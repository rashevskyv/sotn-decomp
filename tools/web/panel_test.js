// SPDX-License-Identifier: AGPL-3.0-or-later
// The dev page parts with no page state (web/lib.js) and the Settings data
// (web/settings_data.json, web/settings_hints.json). No DOM, no game.
// python3 tools/test/run.py offline -k web_panel
"use strict";
const fs = require("fs"), assert = require("assert"), path = require("path");
const ROOT = path.join(__dirname, "../..");
const { view, pad, settings } = require(ROOT + "/web/lib.js");
const gen = require("./gen_settings.js");
const data = JSON.parse(fs.readFileSync(ROOT + "/web/settings_data.json", "utf8"));
const hints = JSON.parse(fs.readFileSync(ROOT + "/web/settings_hints.json", "utf8"));
const near = (a, b) => assert(Math.abs(a - b) < 1e-9, a + " != " + b);

// ---- the map view ----
{
  let v = view.fit([10, 20, 49, 39], 384, 384, 4); // 40 x 20 cells
  near(v.z, 376 / 40);
  near(10 * v.z + v.x, 4); // the left edge sits at the margin
  near((20 * v.z + v.y) + (40 * v.z + v.y), 384); // centred from top to bottom
  // zoom about a point: the cell under the pointer stays under it
  const before = [(100 - v.x) / v.z, (250 - v.y) / v.z];
  const z = view.zoomAt(v, 1.25, 100, 250, 2, 64);
  near(z.z, v.z * 1.25);
  near((100 - z.x) / z.z, before[0]);
  near((250 - z.y) / z.z, before[1]);
  assert.deepStrictEqual(view.cellAt(z, 100, 250), [Math.floor(before[0]), Math.floor(before[1])]);
  // the limits hold, and the view does not jump at a limit
  for (let i = 0; i < 40; i++) { v = view.zoomAt(v, 1.25, 7, 9, 2, 64); }
  near(v.z, 64);
  assert.deepStrictEqual(view.zoomAt(v, 1.25, 300, 300, 2, 64), v);
  for (let i = 0; i < 40; i++) { v = view.zoomAt(v, 0.8, 7, 9, 2, 64); }
  near(v.z, 2);
  assert.deepStrictEqual(view.cellAt({ z: 6, x: 0, y: 0 }, 13, 5), [2, 0]); // the old fixed map
  assert.deepStrictEqual(view.cellAt({ z: 6, x: 12, y: 0 }, 11, 5), [-1, 0]);
  // no rooms: Math.min() and Math.max() of nothing give no view
  assert.strictEqual(view.fit([Infinity, Infinity, -Infinity, -Infinity], 384, 384, 4), null);
  // a stored view: only a sound one is taken
  assert.deepStrictEqual(view.load('{"z":6,"x":1,"y":-2.5}'), { z: 6, x: 1, y: -2.5 });
  const bad = [undefined, "", "x", "null", "[]", "{}", '{"z":6,"x":0}', '{"z":0,"x":0,"y":0}',
    '{"z":-3,"x":0,"y":0}', '{"z":"6","x":0,"y":0}', '{"z":6,"x":null,"y":0}',
    JSON.stringify({ z: NaN, x: 0, y: 0 }), JSON.stringify({ z: 6, x: Infinity, y: 0 })];
  for (const text of bad) { assert.strictEqual(view.load(text), null, "stored view " + text); }
  // the left button pans or clicks; the right button and the middle one do neither
  const d = view.drag(), at = [5, 5], v0 = { z: 6, x: 10, y: 10 };
  for (const button of [1, 2]) {
    assert.strictEqual(d.down({ button }, at, v0), false);
    assert.strictEqual(d.move([80, 80]), null);
    assert.strictEqual(d.up({ button }), "");
  }
  assert.strictEqual(d.up({ button: 0 }), ""); // no press: no click
  assert(d.down({ button: 0 }, at, v0));
  assert.strictEqual(d.move([7, 6]), null); // under 4 px
  assert.strictEqual(d.up({ button: 2 }), ""); // another button does not end it
  assert.strictEqual(d.up({ button: 0 }), "click");
  assert(d.down({ button: 0 }, at, v0));
  assert.deepStrictEqual(d.move([25, 5]), { z: 6, x: 30, y: 10 });
  assert.deepStrictEqual(d.move([6, 5]), { z: 6, x: 11, y: 10 }); // a pan stays a pan
  assert.strictEqual(d.up({ button: 0 }), "pan");
  d.down({ button: 0 }, at, v0);
  d.cancel();
  assert.strictEqual(d.up({ button: 0 }), "");
}

// ---- controllers ----
{
  const mk = (mapping, n, down, axes) => ({ index: 0, id: "Pad", mapping, axes: axes || [0, 0, 0, 0],
    buttons: Array.from({ length: n }, (_, i) => ({ pressed: (down || []).includes(i) })) });
  // SDL gets 6 axes from a device with no standard mapping; the others pass as they are
  const std = mk("standard", 17), wide = mk("", 16, [], [0, 0, 0, 0, 0, 0]), small = mk("", 8, [3], [0.5, -1]);
  assert.strictEqual(pad.sdl(std), std);
  assert.strictEqual(pad.sdl(wide), wide);
  assert.strictEqual(pad.sdl(null), null);
  assert.deepStrictEqual(pad.sdl(small).axes, [0.5, -1, 0, 0, 0, 0]);
  assert.strictEqual(pad.sdl(small).buttons, small.buttons);
  assert.strictEqual(pad.sdl(pad.sdl(small)).axes.length, 6);
  // the copy keeps the rumble: SDL drives it through these
  const act = { playEffect() {} }, rumble = Object.assign(mk("", 8, [], [0, 0]), { vibrationActuator: act, hapticActuators: [act] });
  assert.strictEqual(pad.sdl(rumble).vibrationActuator, act);
  assert.deepStrictEqual(pad.sdl(rumble).hapticActuators, [act]);
  const m = pad.merge([mk("standard", 17, [0], [0.1, 0]), mk("standard", 17, [9], [0, -0.9])]);
  assert(m.buttons[0] && m.buttons[9] && !m.buttons[1]);
  assert.deepStrictEqual(m.axes, [0, -0.9]);
  // the cursor toggle: every button of the chord, not one of them
  assert.deepStrictEqual(pad.chord("8+9"), [8, 9]);
  assert.deepStrictEqual(pad.chord("8"), [8]);
  assert.deepStrictEqual(pad.chord("8+"), [8]); // not [8, 0]: Number("") is 0
  for (const none of ["", " ", "+", "abc", "-"]) {
    assert.deepStrictEqual(pad.chord(none), [], "chord " + JSON.stringify(none));
    assert(!pad.held(Array(20).fill(true), pad.chord(none)), "an empty chord is never held");
  }
  assert(pad.held(m.buttons, [0, 9]) && !pad.held(m.buttons, [8, 9]) && !pad.held(m.buttons, []));
  assert(!pad.held(mk("standard", 17, [10]).buttons.map((b) => b.pressed), pad.chord("8+9")));
  // the toggle buttons are not pressed for the game
  const held = pad.mask(mk("standard", 17, [0, 8, 9]), [8, 9]);
  assert(held.buttons[0].pressed && !held.buttons[8].pressed && !held.buttons[9].pressed);
  assert.strictEqual(held.buttons.length, 17);
  assert.strictEqual(pad.mask(std, []), std);
  assert.strictEqual(pad.mask(null, [8]), null);
  assert(/no mapping, 4 buttons/.test(pad.line(mk("", 4))) && /down: 0 /.test(pad.line(mk("standard", 17, [0]))));
  // the face buttons by their place, not by a PS1 shape
  assert.strictEqual(pad.word(0x80f0, { triangle: 16, circle: 32, cross: 64, square: 128, left: 32768, up: 4096 }),
    "north east south west left");
}

// ---- Settings: the data ----
const src = fs.readFileSync(ROOT + "/src/pc/ini_keys.h", "utf8");
const numeric = [...src.matchAll(/^\s+(?:NUMBER|CHOICE)\((\w+),/gm)].map((m) => m[1]);
{
  assert.strictEqual(fs.readFileSync(ROOT + "/" + gen.OUT, "utf8"), gen.text(),
    gen.OUT + " is stale: run node tools/web/gen_settings.js");
  // every numeric key of ini_keys.h is in one group, with labels and hints
  const other = [...src.matchAll(/^\s+(TEXT|BIND)\((\w+),/gm)]
    .flatMap((m) => (m[1] === "TEXT" ? [m[2]] : ["key_" + m[2], "pad_" + m[2]]));
  assert(numeric.length >= 100 && other.length >= 33, "ini_keys.h: the key list was not read");
  const placed = data.groups.flatMap((g) => g.keys);
  assert.deepStrictEqual(placed.slice().sort(), numeric.slice().sort(), "a key is in no group, or in two");
  assert.deepStrictEqual(data.hidden.slice().sort(), other.slice().sort());
  assert.strictEqual(data.groups[data.groups.length - 1].id, "other");
  for (const g of data.groups) { assert(g.en && g.uk, "group " + g.id + " has no label"); }
  // sentences end at . ! ? (a colon does not end one: "2: until restart")
  const sentences = (s) => s.split(/[.!?]+(?:\s+|$)/).map((p) => p.trim()).filter(Boolean);
  const words = (s) => sentences(s).map((p) => p.split(/\s+/).length);
  assert.deepStrictEqual(words("0: a b. 1: c d e! Ok"), [3, 4, 1]);
  // a PS1 face button shape in Ukrainian or English; the d-pad word is fine
  const shape = /трикутник|квадрат|хрестик|хрест(?![а-яіїєґ])|(?:^|[^а-яіїєґ])(?:коло|кружок)(?![а-яіїєґ])|[△□○✕]|\b(?:Cross|Square|Circle|Triangle)\b/i;
  assert(shape.test("кнопка Хрест") && shape.test("Коло") && shape.test("кружок") && shape.test("Cross")
    && shape.test("the Square button") && !shape.test("Стик як хрестовина") && !shape.test("довколо"));
  const descs = Object.fromEntries([...src.matchAll(/^\s+(?:NUMBER|CHOICE)\((\w+),.*?"((?:[^"\\]|\\.)*)"/gm)]
    .map((m) => [m[1], m[2]]));
  for (const key of numeric) {
    const k = data.keys[key];
    for (const f of ["en", "uk", "hint_en", "hint_uk"]) { assert(k[f], key + " has no " + f); }
    assert(key === "hud_style" || /[а-яіїєґ]/i.test(k.uk), key + ": the Ukrainian label is not Ukrainian");
    assert(/[а-яіїєґ]/i.test(k.hint_uk), key + ": the Ukrainian hint is not Ukrainian");
    assert(Math.max(...words(k.hint_uk)) <= 20, key + ": a Ukrainian hint sentence has over 20 words");
    for (const f of ["en", "uk", "hint_en", "hint_uk"]) { assert(!shape.test(k[f]), key + " " + f + ": a PS1 button shape"); }
    assert(!/кнопк[аиуо]\s+дії/i.test(k.hint_uk), key + ": 'the action button' is no button; name its place");
    assert(!k.reload || ["room", "stage", "start"].includes(k.reload), key + ": reload " + k.reload);
    // the mark follows the description of the key
    if (/\bRead at start\b|at the next start\b/i.test(descs[key])) { assert.strictEqual(k.reload, "start", key + ": reload"); }
    if (/when the area loads|when it loads/i.test(descs[key])) { assert.strictEqual(k.reload, "stage", key + ": reload"); }
  }
  // the pages of the port menu are the groups, in its order
  assert.deepStrictEqual(data.groups.slice(0, 11).map((g) => g.en),
    ["Image", "Language and sound", "Controls", "Improvements", "Cheats",
      "Cheats: God mode", "Cheats: Stats", "Cheats: Level",
      "Cheats: Multipliers", "Cheats: Items and map", "Developer"]);
  assert(data.groups.find((g) => g.id === "developer").dev && !data.groups.find((g) => g.id === "display").dev);
  // a stage key is not a room reload key: ReloadRoom does not read it again
  assert.strictEqual(data.keys.room_stitch.reload, "stage");
  // a key the port menu changes through C code is marked
  for (const key of ["scale", "fullscreen", "aspect", "voice", "language", "buttons", "music_source", "balance_set",
    "room_stitch"]) {
    assert.strictEqual(data.keys[key].port, true, key + " has no port mark");
  }
  assert(!data.keys.room_fill_dim.port);
  assert(!/Застосовує всі значення/.test(data.keys.balance_set.hint_uk), "balance_set: the page applies no values");
  // the names of the values
  for (const c of ["refill", "invincible", "walls", "items", "map", "max_level", "luck", "hp", "mp", "hearts", "stats", "str", "con", "int", "alucard_level", "familiar_level"]) {
    assert.deepStrictEqual(data.keys["cheat_" + c].values.uk, ["вимк.", "увімк.", "до перезапуску"]);
    assert.deepStrictEqual(data.keys["cheat_" + c].values.en, ["off", "on", "until restart"]);
  }
  // the game's own words in the hand-kept Ukrainian: карта, мінікарта, етап
  const handText = (e) => [e.uk, e.hint_uk].filter(Boolean).join("\n");
  for (const [key, e] of Object.entries(hints.keys)) {
    assert(!/мап|мінімап/i.test(handText(e)), key + ": use карта and мінікарта");
    assert(!/рівня знову|рівень знову/i.test(handText(e)), key + ": a stage is етап");
  }
}

// ---- Settings: the hand-kept hints name real groups and keys ----
{
  const numbers = Object.fromEntries([...src.matchAll(/^\s+NUMBER\((\w+),\s*[^,]+,\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),/gm)]
    .map((m) => [m[1], { min: +m[3], max: +m[4] }]));
  const allowed = ["group", "en", "uk", "hint_en", "hint_uk", "reload", "values"];
  const groupIds = data.groups.map((g) => g.id);
  assert(Object.keys(hints.keys).length > 30);
  for (const [key, e] of Object.entries(hints.keys)) {
    assert(numeric.includes(key), "settings_hints.json: unknown key " + key);
    for (const f of Object.keys(e)) { assert(allowed.includes(f), key + ": unknown field " + f); }
    assert(!e.group || groupIds.includes(e.group), key + ": unknown group " + e.group);
    assert(!e.reload || ["room", "stage", "start"].includes(e.reload), key + ": reload " + e.reload);
    if (e.values) {
      const n = numbers[key];
      assert(n && n.min === 0, key + ": values are for a number key from 0");
      for (const lang of ["uk", "en"]) { assert.strictEqual(e.values[lang].length, n.max + 1, key + " values " + lang); }
    }
  }
  // the check itself
  const check = (key, e) => numeric.includes(key) && (!e.group || groupIds.includes(e.group));
  assert(!check("no_such_key", {}) && !check("scale", { group: "no_such_group" }) && check("scale", { group: "display" }));
}

// ---- Settings: the rows; every control calls api.set ----
(async () => {
  const el = (tag, props, ...kids) => Object.assign({ tag, kids }, props || {});
  // the shape of Web_IniJson: a toggle has no names, a choice has one name per
  // value from 0, the minimum of a choice with a default of -1 is -1
  const list = [
    { key: "aspect", value: 0, min: 0, max: 6, names: ["auto", "4:3", "16:10", "16:9", "21:9", "2.39:1", "32:9"], help: "Shape." },
    { key: "buttons", value: -1, min: -1, max: 2, names: ["switch", "xbox", "psx"], help: "" },
    { key: "room_fill", value: 0, min: 0, max: 1, names: null, help: "" },
    { key: "room_fill_dim", value: 60, min: 0, max: 100, names: null, help: "" },
    { key: "room_stitch", value: 0, min: 0, max: 2, names: null, help: "" },
    { key: "cheat_refill", value: 0, min: 0, max: 2, names: null, help: "" },
    { key: "balance_toggles", value: -1, min: -1, max: 8388607, names: null, help: "" },
    { key: "ftp_port", value: 5000, min: 1, max: 65535, names: null, help: "" },
    { key: "scale", value: 5, min: 1, max: 8, names: null, help: "" },
    { key: "brand_new_key", value: 3, min: 0, max: 9, names: null, help: "A new key." },
  ];
  const defaults = { aspect: 0, buttons: -1, room_fill: 1, room_fill_dim: 60, room_stitch: 0, cheat_refill: 0,
    balance_toggles: -1, ftp_port: 5000, scale: 5, brand_new_key: 3 };
  const uk = settings.groups(data, list, "uk", "", defaults);
  const en = settings.groups(data, list, "en", "", defaults);
  const find = (groups, key) => groups.flatMap((g) => g.rows).find((r) => r.key === key);
  assert.strictEqual(uk[0].label, "Зображення");
  assert.strictEqual(find(uk, "aspect").label, "Формат кадру");
  assert.strictEqual(find(en, "aspect").label, "Aspect");
  // a key the data does not know: in Other, its key as the label, the game's help as the hint
  assert.strictEqual(uk[uk.length - 1].id, "other");
  assert.strictEqual(find([uk[uk.length - 1]], "brand_new_key").hint, "A new key.");
  // the search reads the key, both languages, the hints and the name of the group
  for (const q of ["ROOM_FILL_DIM", "темрява", "side darkness"]) {
    assert(find(settings.groups(data, list, "uk", q, defaults), "room_fill_dim"), "search " + q);
  }
  assert(find(settings.groups(data, list, "uk", "зображення", defaults), "aspect"), "a group name finds its rows");
  assert(find(settings.groups(data, list, "en", "Image", defaults), "scale"));
  assert(!find(settings.groups(data, list, "en", "Image", defaults), "ftp_port"));
  for (const q of ["чити", "cheats"]) { // the page name finds the rows of its folders
    assert(find(settings.groups(data, list, "uk", q, defaults), "cheat_refill"), "search " + q);
  }
  assert.deepStrictEqual(settings.groups(data, list, "uk", "no such text", defaults), []);
  assert.deepStrictEqual(settings.groups(data, list, "uk", "undefined", defaults), []);
  // the kinds: names -> list, 0..1 -> toggle, a wide range -> number box, else slider
  const kinds = Object.fromEntries(uk.flatMap((g) => g.rows).map((r) => [r.key, r.kind]));
  assert.deepStrictEqual([kinds.aspect, kinds.buttons, kinds.cheat_refill, kinds.room_fill, kinds.room_stitch,
    kinds.room_fill_dim, kinds.scale, kinds.balance_toggles, kinds.ftp_port],
  ["list", "list", "list", "toggle", "list", "slider", "slider", "number", "number"]);
  // the names of the values come from the data when the game gives none
  assert.deepStrictEqual(find(en, "cheat_refill").names, ["off", "on", "until restart"]);
  assert.deepStrictEqual(find(uk, "room_stitch").names, ["вимк.", "за списком", "авто (тест)"]);

  const calls = [];
  let reloads = 0;
  const api = { set: async (k, v) => { calls.push([k, v]); return v; }, reload: () => { reloads++; } };
  const parts = (key, groups = uk, lang = "uk") => {
    const r = find(groups, key), row = settings.row(el, r, lang, api);
    const [input, out, def, reset] = row.kids[1].kids;
    return { r, row, input, out, def, reset };
  };
  // a list: value names, the default with a reset button
  let p = parts("aspect");
  assert.strictEqual(p.out.textContent, "auto");
  assert.strictEqual(p.reset.disabled, true);
  p.input.value = "1";
  await p.input.onchange();
  assert.deepStrictEqual(calls.pop(), ["aspect", 1]);
  assert.strictEqual(p.out.textContent, "4:3");
  assert.strictEqual(p.reset.disabled, false);
  await p.reset.onclick();
  assert.deepStrictEqual(calls.pop(), ["aspect", 0]);
  assert.strictEqual(p.out.textContent, "auto");
  // a list that starts at -1 (auto): a reset writes -1, not the first name
  p = parts("buttons");
  assert.deepStrictEqual(p.input.kids.map((o) => o.textContent), ["auto", "switch", "xbox", "psx"]);
  assert.deepStrictEqual(p.input.kids.map((o) => o.value), [-1, 0, 1, 2]);
  assert.strictEqual(p.out.textContent, "auto");
  assert.strictEqual(p.reset.disabled, true);
  p.input.value = "2";
  await p.input.onchange();
  assert.deepStrictEqual(calls.pop(), ["buttons", 2]);
  assert.strictEqual(p.out.textContent, "psx");
  await p.reset.onclick();
  assert.deepStrictEqual(calls.pop(), ["buttons", -1]);
  assert.strictEqual(p.out.textContent, "auto");
  // the names of a number key
  p = parts("cheat_refill");
  assert.deepStrictEqual(p.input.kids.map((o) => o.textContent), ["вимк.", "увімк.", "до перезапуску"]);
  assert.deepStrictEqual(parts("cheat_refill", en, "en").input.kids.map((o) => o.textContent), ["off", "on", "until restart"]);
  // a toggle: off now, the default is on
  p = parts("room_fill");
  assert.strictEqual(p.r.kind, "toggle");
  assert.strictEqual(p.out.textContent, "вимк.");
  assert.strictEqual(p.reset.disabled, false);
  p.input.checked = true;
  await p.input.onchange();
  assert.deepStrictEqual(calls.pop(), ["room_fill", 1]);
  assert.strictEqual(p.reset.disabled, true);
  // a slider: unit, range and step; a drag only shows the value, the key is set when it is let go
  p = parts("room_fill_dim");
  assert.strictEqual(p.input.type, "range");
  assert.strictEqual(p.out.textContent, "60 %");
  assert.strictEqual(p.def.textContent, "0…100, типово: 60 %");
  assert.strictEqual(p.input.step, 5);
  p.input.value = "35";
  p.input.oninput();
  assert.strictEqual(p.out.textContent, "35 %");
  assert.strictEqual(calls.length, 0, "a drag must not write the key");
  await p.input.onchange();
  assert.deepStrictEqual(calls.pop(), ["room_fill_dim", 35]);
  assert.strictEqual(p.out.textContent, "35 %");
  // the game refuses: the row shows why
  api.set = async () => { throw new Error("boom"); };
  await p.input.onchange();
  assert.strictEqual(p.out.textContent, "boom");
  api.set = async (k, v) => { calls.push([k, v]); return v; };
  // a wide range: a number box, set on change; an empty box sets nothing
  for (const [key, value, want] of [["balance_toggles", "4095", 4095], ["ftp_port", "5001", 5001]]) {
    p = parts(key);
    assert.strictEqual(p.input.type, "number");
    p.input.value = value;
    await p.input.onchange();
    assert.deepStrictEqual(calls.pop(), [key, want]);
  }
  p.input.value = "";
  await p.input.onchange();
  assert.strictEqual(calls.length, 0);
  // a key that needs a stage load: the mark, and no room reload button
  p = parts("room_stitch");
  let marks = p.row.kids[3].kids;
  assert(marks.some((m) => /етап/.test(m.textContent)), "the stage mark");
  assert(!marks.some((m) => m.tag === "button"), "a stage key has no room reload");
  assert(marks.some((m) => /меню порту/.test(m.textContent)), "the port mark");
  // a key that needs a room reload: the mark and the one-click reload
  const room = { ...data, keys: { ...data.keys, room_fill_dim: { ...data.keys.room_fill_dim, reload: "room" } } };
  p = parts("room_fill_dim", settings.groups(room, list, "uk", "", defaults));
  marks = p.row.kids[3].kids;
  assert(/кімнати/.test(marks[0].textContent));
  marks[1].onclick();
  assert.strictEqual(reloads, 1);
  assert.strictEqual(parts("room_fill_dim").row.kids.length, 3); // no mark
  console.log("panel_test ok");
})().catch((e) => { console.error(e); process.exit(1); });
