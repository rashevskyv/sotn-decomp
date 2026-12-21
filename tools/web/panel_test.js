// SPDX-License-Identifier: AGPL-3.0-or-later
// The dev page parts with no page state (web/lib.js) and the Settings data
// (web/settings_data.json). No DOM, no game. python3 tools/test/run.py offline -k web_panel
"use strict";
const fs = require("fs"), assert = require("assert"), path = require("path");
const ROOT = path.join(__dirname, "../..");
const { view, pad, settings } = require(ROOT + "/web/lib.js");
const gen = require("./gen_settings.js");
const data = JSON.parse(fs.readFileSync(ROOT + "/web/settings_data.json", "utf8"));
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
  const m = pad.merge([mk("standard", 17, [0], [0.1, 0]), mk("standard", 17, [9], [0, -0.9])]);
  assert(m.buttons[0] && m.buttons[9] && !m.buttons[1]);
  assert.deepStrictEqual(m.axes, [0, -0.9]);
  // the cursor toggle: every button of the chord, not one of them
  assert.deepStrictEqual(pad.chord("8+9"), [8, 9]);
  assert(pad.held(m.buttons, [0, 9]) && !pad.held(m.buttons, [8, 9]) && !pad.held(m.buttons, []));
  assert(!pad.held(mk("standard", 17, [10]).buttons.map((b) => b.pressed), pad.chord("8+9")));
  assert(/no mapping, 4 buttons/.test(pad.line(mk("", 4))) && /down: 0 /.test(pad.line(mk("standard", 17, [0]))));
  // the face buttons by their place, not by a PS1 shape
  assert.strictEqual(pad.word(0x80f0, { triangle: 16, circle: 32, cross: 64, square: 128, left: 32768, up: 4096 }),
    "north east south west left");
}

// ---- Settings: the data ----
{
  assert.strictEqual(fs.readFileSync(ROOT + "/" + gen.OUT, "utf8"), gen.text(),
    gen.OUT + " is stale: run node tools/web/gen_settings.js");
  // every numeric key of ini_keys.h is in one group, with labels and hints
  const src = fs.readFileSync(ROOT + "/src/pc/ini_keys.h", "utf8");
  const numeric = [...src.matchAll(/^\s+(?:NUMBER|CHOICE)\((\w+),/gm)].map((m) => m[1]);
  const other = [...src.matchAll(/^\s+(TEXT|BIND)\((\w+),/gm)]
    .flatMap((m) => (m[1] === "TEXT" ? [m[2]] : ["key_" + m[2], "pad_" + m[2]]));
  assert(numeric.length >= 100 && other.length >= 33, "ini_keys.h: the key list was not read");
  const placed = data.groups.flatMap((g) => g.keys);
  assert.deepStrictEqual(placed.slice().sort(), numeric.slice().sort(), "a key is in no group, or in two");
  assert.deepStrictEqual(data.hidden.slice().sort(), other.slice().sort());
  assert.strictEqual(data.groups[data.groups.length - 1].id, "other");
  for (const g of data.groups) { assert(g.en && g.uk, "group " + g.id + " has no label"); }
  const words = (s) => s.split(/[.:!?]\s+/).map((p) => p.trim().split(/\s+/).length);
  for (const key of numeric) {
    const k = data.keys[key];
    for (const f of ["en", "uk", "hint_en", "hint_uk"]) { assert(k[f], key + " has no " + f); }
    assert(/[а-яіїєґ]/i.test(k.uk + k.hint_uk), key + ": the Ukrainian text is not Ukrainian");
    assert(Math.max(...words(k.hint_uk)) <= 20, key + ": a Ukrainian hint sentence has over 20 words");
    assert(!/трикутник|квадрат|хрестик|[△□○✕]/i.test(k.hint_uk), key + ": a PS1 button shape in the hint");
    assert(!k.reload || ["room", "stage", "start"].includes(k.reload), key + ": reload " + k.reload);
  }
  // the pages of the port menu are the groups, in its order
  assert.deepStrictEqual(data.groups.slice(0, 6).map((g) => g.en),
    ["Display", "Language and sound", "Controls", "Improvements", "Cheats", "Developer"]);
  assert(data.groups.find((g) => g.id === "developer").dev && !data.groups.find((g) => g.id === "display").dev);
}

// ---- Settings: the rows; every control calls api.set ----
(async () => {
  const el = (tag, props, ...kids) => Object.assign({ tag, kids }, props || {});
  const list = [
    { key: "aspect", value: 0, min: 0, max: 2, names: ["auto", "4:3", "16:10"], help: "Shape." },
    { key: "buttons", value: -1, min: -1, max: 1, names: ["switch", "xbox"], help: "" },
    { key: "room_fill", value: 0, min: 0, max: 1, names: null, help: "" },
    { key: "room_fill_dim", value: 60, min: 0, max: 100, names: null, help: "" },
    { key: "room_stitch", value: 0, min: 0, max: 2, names: null, help: "" },
    { key: "brand_new_key", value: 3, min: 0, max: 9, names: null, help: "A new key." },
  ];
  const defaults = { aspect: 0, buttons: -1, room_fill: 1, room_fill_dim: 60, room_stitch: 0, brand_new_key: 3 };
  const uk = settings.groups(data, list, "uk", "", defaults);
  const find = (groups, key) => groups.flatMap((g) => g.rows).find((r) => r.key === key);
  assert.strictEqual(uk[0].label, "Екран");
  assert.strictEqual(find(uk, "aspect").label, "Формат кадру");
  assert.strictEqual(find(settings.groups(data, list, "en", "", defaults), "aspect").label, "Aspect");
  // a key the data does not know: in Other, its key as the label, the game's help as the hint
  assert.strictEqual(uk[uk.length - 1].id, "other");
  assert.strictEqual(find([uk[uk.length - 1]], "brand_new_key").hint, "A new key.");
  // the search reads the key, both languages and the hints
  for (const q of ["ROOM_FILL_DIM", "темрява", "side darkness"]) {
    assert(find(settings.groups(data, list, "uk", q, defaults), "room_fill_dim"), "search " + q);
  }
  assert.deepStrictEqual(settings.groups(data, list, "uk", "no such text", defaults), []);

  const calls = [];
  let reloads = 0;
  const api = { set: async (k, v) => { calls.push([k, v]); return v; }, reload: () => { reloads++; } };
  const parts = (key) => {
    const r = find(uk, key), row = settings.row(el, r, "uk", api);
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
  // a list that starts at -1 (auto)
  p = parts("buttons");
  assert.deepStrictEqual(p.input.kids.map((o) => o.textContent), ["auto", "switch", "xbox"]);
  // a toggle: off now, the default is on
  p = parts("room_fill");
  assert.strictEqual(p.r.kind, "toggle");
  assert.strictEqual(p.out.textContent, "вимк.");
  assert.strictEqual(p.reset.disabled, false);
  p.input.checked = true;
  await p.input.onchange();
  assert.deepStrictEqual(calls.pop(), ["room_fill", 1]);
  assert.strictEqual(p.reset.disabled, true);
  // a slider: unit, range and step
  p = parts("room_fill_dim");
  assert.strictEqual(p.out.textContent, "60 %");
  assert.strictEqual(p.def.textContent, "0…100, типово: 60 %");
  assert.strictEqual(p.input.step, 5);
  p.input.value = "35";
  await p.input.oninput();
  assert.deepStrictEqual(calls.pop(), ["room_fill_dim", 35]);
  assert.strictEqual(p.out.textContent, "35 %");
  // the game refuses: the row shows why
  api.set = async () => { throw new Error("boom"); };
  await p.input.oninput();
  assert.strictEqual(p.out.textContent, "boom");
  // a key that needs a room reload: the mark and the one-click reload
  p = parts("room_stitch");
  const marks = p.row.kids[3].kids;
  assert(/кімнати/.test(marks[0].textContent));
  marks[1].onclick();
  assert.strictEqual(reloads, 1);
  assert.strictEqual(parts("aspect").row.kids.length, 3); // no mark
  console.log("panel_test ok");
})().catch((e) => { console.error(e); process.exit(1); });
