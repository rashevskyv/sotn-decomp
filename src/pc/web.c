// SPDX-License-Identifier: AGPL-3.0-or-later
// Browser build (docs/WEBDEV.md): the frame wait, and game data files that
// come from the dev server on their first open.
#include <emscripten.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>

// The game blocks in VSync; Asyncify leaves to the browser here and comes
// back for the next frame. Module.sotn (web/webdev.js) owns the pacing:
//  - a timer runs next to requestAnimationFrame, because a hidden pane (an
//    agent's browser) gets no animation frames
//  - paused: the game stays parked here until step() or resume()
//  - bridge calls made while the game was busy run here, between two frames
// clang-format off
EM_ASYNC_JS(void, Web_WaitFrame, (), {
    const W = Module.sotn;
    await new Promise((resolve) => {
        let done = false;
        const go = () => {
            if (done) { return; }
            done = true;
            W.parked = false;
            W.resume = null;
            resolve();
        };
        W.frame++;
        W.parked = true;
        W.resume = go;
        Promise.resolve().then(() => {
            W.onPark();
            if (W.paused && W.steps <= 0) { return; }
            if (W.paused) { W.steps--; }
            requestAnimationFrame(go);
            setTimeout(go, W.timerMs);
        });
    });
});

EM_JS(int, Web_IsLazy, (const char* path), {
    try {
        return FS.lookupPath(UTF8ToString(path)).node.sotnUrl ? 1 : 0;
    } catch (e) {
        return 0;
    }
});

EM_ASYNC_JS(void, Web_Fetch, (const char* path), {
    const node = FS.lookupPath(UTF8ToString(path)).node;
    const url = node.sotnUrl;
    try {
        const r = await fetch(url);
        if (!r.ok) { throw new Error(r.status); }
        const data = new Uint8Array(await r.arrayBuffer());
        node.contents = data;
        node.usedBytes = data.length;
        Module.sotn.fetched += data.length;
    } catch (e) {
        console.error("[web] fetch " + url + ": " + e);
        node.contents = new Uint8Array(0);
        node.usedBytes = 0;
    }
    delete node.sotnUrl;
});
// clang-format on

void Psyz_WebWaitForNextFrame(void) { Web_WaitFrame(); }

// The page lists every data file at boot as an empty node with its size
// and URL (stat and readdir are right); the bytes come on the first open.
static void Ensure(const char* path) {
    if (path && Web_IsLazy(path)) {
        Web_Fetch(path);
    }
}

FILE* __real_fopen(const char* path, const char* mode);
FILE* __wrap_fopen(const char* path, const char* mode) {
    Ensure(path);
    return __real_fopen(path, mode);
}

int __real_open(const char* path, int flags, ...);
int __wrap_open(const char* path, int flags, ...) {
    int mode = 0;
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        mode = va_arg(ap, int);
        va_end(ap);
    }
    Ensure(path);
    return __real_open(path, flags, mode);
}

// no HD picture packs in the browser build yet (CMakeLists.txt)
int Sotn_HdAddEmbedded(const char* lang) { return 0; }
