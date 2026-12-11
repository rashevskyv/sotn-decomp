#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Build the Artifact (claude.ai page) variant of the menu editor.

It takes the page that build_page.py makes (menu_editor.src.html with the default layout, ini keys and
handlers inlined) and changes it by text replacement only: the model, page, language and preview scripts
stay byte for byte the same (tools/test/run.py checks it). What it adds:
  * <title> first, a claude:search meta, viewport-fit=cover with safe-area padding, light and dark theme tokens
  * big touch targets, and Rename / Help text buttons on every row (a tablet has no F2 and no double click)
  * a last script, id="cloud": Save to cloud / Load from cloud through the artifact `db` capability (the layout
    and every language in one click; on open a banner offers a cloud save that differs from the page), a note
    "message to Claude", the source line, and Download through the `downloads` capability
    (or Copy when downloads is not available)
The page works without any capability: then it is the standalone editor (downloads as before).

usage: build_artifact.py [--out FILE]
  default FILE: $SOTN_ARTIFACT_OUT, or out/menu_editor_artifact/index.html under the repo root (gitignored)
  CAPABILITIES.json (what the hub declares after publishing) is written next to FILE.
"""
import json
import os
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import build_page  # noqa: E402  (not changed by this script)

REPO_ROOT = HERE.parent.parent
DEFAULT_OUT = Path(os.environ.get("SOTN_ARTIFACT_OUT") or REPO_ROOT / "out" / "menu_editor_artifact" / "index.html")

CAPABILITIES = {"db": {"rules": [{"path": "", "read": "owner", "write": "owner"}]}, "downloads": True}

SEARCH = ("A tool to edit the in-game menu of a Castlevania Symphony of the Night PC and Switch port: rename, reorder, "
          "hide and add menu rows and edit the translation files, with checks that follow the game loader. "
          "It shows a tree of rows with large touch buttons and saves the result to the cloud for the game to pick up. "
          "Also called the SOTN menu editor.")

CSS = r"""
/* ---- artifact variant: theme tokens, safe area, touch targets ---- */
:root[data-theme="light"] { color-scheme: light;
  --bg: #f6f6f8; --panel: #ffffff; --ink: #1c1d22; --dim: #62646e; --line: #d4d6dd;
  --accent: #2f5fd0; --accent-ink: #ffffff; --sel: #e4ebfb; --err: #b3201a; --warn: #8a5a00;
  --ok: #1d7a3c; --hid: #8b8d97; --drop: #2f5fd0; --chip: #eceef3; }
:root[data-theme="dark"] { color-scheme: dark;
  --bg: #14151a; --panel: #1d1f26; --ink: #e6e7ec; --dim: #9a9dab; --line: #343744;
  --accent: #7ba0ff; --accent-ink: #0d1020; --sel: #28324f; --err: #ff7b72; --warn: #e3b341;
  --ok: #5fd07f; --hid: #707383; --drop: #7ba0ff; --chip: #2a2d38; }
body { padding: env(safe-area-inset-top) env(safe-area-inset-right) env(safe-area-inset-bottom) env(safe-area-inset-left); }
header, main { padding-left: 16px; padding-right: 16px; }
button, select, input[type=text], input[type=number], textarea { min-height: 44px; }
textarea { width: 100%; resize: vertical; }
button.icon { min-width: 44px; padding: 6px 10px; }
.row .acts { gap: 6px; }
.row .acts svg { width: 24px; height: 24px; }
.row { grid-template-columns: 44px minmax(0, 1fr) auto; }
@container (max-width: 760px) { .row { grid-template-columns: 44px minmax(0, 1fr); } }
.row .grip { font-size: 1.5rem; line-height: 1.2; align-self: stretch; min-height: 44px; }
.caret { min-width: 44px; }
.seg label { min-height: 44px; min-width: 44px; justify-content: center; display: inline-flex; align-items: center; }
label.sw, label:has(> #pvHidden) { min-height: 44px; min-width: 44px; display: inline-flex; align-items: center; gap: 6px; cursor: pointer; }
#pvHidden { width: 24px; height: 24px; }
/* the whole label is the touch target; the switch is only bigger, with its knob in the track */
.sw input { width: 44px; height: 24px; min-height: 0; border-radius: 12px; flex: none; }
.sw input::after { width: 20px; height: 20px; }
.sw input:checked::after { left: 22px; }
.dstrip button { min-width: 44px; }
.row .lab, .row .help { padding: 2px 0; }
#cloud { border: 1px solid var(--line); background: var(--panel); border-radius: 8px; padding: 8px 12px; margin: 8px 0; }
#cloud .flow { margin: 2px 0 6px; padding-left: 10px; border-left: 4px solid var(--accent); }
#cloud .chips { display: flex; flex-wrap: wrap; gap: 6px; margin: 6px 0; font-size: .85rem; }
#cloud label.note { display: block; color: var(--dim); font-size: .9rem; margin-top: 6px; }
#cMsg { min-height: 1.4em; font-size: .9rem; } #cMsg.err { color: var(--err); } #cMsg.ok { color: var(--ok); } #cMsg.warn { color: var(--warn); }
"""

BLOCK = r"""
  <section id="cloud" aria-label="Cloud save">
    <p class="flow"><strong>Flow:</strong> 1. Edit the menu. 2. Press <strong>Save to cloud</strong>. 3. Tell Claude on the PC: &quot;apply the menu&quot;.</p>
    <div class="bar">
      <button id="cSave" class="primary" type="button" disabled>Save to cloud</button>
      <button id="cLoad" type="button" disabled>Load from cloud</button>
    </div>
    <div class="chips" aria-label="Where the menu comes from">
      <span class="chip" id="cSource"></span><span class="chip" id="cTrSource" hidden></span><span class="chip" id="cCloud"></span>
    </div>
    <label class="note" for="cNote">Message to Claude: what to apply (for example: hide Developer on Switch)</label>
    <textarea id="cNote" rows="3" maxlength="2000" spellcheck="true"></textarea>
    <div id="cMsg" role="status" aria-live="polite"></div>
    <div id="cBanner"></div>
    <details id="cCopy" hidden><summary>Text to copy by hand</summary><textarea id="cCopyText" rows="6" readonly aria-label="Text to copy"></textarea></details>
  </section>
"""

JS = r"""
<script id="cloud">
'use strict';
// The cloud layer of the artifact variant. It reads and writes only through window.MenuEditor (S, M, edit).
(() => {
const ME = window.MenuEditor, M = ME.M, S = ME.S;
const $ = (s, el = document) => el.querySelector(s);
const hasClaude = !!(window.claude && typeof window.claude.use === 'function');
let db = null, dl = null, dbState = hasClaude ? 'connecting' : 'none', dlState = hasClaude ? 'connecting' : 'none';
let busy = false, mine = 0, ready = false, pendingNames = '';
const cloud = { layout: null, note: null, langs: [], checked: false, failed: '' };
const src = { layout: null, tr: null };
const trText = map => JSON.stringify(Object.keys(map).sort().map(k => [k, map[k]]));
const fmt = iso => { try { return new Date(iso).toLocaleString(); } catch (e) { return String(iso); } };
const errText = e => (e && ((e.code ? e.code + ': ' : '') + (e.message || ''))) || String(e);
const langIn = () => { const v = $('#langIn').value.trim().toLowerCase(); return /^[a-z]{2,8}$/.test(v) ? v : 'uk'; };
const cmsg = (t, cls) => { const m = $('#cMsg'); m.textContent = t || ''; m.className = cls || ''; };
const umsg = (t, cls) => { const m = $('#msg'); m.textContent = t || ''; m.className = cls || ''; };
const withTimeout = (p, ms = 12000) => Promise.race([p, new Promise((_, no) => setTimeout(() => no({ code: 'timeout', message: 'no answer from the cloud (offline?)' }), ms))]);
const clearBanner = () => $('#cBanner').replaceChildren();
function banner(text, ...btns) {
  const b = document.createElement('div'); b.className = 'banner warn';
  const g = document.createElement('div'); g.className = 'grow'; g.textContent = text; b.append(g, ...btns);
  $('#cBanner').replaceChildren(b);
}
function button(text, fn, primary) {
  const b = document.createElement('button'); b.type = 'button'; b.textContent = text; if (primary) b.className = 'primary';
  b.addEventListener('click', fn); return b;
}

// ---- which source is open -------------------------------------------------------------
const defaultText = (() => { mine++; try { return M.serializeLayout(M.def()); } finally { mine--; } })();
const origParse = M.parseLayout, origTr = M.parseTr, origDef = M.def;
M.parseLayout = function (t) {
  const r = origParse(t);
  if (!mine) src.layout = { label: 'file ' + (pendingNames || 'opened'), text: M.serializeLayout(r.doc) };
  return r;
};
M.parseTr = function (t) {
  const r = origTr(t);
  if (!mine) src.tr = { label: 'file ' + (pendingNames || 'opened'), text: trText(r.map) };
  return r;
};
M.def = function () {
  const d = origDef();
  if (!mine && ready) src.layout = { label: 'built-in default', text: M.serializeLayout(d) };
  return d;
};
document.addEventListener('change', ev => { if (ev.target.matches && ev.target.matches('#fileIn, #fileTr')) pendingNames = [...ev.target.files].map(f => f.name).join(', '); }, true);
window.addEventListener('drop', ev => { if (ev.dataTransfer && ev.dataTransfer.files && ev.dataTransfer.files.length) pendingNames = [...ev.dataTransfer.files].map(f => f.name).join(', '); }, true);
$('#bNewTr').addEventListener('click', () => { if (S.tr && !Object.keys(S.tr.map).length) src.tr = { label: 'new, empty', text: trText({}) }; });
if (S.doc) src.layout = { label: ME.startedDefault ? 'built-in default' : 'browser copy from your last visit', text: M.serializeLayout(S.doc) };
if (S.tr) src.tr = { label: 'browser copy from your last visit', text: trText(S.tr.map) };
ready = true;

function refresh() {
  const a = $('#cSource'), t = $('#cTrSource'), c = $('#cCloud');
  if (!S.doc) a.textContent = 'Menu: nothing open';
  else {
    const s = src.layout || { label: 'unknown', text: null };
    a.textContent = 'Menu: ' + s.label + (s.text !== M.serializeLayout(S.doc) ? ', edited since' : '');
  }
  // the languages of the switch at the top: as shipped with the game, or edited
  const shipped = (window.MenuLangs && MenuLangs.SHIPPED) || {};
  t.hidden = !S.trs;
  if (S.trs) t.textContent = 'Translations: ' + Object.keys(S.trs).sort().map(l => `${langName(l)} ${shipped[l] && trText(S.trs[l]) === trText(shipped[l]) ? 'as shipped' : 'edited'}`).join(', ');
  let text;
  if (dbState === 'none') text = 'Cloud: not available, this page does not run as an Artifact. Download works as in the standalone page.';
  else if (dbState === 'connecting') text = 'Cloud: connecting...';
  else if (dbState === 'off') text = 'Cloud: not available in this view. ' + (dl ? 'Use Download.' : 'Use Copy.');
  else if (!cloud.checked) text = 'Cloud: ' + (cloud.failed || 'not checked yet');
  else if (!cloud.layout) text = 'Cloud: nothing saved yet';
  else {
    const same = S.doc && M.serializeLayout(S.doc) === cloud.layout.text;
    text = `Cloud: menu saved ${fmt(cloud.layout.updated)} (version ${cloud.layout.version})` + (same ? ', same as this page' : S.doc ? ', this page differs' : ', not loaded');
  }
  c.textContent = text;
  $('#cSave').disabled = busy || dbState !== 'ready';
  $('#cLoad').disabled = busy || dbState !== 'ready';
  $('#bSave').textContent = dlState === 'off' ? 'Copy menu.json' : 'Download menu.json';
  $('#bSaveTr').textContent = dlState === 'off' ? 'Copy translation' : 'Download translation';
}
new MutationObserver(refresh).observe($('#status'), { childList: true });

// ---- cloud save and load ---------------------------------------------------------------------
function gather() {
  const items = [], errs = [], warns = [];
  if (S.doc) {
    const v = M.validate(S.doc);
    v.filter(x => x.lvl === 'error').forEach(x => errs.push(x.msg)); v.filter(x => x.lvl === 'warn').forEach(x => warns.push(x.msg));
    // the defaults are a section of the layout file: they go and come with it
    const nd = M.defaultsChanged(S.doc);
    items.push({ id: 'layout', text: M.serializeLayout(S.doc), what: nd ? `layout (defaults changed: ${nd})` : 'layout', extra: { warnings: warns.length } });
  }
  // every language at once: the shown one (S.tr) and the others the language switch keeps (S.trs)
  const trs = Object.assign({}, S.trs || {});
  if (S.tr) trs[S.tr.lang] = S.tr.map;
  for (const lang of Object.keys(trs).sort()) {
    if (S.doc && trs[lang]) {
      const v = M.validateTr(trs[lang], S.doc);
      v.filter(x => x.lvl === 'error').forEach(x => errs.push(`${langName(lang)}: ` + x.msg)); v.filter(x => x.lvl === 'warn').forEach(x => warns.push(`${langName(lang)}: ` + x.msg));
      items.push({ id: 'lang_' + lang, text: M.serializeTr(trs[lang], S.doc), what: 'translation ' + langName(lang), extra: { lang } });
    }
  }
  const note = $('#cNote').value.trim();
  if (note || (cloud.note && cloud.note.text)) items.push({ id: 'note', text: note, what: 'note', extra: {} });
  return { items, errs, warns };
}
async function saveCloud(force) {
  if (busy || dbState !== 'ready') return;
  clearBanner();
  const g = gather();
  if (g.errs.length) { cmsg(`Not saved: ${g.errs.length} error${g.errs.length > 1 ? 's' : ''} (${g.errs.slice(0, 3).join('; ')}). The game would skip those rows or refuse the file. See Problems below.`, 'err'); return; }
  if (!g.items.length) { cmsg('Nothing to save: open a menu first.', 'warn'); return; }
  if (g.warns.length && !force) {
    banner(`${g.warns.length} warning${g.warns.length > 1 ? 's' : ''}: the game loads the file, but check them (see Problems below).`,
      button('Save anyway', () => saveCloud(true)), button('Cancel', clearBanner));
    return;
  }
  busy = true; refresh(); cmsg('Saving to the cloud...', '');
  const done = [], same = [];
  try {
    for (const it of g.items) {
      const ref = db.doc('menu/' + it.id), snap = await withTimeout(ref.get()), old = snap.exists ? snap.data() : null;
      if (old && old.text === it.text) { same.push(it.what); continue; }
      const rec = { text: it.text, updated: new Date().toISOString(), version: (old && Number.isInteger(old.version) ? old.version : 0) + 1, ...it.extra };
      await withTimeout(ref.set(rec));
      done.push(it.what);
      if (it.id === 'layout') { cloud.layout = rec; src.layout = { label: 'cloud saved ' + fmt(rec.updated), text: it.text }; }
      else if (it.id === 'note') cloud.note = rec;
      else { if (!cloud.langs.includes(it.id)) cloud.langs.push(it.id); if (S.tr && it.id === 'lang_' + S.tr.lang) src.tr = { label: 'cloud saved ' + fmt(rec.updated), text: trText(S.tr.map) }; }
    }
    cloud.checked = true; cloud.failed = '';
    cmsg((done.length ? `Saved to the cloud at ${fmt(new Date().toISOString())}: ${done.join(', ')}.` : 'The cloud already has this.') +
      (same.length ? ` Unchanged: ${same.join(', ')}.` : '') + ' Now tell Claude on the PC: "apply the menu".', 'ok');
  } catch (e) {
    cmsg('Cloud save failed: ' + errText(e) + (e && e.code === 'invalid_argument' ? ' (only the owner of this page can save)' : '') + '. Your work is still in the page; use Download or Copy as a backup.', 'err');
  }
  setTimeout(() => { busy = false; refresh(); }, 800);
  refresh();
}
async function peek() {
  try {
    const snap = await withTimeout(db.collection('menu').get());
    const d = {}; snap.docs.forEach(x => { d[x.id] = x.data(); });
    cloud.layout = d.layout && typeof d.layout.text === 'string' ? d.layout : null;
    cloud.note = d.note || null; cloud.langs = Object.keys(d).filter(k => /^lang_[a-z]{2,8}$/.test(k));
    cloud.checked = !(snap.metadata && snap.metadata.fromCache && !snap.docs.length);
    cloud.failed = cloud.checked ? '' : 'cannot confirm yet (offline copy)';
    return d;
  } catch (e) { cloud.checked = false; cloud.failed = 'cannot read (' + errText(e) + ')'; return null; }
}
async function loadCloud() {
  if (busy || dbState !== 'ready') return;
  clearBanner(); busy = true; refresh(); cmsg('Loading from the cloud...', '');
  const d = await peek();
  busy = false;
  if (!d) { cmsg('Cloud load failed: ' + cloud.failed + '.', 'err'); refresh(); return; }
  const parts = [], trs = {};
  if (!cloud.layout && !cloud.langs.length && !d.note) { cmsg('Nothing is saved in the cloud yet.' + (cloud.checked ? '' : ' (The answer is not confirmed: try again online.)'), 'warn'); refresh(); return; }
  let lay = null;
  mine++;
  try {
    if (cloud.layout) lay = M.parseLayout(cloud.layout.text);
    for (const k of cloud.langs) if (typeof d[k].text === 'string') ME.upgradeTr(trs[k.slice(5)] = M.parseTr(d[k].text).map, k.slice(5));
  } catch (e) { mine--; cmsg('The saved file does not open: ' + e.message + '. Nothing changed.', 'err'); refresh(); return; }
  mine--;
  const langs = Object.keys(trs).sort();
  if (lay || langs.length) {
    if (lay) parts.push('menu');
    if (langs.length) parts.push('translations ' + langs.map(langName).join(', '));
    ME.edit(() => {
      if (lay) { S.doc = lay.doc; S.sel = null; S.expanded = new Set(); src.layout = { label: 'cloud saved ' + fmt(cloud.layout.updated), text: M.serializeLayout(lay.doc) }; }
      if (!S.doc) { mine++; S.doc = M.def(); mine--; }
      S.trs = Object.assign(S.trs || {}, trs);
      if (S.tr && trs[S.tr.lang]) {
        S.tr = { lang: S.tr.lang, map: trs[S.tr.lang], orig: M.clone(trs[S.tr.lang]) };
        src.tr = { label: 'cloud saved ' + fmt(d['lang_' + S.tr.lang].updated), text: trText(S.tr.map) };
      }
      return null;
    }, 'Loaded from the cloud: ' + parts.join(', ') + '. Undo brings back the menu that was open.');
  }
  if (d.note && typeof d.note.text === 'string') { $('#cNote').value = d.note.text; parts.push('note'); }
  clearBanner();
  cmsg(`Loaded from the cloud: ${parts.join(', ')}.` +
    (lay && lay.notes.length ? ` The editor adjusted ${lay.notes.length} thing${lay.notes.length > 1 ? 's' : ''} while opening.` : ''), 'ok');
  refresh();
}
$('#cSave').addEventListener('click', () => saveCloud(false));
$('#cLoad').addEventListener('click', loadCloud);
$('#bDefault').textContent = 'Load default';

// ---- downloads through the capability, or Copy ---------------------------------------------------------
function copyText(name, blob) {
  const shown = () => umsg(`Copied ${name} to the clipboard. Paste it into a file called ${name}.`, 'ok');
  const manual = () => blob.text().then(t => {
    $('#cCopyText').value = t; const d = $('#cCopy'); d.hidden = false; d.open = true;
    umsg(`Could not use the clipboard. The text of ${name} is shown below: select it and copy it by hand.`, 'warn');
  });
  let p;
  try { p = navigator.clipboard.write([new ClipboardItem({ 'text/plain': new Blob([blob], { type: 'text/plain' }) })]); } catch (e) { p = Promise.reject(e); }
  p.then(shown, () => blob.text().then(t => navigator.clipboard.writeText(t)).then(shown, manual));
}
function handleDownload(name, blob) {
  if (dl) {
    dl.save({ filename: name, data: blob }).then(
      () => umsg(`Saved ${name} to this device.`, 'ok'),
      e => umsg(e && e.code === 'declined' ? 'Download cancelled.' : 'Download failed: ' + errText(e) + '. Use Save to cloud or Copy.', 'err'));
  } else copyText(name, blob);
}
if (hasClaude) {
  // the page script makes <a download> from a Blob; a frame ignores that, so the click is taken here
  const blobs = new Map(), create = URL.createObjectURL.bind(URL), click = HTMLAnchorElement.prototype.click;
  URL.createObjectURL = b => { const u = create(b); if (b instanceof Blob) blobs.set(u, b); return u; };
  HTMLAnchorElement.prototype.click = function () {
    if (this.hasAttribute('download') && blobs.has(this.href)) { handleDownload(this.getAttribute('download'), blobs.get(this.href)); return; }
    return click.call(this);
  };
}

// ---- touch: Rename and Help text buttons on every row ----------------------------------------------------------
const tree = $('#tree');
function augment() {
  tree.querySelectorAll('.row').forEach(row => {
    const acts = $('.acts', row); if (!acts || acts.querySelector('[data-x]')) return;
    const first = acts.querySelector('button'), ti = first ? first.getAttribute('tabindex') : '-1';
    const mk = (x, text, title) => { const b = document.createElement('button'); b.type = 'button'; b.className = 'icon'; b.dataset.x = x; b.setAttribute('data-act', 'x-' + x); b.setAttribute('tabindex', ti); b.title = title; b.textContent = text; return b; };
    acts.prepend(mk('rename', 'Rename', 'Rename this row'), mk('help', 'Help text', 'Edit the help line'));
  });
}
tree.addEventListener('click', ev => {
  const b = ev.target.closest && ev.target.closest('[data-x]'); if (!b) return;
  const row = b.closest('.row'), t = row && $(b.dataset.x === 'rename' ? '[data-act=rename]' : '[data-act=help]', row);
  if (t) t.dispatchEvent(new MouseEvent('dblclick', { bubbles: true }));
});
new MutationObserver(augment).observe(tree, { childList: true });
augment();

// ---- capabilities arrive later; the page works before and without them --------------------------------------------------
const use = async name => { try { return hasClaude ? await window.claude.use(name) : null; } catch (e) { return null; } };
use('downloads').then(x => { dl = x; dlState = x ? 'ready' : 'off'; refresh(); });
use('db').then(async x => {
  db = x; dbState = x ? 'ready' : 'off'; refresh();
  if (!x) return;
  const d = await peek();
  if (d && d.note && typeof d.note.text === 'string' && !$('#cNote').value) $('#cNote').value = d.note.text;
  // a cloud save that is not what the page shows: offer it, the open menu stays until you press Load
  const trDiffers = d && S.doc && cloud.langs.some(k => S.trs && S.trs[k.slice(5)] && d[k].text !== M.serializeTr(S.trs[k.slice(5)], S.doc));
  if (S.doc && ((cloud.layout && M.serializeLayout(S.doc) !== cloud.layout.text) || trDiffers)) {
    const when = (cloud.layout || d[cloud.langs[0]]).updated;
    banner(`Cloud save from ${fmt(when)}. This page shows ${ME.startedDefault ? 'the standard menu' : 'your browser copy'}.`, button('Load it', loadCloud, true), button('Not now', clearBanner));
  }
  refresh();
});
refresh();
window.MenuCloud = { src, cloud, refresh };
})();
</script>
"""


def replace_once(page, old, new):
    assert page.count(old) == 1, old[:60]
    return page.replace(old, new)


def build():
    page = build_page.build(art=True)  # written outside git, so the title screen art goes in
    page = replace_once(page, '<meta charset="utf-8">\n',
                        '<meta charset="utf-8">\n<title>SOTN Menu Editor</title>\n<meta name="claude:search" content="%s">\n' % SEARCH)
    page = replace_once(page, '<title>SOTN native: menu editor</title>\n', '')
    page = replace_once(page, '<!-- GENERATED from menu_editor.src.html by build_page.py. Edit the .src.html file, not this one. -->',
                        '<!-- GENERATED by build_artifact.py from menu_editor.src.html. Edit the .src.html file or build_artifact.py, not this one. -->')
    page = replace_once(page, 'content="width=device-width, initial-scale=1"', 'content="width=device-width, initial-scale=1, viewport-fit=cover"')
    page = replace_once(page, "</style>\n</head>", CSS + "</style>\n</head>")
    page = replace_once(page, "<header>\n", "<header>\n" + BLOCK)
    page = replace_once(page, "The page edits in your browser and sends nothing anywhere.",
                        "The page edits in your browser. It sends data to the cloud only when you press Save to cloud (the menu with its defaults, and all three languages).")
    page = replace_once(page, "      <li>A hidden row is not",
                        "      <li>On a tablet: tap Rename or Help text on a row, use the arrow buttons and Move to... to reorder, and the eye to hide. Dragging a row may not work on touch. Normal flow: Save to cloud, then tell Claude on the PC to apply the menu. Download or Copy is only a backup.</li>\n      <li>A hidden row is not")
    page = replace_once(page, "</body>", JS + "</body>")
    return page


def main(argv):
    out = Path(argv[argv.index("--out") + 1]) if "--out" in argv else DEFAULT_OUT
    out.parent.mkdir(parents=True, exist_ok=True)
    page = build()
    out.write_text(page, encoding="utf-8", newline="\n")
    (out.parent / "CAPABILITIES.json").write_text(json.dumps(CAPABILITIES, indent=1) + "\n", encoding="utf-8", newline="\n")
    print(f"wrote {out} ({len(page)} bytes) and CAPABILITIES.json")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
