// SPDX-License-Identifier: AGPL-3.0-or-later
// Tests of the model of menu_editor.html in Node (no browser, no DOM).
//   node tools/menu_editor/model_test.js [--round-out FILE] [--edit-out FILE] [--defaults-out FILE]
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
const P = id => fresh().cats.findIndex(c => c.id === id); // the index of a built-in page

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
  ok(M.hiddenIds(fresh()).sort().join() === 'elevator_front,hud_liquid,jp_cards,map_hero_pulse,menu_fill_screen,relic_hint,relic_toggle,room_edge_fade,sound_rumble_panel',
     'the hidden rows of the default: ' + M.hiddenIds(fresh()));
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
  ok(d.cats[P('developer')].rows.join() === fresh().cats[P('developer')].rows.join(), 'show puts the row back where it was');
  // blocked
  ok(/BACK/.test(M.hide(d, 'back')), 'BACK cannot be hidden');
  ok(/CLOSE/.test(M.hide(d, 'close')), 'CLOSE cannot be hidden');
  // a row that opens a page cannot be hidden
  const e = fresh();
  ok(/opens a page/.test(M.hide(e, 'cat_developer')) && e.cats[0].rows.includes('cat_developer'));
  ok(M.hide(e, 'cat_cheats') === null, 'CHEATS (a category row with a handler) can be hidden');
  ok(errs(e).length === 0 && warns(e).length === 0);
  ok(M.show(e, 'cat_cheats', M.def()) === null && e.cats[0].rows.join() === fresh().cats[0].rows.join());
  // a bad file cannot make the editor fail
  assert.throws(() => M.parseLayout('{"version":1,"categories":[],"rows":{}}'), /top page/);
  // the top page keeps one row
  const t = { cats: [{ id: 'top', rows: ['close'] }], rows: { close: { type: 'action', handler: 'close', label: 'CLOSE' } }, meta: { origin: {} } };
  ok(M.blockHide(t, 'close') !== null);
}

// move between pages and inside one page
{
  const d = fresh();
  ok(M.place(d, 'fps', 1, 0, P('developer')) === null);
  ok(d.cats[1].rows[0] === 'fps' && !d.cats[P('developer')].rows.includes('fps'));
  ok(M.place(d, 'fps', 1, 3, 1) === null && d.cats[1].rows[2] === 'fps', 'moving down inside a page adjusts the index');
  ok(M.place(d, 'cat_display', 1, 0, 0) !== null, 'a menu cannot go inside itself');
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

// new menus: create, nest, fill, delete when empty
{
  const d = fresh();
  const a = M.addMenu(d, 'MY MENU', 'MY HELP.', 0);
  ok(a.id === 'menu_my_menu' && d.rows[a.id].opens === a.page && errs(d).length === 0 && warns(d).length === 0, JSON.stringify([a, M.validate(d)]));
  const top = d.cats[0].rows;
  ok(top.indexOf(a.id) === top.indexOf('restart') - 1, 'a new menu goes before RESTART');
  const pa = d.cats.findIndex(c => c.id === a.page);
  const b = M.addMenu(d, 'MY MENU', '', pa), pb = d.cats.findIndex(c => c.id === b.page);
  ok(b.page === 'my_menu_2' && d.cats[pa].rows.join() === b.id + ',back', JSON.stringify(b));
  ok(M.canPlace(d, a.id, pb, 0) !== null, 'a menu cannot go into its own submenu');
  ok(M.place(d, 'fps', pb, 0, P('developer')) === null && errs(d).length === 0);
  ok(/not empty/.test(M.deleteRow(d, b.id, M.def())), 'a menu with rows is not deleted');
  ok(/not empty/.test(M.deleteRow(d, a.id, M.def())));
  const back = M.parseLayout(M.serializeLayout(d)).doc;
  ok(back.cats.length === d.cats.length && back.rows[b.id].opens === b.page, 'new menus survive a save');
  ok(M.place(d, 'fps', P('developer'), 0, pb) === null);
  ok(M.deleteRow(d, b.id, M.def()) === null && M.deleteRow(d, a.id, M.def()) === null);
  ok(d.cats.length === fresh().cats.length && !d.rows[a.id] && !d.rows[b.id] && d.cats[0].rows.join() === fresh().cats[0].rows.join());
  ok(M.addMenu(d, '', '', 0).err && M.addMenu(d, 'Ö', '', 0).err);
  for (let i = d.cats.length; i < 16; i++) ok(!M.addMenu(d, 'M', '', 0).err);
  ok(/16 pages/.test(M.addMenu(d, 'M', '', 0).err) && errs(d).length === 0, JSON.stringify(errs(d)));
}

// work saved before CHEATS was a page gets the page; the other edits stay
{
  const old = JSON.parse(defText);
  old.categories = old.categories.filter(c => c.id !== 'cheats');
  for (const id of Object.keys(old.rows)) if (id.startsWith('cheat_')) delete old.rows[id];
  delete old.rows.cat_cheats.opens;
  old.rows.fps.label = 'MY FPS';
  old.categories[0].rows = old.categories[0].rows.filter(x => x !== 'cat_cheats'); // the owner hid it
  const r = M.parseLayout(JSON.stringify(old));
  const page = r.doc.cats.find(c => c.id === 'cheats');
  ok(r.notes.length === 1 && page.rows.length === 9 && r.doc.rows.cat_cheats.opens === 'cheats' && r.doc.rows.fps.label === 'MY FPS');
  ok(!r.doc.cats[0].rows.includes('cat_cheats') && errs(r.doc).length === 0 && warns(r.doc).length === 0, JSON.stringify(M.validate(r.doc)));
  ok(M.upgrade(r.doc) === false, 'a second upgrade changes nothing');
}

// work saved before the DEVELOPER submenus: their rows move into them; a row the owner moved or hid stays
{
  const old = JSON.parse(defText), subOf = id => old.categories.find(c => c.id === id);
  const dev = subOf('developer'), subs = dev.rows.filter(x => x.startsWith('cat_'));
  dev.rows = dev.rows.flatMap(x => subs.includes(x) ? subOf(old.rows[x].opens).rows.filter(y => y !== 'back') : [x]);
  old.categories = old.categories.filter(c => !subs.some(x => old.rows[x].opens === c.id));
  for (const x of subs) delete old.rows[x];
  dev.rows = dev.rows.filter(x => x !== 'rumble_balance' && x !== 'hd_stats'); // the owner hid hd_stats
  subOf('controls').rows.splice(0, 0, 'rumble_balance'); // and moved rumble_balance
  old.rows.fps.label = 'MY FPS';
  const r = M.parseLayout(JSON.stringify(old)), d = r.doc, page = id => d.cats.find(c => c.id === id).rows;
  ok(r.notes.length === 1 && /DEVELOPER submenus/.test(r.notes[0]), JSON.stringify(r.notes));
  ok(page('developer').join() === fresh().cats[P('developer')].rows.join(), page('developer').join());
  ok(d.cats.map(c => c.id).join() === fresh().cats.map(c => c.id).join(), 'the pages in the built-in order');
  ok(page('balance').join() === fresh().cats[P('balance')].rows.join());
  ok(page('vibration').join() === 'rumble_min,rumble_max,back' && page('controls')[0] === 'rumble_balance');
  ok(!page('recording').includes('hd_stats') && M.hiddenIds(d).includes('hd_stats') && d.rows.fps.label === 'MY FPS');
  const twice = x => x.cats.filter(c => c.id !== M.TITLE).flatMap(c => c.rows).filter((y, i, a) => y !== 'back' && a.indexOf(y) !== i).join();
  ok(twice(d) === twice(fresh()), 'no new row on two pages: ' + twice(d)); // map_100 is on CHEATS and DEVELOPER
  ok(errs(d).length === 0 && warns(d).length === 0, JSON.stringify(M.validate(d)));
  ok(M.upgrade(d) === false, 'a second upgrade changes nothing');
}

// the Options of the title screen
{
  const d = fresh(), t = P(M.TITLE), q = P('qol'), page = () => d.cats[t].rows;
  ok(M.isTitle(d, t) && page().join() === d.cats[q].rows.join(), 'pre-filled with the IMPROVEMENTS rows');
  // adding copies the row and puts it before BACK; removing leaves the port menu alone
  ok(M.place(d, 'hd_textures', t, M.endOf(d, t), 1) === null && d.cats[1].rows.includes('hd_textures') && page().slice(-2).join() === 'hd_textures,back');
  ok(/already has/.test(M.canPlace(d, 'hd_textures', t, -1)));
  ok(M.place(d, 'hd_textures', t, 0, t) === null && page()[0] === 'hd_textures' && page().filter(x => x === 'hd_textures').length === 1, 'reorder');
  ok(M.unlist(d, 'hd_textures') === null && !page().includes('hd_textures') && d.cats[1].rows.includes('hd_textures'));
  ok(/BACK/.test(M.unlist(d, 'back')) && /reordered or removed/.test(M.canPlace(d, 'minimap', 1, t)));
  // hiding in the port menu keeps the title screen option; the row waits in the bin
  ok(M.hide(d, 'minimap') === null && page().includes('minimap') && M.hiddenIds(d).includes('minimap'));
  ok(M.show(d, 'minimap', M.def()) === null && d.cats[q].rows.includes('minimap'));
  // a hidden setting can go on the title screen and stays hidden in the port menu
  ok(M.place(d, 'jp_cards', t, 0, -1) === null && M.hiddenIds(d).includes('jp_cards') && errs(d).length === 0 && warns(d).length === 0, JSON.stringify(M.validate(d)));
  // developer, denied and non-setting rows are refused
  for (const id of ['fps', 'overlay', 'editor', 'hd_dump', 'auto_record', 'balance_set', 'balance_wing_smash', 'map_100', 'rumble_min', 'glitch_ring', 'sound_rumble_panel', 'cheat_items', 'cheat_teleport', 'cheat_character', 'restart', 'cat_display'])
    ok(M.canPlace(d, id, t, -1) !== null, `${id} cannot be a title screen option`);
  for (const id of ['language', 'scale', 'voice_set', 'rumble', 'cheat_walls']) ok(M.canPlace(d, id, t, -1) === null, `${id}: ${M.canPlace(d, id, t, -1)}`);
  const rows = Object.keys(d.rows).length;
  ok(M.addRow(d, { kind: 'key', key: 'fps' }, t).err && Object.keys(d.rows).length === rows, 'a new row of a developer key is refused');
  ok(M.addMenu(d, 'SUB', '', t).err && M.addMenu(d, 'TITLE OPTIONS', '', 0).page === 'title_options_2');
  const bad = fresh(); bad.cats[t].rows.push('editor');
  ok(errs(bad).some(x => /title screen option "editor"/.test(x.msg)));
  const opener = fresh(); opener.rows.cat_display = { ...opener.rows.cat_display, opens: M.TITLE };
  ok(errs(opener).some(x => /opens the title screen options/.test(x.msg)), 'no row of the port menu opens the title screen page');
  const first = JSON.parse(defText); first.categories.unshift(...first.categories.splice(first.categories.findIndex(c => c.id === M.TITLE), 1));
  ok(/title screen options/.test((() => { try { M.parseLayout(JSON.stringify(first)); } catch (e) { return e.message; } })()), 'the title screen page is never the top page');
  // an old file at the row limit: the page comes with the rows that fit, no id without a row
  const full = JSON.parse(defText);
  full.categories = full.categories.filter(c => c.id !== M.TITLE);
  delete full.rows.minimap_size; full.categories.forEach(c => { c.rows = c.rows.filter(x => x !== 'minimap_size'); });
  for (let i = 0; Object.keys(full.rows).length < 128; i++) full.rows['zz' + i] = { type: 'action', handler: 'close', label: 'Z' };
  const fu = M.parseLayout(JSON.stringify(full)).doc, ft = fu.cats.find(c => c.id === M.TITLE);
  ok(Object.keys(fu.rows).length === 128 && !ft.rows.includes('minimap_size') && ft.rows.every(x => fu.rows[x]), 'row limit on upgrade');
  // a file with no such page gets the built-in one; a saved page is kept as it is
  const old = JSON.parse(defText);
  old.categories = old.categories.filter(c => c.id !== M.TITLE);
  const r = M.parseLayout(JSON.stringify(old));
  ok(r.notes.length === 1 && M.serializeLayout(r.doc) === M.serializeLayout(fresh()), JSON.stringify(r.notes));
  const mine = M.parseLayout(M.serializeLayout(d));
  ok(mine.notes.length === 0 && mine.doc.cats[t].rows.join() === page().join());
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
  bad(d => { d.cats[1].rows.push('cat_display'); }, /hold itself/);
  bad(d => { d.cats[1].rows.push('close'); d.cats[1].rows.push('close'); d.cats[2].rows = []; for (let i = 0; i < 33; i++) d.cats[2].rows.push('fps'); }, /32 rows/);
  bad(d => { d.rows.cat_display.opens = 'nowhere'; }, /not there/);
  bad(d => { d.rows.cat_display.opens = 'top'; }, /top page/);
  bad(d => { for (let i = 0; i < 10; i++) d.cats.push({ id: 'x' + i, rows: ['back'] }); }, /16 pages/);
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
  // (each of these tiny files also lacks the title screen page: one note more)
  ok(p.notes.length === 4 && p.doc.cats[0].rows.join() === 'a', JSON.stringify(p.notes));
  // nesting: the game refuses more than 8 levels; a very deep file must not overflow the stack
  const deep = n => '{"version":1,"categories":[{"id":"top","rows":["a"]}],"rows":{"a":{"type":"action","handler":"close","label":"X","zz":' + '['.repeat(n) + ']'.repeat(n) + '}}}';
  ok(M.parseLayout(deep(5)).doc && /too deep/.test((() => { try { M.parseLayout(deep(6)); } catch (e) { return e.message; } })()));
  rej(deep(30000), /too deep/);
  ok(M.parseLayout('{"version":1,"categories":[{"id":"top","rows":["a"]}],"rows":{"a":{"type":"action","handler":"close","label":"[[[[[[[[[["}}}').doc, 'brackets in a string do not count');
  // ids that are names of Object.prototype are plain ids
  const q = M.parseLayout('{"version":1,"categories":[{"id":"top","rows":["__proto__","constructor","toString","close"]}],"rows":{"__proto__":{"type":"action","handler":"close","label":"P"},"close":{"type":"action","handler":"close","label":"C","constructor":1}}}');
  ok(q.notes.length === 3 && q.doc.cats[0].rows.join() === '__proto__,close', JSON.stringify(q.notes));
  ok(Object.keys(q.doc.rows).slice(0, 2).join() === '__proto__,close' && vm.runInContext('({}).type', sandbox) === undefined);
  const qs = JSON.parse(M.serializeLayout(q.doc));
  ok(Object.keys(qs.rows).slice(0, 2).join() === '__proto__,close' && Object.keys(qs.rows.close).includes('constructor'), 'reserved names survive a save');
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
  M.place(d, 'jp_cards', 1, 0, -1);
  ok(M.diff(d, M.def()).shown === 1);
}

// the "defaults" section (docs/MENU_JSON.md "Defaults"): the data, the checks of ini_keys.c, the file form
{
  const data = JSON.parse(fs.readFileSync(path.join(__dirname, 'ini_defaults.json'), 'utf8'));
  ok(M.DKEYS.size === data.keys.length && data.keys.length === 64, 'the page embeds ini_defaults.json: ' + M.DKEYS.size);
  // the denied keys are those of ini_keys.c (via ini_defaults.json), each with its reason
  const denied = [...M.DKEYS.values()].filter(k => k.denied);
  ok(denied.map(k => k.key).join() === data.keys.filter(k => k.denied).map(k => k.key).join() && denied.every(k => k.reason), 'denied keys');
  for (const k of ['editor', 'hd_dump', 'auto_recording', 'cheat_items', 'cheat_map'])
    ok(M.DKEYS.get(k).denied && M.checkDefault(k, 1) === M.DKEYS.get(k).reason && M.setDefault(fresh(), k, 'both', 1) !== null, `${k} is denied`);
  for (const k of M.KEYS.keys()) ok(M.DKEYS.has(k), `menu key ${k} is in ini_defaults.json`);
  // PortIni_CheckDefault (ini_keys_test.c TestDefaults) and the value shape of ParseDefaultSection (menu_json_test.c)
  const take = [['overlay', 1], ['overlay', '1'], ['fps', '1'], ['scale', 'max'], ['scale', 3], ['buttons', 'auto'], ['aspect', '16:9'],
                ['menu_confirm', 'bottom'], ['menu_confirm', 'right'], ['balance_set', 'saturn'], ['rumble_balance', -50], ['balance_toggles', 8388607],
                ['cheat_walls', 1], ['rewind', 0], ['album_ring_fps', 15]];
  for (const [k, v] of take) ok(M.checkDefault(k, v) === null, `${k} = ${JSON.stringify(v)} is taken: ${M.checkDefault(k, v)}`);
  const refuse = [['editor', 1, /password/], ['spawn', 'x', /text key/], ['key_l2', 'Q', /binding/], ['pad_cross', '1', /binding/],
                  ['music_files', 1, /legacy/], ['saturn_balance', 1, /legacy/], ['nokey', 1, /not a key/], ['scale', 9, /out of range/],
                  ['stick_dead', 999, /out of range/], ['cheat_walls', 2, /out of range/], ['language', 1, /names/], ['aspect', '2', /names/],
                  ['hd_textures', 'yes', /integer/], ['overlay', '', /integer/], ['overlay', ' 1', /integer/], ['fps', 'max', /integer/],
                  ['buttons', 'Switch', /names/], ['aspect', 'auto ', /names/], ['overlay', true, /integer or a string/], ['overlay', 1.5, /integer/],
                  ['overlay', null, /integer or a string/], ['overlay', {}, /integer or a string/], ['overlay', [1], /integer or a string/],
                  ['balance_toggles', 99999999, /integer/], ['aspect', 'x'.repeat(24), /too long/], ['aspect', 'line\nbreak', /ASCII/],
                  ['aspect', 'a\\b', /ASCII/], ['rumble_balance', -51, /out of range/]];
  for (const [k, v, re] of refuse) ok(re.test(M.checkDefault(k, v) || ''), `${k} = ${JSON.stringify(v)}: ${M.checkDefault(k, v)} !~ ${re}`);

  // the built-in menu has its own defaults; the checks below start with none
  ok(M.defaultsChanged(fresh()) === 6 && M.getDefault(fresh(), 'scale', 'pc') === 'max' && M.getDefault(fresh(), 'minimap_size', 'switch') === '4x4', 'built-in defaults');
  const none = () => { const x = fresh(); x.defaults = {}; return x; };
  // edits: one platform, both, back to built-in; the file form follows
  const d = none();
  ok(M.defaultsChanged(d) === 0 && M.getDefault(d, 'rewind', 'pc') === 1 && M.getDefault(d, 'rewind', 'switch') === 0, 'built-in rewind: pc 1, switch 0');
  ok(M.setDefault(d, 'glitch_ring', 'both', 1) === null);
  ok(M.setDefault(d, 'scale', 'pc', 'max') === null);
  ok(M.setDefault(d, 'album_ring_fps', 'switch', '15') === null && M.getDefault(d, 'album_ring_fps', 'switch') === 15, 'digits become a number');
  ok(M.setDefault(d, 'aspect', 'both', '16:9') === null);
  ok(M.setDefault(d, 'rewind', 'switch', 1) === null, 'the Switch takes the PC value of rewind');
  ok(M.setDefault(d, 'minimap', 'pc', 1) === null && M.setDefault(d, 'minimap', 'switch', 1) === null, 'equal on both platforms');
  ok(M.setDefault(d, 'overlay', 'pc', 0) === null && !d.defaults.overlay, 'a value equal to the built-in one is not kept');
  // refused edits change nothing
  const before = JSON.stringify(d);
  for (const [k, p, v] of [['editor', 'both', 1], ['scale', 'pc', 9], ['spawn', 'both', 'np3'], ['nokey', 'pc', 1], ['aspect', 'switch', '2']])
    ok(M.setDefault(d, k, p, v) !== null, `${k} ${v} is refused`);
  ok(JSON.stringify(d) === before, 'a refused default changes nothing');
  ok(M.defaultsChanged(d) === 6, 'changed: ' + Object.keys(d.defaults));
  const s = M.defaultSections(d);
  assert.deepStrictEqual(JSON.parse(JSON.stringify(s)), {
    all: { aspect: '16:9', minimap: 1, glitch_ring: 1, rewind: 1 }, pc: { scale: 'max' }, switch: { album_ring_fps: 15 } });
  ok(Object.keys(s.all).join() === 'aspect,minimap,glitch_ring,rewind', 'keys in the order of ini_defaults.json: ' + Object.keys(s.all));
  // the saved text: version, defaults, then the layout; a second save is the same text
  const text = M.serializeLayout(d), j = JSON.parse(text);
  ok(Object.keys(j).join() === 'version,defaults,categories,rows', Object.keys(j).join());
  ok(text.includes(' "defaults": {\n  "all": {"aspect": "16:9", "minimap": 1, "glitch_ring": 1, "rewind": 1},\n  "pc": {"scale": "max"},\n  "switch": {"album_ring_fps": 15}\n },\n'), text.slice(0, 300));
  const back = M.parseLayout(text);
  ok(back.notes.length === 0 && M.serializeLayout(back.doc) === text, 'round trip with defaults');
  assert.deepStrictEqual(JSON.parse(JSON.stringify(back.doc.defaults)), JSON.parse(JSON.stringify(d.defaults)));
  ok(errs(back.doc).length === 0, JSON.stringify(errs(back.doc)));
  // "defaults" and its object 2, "all" 2 + 4 pairs, "pc" 2 + 1 pair, "switch" 2 + 1 pair: 20 jsmn tokens
  ok(M.stats(d).tokens === M.stats(none()).tokens + 20, 'the token count takes the defaults: ' + (M.stats(d).tokens - M.stats(none()).tokens));
  // rewind on the PC only: PC 0 = Switch built-in 0, so "all"; then the Switch back to 1: pc only
  const r = none();
  ok(M.setDefault(r, 'rewind', 'pc', 0) === null && JSON.stringify(M.defaultSections(r)) === '{"all":{"rewind":0}}', JSON.stringify(M.defaultSections(r)));
  ok(M.setDefault(r, 'rewind', 'switch', 1) === null && JSON.stringify(M.defaultSections(r)) === '{"pc":{"rewind":0},"switch":{"rewind":1}}', JSON.stringify(M.defaultSections(r)));
  ok(M.setDefault(r, 'rewind', 'pc', 1) === null && JSON.stringify(M.defaultSections(r)) === '{"all":{"rewind":1}}');
  ok(M.resetDefault(r, 'rewind') === null && M.defaultsChanged(r) === 0 && M.serializeLayout(r) === M.serializeLayout(none()), 'reset: no defaults section');
  // a file: all, then the platform over it; an entry the game skips is dropped with a note
  const file = JSON.parse(defText);
  file.defaults = { all: { glitch_ring: 1, rewind: 0, overlay: 1, scale: 3, aspect: '16:9', editor: 1, nokey: 1, stick_dead: 999, language: 1,
                           spawn: 'np3', key_l2: 'Q', fps: '1', hd_textures: 'yes', music_files: 1, menu_confirm: 'bottom', cheat_map: 2 },
                    pc: { overlay: 0, album_ring_fps: 15 }, switch: { overlay: 1, album_ring_fps: 45 }, future: { k: 1 } };
  const p = M.parseLayout(JSON.stringify(file));
  const g = (k, pl) => M.getDefault(p.doc, k, pl);
  ok(g('glitch_ring', 'pc') === 1 && g('rewind', 'pc') === 0 && g('overlay', 'pc') === 0 && g('scale', 'pc') === 3 && g('aspect', 'pc') === '16:9', 'PC values');
  ok(g('overlay', 'switch') === 1 && g('album_ring_fps', 'switch') === 45 && g('album_ring_fps', 'pc') === 15 && g('fps', 'pc') === 1 && g('menu_confirm', 'switch') === 'bottom', 'Switch values');
  ok(g('editor', 'pc') === 0 && g('stick_dead', 'pc') === 35 && g('language', 'pc') === 'en' && g('hd_textures', 'pc') === 1 && g('cheat_map', 'pc') === 0, 'refused entries keep the built-in value');
  ok(p.notes.length === 10 && p.notes.some(x => /"future"/.test(x)) && p.notes.some(x => /all "editor": denied/.test(x)) && p.notes.some(x => /all "stick_dead": out of range/.test(x)), JSON.stringify(p.notes));
  ok(errs(p.doc).length === 0);
  // the wrong shape: no default at all
  for (const bad of [[1], 'x', { all: 5, pc: { overlay: 1 } }]) {
    const f2 = JSON.parse(defText); f2.defaults = bad;
    const q = M.parseLayout(JSON.stringify(f2));
    ok(M.defaultsChanged(q.doc) === 0 && q.notes.length === 1 && /ignores every default/.test(q.notes[0]), JSON.stringify(q.notes));
  }
  // a bad "pc" or "switch": the game reads only "all" and its own one, so the other platform keeps its defaults
  for (const [bad, plat, other] of [['pc', 'pc', 'switch'], ['switch', 'switch', 'pc']]) {
    const f2 = JSON.parse(defText); f2.defaults = { all: { overlay: 1 }, [bad]: 5, [other]: { fps: 1 } };
    const q = M.parseLayout(JSON.stringify(f2));
    ok(q.notes.length === 1 && /ignores every default on the/.test(q.notes[0]), JSON.stringify(q.notes));
    ok(M.getDefault(q.doc, 'overlay', plat) === M.builtinDefault('overlay', plat) && M.getDefault(q.doc, 'fps', plat) === M.builtinDefault('fps', plat), `${plat} keeps none`);
    ok(M.getDefault(q.doc, 'overlay', other) === 1 && M.getDefault(q.doc, 'fps', other) === 1, `${other} keeps all and its own`);
  }
  // a file with no defaults section, an old browser copy with no defaults: no change
  const bare = JSON.parse(defText); delete bare.defaults;
  ok(M.parseLayout(JSON.stringify(bare)).notes.length === 0 && M.defaultsChanged(M.parseLayout(JSON.stringify(bare)).doc) === 0);
  const old = fresh(); delete old.defaults;
  ok(M.serializeLayout(old) === M.serializeLayout(none()) && !('defaults' in JSON.parse(M.serializeLayout(old))), 'a doc with no defaults saves as before');
  ok(M.setDefault(old, 'fps', 'both', 1) === null && old.defaults.fps.pc === 1, 'an old copy takes a default');
  // validate: an entry that is wrong (only a broken browser copy has one) is an error
  const v = fresh(); v.defaults = { scale: { pc: 9 }, editor: { pc: 1 }, nokey: { switch: 1 } };
  const ve = errs(v);
  ok(ve.length === 3 && ve.every(x => x.dkey) && ve.some(x => /out of range/.test(x.msg)) && ve.some(x => /password/.test(x.msg)) && ve.some(x => /not a key/.test(x.msg)), JSON.stringify(ve));
  // the key of a row: its ini key, or the key of its custom handler; text and binding keys show a lock
  ok(M.defaultKeyOf({ type: 'toggle', ini: 'fps' }) === 'fps' && M.defaultKeyOf({ type: 'custom', handler: 'music' }) === 'music_source');
  ok(M.defaultKeyOf({ type: 'action', handler: 'back' }) === null && M.defaultKeyOf({ type: 'custom', ini: 'spawn', handler: 'x' }) === 'spawn');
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
  assert.strictEqual(M.unlist(d, 'show_loading_text'), null); // and off the title screen: in no page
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
// the built-in layout with defaults set as the page sets them, for the game check (run.py menu_editor):
// --dump-menu en (PC) must show OVERLAY ON, FPS ON, MINIMAP SIZE 7X5, STICK DEAD ZONE 50%; the Switch 4X4
if (process.argv.includes('--defaults-out')) {
  const out = process.argv[process.argv.indexOf('--defaults-out') + 1];
  const d = fresh();
  for (const [k, p, v] of [['overlay', 'both', 1], ['fps', 'both', 1], ['stick_dead', 'both', 50], ['minimap_size', 'pc', '7x5'], ['minimap_size', 'switch', '4x4']])
    assert.strictEqual(M.setDefault(d, k, p, v), null, k);
  assert.strictEqual(errs(d).length, 0, JSON.stringify(errs(d)));
  fs.writeFileSync(out, M.serializeLayout(d));
}
console.log(`menu_editor model_test ok (${n} checks)`);
