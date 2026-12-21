// SPDX-License-Identifier: AGPL-3.0-or-later
// Parts of the dev page with no page state: the map view, the controller
// helpers and the Settings rows. tools/web/panel_test.js runs them in Node.
'use strict';
(function () {

// ---- map view: canvas px = cell * z + x (and y) ------------------------------
const view = {
  // zoom by `factor`; the cell under canvas point px, py stays there
  zoomAt(v, factor, px, py, min, max) {
    const z = Math.max(min, Math.min(max, v.z * factor)), k = z / v.z;
    return { z, x: px - (px - v.x) * k, y: py - (py - v.y) * k };
  },
  // the cells left..right, top..bottom (inclusive) centred in w x h
  // null: no cells (a box of infinities)
  fit([left, top, right, bottom], w, h, margin) {
    if (![left, top, right, bottom].every(Number.isFinite)) { return null; }
    const z = Math.min((w - 2 * margin) / (right - left + 1), (h - 2 * margin) / (bottom - top + 1));
    return { z, x: (w - (left + right + 1) * z) / 2, y: (h - (top + bottom + 1) * z) / 2 };
  },
  // the view stored as text: null unless z > 0 and x, y, z are finite numbers
  load(text) {
    try {
      const v = JSON.parse(text);
      return v && [v.z, v.x, v.y].every((n) => typeof n === 'number' && Number.isFinite(n)) && v.z > 0
        ? { z: v.z, x: v.x, y: v.y } : null;
    } catch (e) { return null; }
  },
  // The left button only: a press that moves more than 4 px is a pan, else
  // a click (the warp). A right or middle button is neither.
  drag() {
    let d = null;
    return {
      down(e, at, v) {
        if (e.button !== 0) { return false; }
        d = { at, from: v, moved: false };
        return true;
      },
      // the panned view; null: no pan (yet)
      move(at) {
        if (!d || !(d.moved || Math.hypot(at[0] - d.at[0], at[1] - d.at[1]) > 4)) { return null; }
        d.moved = true;
        return { z: d.from.z, x: d.from.x + at[0] - d.at[0], y: d.from.y + at[1] - d.at[1] };
      },
      // 'click', 'pan' or '' (another button, or no press)
      up(e) {
        if (e.button !== 0 || !d) { return ''; }
        const r = d.moved ? 'pan' : 'click';
        d = null;
        return r;
      },
      cancel() { d = null; },
    };
  },
  cellAt: (v, px, py) => [Math.floor((px - v.x) / v.z), Math.floor((py - v.y) / v.z)],
};

// ---- controllers (Gamepad API objects) -----------------------------------------
const pad = {
  // The device as SDL must see it. SDL read L2 and R2 as held on every test
  // device with no standard mapping and fewer than 6 axes (any button count);
  // with 6 axes the pad word was clean. Such a device gets axes at rest.
  sdl: (p) => (!p || p.mapping === 'standard' || p.axes.length >= 6 ? p : pad.copy(p, {
    axes: [...p.axes, 0, 0, 0, 0, 0, 0].slice(0, 6) })),
  // a plain copy of a Gamepad (the real one has read-only fields), with changes
  copy: (p, change) => Object.assign({ id: p.id, index: p.index, connected: p.connected,
    mapping: p.mapping, timestamp: p.timestamp, buttons: p.buttons, axes: p.axes,
    vibrationActuator: p.vibrationActuator, hapticActuators: p.hapticActuators }, change),
  // the pad with the buttons of the list up (not pressed) for the game
  mask: (p, list) => (!p || !list.length ? p : pad.copy(p, { buttons: Array.from(p.buttons,
    (b, i) => (list.includes(i) ? { pressed: false, touched: false, value: 0 } : b)) })),
  // all pads as one: a button is down when it is down on any pad; the left
  // stick of the pad that moves it most
  merge(pads) {
    const buttons = [], axes = [0, 0];
    for (const p of pads) {
      p.buttons.forEach((b, i) => { buttons[i] = buttons[i] || b.pressed; });
      if (Math.hypot(p.axes[0] || 0, p.axes[1] || 0) > Math.hypot(axes[0], axes[1])) {
        axes[0] = p.axes[0] || 0;
        axes[1] = p.axes[1] || 0;
      }
    }
    return { buttons, axes };
  },
  // "8+9" -> [8, 9]; every button of the list must be down. Text with no
  // number is no chord: the toggle is off.
  chord: (text) => (String(text).match(/\d+/g) || []).map(Number),
  held: (buttons, chord) => chord.length > 0 && chord.every((i) => buttons[i]),
  // one status line of a pad
  line(p) {
    const down = p.buttons.map((b, i) => (b.pressed ? i : -1)).filter((i) => i >= 0);
    return `#${p.index} ${p.id} [${p.mapping || 'no mapping'}, ${p.buttons.length} buttons]` +
      `  down: ${down.join(' ') || '-'}  axes: ${Array.from(p.axes).slice(0, 4).map((a) => a.toFixed(2)).join(' ')}`;
  },
  // the names of the bits of a PS1 pad word; PAD: webdev.PAD. The face
  // buttons have the name of their place.
  word: (w, PAD) => Object.keys(PAD).filter((n) => w & PAD[n])
    .map((n) => ({ cross: 'south', circle: 'east', square: 'west', triangle: 'north' }[n] || n)).join(' ') || '-',
};

// ---- Settings ----------------------------------------------------------------------
const TEXT = {
  uk: { on: 'увімк.', off: 'вимк.', def: 'типово', reset: 'скинути', dev: 'для розробки',
    room: 'Діє після перезавантаження кімнати.', stage: 'Діє, коли завантажується етап.',
    port: 'Може не подіяти: меню порту виконує додатковий код, коли значення змінюється.',
    start: 'Діє з наступного запуску гри. Сторінка не зберігає sotn.ini після оновлення.',
    reload: 'Перезавантажити кімнату', search: 'Пошук: назва, ключ або слово з підказки',
    none: 'Нічого не знайдено.', all: 'Розгорнути все', fold: 'Згорнути все',
    hidden: 'Не числа, тому їх тут немає (sotn.ini; клавіші й кнопки — сторінка «Керування» меню порту): ' },
  en: { on: 'on', off: 'off', def: 'default', reset: 'reset', dev: 'developer',
    room: 'Acts after a room reload.', stage: 'Acts when the stage loads.',
    port: 'May have no effect: the port menu runs extra code when the value changes.',
    start: 'Acts at the next start of the game. The page loses sotn.ini at a reload.',
    reload: 'Reload the room', search: 'Search: a name, a key or a word of the hint',
    none: 'Nothing found.', all: 'Open all', fold: 'Close all',
    hidden: 'Not numbers, so not here (sotn.ini; keys and buttons are on the Controls page of the port menu): ' },
};
const settings = {
  TEXT,
  // data: web/settings_data.json; list: webdev.ini.list(); defaults: {key: value}
  // -> [{id, label, dev, rows: [row]}]; a key the data does not know lands in Other
  groups(data, list, lang, query, defaults) {
    const byKey = new Map(list.map((k) => [k.key, k])), used = new Set();
    const q = (query || '').trim().toLowerCase();
    const row = (key) => {
      const k = byKey.get(key), d = data.keys[key] || {};
      used.add(key);
      const r = {
        key, value: k.value, min: k.min, max: k.max, step: d.step || 1,
        names: k.names || (d.values && d.values[lang]) || null,
        unit: d.unit || '', reload: d.reload || '', port: !!d.port,
        def: defaults ? defaults[key] : undefined,
        label: d[lang] || d.en || key,
        hint: (lang === 'uk' && d.hint_uk) || d.hint_en || k.help || '',
      };
      r.kind = r.names ? 'list' : r.min === 0 && r.max === 1 ? 'toggle'
        : (r.max - r.min) / r.step > 300 ? 'number' : 'slider';
      r.find = [key, d.en, d.uk, d.hint_en, d.hint_uk, k.help].filter(Boolean).join('\n').toLowerCase();
      return r;
    };
    const out = data.groups.map((g) => ({ id: g.id, label: g[lang] || g.en, dev: g.dev,
      rows: g.keys.filter((key) => byKey.has(key)).map(row) }));
    out[out.length - 1].rows.push(...list.filter((k) => !used.has(k.key)).map((k) => row(k.key)));
    // a group name finds all the rows of the group
    out.forEach((g, i) => {
      const names = [data.groups[i].en, data.groups[i].uk].filter(Boolean).join('\n').toLowerCase();
      g.rows = g.rows.filter((r) => names.includes(q) || r.find.includes(q));
    });
    return out.filter((g) => g.rows.length);
  },
  // the text of a value of row r
  show(r, v, lang) {
    if (v === undefined) { return '?'; }
    if (r.kind === 'list') { return r.names[v] !== undefined ? r.names[v] : v < 0 ? 'auto' : String(v); }
    if (r.kind === 'toggle') { return v ? TEXT[lang].on : TEXT[lang].off; }
    return v + (r.unit ? ' ' + r.unit : '');
  },
  // One row. el(tag, props, ...kids) makes an element. api.set(key, number)
  // resolves to the value the game took; every control calls it.
  row(el, r, lang, api) {
    const t = TEXT[lang];
    const out = el('output', { textContent: settings.show(r, r.value, lang) });
    const reset = el('button', { className: 'set-reset', textContent: '↺ ' + t.reset,
      title: t.def + ': ' + settings.show(r, r.def, lang), onclick: () => set(r.def) });
    let input;
    const sync = (v) => {
      r.value = v;
      out.textContent = settings.show(r, v, lang);
      reset.disabled = r.def === undefined || v === r.def;
      if (r.kind === 'toggle') { input.checked = !!v; } else { input.value = v; }
    };
    const set = async (v) => {
      try { sync(await api.set(r.key, +v)); } catch (e) { out.textContent = String(e && e.message || e); }
    };
    if (r.kind === 'list') {
      const values = [];
      for (let v = Math.min(r.min, 0); v <= r.max; v++) { values.push(v); }
      input = el('select', { onchange: () => set(input.value) },
        ...values.map((v) => el('option', { value: v, textContent: settings.show(r, v, lang) })));
    } else if (r.kind === 'toggle') {
      input = el('input', { type: 'checkbox', onchange: () => set(input.checked ? 1 : 0) });
    } else {
      // a slider sets the key when it is let go (a drag is many values); a
      // wide range is a number box
      const range = r.min + ' … ' + r.max + (r.unit ? ' ' + r.unit : '');
      input = el('input', { type: r.kind === 'number' ? 'number' : 'range', min: r.min, max: r.max,
        step: r.step, title: range,
        oninput: () => { if (r.kind === 'slider') { out.textContent = settings.show(r, +input.value, lang); } },
        onchange: () => { if (input.value !== '') { set(input.value); } } });
    }
    sync(r.value);
    const marks = [];
    if (r.port) { marks.push(el('span', { className: 'set-mark', textContent: '⚠ ' + t.port })); }
    if (r.reload) {
      marks.push(el('span', { className: 'set-mark', textContent: '⟳ ' + t[r.reload] }));
      if (r.reload === 'room') {
        marks.push(el('button', { textContent: t.reload, onclick: () => api.reload() }));
      }
    }
    return el('div', { className: 'set' },
      el('div', { className: 'set-head' }, el('b', { textContent: r.label }),
        el('code', { textContent: r.key })),
      el('div', { className: 'set-ctl' }, input, out,
        el('span', { className: 'set-def', textContent: (r.kind === 'slider' || r.kind === 'number' ? r.min + '…' + r.max + ', ' : '') +
          t.def + ': ' + settings.show(r, r.def, lang) }), reset),
      el('div', { className: 'hint', textContent: r.hint }),
      ...(marks.length ? [el('div', { className: 'set-reload' }, ...marks)] : []));
  },
};

const lib = { view, pad, settings };
if (typeof module !== 'undefined') { module.exports = lib; } else { window.sotnLib = lib; }
})();
