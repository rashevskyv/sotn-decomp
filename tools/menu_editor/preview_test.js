// SPDX-License-Identifier: AGPL-3.0-or-later
// Tests of the game preview of menu_editor.html in Node (no browser, no DOM).
//   node tools/menu_editor/preview_test.js [--over FILE] [--dump-menu EXE [--es-pack DIR]]
// For the built-in layout, the preview model gives every page, row, label, value and help of the
// menu_dump baselines (tools/test/menu_dump/<en|uk|es>.<pc|switch>.txt) byte for byte. The model builds
// labels, help, standard values and the C handler values covered by this task. The remaining C
// handler values come from the baselines. Also: the box geometry of DrawMain/Box, the scroll bar and the width check.
// --dump-menu EXE (a Linux build of the game): the nine rows the C handlers draw (scale, language, voice_set,
// button_marks, menu_confirm, look_stick_range_px, rumble, rumble_balance, jp_cards) are compared with a live
// `EXE --dump-menu <lang> [--dump-menu-switch] --menu-json LAYOUT` for every value the editor accepts, in en, uk
// and es (es needs --es-pack: the es pack folder) and on both views; the layout is the editor's own export.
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
      // Until the hint words ship, menu.json supplies this translation.
      // The built-in English fallback is checked against both dumps above.
      if (id === 'hint_add' && P.texts(doc, id).word < 0) {
        const [label, help] = lang === 'uk'
          ? ['Додати підказку тут', 'Зберігає знімок цього місця як мітку на мапі.']
          : ['Añadir pista aquí', 'Guarda una imagen del lugar como marca.'];
        assert.deepStrictEqual([...P.label(doc, id, lang, file)], P.cells([], lang, label));
        assert.deepStrictEqual([...P.help(doc, id, lang, file)], P.cells([], lang, help));
        continue;
      }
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
  ok(P.toDump('en', P.value(doc, 'minimap', 'en', 'pc')) === '< On >');
}

// the values follow the defaults of the layout, for the platform of the preview
{
  const doc = M.def();
  const val = (id, lang, plat) => P.toDump(lang, P.value(doc, id, lang, plat));
  ok(M.setDefault(doc, 'overlay', 'both', 1) === null && val('overlay', 'en', 'pc') === '< On >' && val('overlay', 'en', 'switch') === '< On >');
  ok(M.setDefault(doc, 'minimap', 'pc', 0) === null && val('minimap', 'en', 'pc') === '< Off >' && val('minimap', 'en', 'switch') === '< On >', 'the PC only');
  ok(M.setDefault(doc, 'minimap_size', 'switch', '5x3') === null && val('minimap_size', 'en', 'switch') === '< 5x3 >' && val('minimap_size', 'en', 'pc') === '< 11x7 >');
  ok(M.setDefault(doc, 'stick_dead', 'both', 50) === null && val('stick_dead', 'en', 'pc') === '< 50% >', val('stick_dead', 'en', 'pc'));
  ok(val('overlay', 'uk', 'pc') !== P.toDump('uk', P.value(M.def(), 'overlay', 'uk', 'pc')), 'uk: the ON word of the pack');
  // the scene of the page draws them
  const qol = doc.cats.findIndex(c => c.id === 'qol');
  ok(M.place(doc, 'minimap_size', qol, 0) === null); // not listed by default
  const line = plat => P.toDump('en', P.scene(doc, qol, { lang: 'en', plat }).rows.find(r => r.id === 'minimap_size').value);
  ok(line('pc') === '< 11x7 >' && line('switch') === '< 5x3 >');
  // scale follows ValScale for both built-in and changed defaults
  ok(val('scale', 'en', 'pc') === '< Max' && !P.value(doc, 'scale', 'en', 'pc').approx);
  ok(M.setDefault(doc, 'scale', 'pc', 3) === null && val('scale', 'en', 'pc') === '< 3 >' && !P.value(doc, 'scale', 'en', 'pc').approx && val('scale', 'en', 'switch') === '< Max', 'scale 3 on the PC only');
  // a handler the page does not model stays the plain word, marked approximate
  ok(M.setDefault(doc, 'aspect', 'pc', '16:9') === null && val('aspect', 'en', 'pc') === '< 16:9 >' && P.value(doc, 'aspect', 'en', 'pc').approx);
  ok(M.setDefault(doc, 'fullscreen', 'pc', 0) === null && val('fullscreen', 'en', 'pc') === '< Off >');
  // the built-in Switch value of rewind (0) shows on a rewind row
  M.addRow(doc, { kind: 'key', key: 'rewind' }, 2);
  ok(val('rewind', 'en', 'pc') === '< On >' && val('rewind', 'en', 'switch') === '< Off >', 'rewind: on on the PC, off on the Switch');
  // a reset gives the value of the program, which differs from the built-in menu
  for (const k of Object.keys(doc.defaults)) M.resetDefault(doc, k);
  ok(val('overlay', 'en', 'pc') === '< Off >' && val('scale', 'en', 'pc') === '< 5 >' && !P.value(doc, 'scale', 'en', 'pc').approx, val('scale', 'en', 'pc'));
}

// the balance rows follow the balance_set and balance_toggles defaults (Balance_UsesSaturn, Balance_DisplayedSet)
{
  const doc = M.def();
  const val = (id, lang) => P.toDump(lang, P.value(doc, id, lang, 'pc'));
  const bal = Object.keys(doc.rows).filter(id => (M.HANDLERS.get(doc.rows[id].handler) || {}).balance);
  ok(bal.length === 13, 'balance rows: ' + bal.length);
  ok(M.setDefault(doc, 'balance_set', 'both', 'saturn') === null && val('balance_set', 'en') === '< Saturn >' && !P.value(doc, 'balance_set', 'en', 'pc').approx);
  ok(bal.every(id => val(id, 'en') === '< Saturn >'), 'the saturn set: every rule Saturn');
  // the built-in default is the Saturn set, so compare with the PS1 set
  const ps1 = M.def();
  M.setDefault(ps1, 'balance_set', 'both', 'ps1');
  ok(val('balance_set', 'uk') !== P.toDump('uk', P.value(ps1, 'balance_set', 'uk', 'pc')), 'uk: the word of the set');
  ok(M.setDefault(doc, 'balance_toggles', 'both', 1 << 10) === null && val('balance_set', 'en') === '< Custom >');
  ok(val('balance_bat_pentagram', 'en') === '< Saturn >' && val('balance_wing_smash', 'en') === '< PS1 >', 'the toggles: one bit each');
}

// the box: the top page (9 rows, en) and the balance page (a long one: a scroll bar)
{
  const doc = M.def();
  const top = P.scene(doc, 0, { lang: 'en', plat: 'pc', sel: 0 });
  ok(top.n === 9 && !top.bar && top.vis === 9, 'top page: 9 rows, no bar');
  ok(top.box.h === 9 * 12 - 5 + 16&& top.box.x === Math.trunc((256 - top.box.w) / 2), JSON.stringify(top.box));
  const dev = doc.cats.findIndex(c => c.id === 'overlays');
  const bal = doc.cats.findIndex(c => c.id === 'balance');
  const d = P.scene(doc, bal, { lang: 'en', plat: 'pc', sel: 13 });
  ok(d.bar && d.vis === 11 && d.top === 3, 'the selected row scrolls into view: top ' + d.top);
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
// the values of the C handlers by their examples (the live dump below checks them all), with no game
{
  const doc = M.def();
  const val = (id, lang = 'en', plat = 'pc') => P.toDump(lang, P.value(doc, id, lang, plat));
  const set = (k, plat, v) => assert.strictEqual(M.setDefault(doc, k, plat, v), null, `${k} ${v}`);
  set('rumble_balance', 'both', -20); ok(val('rumble_balance') === '< L100 R80 >', val('rumble_balance'));
  set('rumble_balance', 'both', 20); ok(val('rumble_balance') === '< L80 R100 >');
  set('rumble_balance', 'both', 0); ok(val('rumble_balance') === '< L100 R100 >');
  set('buttons', 'both', 'switch'); ok(val('button_marks') === '< Nintendo >');
  set('buttons', 'both', 'psx'); ok(val('button_marks') === '< PlayStation >');
  set('buttons', 'both', 'auto'); ok(val('button_marks', 'en', 'switch') === '< Auto: PS >', 'the headless dump has the PlayStation set for auto');
  set('menu_confirm', 'both', 'east'); ok(val('menu_confirm') === '< \\x02 >', val('menu_confirm'));
  set('menu_confirm', 'both', 'right'); ok(val('menu_confirm') === '< \\x02 >');
  set('menu_confirm', 'both', 'bottom'); ok(val('menu_confirm') === '< \\x03 >');
  set('menu_confirm', 'both', 'auto'); ok(val('menu_confirm') === '< Auto: \\x03 >');
  set('look_stick_range_px', 'both', 0); ok(val('look_stick_range_px') === '< Off >');
  set('look_stick_range_px', 'both', 77); ok(val('look_stick_range_px') === '< 77 >');
  set('scale', 'both', 1); ok(val('scale') === '  1 >');
  set('scale', 'both', 'max'); ok(val('scale') === '< Max' && !P.value(doc, 'scale', 'en', 'pc').approx);
  set('jp_cards', 'both', 'jp'); ok(val('jp_cards') === '< Japanese >');
  set('jp_cards', 'both', 'off'); ok(val('jp_cards') === '< Off >');
  set('rumble', 'both', 'damage'); ok(val('rumble') === '< Damage >');
  // the voice set is taken as chosen (the clips are assumed): the note of the page says so
  set('voice', 'both', 'jp'); ok(val('voice_set') === '< Japanese >' && P.value(doc, 'voice_set', 'en', 'pc').assumes === 'voice');
  set('voice', 'both', 'psp'); ok(val('voice_set') === '< PSP English >');
  M.resetDefault(doc, 'voice'); ok(val('voice_set') === '< PS1 English >' && !P.value(doc, 'voice_set', 'en', 'pc').assumes);
  ok(/The preview assumes the selected voice clips are installed/.test(page) && !/\(scale, aspect, voice\.\.\.\)/.test(page), 'the note of the page');
  // the language: no override shows the viewed language (as the dump); an override shows its word (the restart is told by the help line)
  // a language by its name in the viewed language, never its code (owner)
  const langVal = (l, i, en) => P.toDump(l, P.add(P.word(P.add([], l, '< '), l, P.D.P.P_LANG_EN + i, en), l, ' >'));
  ok(['en', 'uk', 'es'].every((l, i) => val('language', l) === langVal(l, i, ['English', 'Ukrainian', 'Spanish'][i])), 'no override: the viewed language');
  ok(!/< (EN|UK|ES) >/.test(val('language', 'en')), 'no language code');
  set('language', 'pc', 'es');
  ok(val('language', 'en', 'pc') === '< Spanish >', val('language', 'en', 'pc'));
  ok(val('language', 'es', 'pc') === langVal('es', 2, 'Spanish') && val('language', 'en', 'switch') === '< English >', 'es default in es, English on the Switch');
  // a row that a saved layout moved, renamed or rewired shows by its handler, not by its id or ini key
  const d2 = M.def();
  d2.rows.look_stick_range_px.ini = 'stick_dead'; d2.rows.moved = { ...d2.rows.rumble_balance }; delete d2.rows.rumble_balance;
  assert.strictEqual(M.setDefault(d2, 'rumble_balance', 'pc', -20), null); assert.strictEqual(M.setDefault(d2, 'look_stick_range_px', 'pc', 0), null);
  ok(P.toDump('en', P.value(d2, 'moved', 'en', 'pc')) === '< L100 R80 >' && P.toDump('en', P.value(d2, 'look_stick_range_px', 'en', 'pc')) === '< Off >', 'by the handler');
}

// the game applies different auto button sets and rounds vibration balance during startup.
// An existing layout can set a common default and override it for just one platform.
{
  const file = JSON.parse(M.serializeLayout(M.def()));
  for (const [all, sw, pcGame, swGame, pcDump, swDump] of [
    [-23, 23, '< L100 R80 >', '< L80 R100 >', '< L100 R77 >', '< L77 R100 >'],
    [23, -23, '< L80 R100 >', '< L100 R80 >', '< L77 R100 >', '< L100 R77 >'],
    [-4, 4, '< L100 R100 >', '< L100 R100 >', '< L100 R96 >', '< L96 R100 >'],
  ]) {
    file.defaults = { all: { rumble_balance: all }, switch: { rumble_balance: sw } };
    const doc = M.parseLayout(JSON.stringify(file)).doc;
    for (const [plat, marks, gameBalance, dumpBalance] of [
      ['pc', '< Auto: PS >', pcGame, pcDump],
      ['switch', '< Auto: Nintendo >', swGame, swDump],
    ]) {
      const shown = id => {
        const index = doc.cats.findIndex(c => c.rows.includes(id));
        const scene = P.scene(doc, index, { lang: 'en', plat });
        return P.toDump('en', scene.rows.find(r => r.id === id).value);
      };
      ok(shown('button_marks') === marks, plat + ': auto button set in the scene');
      ok(shown('rumble_balance') === gameBalance, plat + ': startup rumble balance');
      ok(P.toDump('en', P.value(doc, 'button_marks', 'en', plat)) === '< Auto: PS >', plat + ': auto button set in the dump');
      ok(P.toDump('en', P.value(doc, 'rumble_balance', 'en', plat)) === dumpBalance, plat + ': raw rumble balance in the dump');
    }
  }
}

// explicit marks in the scene: the confirm default and the button set decide; auto keeps the hardware of the
// platform (south on the PC, east on the Switch); an explicit default is shown as it is, never swapped twice
{
  const m = P.D.marks;
  ok(['switch', 'xbox', 'pc'].every(k => m[k].length === 4 && m[k].every(g => g.length === 11 && g.every(r => r.length === 11))), 'a mark is 11 x 11');
  ok(JSON.stringify(m.xbox[1]) !== JSON.stringify(m.pc[1]) && JSON.stringify(m.xbox[1]) !== JSON.stringify(m.switch[1]), 'the east marks of the three sets differ');
  ok(P.width('en', [2]) === 12 && P.width('uk', [P.FE, 2]) === 12 && P.MARK_W === 11, 'a mark is 11 px and 1 px follows it');
  for (const lang of ['en', 'uk']) {
    // where the mark byte n stands in a line (en: the code, uk: the code after FE), or -1
    const at = (codes, n) => codes.findIndex((c, i) => c === n && (lang === 'en' || codes[i - 1] === P.FE));
    for (const plat of ['pc', 'switch']) {
      const hw = plat === 'switch' ? 'switch' : 'pc';
      // [confirm default, the OK mark in the scene (2 east, 3 south), buttons default, the set of the canvas]
      const cases = [['auto', plat === 'switch' ? 2 : 3, 'auto', hw], ['east', 2, 'xbox', 'xbox'], ['right', 2, 'xbox', 'xbox'], ['south', 3, 'xbox', 'xbox'], ['bottom', 3, 'xbox', 'xbox'],
                     ['east', 2, 'psx', 'pc'], ['south', 3, 'switch', 'switch'], ['right', 2, 'auto', hw], ['bottom', 3, 'psx', 'pc']];
      const scenes = {};
      for (const [cf, okMark, bs, set] of cases) {
        const doc = M.def();
        assert.strictEqual(M.setDefault(doc, 'menu_confirm', plat, cf), null);
        assert.strictEqual(M.setDefault(doc, 'buttons', plat, bs), null);
        const sc = P.scene(doc, doc.cats.findIndex(c => c.id === 'controls'), { lang, plat, selId: 'menu_confirm' });
        const row = sc.rows.find(r => r.id === 'menu_confirm'), where = `${lang} ${plat} confirm ${cf} buttons ${bs}`;
        ok(at(row.line, okMark) >= 0 && at(row.line, 5 - okMark) < 0, `${where}: the mark of the row`);
        const hint = sc.ops.find(o => o.text && o.at[1] === sc.box.y + sc.box.h + 4).text;
        ok(at(hint, okMark) >= 0 && at(hint, 5 - okMark) > at(hint, okMark), `${where}: the hint is OK then BACK`);
        ok(sc.east === (okMark === 2) && sc.set === set && sc.ops.every(o => !o.text || o.set === set), `${where}: the button set ${sc.set}`);
        scenes[cf + '/' + bs] = { sc, row };
      }
      // east and south have marks of the same size: the box, the row and the hint do not move
      const [e, so] = [scenes['east/xbox'], scenes['south/xbox']];
      ok(e.sc.box.w === so.sc.box.w && e.sc.box.h === so.sc.box.h && P.width(lang, e.row.line) === P.width(lang, so.row.line), `${lang} ${plat}: the same geometry`);
      ok(scenes['right/xbox'].row.line.join() === e.row.line.join() && scenes['bottom/xbox'].row.line.join() === so.row.line.join(), `${lang} ${plat}: right and bottom are east and south`);
    }
    // the hardware default: the Switch swaps the dumped marks once, the PC not at all
    const a = p => P.scene(M.def(), M.def().cats.findIndex(c => c.id === 'controls'), { lang, plat: p, selId: 'menu_confirm' });
    ok(at(a('pc').rows.find(r => r.id === 'menu_confirm').line, 3) >= 0 && at(a('switch').rows.find(r => r.id === 'menu_confirm').line, 2) >= 0, `${lang}: auto is south on the PC and east on the Switch`);
  }
}

// --dump-menu EXE: the rows of the C handlers against a live dump of the game (see the head of the file)
const argOf = name => process.argv.includes(name) ? process.argv[process.argv.indexOf(name) + 1] : null;
if (process.argv.includes('--dump-menu')) {
  assert(argOf('--dump-menu'), '--dump-menu needs a game executable path');
  const cp = require('child_process'), os = require('os');
  const exe = path.resolve(argOf('--dump-menu')), esPack = argOf('--es-pack') ? path.resolve(argOf('--es-pack')) : null;
  assert(fs.statSync(exe).isFile(), `--dump-menu: no game at ${exe}`);
  assert(!esPack || fs.statSync(esPack).isDirectory(), `--es-pack: no folder ${esPack}`);
  // row id of the default layout -> the ini key whose default it shows
  const ROWS = { scale: 'scale', language: 'language', voice_set: 'voice', button_marks: 'buttons', menu_confirm: 'menu_confirm',
                 look_stick_range_px: 'look_stick_range_px', rumble: 'rumble', rumble_balance: 'rumble_balance', jp_cards: 'jp_cards' };
  // every value the editor takes for a key: each integer, each name and each alias
  const accepted = key => {
    const d = M.DKEYS.get(key), out = [];
    if (d.type === 'int') for (let v = d.min; v <= d.max; v++) out.push(v);
    else out.push(...d.choices);
    return out.concat(d.extra);
  };
  const vals = {};
  for (const [id, key] of Object.entries(ROWS)) {
    vals[key] = accepted(key);
    ok(M.def().rows[id] && P.C_KEY[M.def().rows[id].handler] === key, `${id}: its handler shows the default of ${key}`);
  }
  const steps = Math.max(...Object.values(vals).map(a => a.length));
  // the PC and Switch walk the value lists in opposite directions, so both views see every value
  const build = i => {
    const doc = M.def();
    for (const [key, a] of Object.entries(vals)) {
      assert.strictEqual(M.setDefault(doc, key, 'pc', a[i % a.length]), null, `${key} pc ${a[i % a.length]}`);
      assert.strictEqual(M.setDefault(doc, key, 'switch', a[a.length - 1 - (i % a.length)]), null, `${key} switch`);
    }
    return doc;
  };
  // the rows renamed, rewired to another ini key and put on other pages: the handler still decides
  const moved = doc => {
    const ids = {}, pages = doc.cats.map((c, p) => p).filter(p => p > 0 && doc.cats[p].id !== 'developer');
    const rewire = { look_stick_range_px: 'stick_dead', rumble_balance: 'rumble_min', menu_confirm: 'minimap_size', jp_cards: 'minimap_size', rumble: 'sound_mode' };
    Object.keys(ROWS).forEach((id, k) => {
      const nid = 'moved_' + id;
      doc.rows[nid] = { ...doc.rows[id], ...(rewire[id] ? { ini: rewire[id] } : {}) };
      delete doc.rows[id];
      doc.cats.forEach(c => { const at = c.rows.indexOf(id); if (at >= 0) c.rows.splice(at, 1); });
      doc.cats[pages[k % pages.length]].rows.push(nid);
      ids[id] = nid;
    });
    return ids;
  };
  const env = { ...process.env };
  delete env.DISPLAY; delete env.WAYLAND_DISPLAY;
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'preview_dump_'));
  let runs = 0;
  const skipped = new Set();
  try {
    // the clips Voice_SetAvailable looks for (it opens voice/<set>/358.pcm): with them jp and psp can be chosen
    for (const vs of ['jp', 'psp']) {
      fs.mkdirSync(path.join(tmp, 'voice', vs), { recursive: true });
      fs.writeFileSync(path.join(tmp, 'voice', vs, '358.pcm'), '');
    }
    if (esPack) { fs.mkdirSync(path.join(tmp, 'lang')); fs.symlinkSync(esPack, path.join(tmp, 'lang', 'es'), 'dir'); }
    const layout = path.join(tmp, 'layout.json');
    // one dump of the game for a layout, and the nine rows against the preview
    const dump = (lang, plat, doc, ids) => {
      fs.writeFileSync(layout, M.serializeLayout(doc));
      const args = ['--dump-menu', lang, ...(plat === 'switch' ? ['--dump-menu-switch'] : []), '--menu-json', layout];
      const r = cp.spawnSync(exe, args, { cwd: tmp, env, encoding: 'utf8', timeout: 60000, maxBuffer: 1 << 24 });
      runs++;
      const where = `${lang} ${plat}`;
      assert(r.status === 0, `${where}: --dump-menu exit ${r.status} ${r.error || ''}: ${String(r.stderr).slice(-400)}`);
      assert(!/built-in menu|skipped|ignored/.test(r.stderr), `${where}: the game refused the layout: ${r.stderr.slice(-400)}`);
      const got = new Map(r.stdout.split('\n').filter(l => l && !l.startsWith('#')).map(l => l.split('\t')).map(f => [f[1], f]));
      assert(got.size > 40, `${where}: the dump has ${got.size} rows`);
      for (const id of Object.keys(ROWS)) {
        const row = ids[id], f = got.get(row);
        assert(f, `${where}: no row ${row} in the dump`);
        const want = P.toDump(lang, P.value(doc, row, lang, plat)), pages = doc.cats.filter(c => c.rows.includes(row)).map(c => c.id);
        ok(f[3] === want, `${where} ${row}: the game draws ${f[3]}, the preview ${want}; defaults ${JSON.stringify(doc.defaults[ROWS[id]])}`);
        // a hidden row (jp_cards in the built-in menu) is dumped with the page "none"
        ok(pages.length ? pages.includes(f[0]) : f[0] === 'none', `${where} ${row}: the page ${f[0]} is not one of ${pages}`);
      }
    };
    const same = Object.fromEntries(Object.keys(ROWS).map(id => [id, id]));
    for (let i = 0; i < steps; i++) {
      const doc = build(i), doc2 = i % 12 === 0 || i === steps - 1 ? build(i) : null, ids2 = doc2 && moved(doc2);
      for (const lang of ['en', 'uk', 'es']) {
        if (lang === 'es' && !esPack) { skipped.add(lang); continue; }
        for (const plat of ['pc', 'switch']) {
          dump(lang, plat, doc, same);
          if (doc2) dump(lang, plat, doc2, ids2);
        }
      }
    }
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
  console.log(`menu_editor preview_test: ${steps} steps, ${runs} live dumps equal` + (skipped.size ? `; ${[...skipped].join()} skipped (no --es-pack)` : ''));
}

// the Options of the title screen: the rows of a title page as text, on/off with no "< >", defaults followed
{
  const doc = M.def(), root = doc.cats.findIndex(c => c.id === M.TITLE);
  const top = P.titleScene(doc, root, { lang: 'en', plat: 'pc' });
  ok(top.n === P.pageRows(doc, root, 'pc').length && top.head === 'Options', 'title rows, folders too');
  ok(top.rows.find(r => r.id === 'cat_title_cheats').valueText === '' && top.rows.find(r => r.id === 'cat_title_cheats').labelText === 'Cheats', 'a folder has its name and no value');
  const p = doc.cats.findIndex(c => c.id === 'title_improvements');
  const en = P.titleScene(doc, p, { lang: 'en', plat: 'pc' });
  ok(en.n === P.pageRows(doc, p, 'pc').length && en.vis === Math.min(11, en.n) && en.head === 'Improvements','a folder is headed by its name: ' + en.head);
  const t = en.rows.find(r => doc.rows[r.id].type === 'toggle');
  ok(t && /^(On|Off)( |$)/.test(t.valueText), 'a title toggle is a word: ' + (t && t.valueText));
  ok(en.rows.find(r => doc.rows[r.id].handler === 'back').valueText === '', 'BACK has no value');
  const last = P.titleScene(doc, p, { lang: 'en', plat: 'pc', selId: en.rows[en.n - 1].id });
  ok(last.sel === en.n - 1 && last.top === en.n - last.vis, 'the selected row is on screen');
  const uk = P.titleScene(doc, p, { lang: 'uk', plat: 'pc', tr: { [t.id]: 'Ґанок їжі' } });
  const u = uk.rows.find(r => r.id === t.id);
  ok(u.labelText.toUpperCase() === 'ҐАНОК ЇЖІ', 'uk cells back to text: ' + u.labelText);
  const key = M.defaultKeyOf(doc.rows[t.id]), was = M.getDefault(doc, key, 'pc');
  M.setDefault(doc, key, 'pc', was ? 0 : 1);
  ok(P.titleScene(doc, p, { lang: 'en', plat: 'pc' }).rows.find(r => r.id === t.id).valueText !== t.valueText, 'a changed default changes the title value');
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
