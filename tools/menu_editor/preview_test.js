// SPDX-License-Identifier: AGPL-3.0-or-later
// Tests of the game preview of menu_editor.html in Node (no browser, no DOM).
//   node tools/menu_editor/preview_test.js
// For the built-in layout, the preview model gives every page, row, label, value and help of the
// menu_dump baselines (tools/test/menu_dump/<en|uk|es>.<pc|switch>.txt) byte for byte. The values of
// rows whose handler draws the value in C are copied from those baselines when the page is built, so
// for them the test only checks the lookup; labels, help lines and the toggle, number and choice values
// are made by the model. Also: the box geometry of DrawMain/Box, the scroll bar and the width check.
'use strict';
const fs = require('fs');
const path = require('path');
const vm = require('vm');
const assert = require('assert');

const root = path.resolve(__dirname, '..', '..');
const page = fs.readFileSync(path.join(__dirname, 'menu_editor.html'), 'utf8');
const sandbox = { TextEncoder, console };
vm.createContext(sandbox);
for (const id of ['model', 'preview-model']) {
  const m = new RegExp(`<script id="${id}">([\\s\\S]*?)<\\/script>`).exec(page);
  assert(m, `no ${id} script in menu_editor.html`);
  vm.runInContext(m[1], sandbox);
}
const M = sandbox.MenuModel, P = sandbox.MenuPreview;
let n = 0;
const ok = (cond, msg) => { assert(cond, msg); n++; };

// the default against every baseline
for (const lang of ['en', 'uk', 'es']) {
  for (const plat of ['pc', 'switch']) {
    const file = path.join(root, 'tools/test/menu_dump', `${lang}.${plat}.txt`);
    const doc = M.def();
    const want = fs.readFileSync(file, 'utf8').split('\n').filter(l => l && !l.startsWith('#')).map(l => l.split('\t'));
    const got = [];
    doc.cats.forEach((c, p) => P.pageRows(doc, p, plat).forEach(id => got.push([c.id, id])));
    const shown = new Set(got.map(g => g[1]));
    Object.keys(doc.rows).filter(id => !shown.has(id) && !M.refs(doc).has(id)).forEach(id => got.push(['none', id]));
    assert.deepStrictEqual(got.map(g => g.join('/')), want.map(w => w[0] + '/' + w[1]), `${lang} ${plat}: the rows of the pages`);
    for (const [cat, id, label, value, help] of want) {
      const where = `${lang} ${plat} ${cat}/${id}`;
      ok(P.toDump(lang, P.label(doc, id, lang, null)) === label, `${where}: label ${P.toDump(lang, P.label(doc, id, lang, null))} != ${label}`);
      const v = P.value(doc, id, lang, plat);
      ok((v ? P.toDump(lang, v) : '-') === value, `${where}: value ${v && P.toDump(lang, v)} != ${value}`);
      ok(P.toDump(lang, P.help(doc, id, lang, null)) === help, `${where}: help`);
    }
  }
}

// the page opens with the shipped translations (tools/lang/<xx>/menu.json): they give the same text as the port words
{
  const page2 = fs.readFileSync(path.join(__dirname, 'menu_editor.html'), 'utf8');
  const shipped = JSON.parse(/const SHIPPED = (\{[\s\S]*?\});\n/.exec(page2)[1]);
  const doc = M.def();
  for (const lang of ['uk', 'es']) {
    const file = JSON.parse(fs.readFileSync(path.join(root, 'tools/lang', lang, 'menu.json'), 'utf8'));
    assert.deepStrictEqual(shipped[lang], file, `${lang}: the inlined translation is tools/lang/${lang}/menu.json`);
    // Save to cloud sends every language: the shipped ones must not stop it with a warning
    ok(M.validateTr(file, doc).length === 0, `${lang}: ${JSON.stringify(M.validateTr(file, doc).slice(0, 3))}`);
    for (const id of Object.keys(doc.rows)) {
      ok(P.toDump(lang, P.label(doc, id, lang, file)) === P.toDump(lang, P.label(doc, id, lang, null)), `${lang} ${id}: the shipped label differs from the port word`);
      ok(P.toDump(lang, P.help(doc, id, lang, file)) === P.toDump(lang, P.help(doc, id, lang, null)), `${lang} ${id}: the shipped help differs`);
    }
  }
}

// the value of a toggle, number or choice row is made by the model, not copied
{
  const doc = M.def();
  const made = Object.keys(doc.rows).filter(id => ['toggle', 'number', 'choice'].includes(doc.rows[id].type) && !(doc.rows[id].handler && P.D.values.en.pc[doc.rows[id].handler]));
  ok(made.length > 30, 'most value rows are made by the model: ' + made.length);
  doc.rows.stick_dead.format = '%d PERCENT';
  ok(P.toDump('en', P.value(doc, 'stick_dead', 'en', 'pc')) === '35 PERCENT');
  doc.rows.fps.type = 'toggle';
  ok(P.toDump('en', P.value(doc, 'minimap', 'en', 'pc')) === '< ON >');
}

// the values follow the defaults of the layout, for the platform of the preview
{
  const doc = M.def();
  const val = (id, lang, plat) => P.toDump(lang, P.value(doc, id, lang, plat));
  ok(M.setDefault(doc, 'overlay', 'both', 1) === null && val('overlay', 'en', 'pc') === '< ON >' && val('overlay', 'en', 'switch') === '< ON >');
  ok(M.setDefault(doc, 'minimap', 'pc', 0) === null && val('minimap', 'en', 'pc') === '< OFF >' && val('minimap', 'en', 'switch') === '< ON >', 'the PC only');
  ok(M.setDefault(doc, 'minimap_size', 'switch', '5x3') === null && val('minimap_size', 'en', 'switch') === '< 5X3 >' && val('minimap_size', 'en', 'pc') === '< 4X4 >');
  ok(M.setDefault(doc, 'stick_dead', 'both', 50) === null && val('stick_dead', 'en', 'pc') === '< 50% >', val('stick_dead', 'en', 'pc'));
  ok(val('overlay', 'uk', 'pc') !== P.toDump('uk', P.value(M.def(), 'overlay', 'uk', 'pc')), 'uk: the ON word of the pack');
  // the scene of the page draws them
  const qol = doc.cats.findIndex(c => c.id === 'qol');
  const line = plat => P.toDump('en', P.scene(doc, qol, { lang: 'en', plat }).rows.find(r => r.id === 'minimap_size').value);
  ok(line('pc') === '< 4X4 >' && line('switch') === '< 5X3 >');
  // a row the C code draws: the baseline while the default is the built-in menu's, else the plain word (approximate)
  ok(val('scale', 'en', 'pc') === '< MAX' && !P.value(doc, 'scale', 'en', 'pc').approx);
  ok(M.setDefault(doc, 'scale', 'pc', 3) === null && val('scale', 'en', 'pc') === '< 3 >' && P.value(doc, 'scale', 'en', 'pc').approx && val('scale', 'en', 'switch') === '< MAX');
  ok(M.setDefault(doc, 'fullscreen', 'pc', 0) === null && val('fullscreen', 'en', 'pc') === '< OFF >');
  // the built-in Switch value of rewind (0) shows on a rewind row
  M.addRow(doc, { kind: 'key', key: 'rewind' }, 2);
  ok(val('rewind', 'en', 'pc') === '< ON >' && val('rewind', 'en', 'switch') === '< OFF >', 'rewind: on on the PC, off on the Switch');
  // a reset gives the value of the program, which differs from the built-in menu
  for (const k of Object.keys(doc.defaults)) M.resetDefault(doc, k);
  ok(val('overlay', 'en', 'pc') === '< OFF >' && P.value(doc, 'scale', 'en', 'pc').approx);
}

// the balance rows follow the balance_set and balance_toggles defaults (Balance_UsesSaturn, Balance_DisplayedSet)
{
  const doc = M.def();
  const val = (id, lang) => P.toDump(lang, P.value(doc, id, lang, 'pc'));
  const bal = Object.keys(doc.rows).filter(id => (M.HANDLERS.get(doc.rows[id].handler) || {}).balance);
  ok(bal.length === 13, 'balance rows: ' + bal.length);
  ok(M.setDefault(doc, 'balance_set', 'both', 'saturn') === null && val('balance_set', 'en') === '< SATURN >' && !P.value(doc, 'balance_set', 'en', 'pc').approx);
  ok(bal.every(id => val(id, 'en') === '< SATURN >'), 'the saturn set: every rule SATURN');
  ok(val('balance_set', 'uk') !== P.toDump('uk', P.value(M.def(), 'balance_set', 'uk', 'pc')), 'uk: the word of the set');
  ok(M.setDefault(doc, 'balance_toggles', 'both', 1 << 10) === null && val('balance_set', 'en') === '< CUSTOM >');
  ok(val('balance_bat_pentagram', 'en') === '< SATURN >' && val('balance_wing_smash', 'en') === '< PS1 >', 'the toggles: one bit each');
}

// the box: the top page (9 rows, en) and the developer page (a long one: a scroll bar)
{
  const doc = M.def();
  const top = P.scene(doc, 0, { lang: 'en', plat: 'pc', sel: 0 });
  ok(top.n === 9 && !top.bar && top.vis === 9, 'top page: 9 rows, no bar');
  ok(top.box.h === 9 * 12 - 5 + 16&& top.box.x === Math.trunc((256 - top.box.w) / 2), JSON.stringify(top.box));
  const dev = doc.cats.findIndex(c => c.id === 'developer');
  const d = P.scene(doc, dev, { lang: 'en', plat: 'pc', sel: 20 });
  ok(d.bar && d.vis === 11 && d.top === 10, 'the selected row scrolls into view: top ' + d.top);
  ok(d.ops.some(o => o.rect && o.rgb.join() === '220,220,220'), 'a scroll thumb');
  ok(d.ops.filter(o => o.text && o.rgb.join() === '255,255,64').length === 2, 'the selected line and the hint are yellow');
  ok(P.lineAt(d, d.box.x + 10, d.box.y + 8 + 12 * 3) === d.top + 3, 'a click finds its line');
  // the width check: a long label goes red
  doc.rows.fps.label = 'A VERY LONG LABEL OF THE FPS ROW TOO WIDE';
  const w = P.scene(doc, dev, { lang: 'en', plat: 'pc', selId: 'fps' });
  ok(w.rows.find(r => r.id === 'fps').over && !w.rows.find(r => r.id === 'overlay').over, 'a too wide row is flagged');
  ok(w.rows[w.sel].id === 'fps', 'selId picks the row');
  // switch: the PC-only row is not in the display page
  const disp = doc.cats.findIndex(c => c.id === 'display');
  ok(P.pageRows(doc, disp, 'pc').includes('fullscreen') && !P.pageRows(doc, disp, 'switch').includes('fullscreen'));
  // a translation entry wins over the port word
  ok(P.toDump('uk', P.label(doc, 'scale', 'uk', { scale: 'Розмір' })) !== P.toDump('uk', P.label(doc, 'scale', 'uk', null)));
}
// --over FILE: the rows tools/lang/menu_lang.py width flags for the default (run.py writes it, one
// "lang view page row" a line); the red rows of the preview must be the same
if (process.argv.includes('--over')) {
  const want = fs.readFileSync(process.argv[process.argv.indexOf('--over') + 1], 'utf8').split('\n').filter(Boolean).sort();
  const doc = M.def(), got = [];
  for (const lang of ['en', 'uk', 'es']) for (const plat of ['pc', 'switch']) {
    doc.cats.forEach((c, p) => P.scene(doc, p, { lang, plat }).rows.filter(r => r.over).forEach(r => got.push(`${lang} ${plat} ${c.id} ${r.id}`)));
  }
  assert.deepStrictEqual(got.sort(), want, 'the red rows differ from menu_lang.py width');
}
console.log(`menu_editor preview_test ok (${n} checks)`);
