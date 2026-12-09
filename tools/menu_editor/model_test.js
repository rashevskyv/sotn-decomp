// SPDX-License-Identifier: AGPL-3.0-or-later
// Tests of the model of menu_editor.html in Node (no browser, no DOM).
//   node tools/menu_editor/model_test.js [--round-out FILE] [--edit-out FILE]
// Checks: the embedded default is data/menu/menu_default.json; open and save is a round trip;
// the checks of the loader; hide, move, rename and add. --round-out writes the default as the page
// saves it, --edit-out writes a layout with a scripted edit; run.py menu_editor feeds both to the game.
'use strict';
const fs = require('fs');
const path = require('path');
const vm = require('vm');
const assert = require('assert');

const root = path.resolve(__dirname, '..', '..');
const page = fs.readFileSync(path.join(__dirname, 'menu_editor.html'), 'utf8');
const m = /<script id="model">([\s\S]*?)<\/script>/.exec(page);
assert(m, 'no model script in menu_editor.html');
const sandbox = { TextEncoder, console };
vm.createContext(sandbox);
vm.runInContext(m[1], sandbox);
const M = sandbox.MenuModel;
const defText = fs.readFileSync(path.join(root, 'data/menu/menu_default.json'), 'utf8');

let n = 0;
const ok = (cond, msg) => { assert(cond, msg); n++; };
const errs = doc => M.validate(doc).filter(x => x.lvl === 'error');
const warns = doc => M.validate(doc).filter(x => x.lvl === 'warn');
const fresh = () => M.parseLayout(defText).doc;

// the embedded default is the file
const embedded = vm.runInContext('EMBED.defaultText', sandbox);
ok(embedded === defText, 'embedded default differs from data/menu/menu_default.json');

// round trip: open the default, save, same meaning
{
  const a = JSON.parse(defText);
  const text = M.serializeLayout(fresh());
  const b = JSON.parse(text);
  assert.deepStrictEqual(b, a);
  ok(true);
  assert.deepStrictEqual(Object.keys(b.rows), Object.keys(a.rows)); // row order kept
  for (const id of Object.keys(a.rows)) assert.deepStrictEqual(Object.keys(b.rows[id]), Object.keys(a.rows[id]), id); // key order kept
  ok(M.serializeLayout(M.parseLayout(text).doc) === text, 'second save differs');
  ok(/^[\x00-\x7e]*$/.test(text), 'output is not ASCII');
  ok(M.validate(fresh()).length === 0, 'the built-in default has problems: ' + JSON.stringify(M.validate(fresh())));
  ok(M.hiddenIds(fresh()).join() === 'map_100', 'map_100 is the one unreferenced row of the default');
}

// hide / show: hidden rows leave every page and stay in rows
{
  const d = fresh();
  ok(M.hide(d, 'fps') === null);
  ok(!M.refs(d).has('fps') && d.rows.fps, 'a hidden row stays defined');
  ok(M.hiddenIds(d).includes('fps'));
  const out = JSON.parse(M.serializeLayout(d));
  ok(out.rows.fps && !out.categories.some(c => c.rows.includes('fps')));
  ok(errs(d).length === 0 && warns(d).length === 0);
  ok(M.show(d, 'fps', M.def()) === null);
  ok(d.cats[5].rows.join() === fresh().cats[5].rows.join(), 'show puts the row back where it was');
  // blocked
  ok(/BACK/.test(M.hide(d, 'back')), 'BACK cannot be hidden');
  ok(/CLOSE/.test(M.hide(d, 'close')), 'CLOSE cannot be hidden');
  // a row that opens a page cannot be hidden
  const e = fresh();
  ok(/opens a page/.test(M.hide(e, 'cat_developer')) && e.cats[0].rows.includes('cat_developer'));
  ok(M.hide(e, 'cat_cheats') === null, 'a category row with a handler and no page can be hidden');
  // a bad file cannot make the editor fail
  assert.throws(() => M.parseLayout('{"version":1,"categories":[],"rows":{}}'), /top page/);
  // the top page keeps one row
  const t = { cats: [{ id: 'top', rows: ['close'] }], rows: { close: { type: 'action', handler: 'close', label: 'CLOSE' } }, meta: { origin: {} } };
  ok(M.blockHide(t, 'close') !== null);
}

// move between pages and inside one page
{
  const d = fresh();
  ok(M.place(d, 'fps', 1, 0, 5) === null);
  ok(d.cats[1].rows[0] === 'fps' && !d.cats[5].rows.includes('fps'));
  ok(M.place(d, 'fps', 1, 3, 1) === null && d.cats[1].rows[2] === 'fps', 'moving down inside a page adjusts the index');
  ok(M.place(d, 'cat_display', 1, 0, 0) !== null, 'a category row cannot leave the top page');
  ok(M.place(d, 'fps', 1, 0, 1) === null);
  ok(errs(d).length === 0);
  // a full page refuses
  const f = fresh();
  for (let i = 0; i < 40; i++) { const r = M.addRow(f, { kind: 'key', key: 'fps' }, 2); if (r.err) break; }
  ok(f.cats[2].rows.length === 32, 'a page takes 32 rows');
  const before = JSON.stringify(f);
  ok(M.place(f, 'scale', 2, 0, 1) !== null && JSON.stringify(f) === before, 'a refused move changes nothing');
}

// rename: a category row without its own label writes the page
{
  const d = fresh();
  M.setLayoutText(d, 'cat_display', 'label', 'SCREEN');
  ok(d.cats[1].label === 'SCREEN' && d.rows.cat_display.label === undefined);
  M.setLayoutText(d, 'cat_cheats', 'label', 'CHEATING');
  ok(d.rows.cat_cheats.label === 'CHEATING');
  M.setLayoutText(d, 'scale', 'help', 'NEW HELP');
  ok(d.rows.scale.help === 'NEW HELP' && errs(d).length === 0);
  ok(M.checkLayoutText('label', 'Déjà') !== null, 'accents are refused in the layout');
  ok(M.checkLayoutText('label', 'X'.repeat(48)) !== null);
  ok(M.checkLayoutText('label', 'X'.repeat(47)) === null);
  ok(M.checkLayoutText('help', 'X'.repeat(96)) !== null);
  ok(M.checkLayoutText('label', 'A "B"') !== null);
}

// add and delete
{
  const d = fresh();
  const r = M.addRow(d, { kind: 'key', key: 'rewind' }, 2);
  ok(r.id === 'rewind' && d.rows.rewind.type === 'toggle' && d.rows.rewind.ini === 'rewind' && d.cats[2].rows.includes('rewind'));
  ok(errs(d).length === 0, JSON.stringify(errs(d)));
  const s = M.addRow(d, { kind: 'key', key: 'scale' }, 1);
  ok(d.rows[s.id].type === 'custom' && d.rows[s.id].handler === 'scale');
  const fs2 = M.addRow(d, { kind: 'key', key: 'fullscreen' }, 1);
  ok(d.rows[fs2.id].platform === 'pc');
  const a = M.addRow(d, { kind: 'handler', name: 'rumble_test' }, 1);
  ok(d.rows[a.id].type === 'action');
  const c = M.addRow(d, { kind: 'key', key: 'sound_mode' }, 1), cc = M.addRow(d, { kind: 'key', key: 'equip_sort_hand' }, 1), n2 = M.addRow(d, { kind: 'key', key: 'rumble_strength' }, 1);
  ok(d.rows[c.id].type === 'choice' && d.rows[cc.id].type === 'choice' && d.rows[n2.id].type === 'number');
  ok(errs(d).length === 0, JSON.stringify(errs(d)));
  ok(M.deleteRow(d, 'fps', M.def()) !== null, 'a built-in row cannot be deleted');
  ok(M.deleteRow(d, 'rewind', M.def()) === null && !d.rows.rewind && !d.cats[2].rows.includes('rewind'));
  ok(!M.KEYS.has('music_files') && !M.KEYS.has('spawn') && !M.KEYS.has('l2') && !M.KEYS.has('saturn_balance'), 'text, binding and legacy keys are not menu keys');
  ok(M.KEYS.size > 50 && M.HANDLERS.size >= 30);
}

// the loader rules
{
  const bad = (mut, re) => { const d = fresh(); mut(d); const e = errs(d); ok(e.some(x => re.test(x.msg + ' ' + x.rule)), `${re} not found in ${JSON.stringify(e)}`); };
  bad(d => { d.rows.fps.ini = 'nope'; }, /unknown ini/);
  bad(d => { d.rows.fps.handler = 'nope'; }, /unknown handler/);
  bad(d => { d.rows.fps.type = 'bogus'; }, /unknown type/);
  bad(d => { d.rows.scale.type = 'toggle'; }, /custom row/);
  bad(d => { d.rows.fps.label = 'café'; }, /ASCII/);
  bad(d => { d.rows.fps.label = 'X'.repeat(48); }, /at most 47/);
  bad(d => { d.rows.fps.help = 'X'.repeat(96); }, /at most 95/);
  bad(d => { d.rows.stick_dead.format = '%s'; }, /%d/);
  bad(d => { d.rows.stick_dead.format = '%d %d'; }, /%d/);
  bad(d => { d.rows.stick_dead.format = '< %d%% >'; d.rows.stick_dead.format = 'x'; }, /%d/);
  bad(d => { d.rows.fps.step = 0; }, /step/);
  bad(d => { d.rows.fps.restart = 'yes'; }, /restart/);
  bad(d => { d.rows.back.restart = true; }, /restart/);
  bad(d => { d.cats[1].rows.push('cat_cheats'); }, /first page/);
  bad(d => { d.cats[1].rows.push('close'); d.cats[1].rows.push('close'); d.cats[2].rows = []; for (let i = 0; i < 33; i++) d.cats[2].rows.push('fps'); }, /32 rows/);
  bad(d => { d.rows.cat_display.opens = 'nowhere'; }, /not there/);
  bad(d => { d.rows.cat_display.opens = 'top'; }, /top page/);
  bad(d => { d.cats.push({ id: 'x1', rows: ['back'] }, { id: 'x2', rows: ['back'] }, { id: 'x3', rows: ['back'] }, { id: 'x4', rows: ['back'] }); }, /8 pages/);
  bad(d => { for (let i = 0; i < 100; i++) d.rows['extra' + i] = { type: 'toggle', ini: 'fps', label: 'X' }; }, /128 rows/);
  bad(d => { d.rows.fps.label = ''; }, /no label/);
  bad(d => { d.rows.back.handler = 'scale'; }, /action handler/);
  bad(d => { d.rows.fps.handler = 'close'; }, /value row/);
  bad(d => { d.rows.minimap_x.type = 'toggle'; }, /toggle/);
  bad(d => { d.rows.minimap.type = 'choice'; }, /choice/);
  bad(d => { d.rows.jp_cards.type = 'number'; }, /choice/);
  bad(d => { d.rows['bad id'] = { type: 'toggle', ini: 'fps', label: 'X' }; }, /row id/);
  const w = fresh(); w.cats[2].rows = w.cats[2].rows.filter(x => x !== 'back');
  ok(warns(w).some(x => /BACK/.test(x.msg)), 'a page with no BACK row warns');
  const o = fresh(); o.rows.cat_display.opens = 'qol'; o.rows.cat_quality_of_life.opens = 'qol';
  ok(warns(o).some(x => /no row opens page "display"/.test(x.msg)), 'an unreachable page warns');
  const fsr = fresh(); delete fsr.rows.fullscreen.platform;
  ok(errs(fsr).some(x => /PC only/.test(x.msg)), 'fullscreen on all platforms: the Switch has no such handler');
  // review fixes: page port words, an empty format, the top page after the platform filter
  bad(d => { d.cats[1].word = 'x'; }, /word/);
  bad(d => { d.cats[1].help_word = 99999; }, /help_word/);
  { const e = fresh(); e.rows.stick_dead.format = ''; ok(errs(e).length === 0, 'an empty format is the default format'); }
  bad(d => { d.cats[0].rows.forEach(id => { d.rows[id].platform = 'switch'; }); }, /PC the top page has no rows/);
  // the tokens limit: 2048 jsmn tokens
  const big = fresh();
  for (let i = 0; i < 60; i++) big.rows['pad' + i] = { type: 'toggle', ini: 'fps', label: 'X', help: 'Y', word: 1, help_word: 2, step: 1 };
  ok(M.tokens({ a: 1 }) === 3 && M.tokens([1, 'a']) === 3);
  ok(M.stats(big).tokens > 1000);
}

// parse of files that the game would refuse
{
  const rej = (text, re) => assert.throws(() => M.parseLayout(text), re);
  rej('{', /not valid JSON/); rej('[]', /not an object/); rej('{"version":2,"categories":[],"rows":{}}', /version/);
  rej('{"version":1,"rows":{}}', /categories/); rej('{"version":1,"categories":[]}', /rows/);
  rej(defText + ' '.repeat(70000), /too big/);
  ok(true);
  const p = M.parseLayout('{"version":1,"categories":[{"id":"top","rows":["a","zz",5]}],"rows":{"a":{"type":"action","handler":"close","label":"X"},"b":5}}');
  ok(p.notes.length === 3 && p.doc.cats[0].rows.join() === 'a', JSON.stringify(p.notes));
  // nesting: the game refuses more than 8 levels; a very deep file must not overflow the stack
  const deep = n => '{"version":1,"categories":[{"id":"top","rows":["a"]}],"rows":{"a":{"type":"action","handler":"close","label":"X","zz":' + '['.repeat(n) + ']'.repeat(n) + '}}}';
  ok(M.parseLayout(deep(5)).doc && /too deep/.test((() => { try { M.parseLayout(deep(6)); } catch (e) { return e.message; } })()));
  rej(deep(30000), /too deep/);
  ok(M.parseLayout('{"version":1,"categories":[{"id":"top","rows":["a"]}],"rows":{"a":{"type":"action","handler":"close","label":"[[[[[[[[[["}}}').doc, 'brackets in a string do not count');
  // ids that are names of Object.prototype are plain ids
  const q = M.parseLayout('{"version":1,"categories":[{"id":"top","rows":["__proto__","constructor","toString","close"]}],"rows":{"__proto__":{"type":"action","handler":"close","label":"P"},"close":{"type":"action","handler":"close","label":"C","constructor":1}}}');
  ok(q.notes.length === 2 && q.doc.cats[0].rows.join() === '__proto__,close', JSON.stringify(q.notes));
  ok(Object.keys(q.doc.rows).join() === '__proto__,close' && vm.runInContext('({}).type', sandbox) === undefined);
  const qs = JSON.parse(M.serializeLayout(q.doc));
  ok(Object.keys(qs.rows).join() === '__proto__,close' && Object.keys(qs.rows.close).includes('constructor'), 'reserved names survive a save');
  ok(M.parseTr('{"__proto__":"A","constructor":"B"}').map.__proto__ === 'A');
  ok(M.validateTr(M.parseTr('{"constructor":"B"}').map, fresh()).some(x => /no row has this id/.test(x.msg)));
}

// translation files
{
  const d = fresh();
  const t = M.parseTr('{"scale":"Масштаб","scale.help":"x","zzz":"y","fps":""}');
  const v = M.validateTr(t.map, d);
  ok(v.some(x => /empty/.test(x.msg)) && v.some(x => /no row has this id/.test(x.msg)));
  ok(M.validateTr({ a: 'x'.repeat(63) }, d).some(x => x.lvl === 'warn' && /62/.test(x.msg)));
  ok(M.validateTr({ 'bad key': 'x' }, d).some(x => x.lvl === 'error'));
  const out = M.serializeTr({ 'scale.help': 'h', zzz: 'z', scale: 'S', back: 'B' }, d);
  ok(Object.keys(JSON.parse(out)).join() === 'back,scale,scale.help,zzz', out);
  ok(M.validateTr({ scale: 'S', 'scale.help': 'h', back: 'B' }, d).length === 0);
  ok(M.looksLikeLayout(defText) && !M.looksLikeLayout('{"scale":"x"}'));
  // the shipped uk and es examples parse
  for (const lang of ['uk', 'es']) {
    const f = path.join(root, 'tools/lang', lang, 'menu.json');
    if (!fs.existsSync(f)) continue;
    const r = M.parseTr(fs.readFileSync(f, 'utf8'));
    const iss = M.validateTr(r.map, d).filter(x => x.lvl === 'error');
    ok(iss.length === 0, lang + ' ' + JSON.stringify(iss.slice(0, 3)));
  }
}

// the summary against the default
{
  const d = fresh();
  ok(M.diffText(M.diff(d, M.def())) === 'no change');
  M.hide(d, 'fps'); M.hide(d, 'editor');
  M.place(d, 'scale', 1, 5, 1);
  M.setLayoutText(d, 'close', 'label', 'LEAVE');
  M.addRow(d, { kind: 'key', key: 'rewind' }, 2);
  const x = M.diff(d, M.def());
  ok(x.hidden === 2 && x.moved === 1 && x.renamed === 1 && x.added === 1, JSON.stringify(x));
  M.place(d, 'map_100', 1, 0, -1);
  ok(M.diff(d, M.def()).shown === 1);
}

// the built-in default opened and saved, for the game check
if (process.argv.includes('--round-out')) {
  const out = process.argv[process.argv.indexOf('--round-out') + 1];
  fs.writeFileSync(out, M.serializeLayout(fresh()));
}

// an edited layout for the game check: hide + move + rename + add
if (process.argv.includes('--edit-out')) {
  const out = process.argv[process.argv.indexOf('--edit-out') + 1];
  const d = fresh();
  assert.strictEqual(M.hide(d, 'hd_dump'), null);            // a developer row hidden
  assert.strictEqual(M.hide(d, 'show_loading_text'), null);  // one row hidden
  assert.strictEqual(M.place(d, 'minimap', 1, 0, 1), null);  // moved to the top of its page
  assert.strictEqual(M.place(d, 'cat_controls', 0, 1, 0), null); // a category moved up
  assert.strictEqual(M.place(d, 'map_100', 4, 0, -1), null); // a hidden row brought back
  M.setLayoutText(d, 'cat_display', 'label', 'SCREEN');
  M.setLayoutText(d, 'scale', 'label', 'PIXEL SIZE');
  M.addRow(d, { kind: 'key', key: 'rewind' }, 4);
  assert.strictEqual(errs(d).length, 0, JSON.stringify(errs(d)));
  fs.writeFileSync(out, M.serializeLayout(d));
  console.log('wrote', out);
}
console.log(`menu_editor model_test ok (${n} checks)`);
