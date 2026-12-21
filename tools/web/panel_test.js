// SPDX-License-Identifier: AGPL-3.0-or-later
// Settings rows of web/panel.js: a list row and a slider row both call webdev.ini.set. No DOM, no game.
"use strict";
const fs = require("fs"), assert = require("assert");
const src = fs.readFileSync(__dirname + "/../../web/panel.js", "utf8");
const m = src.match(/  function row\(k\) \{[\s\S]*?\n  \}\n/);
assert(m, "row() not found in web/panel.js");
const calls = [];
const el = (tag, props, ...kids) => Object.assign({ tag, kids }, props || {});
const webdev = { ini: { set: async (k, v) => { calls.push([k, v]); return v; } } };
const row = new Function("el", "webdev", m[0] + "; return row;")(el, webdev);
(async () => {
  const list = row({ key: "aspect", value: 0, names: ["16:9", "4:3"] });
  const [, sel, out] = list.kids;
  assert.strictEqual(out.textContent, "16:9");
  await sel.onchange.call(null, sel.value = "1");
  assert.deepStrictEqual(calls, [["aspect", 1]]);
  assert.strictEqual(out.textContent, "4:3");
  const sl = row({ key: "room_fill", value: 0, min: 0, max: 1 });
  sl.kids[1].value = "1";
  await sl.kids[1].oninput();
  assert.deepStrictEqual(calls[1], ["room_fill", 1]);
  webdev.ini.set = async () => { throw new Error("boom"); };
  await sel.onchange();
  assert.strictEqual(out.textContent, "boom");
  console.log("panel_test ok");
})();
