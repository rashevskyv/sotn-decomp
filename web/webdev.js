// SPDX-License-Identifier: AGPL-3.0-or-later
// Boot of the browser build and the bridge `webdev` (docs/WEBDEV.md).
// Every webdev call returns a Promise: the C side runs between two frames,
// while the game is parked in Web_WaitFrame (src/pc/web.c).
'use strict';
// in a function: the names of build/web/index.js (run, abort, ...) are global
(() => {

const canvas = document.getElementById('canvas');

// screenshots at any time, also while the game is paused
const getContext = HTMLCanvasElement.prototype.getContext;
HTMLCanvasElement.prototype.getContext = function (type, attrs) {
  if (/^webgl/.test(type)) {
    attrs = Object.assign({}, attrs, { preserveDrawingBuffer: true });
  }
  return getContext.call(this, type, attrs);
};

const query = new URLSearchParams(location.search);
const logLines = [];
function log(text) {
  logLines.push(text);
  if (logLines.length > 3000) { logLines.shift(); }
  if (webdev.onLog) { webdev.onLog(text); }
}

let readyResolve;
const S = {            // Module.sotn: shared with src/pc/web.c
  frame: 0,            // frames since boot
  parked: false,       // the game waits for the next frame
  paused: false,
  steps: 0,            // frames to run while paused
  timerMs: 17,         // frame timer next to requestAnimationFrame
  fetched: 0,          // bytes of game data loaded
  resume: null,
  jobs: [],
  onPark() {
    readyResolve();
    if (rec.on) { rec.push(Module._Web_Pad()); }
    const jobs = S.jobs.splice(0);
    for (const job of jobs) { job(); }
    if (webdev.onFrame) { webdev.onFrame(S.frame); }
  },
};

const Module = window.Module = {
  canvas,
  sotn: S,
  // ?args=--wide+3+--stage+no1 : the options of the PC program
  arguments: (query.get('args') || '').split(' ').filter(Boolean),
  print: log,
  printErr: log,
  // the runtime is gone: no job runs again, the queued ones fail now
  onAbort: (what) => {
    S.dead = true;
    log('[web] abort: ' + what + '\n' + new Error().stack);
    for (const job of S.jobs.splice(0)) { job(); }
  },
};

// --- input recorder: PS1 pad words, run-length ---
const rec = {
  on: false, runs: [],
  push(word) {
    const last = rec.runs[rec.runs.length - 1];
    if (last && last[0] === word) { last[1]++; } else { rec.runs.push([word, 1]); }
  },
};

function run(fn) {
  return new Promise((resolve, reject) => {
    const job = () => {
      if (S.dead) { reject(new Error('the game has aborted (see webdev.log)')); return; }
      try { resolve(fn()); } catch (e) { reject(e); }
    };
    if (S.parked || S.dead) { job(); } else { S.jobs.push(job); }
  });
}

function request(method, url, body) {
  let ptr = 0, len = 0;
  if (body != null) {
    const bytes = typeof body === 'string' ? new TextEncoder().encode(body) : body;
    len = bytes.length;
    ptr = Module._malloc(len + 1);
    Module.HEAPU8.set(bytes, ptr);
    Module.HEAPU8[ptr + len] = 0;
  }
  const code = Module.ccall('Web_Request', 'number',
    ['string', 'string', 'number', 'number'], [method, url, ptr, len]);
  if (ptr) { Module._free(ptr); }
  const at = Module._Web_ReplyBody(), n = Module._Web_ReplyLen();
  const type = Module.UTF8ToString(Module._Web_ReplyType());
  const bytes = Module.HEAPU8.slice(at, at + n);
  let data = bytes;
  if (/json/.test(type)) {
    data = JSON.parse(new TextDecoder().decode(bytes));
  } else if (/^text/.test(type)) {
    data = new TextDecoder().decode(bytes);
  }
  return { code, type, data };
}
const call = (name, ret, types, args) => Module.ccall(name, ret, types || [], args || []);
const json = (name) => JSON.parse(call(name, 'string'));
const qs = (o) => Object.entries(o).filter(([, v]) => v != null)
  .map(([k, v]) => k + '=' + encodeURIComponent(v)).join('&');

let castle = null, stageNames = null; // /castle.json; its [[id, name], ...]
function stageId(stage) {
  if (typeof stage === 'number') { return stage; }
  const hit = stageNames.find(([, name]) => name.toLowerCase() === String(stage).toLowerCase());
  if (!hit) { throw new Error('unknown stage ' + stage); }
  return hit[0];
}

const webdev = window.webdev = {
  ready: new Promise((resolve) => { readyResolve = resolve; }),
  module: Module,
  log: logLines,
  run,

  // one route of the in-game editor server (src/pc/editor_net.c)
  http: (method, url, body) => run(() => request(method, url, body)),
  // the light sliders (/light) in a new window; it calls back through opener
  async lightPage() {
    // before the await: later the browser blocks the window
    const w = window.open('', '_blank', 'width=1280,height=760');
    if (!w) { throw new Error('the browser blocked the window'); }
    const page = await webdev.http('GET', '/light');
    w.document.write(page.data);
    w.document.close();
  },

  // --- state ---
  state: () => run(() => Object.assign(request('GET', '/state').data,
    { frame: S.frame, paused: S.paused, fetchedBytes: S.fetched })),
  castle: () => run(() => request('GET', '/castle.json').data),
  // where the picture is: draw (game px) and present (window px) areas
  view: () => run(() => json('Web_ViewJson')),

  // --- warp: stage is a number or a name of castle().stages ("NO1") ---
  // room: index in the stage's room table; cx, cy: map cell inside the room
  async warp(stage, room, cx, cy) {
    if (!castle) { castle = await webdev.castle(); stageNames = castle.stages; }
    const id = stageId(stage);
    // no room: the first room of the stage; no cell: its bottom left cell
    const r = castle.rooms.find((x) => x[0] === id && (room == null || x[1] === room));
    if (!r) { return { ok: false, error: 'no room ' + room + ' in the castle list of ' + stage }; }
    return run(() => request('POST', '/warp?' + qs({
      stage: id, room: r[1], cx: cx == null ? r[2] : cx, cy: cy == null ? r[5] : cy,
    })).data);
  },
  reloadRoom: () => run(() => call('Web_ReloadRoom', 'number') !== 0),

  // --- sotn.ini keys, live ---
  ini: {
    list: () => run(() => json('Web_IniJson')),
    get: async (key) => {
      const k = (await webdev.ini.list()).find((x) => x.key === key);
      return k ? k.value : undefined;
    },
    // value: a number, or a name of a choice key ("stereo", "ps1")
    set: (key, value) => run(() => {
      if (typeof value === 'string' && isNaN(value)) {
        const k = json('Web_IniJson').find((x) => x.key === key);
        const i = k && k.names ? k.names.indexOf(value) : -1;
        if (i < 0) { throw new Error('no value ' + value + ' for ' + key); }
        value = i;
      }
      const v = call('Web_IniSet', 'number', ['string', 'number'], [key, +value]);
      if (v === -2147483648) { throw new Error('unknown ini key ' + key); }
      return v;
    }),
  },
  cheat: (name, on) => run(() => request('POST', '/cheat?' + qs({ name, on: on ? 1 : 0 })).data),

  // --- entities; x, y are screen pixels, rx, ry room pixels ---
  ent: {
    list: () => run(() => json('Web_EntJson')),
    // The C side keeps a move, a clone or a delete of an entity of the
    // room's list as a row of the room patch (patch.get().entities). An
    // entity that another entity made has no row: the edit is live only.
    move: (slot, x, y) => run(() => {
      const before = json('Web_EntJson').find((e) => e.slot === slot);
      const r = call('Web_EntMove', 'number', ['number', 'number', 'number'], [slot, x, y]);
      if (!r) { throw new Error('no entity in slot ' + slot); }
      if (webdev.onEdit) {
        webdev.onEdit({ kind: 'move', slot, x, y, from: [before.x, before.y], kept: r === 2 });
      }
      return true;
    }),
    delete: (slot) => run(() => {
      const r = call('Web_EntDelete', 'number', ['number'], [slot]);
      if (r && webdev.onEdit) { webdev.onEdit({ kind: 'delete', slot, kept: r === 2 }); }
      return r !== 0;
    }),
    spawn: (id, x, y, params) => run(() => call('Web_EntSpawn', 'number',
      ['number', 'number', 'number', 'number'], [id, x, y, params || 0])),
    // returns the slot of the copy, -1: none (the C side adds 256: kept)
    clone: (slot, x, y) => run(() => {
      const r = call('Web_EntClone', 'number', ['number', 'number', 'number'], [slot, x, y]);
      if (r >= 0 && webdev.onEdit) { webdev.onEdit({ kind: 'clone', slot, x, y, kept: r >= 256 }); }
      return r >= 0 ? r & 255 : r;
    }),
    hp: (slot, v) => run(() => request('POST', '/hp?' + qs({ slot, v })).code === 200),
  },
  player: {
    move: (x, y) => webdev.ent.move(0, x, y),
    set: (o) => run(() => request('POST', '/sub?' + qs({
      id: o.sub, hp: o.hp, mp: o.mp, hearts: o.hearts })).data),
  },

  // --- room layers; bg 0: foreground, 1: the first background layer ---
  tile: {
    get: (bg, tx, ty) => run(() => call('Web_TileGet', 'number',
      ['number', 'number', 'number'], [bg, tx, ty])),
    set: (bg, tx, ty, tile) => run(() => {
      const old = call('Web_TileSet', 'number',
        ['number', 'number', 'number', 'number'], [bg, tx, ty, tile]);
      if (old < 0) { throw new Error('no such cell (or a stitched room)'); }
      if (webdev.onEdit) { webdev.onEdit({ kind: 'tile', bg, tx, ty, tile, old }); }
      return old;
    }),
    // the layers, tile tables and tile pixels of the room on screen
    room: () => run(() => request('GET', '/room.bin').data),
    gfx: () => run(() => request('GET', '/gfx.bin').data),
  },
  layers: (hide) => run(() => request(hide == null ? 'GET' : 'POST',
    '/layers' + (hide == null ? '.json' : '?' + qs(hide))).data),

  undo: () => run(() => {
    const r = call('Web_Undo', 'number');
    if (r > 0 && webdev.onEdit) { webdev.onEdit({ kind: 'undo' }); }
    return r;
  }),

  // --- patch: the tile and entity rows of this session (format version 2,
  // src/pc/room_patch.c; docs/WEBDEV_TRANSFER.md says where a file goes) ---
  patch: {
    get: () => run(() => json('Web_PatchJson')),
    load: (p) => run(() => call('Web_PatchLoad', 'number', ['string'],
      [typeof p === 'string' ? p : JSON.stringify(p)])),
    clear: () => run(() => { call('Web_PatchClear'); }),
    // Writes through the dev server, into <out>/patches/: for each stage
    // <time>-<stage>.json with its rows and its name (for
    // tools/gen_room_patch.py --add), then <time>.json with every row (a
    // room_patch.json). The full file is written only when every stage file
    // is: else ok is false, error says "not saved" for it, and the stage
    // files that went before stay in stageFiles.
    // Returns {ok, file, stageFiles, patch}; ok false: error has the fault.
    async export() {
      const p = await webdev.patch.get();
      const post = async (body) => (await fetch('/patch', { method: 'POST',
        headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) })).json();
      const r = { ok: true, patch: p, stageFiles: [] };
      if (!castle) { castle = await webdev.castle(); stageNames = castle.stages; }
      for (const id of new Set(p.tiles.concat(p.entities).map((row) => row[0]))) {
        const hit = stageNames.find((s) => s[0] === id);
        const one = await post(Object.assign({}, p, { name: hit ? hit[1].toUpperCase() : 'ST' + id,
          tiles: p.tiles.filter((row) => row[0] === id),
          entities: p.entities.filter((row) => row[0] === id) }));
        if (!one.ok) {
          return Object.assign(r, one, { ok: false, error: 'stage ' + id + ': ' + one.error +
            ' (the full file is not saved)' });
        }
        r.stageFiles.push(one.file);
      }
      return Object.assign(r, await post(p));
    },
  },

  // --- time ---
  pause() { S.paused = true; S.steps = 0; return webdev.frame(); },
  resume() { S.paused = false; if (S.resume) { S.resume(); } },
  // runs n frames, then stays paused; resolves when they are done
  step(n) {
    S.paused = true;
    S.steps = n || 1;
    const target = S.frame + S.steps;
    if (S.resume) { S.steps--; S.resume(); }
    return webdev.frame(target);
  },
  // resolves at the next parked frame (or at frame number `target`)
  frame: (target) => new Promise((resolve, reject) => {
    const wait = () => {
      if (S.dead) { reject(new Error('the game has aborted (see webdev.log)')); }
      else if (S.parked && (target == null || S.frame >= target)) { resolve(S.frame); }
      else { setTimeout(wait, 4); }
    };
    wait();
  }),

  // --- picture and input ---
  // PNG data URL of the game picture; scale < 1 makes it smaller
  screenshot: (scale) => run(() => {
    if (!scale || scale === 1) { return canvas.toDataURL('image/png'); }
    const c = document.createElement('canvas');
    c.width = Math.round(canvas.width * scale);
    c.height = Math.round(canvas.height * scale);
    c.getContext('2d').drawImage(canvas, 0, 0, c.width, c.height);
    return c.toDataURL('image/png');
  }),
  // pad("0x40:10,0:1"): PS1 pad word : frames, queued for pad 1
  // (the C side reads the query as it is: only digits, x, ':' and ',')
  pad: (seq) => run(() => {
    if (!/^[0-9a-fx:,]*$/i.test(seq)) { throw new Error('bad pad sequence ' + seq); }
    return request('POST', '/pad?seq=' + seq).data;
  }),
  // press('cross', 4): a named PS1 button for n frames, then released
  press: (name, frames) => webdev.pad(PAD[name] + ':' + (frames || 4) + ',0:1'),
  // key('F2'), key('KeyX', 300): a keyboard key by its KeyboardEvent.code,
  // held for ms; for the port's own keys (F1 menu, F2 developer castle map)
  key: (code, ms) => new Promise((resolve) => {
    const key = code.replace(/^Key|^Digit/, '');
    const o = { code, key: key.length === 1 ? key.toLowerCase() : key, bubbles: true, cancelable: true };
    window.dispatchEvent(new KeyboardEvent('keydown', o));
    setTimeout(() => { window.dispatchEvent(new KeyboardEvent('keyup', o)); resolve(); }, ms || 120);
  }),
  record: {
    start() { rec.runs = []; rec.on = true; },
    stop() { rec.on = false; return rec.runs.map(([w, n]) => w + ':' + n).join(','); },
  },
};

// PS1 pad bits (sotn.ini bindings name them the same way)
const PAD = { l2: 1, r2: 2, l1: 4, r1: 8, triangle: 16, circle: 32, cross: 64,
  square: 128, select: 256, l3: 512, r3: 1024, start: 2048, up: 4096,
  right: 8192, down: 16384, left: 32768 };
webdev.PAD = PAD;

// --- controllers: a device with no standard mapping gets 6 axes for SDL ---
// sotnLib.pad.sdl (web/lib.js) has the reason. rawPads is the browser's own
// list; a test puts its script devices there.
const browserPads = navigator.getGamepads ? navigator.getGamepads.bind(navigator) : () => [];
webdev.rawPads = () => [...browserPads()];
// webdev.hiddenButtons: the buttons of the toggle of the pad cursor (panel.js),
// not pressed for the game while they are held
webdev.hiddenButtons = [];
navigator.getGamepads = () => webdev.rawPads().map((p) => sotnLib.pad.mask(sotnLib.pad.sdl(p), webdev.hiddenButtons));
for (const type of ['gamepadconnected', 'gamepaddisconnected']) {
  window.addEventListener(type, (e) => {
    const fixed = sotnLib.pad.sdl(e.gamepad);
    if (fixed !== e.gamepad) { // SDL gets the event again, with the fixed device
      e.stopImmediatePropagation();
      window.dispatchEvent(Object.assign(new Event(type), { gamepad: fixed }));
    }
  }, true);
}

// --- boot: list the data files as empty nodes, then start the program ---
(async () => {
  const status = document.getElementById('status');
  let files;
  try {
    files = await (await fetch('/data.json')).json();
  } catch (e) {
    status.textContent = 'No dev server (tools/web/serve.py)';
    return;
  }
  Module.preRun = [() => {
    const FS = Module.FS, dirs = new Set();
    for (const [path, size] of files) {
      const full = '/data/' + path, dir = full.slice(0, full.lastIndexOf('/'));
      if (!dirs.has(dir)) { FS.mkdirTree(dir); dirs.add(dir); }
      const node = FS.create(full);
      node.usedBytes = size;
      node.sotnUrl = encodeURI(full);
    }
  }];
  status.textContent = files.length + ' data files listed, starting…';
  const script = document.createElement('script');
  script.src = '/build/index.js';
  script.onerror = () => { status.textContent = 'build/web/index.js is missing: build first'; };
  document.body.appendChild(script);
  await webdev.ready;
  status.textContent = '';
})();
})();
