// SPDX-License-Identifier: AGPL-3.0-or-later
// The dev page around the game: picture fit, tools on the picture, the side
// panel and the notes for Claude (webdev.annotations). Everything goes
// through the bridge of webdev.js; docs/WEBDEV.md.
'use strict';
(() => {
const $ = (s) => document.querySelector(s);
const el = (tag, props, ...kids) => {
  const e = Object.assign(document.createElement(tag), props || {});
  e.append(...kids);
  return e;
};
const hex = (v) => '0x' + (v >>> 0).toString(16).toUpperCase();
const canvas = $('#canvas'), marks = $('#marks'), pins = $('#pins');
const mctx = marks.getContext('2d');
const S = webdev.module.sotn;
// status('') clears only a text of the same owner: the tool and the pad cursor
// must not wipe an error
let statusOwner = '';
const status = (t, owner = '') => {
  if (t) { $('#status').textContent = t; statusOwner = owner; }
  else if (statusOwner === owner) { $('#status').textContent = ''; }
};
// a browser can refuse the storage (a private window, a policy)
// (even reading the global can throw: the area is named)
const store = (area, key, value) => { try { window[area][key] = value; } catch (e) { /* kept in memory only */ } };
const stored = (area, key) => { try { return window[area][key]; } catch (e) { return undefined; } };

// ---- picture geometry ------------------------------------------------------
// webdev.view(), read at each poll: draw (game px) lands on present (window px)
let video = { draw: [0, 0, 256, 240], present: [0, 0, 256, 240], display: [256, 240] };
function fit() {
  // The canvas fills the view (webdev.css) and is the game's window: the
  // game follows its size as the PC build follows a window resize.
  for (const o of [marks, pins]) {
    o.style.left = canvas.offsetLeft + 'px';
    o.style.top = canvas.offsetTop + 'px';
    o.style.width = canvas.offsetWidth + 'px';
    o.style.height = canvas.offsetHeight + 'px';
  }
  if (marks.width !== canvas.offsetWidth || marks.height !== canvas.offsetHeight) {
    marks.width = canvas.offsetWidth;
    marks.height = canvas.offsetHeight;
  }
}
// overlay px (CSS px inside the picture) <-> game px (PS1 frame, 0,0 top left)
const axis = (i) => {
  const d = video.draw, p = video.present, size = i ? marks.height : marks.width;
  // game px per overlay px, and the overlay px of game 0
  const k = (d[i + 2] - d[i]) / (p[i + 2] - p[i]) * video.display[i] / size;
  return [k, (p[i] * size / video.display[i]) - d[i] / k];
};
const toGame = (x, y) => {
  const [kx, x0] = axis(0), [ky, y0] = axis(1);
  return [Math.round((x - x0) * kx), Math.round((y - y0) * ky)];
};
const toOver = (gx, gy) => {
  const [kx, x0] = axis(0), [ky, y0] = axis(1);
  return [gx / kx + x0, gy / ky + y0];
};
const pxScale = () => 1 / axis(0)[0]; // overlay px per game px

// ---- shared state, polled --------------------------------------------------
let st = null, ents = [], tab = 'state';
const hooks = []; // per tab: called after each poll
async function poll() {
  if (!S.parked && !S.frame) { return; }
  try {
    st = await webdev.state();
    video = await webdev.view();
    if (tab === 'entities' || tool === 'move' || selSlot >= 0) { ents = await webdev.ent.list(); }
  } catch (e) { return; }
  for (const h of hooks) { h(); }
}

// ---- tabs ------------------------------------------------------------------
const TABS = ['state', 'settings', 'map', 'tiles', 'entities', 'notes', 'pad', 'log'];
const shown = {};
function showTab(name) {
  tab = name;
  for (const t of TABS) {
    $('#tab-' + t).hidden = t !== name;
    $('#tabs').children[TABS.indexOf(t)].classList.toggle('on', t === name);
  }
  if (shown[name]) { shown[name](); }
}
for (const t of TABS) {
  $('#tabs').append(el('button', { textContent: t[0].toUpperCase() + t.slice(1), onclick: () => showTab(t) }));
}

// ---- State -----------------------------------------------------------------
{
  const kv = el('div', { className: 'kv' });
  const cheats = el('div');
  for (const c of ['refill', 'invincible', 'walls', 'items', 'map']) {
    const box = el('input', { type: 'checkbox', id: 'cheat-' + c,
      onchange: () => webdev.cheat(c, box.checked) });
    cheats.append(el('label', {}, box, ' ' + c + ' '));
  }
  $('#tab-state').append(kv, el('h3', { textContent: 'Cheats' }), cheats,
    el('h3', { textContent: 'Room' }),
    el('button', { textContent: 'Reload room', onclick: () => webdev.reloadRoom() }));
  hooks.push(() => {
    if (tab !== 'state' || !st) { return; }
    const rows = {
      Stage: st.name + ' (' + hex(st.stage) + ')', 'Room layer': st.layer,
      'Map cell': st.cell.join(', '), 'Room cells': st.room.join(', '),
      'Player (room px)': st.player.join(', '), Scroll: st.scroll.join(', '),
      HP: st.hp + ' / ' + st.hpMax, MP: st.mp.join(' / '), Hearts: st.hearts.join(' / '),
      Level: st.lv, Character: st.char, 'Can warp': st.canWarp ? 'yes' : st.reason,
      Frame: st.frame, Paused: st.paused, 'Data loaded': (st.fetchedBytes / 1048576).toFixed(1) + ' MB',
    };
    kv.replaceChildren(...Object.entries(rows).flatMap(([k, v]) =>
      [el('span', { textContent: k }), el('span', { textContent: String(v) })]));
    for (const c of ['refill', 'invincible', 'walls', 'items', 'map']) {
      $('#cheat-' + c).checked = !!st.cheats[c];
    }
  });
}

// ---- Settings: the rows of the port menu (data/menu/menu_default.json) -----
{
  // The groups, labels and hints: web/settings_data.json (tools/web/gen_settings.js).
  // The rows: sotnLib.settings (web/lib.js). A default is the value at page
  // load: the page starts with no sotn.ini.
  const SET = sotnLib.settings;
  let data = null, defaults = null, lang = stored('localStorage', 'sotnLang') === 'en' ? 'en' : 'uk';
  const folded = {}; // group id -> closed by the owner (true) or opened (false)
  const list = el('div'), search = el('input', { type: 'search', style: 'flex:1', oninput: () => render() });
  const langs = ['uk', 'en'].map((l) => el('button', { textContent: l,
    onclick: () => { lang = l; store('localStorage', 'sotnLang', l); render(); } }));
  const foldAll = (v) => el('button', { onclick: () => {
    for (const g of data.groups) { folded[g.id] = v; }
    render();
  } });
  const openAll = foldAll(false), closeAll = foldAll(true);
  const api = { set: (key, v) => webdev.ini.set(key, v), reload: () => webdev.reloadRoom() };
  // the keys; the first successful read is the defaults (before any change here)
  async function readList() {
    const keys = await webdev.ini.list();
    if (!defaults) { defaults = Object.fromEntries(keys.map((k) => [k.key, k.value])); }
    return keys;
  }
  webdev.ready.then(readList).catch(() => { /* the tab reads it again */ });
  async function render() {
    const t = SET.TEXT[lang], q = search.value;
    const keys = await readList();
    langs.forEach((b) => b.classList.toggle('on', b.textContent === lang));
    search.placeholder = t.search;
    openAll.textContent = t.all;
    closeAll.textContent = t.fold;
    const groups = SET.groups(data, keys, lang, q, defaults);
    list.replaceChildren(...groups.map((g) => {
      const d = el('details', { className: 'set-group', open: q ? true : !(g.id in folded ? folded[g.id] : g.dev),
        ontoggle: () => { if (!search.value) { folded[g.id] = !d.open; } } },
      el('summary', {}, g.label + ' (' + g.rows.length + ')',
        g.dev ? el('span', { className: 'set-dev', textContent: t.dev }) : ''),
      ...g.rows.map((r) => SET.row(el, r, lang, api)));
      return d;
    }), groups.length ? '' : el('p', { className: 'hint', textContent: t.none }),
    el('p', { className: 'hint', textContent: t.hidden + data.hidden.join(', ') }));
  }
  $('#tab-settings').append(el('div', { className: 'set-bar' }, search, ...langs),
    el('div', { className: 'set-bar' }, openAll, closeAll), list);
  shown.settings = async () => {
    if (!data) {
      try {
        const r = await fetch('settings_data.json');
        if (!r.ok) { throw new Error(r.status); }
        data = await r.json();
      } catch (e) {
        list.replaceChildren(el('p', { className: 'hint',
          textContent: 'settings_data.json missing: run node tools/web/gen_settings.js (' + (e.message || e) + ')' }));
        return;
      }
    }
    await render();
  };
}

// ---- Map: click a cell to warp ----------------------------------------------
{
  let castle = null, inv = 0;
  const c = el('canvas', { id: 'map-canvas', width: 384, height: 384 });
  const pick = el('div'), info = el('div', { className: 'hint' });
  const ctx = c.getContext('2d'), V = sotnLib.view, zoomText = el('span', { className: 'hint' });
  // the view: canvas px = cell * z + x; kept for the tab (sessionStorage)
  let v = V.load(stored('sessionStorage', 'sotnMapView')); // null: none, or a broken one
  const drag = V.drag();
  const name = (id) => (castle.stages.find((s) => s[0] === id) || [0, hex(id)])[1];
  const owners = (cx, cy) => castle.rooms.filter((r) => (r[0] & 0x20) === inv &&
    cx >= r[2] && cx <= r[4] && cy >= r[3] && cy <= r[5]);
  const pxOf = (e) => { // canvas px of a pointer event
    const r = c.getBoundingClientRect();
    return [(e.clientX - r.left) * c.width / r.width, (e.clientY - r.top) * c.height / r.height];
  };
  const cellOf = (e) => V.cellAt(v, ...pxOf(e));
  function setView(nv) {
    v = nv;
    store('sessionStorage', 'sotnMapView', JSON.stringify(v));
    draw();
  }
  function fitView() {
    const rooms = castle.rooms.filter((r) => (r[0] & 0x20) === inv);
    if (!rooms.length) { return; } // no cells: keep the view
    setView(V.fit([Math.min(...rooms.map((r) => r[2])), Math.min(...rooms.map((r) => r[3])),
      Math.max(...rooms.map((r) => r[4])), Math.max(...rooms.map((r) => r[5]))], c.width, c.height, 4));
  }
  const zoom = (factor, px, py) => setView(V.zoomAt(v, factor, px, py, 2, 64));
  function draw() {
    if (!castle || tab !== 'map' || !v) { return; }
    const z = v.z, gap = z >= 4 ? 1 : 0;
    ctx.fillStyle = '#0b0c10';
    ctx.fillRect(0, 0, c.width, c.height);
    for (const r of castle.rooms) {
      if ((r[0] & 0x20) !== inv) { continue; }
      const here = st && st.stage === r[0] && st.cell[0] >= r[2] && st.cell[0] <= r[4] &&
        st.cell[1] >= r[3] && st.cell[1] <= r[5];
      ctx.fillStyle = here ? '#fff' : `hsl(${((r[0] & 31) * 47 + (r[0] >> 6) * 23) % 360} 45% 45%)`;
      ctx.fillRect(r[2] * z + v.x, r[3] * z + v.y, (r[4] - r[2] + 1) * z - gap, (r[5] - r[3] + 1) * z - gap);
    }
    if (st) {
      ctx.fillStyle = '#f33';
      ctx.fillRect(st.cell[0] * z + v.x + 1, st.cell[1] * z + v.y + 1, Math.max(2, z - 3), Math.max(2, z - 3));
    }
    zoomText.textContent = ' ' + z.toFixed(1) + ' px per cell. Wheel: zoom. Drag: move.';
  }
  async function go(r, cx, cy) {
    pick.replaceChildren();
    const res = await webdev.warp(r[0], r[1], cx, cy);
    info.textContent = res.ok ? 'Warp to ' + name(r[0]) + ' room ' + r[1] : 'Refused: ' + res.error;
  }
  c.onwheel = (e) => {
    if (!v) { return; }
    e.preventDefault(); // the panel must not scroll
    if (!e.deltaY) { return; } // a sideways wheel
    zoom(e.deltaY < 0 ? 1.25 : 0.8, ...pxOf(e));
  };
  c.onpointerdown = (e) => { if (v && drag.down(e, pxOf(e), v)) { c.setPointerCapture(e.pointerId); } };
  c.onpointermove = (e) => {
    if (!v) { return; }
    const pan = drag.move(pxOf(e));
    if (pan) { setView(pan); return; }
    const [cx, cy] = cellOf(e);
    info.textContent = cx + ', ' + cy + '  ' + owners(cx, cy).map((r) => name(r[0]) + ' room ' + r[1]).join(' / ');
  };
  c.onpointerup = (e) => {
    if (drag.up(e) !== 'click' || !v) { return; }
    const [cx, cy] = cellOf(e), list = owners(cx, cy);
    if (list.length === 1) { go(list[0], cx, cy); return; }
    pick.replaceChildren(...list.map((r) => el('button',
      { textContent: name(r[0]) + ' room ' + r[1], onclick: () => go(r, cx, cy) })));
  };
  c.onpointercancel = () => drag.cancel();
  $('#tab-map').append(
    el('div', {},
      el('button', { textContent: 'Normal / inverted castle', onclick: () => { inv ^= 0x20; fitView(); } }),
      el('button', { textContent: '−', title: 'Zoom out', onclick: () => zoom(0.8, c.width / 2, c.height / 2) }),
      el('button', { textContent: '+', title: 'Zoom in', onclick: () => zoom(1.25, c.width / 2, c.height / 2) }),
      el('button', { textContent: 'Fit', title: 'Show the whole castle', onclick: fitView }),
      zoomText),
    c, info, pick);
  shown.map = async () => {
    if (!castle) { castle = await webdev.castle(); }
    const now = st ? st.stage & 0x20 : inv; // the castle of the player
    if (!v || now !== inv) {
      inv = now;
      fitView();
    }
    draw();
  };
  webdev.mapView = { get: () => v, zoom, fit: () => fitView() }; // for an agent and the tests
  hooks.push(draw);
}

// ---- tools on the picture ---------------------------------------------------
// 'annot': mark for a note, 'paint'/'pick': tiles, 'move': the chosen entity
let tool = '', selSlot = -1, brush = 0, layer = 0;
function setTool(t) {
  tool = tool === t ? '' : t;
  document.body.classList.toggle('annot', !!tool);
  $('#b-annot').classList.toggle('on', tool === 'annot');
  for (const b of document.querySelectorAll('[data-tool]')) {
    b.classList.toggle('on', b.dataset.tool === tool);
  }
  status(tool ? 'Tool: ' + tool : '', 'tool');
}
const cellAt = (gx, gy) => [(gx + st.scroll[0]) >> 4, (gy + st.scroll[1]) >> 4];
let stroke = null; // the mark in progress: overlay px
const highlights = []; // {until, draw(ctx)}
function overlay() {
  fit();
  mctx.clearRect(0, 0, marks.width, marks.height);
  const now = Date.now();
  for (let i = highlights.length - 1; i >= 0; i--) {
    if (highlights[i].until < now) { highlights.splice(i, 1); } else { highlights[i].draw(mctx); }
  }
  const e = ents.find((x) => x.slot === selSlot);
  if (e && st) {
    const [x, y] = toOver(e.x, e.y), k = pxScale();
    mctx.strokeStyle = '#4f4';
    mctx.lineWidth = 2;
    mctx.strokeRect(x - 12 * k, y - 12 * k, 24 * k, 24 * k);
  }
  if (stroke) { drawMark(mctx, stroke, 1); }
  // the pins of the notes of this room
  for (const p of pins.children) {
    const n = p.note, here = st && n.stage === st.stage && n.layer === st.layer;
    p.hidden = !here;
    if (here) {
      const [x, y] = toOver(n.mark.room[0] - st.scroll[0], n.mark.room[1] - st.scroll[1]);
      p.style.left = x + 'px';
      p.style.top = y + 'px';
    }
  }
}
function drawMark(ctx, m, k) {
  ctx.strokeStyle = '#ffd000';
  ctx.lineWidth = 3;
  ctx.beginPath();
  if (m.kind === 'point') {
    ctx.arc(m.pts[0][0] * k, m.pts[0][1] * k, 14, 0, 7);
  } else if (m.kind === 'rect') {
    const a = m.pts[0], b = m.pts[m.pts.length - 1];
    ctx.rect(a[0] * k, a[1] * k, (b[0] - a[0]) * k, (b[1] - a[1]) * k);
  } else {
    m.pts.forEach((p, i) => (i ? ctx.lineTo(p[0] * k, p[1] * k) : ctx.moveTo(p[0] * k, p[1] * k)));
  }
  ctx.stroke();
}

// pointer (mouse, touch, pad cursor): x, y are overlay px
let down = false;
async function toolDown(x, y, shift) {
  down = true;
  if (tool === 'annot') {
    stroke = { kind: shift || $('#annot-rect').checked ? 'rect' : 'free', pts: [[x, y]] };
  } else { await toolMove(x, y); }
}
async function toolMove(x, y) {
  if (!down || !st) { return; }
  const [gx, gy] = toGame(x, y);
  if (tool === 'annot' && stroke) {
    stroke.pts.push([x, y]);
  } else if (tool === 'paint') {
    const [tx, ty] = cellAt(gx, gy);
    if (await webdev.tile.get(layer, tx, ty) !== brush) {
      webdev.tile.set(layer, tx, ty, brush).catch((e) => status(e.message));
    }
  } else if (tool === 'pick') {
    const [tx, ty] = cellAt(gx, gy);
    setBrush(await webdev.tile.get(layer, tx, ty));
  } else if (tool === 'move' && selSlot >= 0) {
    down = false; // one move per press
    webdev.ent.move(selSlot, gx, gy).catch((e) => status(e.message));
  }
}
function toolUp() {
  down = false;
  if (tool === 'annot' && stroke) {
    const a = stroke.pts[0], b = stroke.pts[stroke.pts.length - 1];
    const far = stroke.pts.some((p) => Math.hypot(p[0] - a[0], p[1] - a[1]) > 8);
    if (!far) { stroke = { kind: 'point', pts: [a] }; }
    else if (stroke.kind === 'rect') { stroke.pts = [a, b]; }
    openNote();
  }
}
const overXY = (e) => {
  const r = marks.getBoundingClientRect();
  return [e.clientX - r.left, e.clientY - r.top];
};
marks.onpointerdown = (e) => { marks.setPointerCapture(e.pointerId); toolDown(...overXY(e), e.shiftKey); };
marks.onpointermove = (e) => toolMove(...overXY(e));
marks.onpointerup = () => toolUp();

// what Claude (or the panel) changed: shown on the picture, with Undo
webdev.onEdit = (e) => {
  if (!st) { return; }
  const until = Date.now() + 4000, k = pxScale;
  if (e.kind === 'tile') {
    highlights.push({ until, draw(c) {
      const [x, y] = toOver(e.tx * 16 - st.scroll[0], e.ty * 16 - st.scroll[1]);
      c.strokeStyle = '#f0f';
      c.lineWidth = 3;
      c.strokeRect(x, y, 16 * k(), 16 * k());
    } });
    status(`Tile ${e.bg ? 'bg' : 'fg'} ${e.tx},${e.ty}: ${hex(e.old)} → ${hex(e.tile)}`);
  } else if (e.kind === 'move') {
    highlights.push({ until, draw(c) {
      const a = toOver(e.from[0], e.from[1]), b = toOver(e.x, e.y);
      c.strokeStyle = '#f0f';
      c.lineWidth = 3;
      c.beginPath();
      c.moveTo(a[0], a[1]);
      c.lineTo(b[0], b[1]);
      c.stroke();
      c.strokeRect(b[0] - 12 * k(), b[1] - 12 * k(), 24 * k(), 24 * k());
    } });
    status(`Entity slot ${e.slot}: ${e.from} → ${e.x},${e.y}${e.kept ? '' : ' (live only)'}`);
  } else if (e.kind === 'delete' || e.kind === 'clone') {
    status(`Entity slot ${e.slot}: ${e.kind}${e.kept ? '' : ' (live only: no patch row)'}`);
  } else { status('Undone'); }
  $('#b-undo').classList.add('flash');
  setTimeout(() => $('#b-undo').classList.remove('flash'), 1300);
};

// ---- Tiles ------------------------------------------------------------------
let setBrush = () => {};
{
  // room.bin and gfx.bin: the formats of tools/editor/index.html
  let room = null, gfx = null, key = '';
  const cache = new Map();
  const pal = el('canvas', { id: 'tiles-canvas' }), pctx = pal.getContext('2d');
  const info = el('div', { className: 'hint' });
  const COLS = 16;
  let list = [];
  function parseRoom(u8) {
    const buf = u8.buffer, h = new Uint16Array(buf, 0, 16);
    if (h[0] !== 0x5253) { throw new Error('bad room.bin'); }
    let o = 32;
    const L = [];
    for (let i = 0; i < 2; i++) {
      const w = h[4 + i * 2], ht = h[5 + i * 2];
      L.push({ w, h: ht, flags: h[8 + i], tiles: new Uint16Array(buf, o, w * ht) });
      o += w * ht * 2;
    }
    for (let i = 0; i < 2; i++) {
      L[i].page = new Uint8Array(buf, o, 4096);
      L[i].gfx = new Uint8Array(buf, o + 4096, 4096);
      L[i].clut = new Uint8Array(buf, o + 8192, 4096);
      o += 12288;
    }
    return { stage: h[2], layer: h[3], L };
  }
  function tileCanvas(li, t) {
    const k = li + ':' + t;
    if (cache.has(k)) { return cache.get(k); }
    const Ld = room.L[li], c = el('canvas', { width: 16, height: 16 });
    const img = c.getContext('2d').createImageData(16, 16);
    const tp = Ld.page[t] + 8, gi = Ld.gfx[t];
    const p = (Ld.clut[t] + (Ld.flags & 0x200 ? 0x100 : 0)) * 16;
    const vx = (tp & 15) * 64 - 512, vy = ((tp >> 4) & 1) * 256 + (gi & 0xF0), u0 = (gi & 0xF) * 16;
    if (vx >= 0 && vx < 512) {
      for (let y = 0; y < 16; y++) {
        for (let x = 0; x < 16; x++) {
          const u = u0 + x, hw = gfx.vram[(vy + y) * 512 + vx + (u >> 2)];
          const col = gfx.clut[p + ((hw >> ((u & 3) * 4)) & 15)];
          if (!col) { continue; }
          const i = (y * 16 + x) * 4;
          img.data[i] = (col & 31) * 255 / 31;
          img.data[i + 1] = ((col >> 5) & 31) * 255 / 31;
          img.data[i + 2] = ((col >> 10) & 31) * 255 / 31;
          img.data[i + 3] = 255;
        }
      }
    }
    c.getContext('2d').putImageData(img, 0, 0);
    cache.set(k, c);
    return c;
  }
  function draw() {
    if (!room) { return; }
    const Ld = room.L[layer];
    let n = 4095;
    while (n > 0 && !Ld.gfx[n] && !Ld.page[n] && !Ld.clut[n]) { n--; }
    list = Array.from({ length: n }, (_, i) => i + 1);
    pal.width = COLS * 17;
    pal.height = Math.ceil(list.length / COLS) * 17;
    pal.style.width = pal.width * 1.4 + 'px';
    pctx.fillStyle = '#000';
    pctx.fillRect(0, 0, pal.width, pal.height);
    list.forEach((t, i) => {
      const x = (i % COLS) * 17, y = Math.floor(i / COLS) * 17;
      pctx.drawImage(tileCanvas(layer, t), x, y);
      if (t === brush) {
        pctx.strokeStyle = '#ffd000';
        pctx.strokeRect(x + 0.5, y + 0.5, 15, 15);
      }
    });
    info.textContent = `${st ? st.name : ''} layer ${room.layer}, ${layer ? 'bg' : 'fg'} ` +
      `${Ld.w}x${Ld.h} tiles; brush ${hex(brush)}`;
  }
  async function load() {
    const g = (await webdev.tile.gfx()).buffer;
    gfx = { vram: new Uint16Array(g, 0, 512 * 512), clut: new Uint16Array(g, 512 * 512 * 2, 0x3000) };
    room = parseRoom(await webdev.tile.room());
    cache.clear();
    draw();
  }
  setBrush = (t) => { if (t >= 0) { brush = t; draw(); } };
  pal.onclick = (e) => {
    const r = pal.getBoundingClientRect(), s = pal.width / r.width;
    const i = Math.floor((e.clientY - r.top) * s / 17) * COLS + Math.floor((e.clientX - r.left) * s / 17);
    if (list[i]) { setBrush(list[i]); }
  };
  const tb = (name, text) => el('button', { textContent: text, onclick: () => setTool(name) });
  const paint = tb('paint', 'Paint'), pk = tb('pick', 'Pick');
  paint.dataset.tool = 'paint';
  pk.dataset.tool = 'pick';
  const file = el('input', { type: 'file', accept: '.json', onchange: async () => {
    status((await webdev.patch.load(await file.files[0].text())) + ' tile edits loaded');
  } });
  $('#tab-tiles').append(
    el('div', {}, paint, pk,
      el('button', { textContent: 'fg / bg', onclick: () => { layer ^= 1; draw(); } }),
      el('button', { textContent: 'Reload tiles', onclick: load })),
    el('p', { className: 'hint', textContent:
      'Choose a tile below, press Paint, then draw on the game picture. Pick takes the tile under the pointer. ' +
      'A tile edit changes the room layer, so the collision follows.' }),
    info, pal,
    el('h3', { textContent: 'Patch' }),
    el('div', {},
      el('button', { textContent: 'Export changes', onclick: async () => {
        const r = await webdev.patch.export();
        status(r.ok
          ? `Patch saved: ${[r.file].concat(r.stageFiles).join(', ')} ` +
            `(${r.patch.tiles.length} tiles, ${r.patch.entities.length} entity rows)`
          : 'Patch not saved: ' + r.error);
      } }),
      el('button', { textContent: 'Drop all edits', onclick: () => webdev.patch.clear() })),
    el('div', {}, 'Load a patch: ', file));
  shown.tiles = load;
  // ponytail: the bg layer is painted as if it scrolls with the fg layer;
  // a parallax bg needs its own scroll from the game.
  hooks.push(() => {
    if (tab === 'tiles' && st && key !== st.stage + ':' + st.layer) {
      key = st.stage + ':' + st.layer;
      load().catch(() => { key = ''; });
    }
  });
}

// ---- Entities ---------------------------------------------------------------
{
  const body = el('tbody');
  const id = el('input', { type: 'number', value: 1, min: 1, max: 255, style: 'width:60px' });
  const params = el('input', { type: 'number', value: 0, style: 'width:60px' });
  const mv = el('button', { textContent: 'Move (click the picture)', onclick: () => setTool('move') });
  mv.dataset.tool = 'move';
  $('#tab-entities').append(
    el('div', {}, mv,
      el('button', { textContent: 'Clone', onclick: () => {
        const e = ents.find((x) => x.slot === selSlot);
        if (e) { webdev.ent.clone(e.slot, e.x + 24, e.y); }
      } }),
      el('button', { textContent: 'Delete', onclick: () => webdev.ent.delete(selSlot) })),
    el('div', {}, 'Spawn id ', id, ' params ', params, ' ',
      el('button', { textContent: 'Spawn at the centre', onclick: async () => {
        selSlot = await webdev.ent.spawn(+id.value, 128, 120, +params.value);
      } })),
    el('p', { className: 'hint', textContent:
      'Slot 0 is the player. Slots 64 and up belong to the stage. x, y are screen pixels.' }),
    el('table', {}, el('thead', {}, el('tr', {},
      ...['slot', 'id', 'x', 'y', 'hp', 'params', 'step'].map((h) => el('th', { textContent: h })))), body));
  hooks.push(() => {
    if (tab !== 'entities') { return; }
    body.replaceChildren(...ents.map((e) => {
      const tr = el('tr', { className: e.slot === selSlot ? 'sel' : '',
        onclick: () => { selSlot = e.slot === selSlot ? -1 : e.slot; } },
      ...[e.slot, hex(e.id), e.x, e.y, e.hp, e.params, e.step].map((v) => el('td', { textContent: v })));
      return tr;
    }));
  });
}

// ---- Notes for Claude: webdev.annotations ----------------------------------
const notes = [];
{
  let pausedByNote = false, draft = null;
  const save = (n, png) => fetch('/inbox', { method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ json: n, png }) }).then((r) => r.json()).catch(() => ({ ok: false }));
  function render() {
    pins.replaceChildren(...notes.map((n) => {
      const p = el('div', { className: 'pin' + (n.status === 'done' ? ' done' : ''),
        textContent: n.id, title: n.note + (n.reply ? '\n→ ' + n.reply : ''),
        onclick: () => showTab('notes') });
      p.note = n;
      return p;
    }));
    $('#tab-notes').replaceChildren(
      el('p', { className: 'hint', textContent:
        'Annotate (Alt+3): mark a place on the picture, type what to change, Send. Claude reads the notes and answers here.' }),
      el('label', {}, el('input', { type: 'checkbox', id: 'annot-rect', checked: rect,
        onchange: (e) => { rect = e.target.checked; } }), ' rectangle (or hold Shift); off: freehand'),
      ...notes.slice().reverse().map((n) => el('div', { className: 'note ' + n.status },
        el('b', { textContent: `#${n.id} ${n.status} — ${n.name} layer ${n.layer}` }),
        el('div', { textContent: n.note }),
        n.reply ? el('div', { className: 'reply', textContent: '→ ' + n.reply }) : '',
        n.file ? el('img', { src: '/inbox/' + n.file + '.png', loading: 'lazy' }) : '')));
  }
  let rect = false;
  // the mark is finished: collect what is under it, then ask for the text
  window.openNote = async function openNote() {
    const m = stroke;
    if (!m || !st) { stroke = null; return; }
    if (!S.paused) { pausedByNote = true; await webdev.pause(); }
    const s = await webdev.state(), all = await webdev.ent.list();
    const xs = m.pts.map((p) => p[0]), ys = m.pts.map((p) => p[1]);
    const a = toGame(Math.min(...xs), Math.min(...ys)), b = toGame(Math.max(...xs), Math.max(...ys));
    const c = [(a[0] + b[0]) >> 1, (a[1] + b[1]) >> 1];
    const grow = m.kind === 'point' ? 24 : 8;
    const cell = [(c[0] + s.scroll[0]) >> 4, (c[1] + s.scroll[1]) >> 4];
    const ini = {};
    for (const k of await webdev.ini.list()) { ini[k.key] = k.names ? k.names[k.value] : k.value; }
    draft = {
      status: 'open', time: new Date().toISOString(), note: '',
      stage: s.stage, name: s.name, layer: s.layer, mapCell: s.cell, roomCells: s.room,
      player: s.player, scroll: s.scroll,
      mark: { kind: m.kind, screen: [a[0], a[1], b[0], b[1]],
        room: [c[0] + s.scroll[0], c[1] + s.scroll[1]],
        roomBox: [a[0] + s.scroll[0], a[1] + s.scroll[1], b[0] + s.scroll[0], b[1] + s.scroll[1]] },
      tile: { tx: cell[0], ty: cell[1],
        fg: await webdev.tile.get(0, cell[0], cell[1]), bg: await webdev.tile.get(1, cell[0], cell[1]),
        box: [(a[0] + s.scroll[0]) >> 4, (a[1] + s.scroll[1]) >> 4,
          (b[0] + s.scroll[0]) >> 4, (b[1] + s.scroll[1]) >> 4] },
      entities: all.filter((e) => e.x >= a[0] - grow && e.x <= b[0] + grow &&
        e.y >= a[1] - grow && e.y <= b[1] + grow),
      settings: ini,
    };
    // the picture with the mark, cut around it
    const k = canvas.width / marks.width, full = el('canvas', { width: canvas.width, height: canvas.height });
    const fc = full.getContext('2d');
    fc.drawImage(canvas, 0, 0);
    drawMark(fc, m, k);
    const pad = 110 * k;
    const x0 = Math.max(0, Math.min(...xs) * k - pad), y0 = Math.max(0, Math.min(...ys) * k - pad);
    const x1 = Math.min(full.width, Math.max(...xs) * k + pad), y1 = Math.min(full.height, Math.max(...ys) * k + pad);
    const cut = el('canvas', { width: x1 - x0, height: y1 - y0 });
    cut.getContext('2d').drawImage(full, -x0, -y0);
    draft.png = cut.toDataURL('image/png');
    $('#note-what').textContent = `${s.name} layer ${s.layer}, map cell ${s.cell}; tile ${cell} ` +
      `fg ${hex(draft.tile.fg)}; ${draft.entities.length} entities: ` +
      draft.entities.map((e) => `slot ${e.slot} id ${hex(e.id)}`).join(', ');
    $('#note').hidden = false;
    $('#note-text').value = '';
    $('#note-text').focus();
  };
  function close() {
    $('#note').hidden = true;
    stroke = null;
    draft = null;
    if (pausedByNote) { pausedByNote = false; webdev.resume(); }
  }
  $('#note-cancel').onclick = close;
  $('#note-send').onclick = async () => {
    const n = draft, png = n.png;
    delete n.png;
    n.note = $('#note-text').value.trim();
    n.id = notes.reduce((m, x) => Math.max(m, x.id), 0) + 1;
    const r = await save(n, png);
    if (r.ok) { n.file = r.file; } else { status('The dev server did not save the note; it stays in this page.'); }
    notes.push(n);
    close();
    render();
    setTool('');
  };
  // dictation, Ukrainian
  const SR = window.SpeechRecognition || window.webkitSpeechRecognition;
  $('#note-mic').hidden = !SR;
  $('#note-mic').onclick = () => {
    const r = new SR();
    r.lang = 'uk-UA';
    r.onresult = (e) => { $('#note-text').value += e.results[0][0].transcript + ' '; };
    r.onerror = (e) => status('Dictation: ' + e.error);
    r.start();
  };
  webdev.annotations = {
    list: () => notes.map((n) => Object.assign({}, n)),
    // the open notes not handed out before
    take: () => notes.filter((n) => n.status === 'open' && !n.taken)
      .map((n) => { n.taken = true; return Object.assign({}, n); }),
    async resolve(id, comment) {
      const n = notes.find((x) => x.id === id);
      if (!n) { throw new Error('no note ' + id); }
      n.status = 'done';
      n.reply = comment || '';
      if (n.file) { await save(n); }
      render();
      return true;
    },
    png: (id) => { const n = notes.find((x) => x.id === id); return n && n.file ? '/inbox/' + n.file + '.png' : null; },
  };
  // the notes of earlier page loads
  fetch('/inbox').then((r) => r.json()).then(async (names) => {
    for (const f of names.filter((x) => x.endsWith('.json'))) {
      try { notes.push(await (await fetch('/inbox/' + f)).json()); } catch (e) { /* a broken file */ }
    }
    notes.sort((a, b) => a.id - b.id);
    render();
  }).catch(render);
  render();
}

// ---- Pad: the controller cursor and the input recorder -----------------------
{
  // While the cursor is on, the game is paused: the pad drives the pointer.
  // The toggle is two buttons at once (8+9: the two small middle buttons). One
  // button of the game as the toggle paused the game by accident (it was the
  // left stick press), and the pad then seemed dead.
  const P = sotnLib.pad;
  let on = false, x = 200, y = 200, was = [], wasChord = false, pausedHere = false, word = 0, sdl = '', tick = 0;
  hooks.push(() => $('#b-pause').classList.toggle('on', S.paused)); // a pause by any way shows in the bar
  const cfg = { toggle: '8+9', click: 0, annot: 3 }; // middle buttons, south, north (standard mapping)
  const cur = $('#cursor'), seq = el('textarea', { rows: 4, style: 'width:100%' });
  const padStatus = el('pre', { id: 'pad-status' });
  const num = (k) => el('input', { type: k === 'toggle' ? 'text' : 'number', min: 0, max: 19, value: cfg[k], style: 'width:50px',
    onchange: (e) => { cfg[k] = k === 'toggle' ? e.target.value : +e.target.value; } });
  function setOn(v) {
    on = v;
    document.body.classList.toggle('padcursor', on);
    if (on && !S.paused) { pausedHere = true; webdev.pause(); }
    if (!on && pausedHere) { pausedHere = false; webdev.resume(); }
    status(on ? 'Controller cursor ON: the game is paused. Buttons ' + cfg.toggle + ' or the Pad tab turn it off.' : '', 'pad');
  }
  // what each layer sees: the browser, SDL (the log), the game (the pad word)
  function showStatus(raw) {
    for (const t of webdev.log.slice(-200)) { if (/AddGamepad|RemoveGamepad|gamepad already/.test(t)) { sdl = t.replace(/^.*\]\s*/, ''); } }
    if (!S.dead) { webdev.run(() => webdev.module._Web_Pad()).then((w) => { word = w; }, () => {}); }
    padStatus.textContent = (raw.length ? raw.map(P.line).join('\n')
      : 'The browser shows no controller.\nClick the page, then press a button on the controller.\n' +
        'A browser shows a controller only after a button press while the page has the focus.') +
      '\nPage focus: ' + (document.hasFocus() ? 'yes' : 'NO (click the page)') +
      '\nSDL: ' + (sdl || 'no controller yet') +
      '\nGame pad word: ' + hex(word) + '  ' + P.word(word, webdev.PAD) +
      '\nGame: ' + (S.paused ? 'PAUSED' : 'runs') + ', cursor ' + (on ? 'ON' : 'off');
  }
  setInterval(() => {
    const raw = webdev.rawPads().filter(Boolean);
    if (tab === 'pad' && ++tick % 12 === 0) { showStatus(raw); } // 5 times a second
    if (!raw.length) { wasChord = false; was = []; webdev.hiddenButtons = []; return; }
    const pad = P.merge(raw), now = pad.buttons, hit = (i) => now[i] && !was[i];
    const keys = P.chord(cfg.toggle), chord = P.held(now, keys);
    if (chord && !wasChord) { setOn(!on); }
    wasChord = chord;
    // The game must not see the toggle buttons (Select + Start of a standard
    // pad): hidden while the chord is held and until all are let go, else
    // Start would open the pause menu as the game resumes.
    if (chord) { webdev.hiddenButtons = keys; }
    else if (!keys.some((i) => now[i])) { webdev.hiddenButtons = []; }
    if (on) {
      const v = $('#view').getBoundingClientRect(), dead = (a) => (Math.abs(a) < 0.15 ? 0 : a);
      x = Math.max(0, Math.min(v.width - 1, x + dead(pad.axes[0]) * 9));
      y = Math.max(0, Math.min(v.height - 1, y + dead(pad.axes[1]) * 9));
      cur.style.left = x + 'px';
      cur.style.top = y + 'px';
      const ox = x - marks.offsetLeft, oy = y - marks.offsetTop;
      if (hit(cfg.annot)) { setTool('annot'); }
      if (hit(cfg.click)) {
        if (tool) { toolDown(ox, oy, false); }
        else { const t = document.elementFromPoint(v.left + x, v.top + y); if (t) { t.click(); } }
      } else if (now[cfg.click]) { toolMove(ox, oy); }
      else if (was[cfg.click] && tool) { toolUp(); }
    }
    was = now;
  }, 16);
  $('#tab-pad').append(
    el('h3', { textContent: 'Controller status' }),
    padStatus,
    el('h3', { textContent: 'Controller cursor' }),
    el('p', { className: 'hint', textContent:
      'The toggle buttons, pressed together, turn the pointer on and pause the game. The left stick moves the pointer. ' +
      'Button numbers follow the browser standard mapping (0 south, 1 east, 2 west, 3 north, 8 and 9 the middle buttons, 10 left stick press). ' +
      'The default toggle 8+9 is Select + Start: the game does not see them while both are held and until both are let go, ' +
      'but one pressed a moment before the other still reaches the game. Text with no number (an empty box) turns the toggle off.' }),
    el('div', {}, 'Toggle ', num('toggle'), ' Click ', num('click'), ' Annotate ', num('annot'), ' ',
      el('button', { textContent: 'Cursor on / off', onclick: () => setOn(!on) })),
    el('h3', { textContent: 'Input recorder' }),
    el('div', {},
      el('button', { textContent: 'Record', onclick: () => webdev.record.start() }),
      el('button', { textContent: 'Stop', onclick: () => { seq.value = webdev.record.stop(); } }),
      el('button', { textContent: 'Play', onclick: () => webdev.pad(seq.value) })),
    seq);
}

// ---- Log --------------------------------------------------------------------
shown.log = () => {
  $('#log').textContent = webdev.log.slice(-400).join('\n');
  $('#tab-log').scrollTop = 1e9;
};
webdev.onLog = (t) => {
  if (/^\[web\] abort|RuntimeError/.test(t)) { status(t); }
};
for (const t of webdev.log) { webdev.onLog(t); }
window.addEventListener('unhandledrejection', (e) => {
  webdev.log.push('[web] ' + (e.reason && e.reason.stack || e.reason));
  status('The game stopped: ' + (e.reason && e.reason.message || e.reason));
});

// ---- the bar ------------------------------------------------------------------
function pauseToggle() {
  if (S.paused) { webdev.resume(); } else { webdev.pause(); }
  $('#b-pause').classList.toggle('on', S.paused);
}
$('#b-pause').onclick = pauseToggle;
$('#b-step').onclick = () => { webdev.step(1); $('#b-pause').classList.add('on'); };
$('#b-full').onclick = () => $('#view').requestFullscreen();
$('#b-shot').onclick = async () => {
  el('a', { href: await webdev.screenshot(), download: 'sotn-' + S.frame + '.png' }).click();
};
$('#b-annot').onclick = () => setTool('annot');
$('#b-undo').onclick = async () => {
  const r = await webdev.undo();
  if (r <= 0) { status(r ? 'That edit belongs to another room (go there first) or to before a room reload (no undo).' : 'Nothing to undo.'); }
};
$('#b-panel').onclick = () => document.body.classList.toggle('nopanel');
// Alt+1, 2, 3: the game owns the letters and the F keys
window.addEventListener('keydown', (e) => {
  const map = { Digit1: pauseToggle, Digit2: () => $('#b-step').onclick(), Digit3: () => setTool('annot') };
  if (e.altKey && map[e.code]) { e.preventDefault(); e.stopPropagation(); map[e.code](); }
}, true);
// typing in the page must not reach the game
for (const type of ['keydown', 'keyup', 'keypress']) {
  window.addEventListener(type, (e) => {
    if (/^(INPUT|TEXTAREA|SELECT)$/.test(e.target.tagName)) { e.stopPropagation(); }
  }, true);
}
canvas.addEventListener('mousedown', () => canvas.focus());

setInterval(overlay, 100);
setInterval(poll, 400);
window.addEventListener('resize', fit);
showTab('state');
})();
