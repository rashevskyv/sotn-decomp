// SPDX-License-Identifier: AGPL-3.0-or-later
// Editor server: a small HTTP server inside the game, port 8080. Off by
// default; editor = 1 in sotn.ini, --editor (PC) or the port menu row EDITOR
// (live, no restart) starts it. It
// serves the editor page (tools/editor/index.html, built in) and its API:
//
//   GET  /             the page
//   GET  /ring                       the recordings viewer
//   GET  /ring_decode.js             the decoder of old ring_*.bin files
//   GET  /recordings                 JSON: name, size (stat), time (Unix), kind
//   GET  /recordings/<ring.bin>      an old bug frame ring (read only)
//   GET  /recordings/<glitch>/<file> NNNN.png, frames.json (old: NN.png,
//                                    info.txt), streamed
//   GET  /perf                       logs/perf.log (perf_log), streamed
//   GET  /bench                      the newest speed test report, streamed;
//        /bench?handheld, ?docked, ?pc or ?handheld_1080: that one
//   GET  /shots                      the screenshots page
//   GET  /shots.json                 JSON, newest first, at most 200: name,
//                                    url, size, time, kind (album or png)
//   GET  /shots/latest               the newest picture itself
//   GET  /shots/a/<root>/<Y>/<M>/<D>/<name>.jpg   a Switch album picture
//   GET  /layers                     the layer inspector page
//   GET  /layers.json                the room layers, camera and entities
//   POST /layers?hide=&ent=&params=  hide layers (bit mask) and the sprites
//                                    of one stage entity id (0: none)
//   GET  /light                      the light sliders page
//   GET  /light.json                 the light values of the room on screen
//   GET  /light.txt                  all light values (light_tune.c)
//   POST /light?scope=&what=&v=[&save=1]  set; &reset=1; or ?off=0|1
//   POST /light?at=X,Y&v=[&save=1]   own strength of one source; &reset=1
//   GET  /light/frame                the game picture ordered before
//                                    (light_page.h); every request orders
//                                    the next one
//   GET  /light/castle_1.png, castle_2.png  the painted castle
//   GET  /state        JSON: stage, room, player, warp state, cheats
//   GET  /castle.json  the castle rooms in map cells (the teleport map)
//   GET  /room.bin     the current room layers and their tile tables
//   GET  /gfx.bin      the stage tile pixels and palettes
//   GET  /native.bin   the native planes of a Saturn stage room (404 if none)
//   GET  /patch        the apron patch of the stage (text)
//   POST /patch        save the apron patch (text body), shown at once
//   POST /warp?stage=&room=&cx=&cy=   teleport, 409 + reason when refused
//   POST /cheat?name=&on=             switch a cheat (as the port menu)
//   POST /equip?hand=&item=           equip a hand item (as the menu does)
//   POST /save?slot=                  write the save (as the save coffin)
//   POST /gain?exp=  or  ?t=&a=       tests: set the experience, or a pick-up
//                                     (t 0x8000 life, 0x4000 heart, 0x2000 relic)
//   POST /stick?x=&y=&rx=&ry=         tests: a virtual pad, left and right stick -32768..32767
//   GET  /vram?x=&y=&w=&h=            tests: the 16 bit words of a VRAM rect
//   POST /pad?seq=W:N,W:N             tests: pad 1 holds PSX word W for N frames
//
// No password: anyone on the network can use it while it is on. A recording
// transfer runs on its own thread, with one buffer dispatch per vsync. A
// watcher thread accepts and waits for the requests, so a frame without a
// request has no socket call on the game thread. Each connection handles one
// request and closes.
#include <game.h>
#include "pc.h"
#include "cheat_save.h"
#include "ftp_server.h"
#include "ini_keys.h"
#include "castle_view.h"
#include "light_page.h"
#include "light_tune.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
void Editor_OnFrame(void) {} // ponytail: no winsock port, PC Linux + Switch
void Editor_Shutdown(void) {}
void Editor_RefreshAddress(void) {}
u16 Editor_Pad(u16 pressed) { return pressed; }
const char* Editor_Status(void) {
    return g_EditorOn ? "Not in the Windows build" : NULL;
}
#else
// Editor sockets and recordings use native descriptors, not the PS1 file API.
#undef open
#undef close
#undef read
#include <SDL3/SDL.h>
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

// tests: SOTN_EDITOR_PORT moves it, so parallel hidden runs do not collide
static int EditorPort(void) {
    const char* s = getenv("SOTN_EDITOR_PORT");
    return s && atoi(s) > 0 ? atoi(s) : 8080;
}
#define PORT EditorPort()
#define MAX_HEAD 8192
#define MAX_BODY (1 << 20)

extern u16 g_TileVram[512 * 512]; // sim_pc.c: VRAM x 512..1023, y 0..511

static int s_listen = -1;
static int s_failed;

#define MAX_WAIT 8   // accepted connections whose request has not arrived
#define IDLE_MS 2000 // a browser's spare connection sends nothing: it goes
#define POLL_MS 100  // the watcher sees a stop at most this late
enum { SLOT_FREE = -1, SLOT_BUSY = -2 };
// the watcher runs exactly while s_listen >= 0. It hands one connection with
// a request to the game thread through s_ready.
static SDL_Thread* s_watcher;
static SDL_AtomicInt s_stop, s_ready = {SLOT_FREE};
#ifdef __SWITCH__
// libnx: <switch.h> does not mix with the psyz types
unsigned svcSetThreadPriority(unsigned handle, unsigned priority);
#endif

// a growing reply buffer
static char* s_out;
static int s_len, s_cap;

static void Put(const void* p, int n) {
    if (s_len + n > s_cap) {
        s_cap = (s_len + n) * 2 + 4096;
        s_out = realloc(s_out, s_cap);
    }
    memcpy(s_out + s_len, p, n);
    s_len += n;
}

static void Putf(const char* fmt, ...) {
    char buf[512];
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    Put(buf, n < (int)sizeof(buf) ? n : (int)sizeof(buf) - 1);
}

static void PutJsonString(const char* s) {
    Put("\"", 1);
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') {
            Put("\\", 1);
        }
        if ((u8)*s >= 32) {
            Put(s, 1);
        }
    }
    Put("\"", 1);
}

static int SendAll(int fd, const char* p, int n) {
    int k;
    while (n > 0) {
        k = send(fd, p, n, 0);
        if (k <= 0) {
            return -1;
        }
        p += k;
        n -= k;
    }
    return 0;
}

#ifdef __EMSCRIPTEN__
// Browser build: no socket. The page calls Route through Web_Request and
// reads the last reply here (web/webdev.js, docs/WEBDEV.md).
static int s_webCode, s_webLen;
static const char* s_webType;
static const void* s_webBody;
#endif

static void Reply(int fd, int code, const char* type, const void* body,
                  int len) {
#ifdef __EMSCRIPTEN__
    s_webCode = code;
    s_webType = type;
    s_webBody = body;
    s_webLen = len;
    return;
#endif
    char head[256];
    int n = snprintf(head, sizeof(head),
                     "HTTP/1.1 %d %s\r\nContent-Type: %s\r\n"
                     "Content-Length: %d\r\nConnection: close\r\n"
                     "Cache-Control: no-store\r\n"
                     "Access-Control-Allow-Origin: *\r\n\r\n",
                     code,
                     code == 200   ? "OK"
                     : code == 404 ? "Not Found"
                     : code == 409 ? "Conflict"
                     : code == 503 ? "Service Unavailable"
                                   : "Bad Request",
                     type, len);
    if (SendAll(fd, head, n) == 0) {
        SendAll(fd, body, len);
    }
}

static void ReplyOut(int fd, int code, const char* type) {
    Reply(fd, code, type, s_out, s_len);
}

static int Arg(const char* query, const char* key, int def) {
    char k[16];
    const char* p = query;
    int n = snprintf(k, sizeof(k), "%s=", key);
    while (p && (p = strstr(p, k))) {
        if (p == query || p[-1] == '&' || p[-1] == '?') {
            return (int)strtol(p + n, NULL, 0);
        }
        p += n;
    }
    return def;
}

// tests: frame-exact pad 1 input. POST /pad?seq=W:N,W:N,... queues the PSX
// pad word W for N game frames (ReadPads calls Editor_Pad once a frame).
static u16 s_padWord[1024];
static int s_padHead, s_padTail;
u16 Editor_Pad(u16 pressed) {
    if (s_padHead == s_padTail) {
        return pressed;
    }
    return s_padWord[s_padHead++ % LEN(s_padWord)];
}
static int PadQueue(const char* query) {
    const char* p = query ? strstr(query, "seq=") : NULL;
    char* end;
    if (p) {
        p += 3; // at '=', then each ','
    }
    while (p && *p) {
        long w = strtol(p + 1, &end, 0);
        long k = *end == ':' ? strtol(end + 1, &end, 0) : 1;
        while (k-- > 0 && s_padTail - s_padHead < (int)LEN(s_padWord)) {
            s_padWord[s_padTail++ % LEN(s_padWord)] = (u16)w;
        }
        p = *end == ',' ? end : NULL;
    }
    return s_padTail - s_padHead;
}

// The cheats of the "cheats" object and of POST /cheat. max 1: a switch,
// 3: the index of a multiplier, 0: the character.
static const struct {
    const char* name;
    int* var;
    int max;
} s_Cheats[] = {
    {"refill", &g_Cheat.refill, 1},
    {"invincible", &g_Cheat.invincible, 1},
    {"walls", &g_Cheat.walls, 1},
    {"items", &g_Cheat.items, 1},
    {"map", &g_Cheat.map, 1},
    {"skip_prologue", &g_Cheat.skipPrologue, 1},
    {"character", &g_Cheat.character, 0},
    {"max_level", &g_Cheat.maxLevel, 1},
    {"luck", &g_Cheat.stat[STAT_LCK], 1},
    {"hp", &g_Cheat.hp, 1},
    {"mp", &g_Cheat.mp, 1},
    {"hearts", &g_Cheat.hearts, 1},
    {"stats", &g_Cheat.stats, 1},
    {"str", &g_Cheat.stat[STAT_STR], 1},
    {"con", &g_Cheat.stat[STAT_CON], 1},
    {"int", &g_Cheat.stat[STAT_INT], 1},
    {"alucard_level", &g_Cheat.alucardLevel, 1},
    {"familiar_level", &g_Cheat.familiarLevel, 1},
    {"gold_mult", &g_Cheat.goldMult, 3},
    {"exp_mult", &g_Cheat.expMult, 3},
    {"familiar_exp_mult", &g_Cheat.familiarExpMult, 3},
};

static void State(void) {
    const char* why = Cheat_WarpRefusal();
    Putf("{\"stage\":%d,\"name\":", g_StageId);
    PutJsonString(Castle_StageName(g_StageId));
    Putf(",\"layer\":%d,\"room\":[%d,%d,%d,%d],\"cell\":[%d,%d]", g_ApronLayer,
         g_Tilemap.left, g_Tilemap.top, g_Tilemap.right, g_Tilemap.bottom,
         D_8009791C.x, D_8009791C.y);
    Putf(",\"player\":[%d,%d],\"scroll\":[%d,%d],\"wide\":[%d,%d]",
         PLAYER.posX.i.hi + g_Tilemap.scrollX.i.hi,
         PLAYER.posY.i.hi + g_Tilemap.scrollY.i.hi, g_Tilemap.scrollX.i.hi,
         g_Tilemap.scrollY.i.hi, g_WideX, g_WideY);
    Putf(",\"hp\":%d,\"mist\":%d,\"canWarp\":%s,\"reason\":", g_Status.hp,
         (g_Player.status & PLAYER_STATUS_MIST_FORM) != 0,
         why ? "false" : "true");
    PutJsonString(why ? why : "");
    Putf(",\"cheats\":{");
    for (int i = 0; i < LEN(s_Cheats); i++) {
        Putf("%s\"%s\":%d", i ? "," : "", s_Cheats[i].name, *s_Cheats[i].var);
    }
    Putf("},\"char\":%d,\"saveChar\":%d,\"sub\":[%d,%u],\"leap\":%d",
         g_PlayableCharacter, g_CheatSaveChar, g_Status.subWeapon,
         g_Status.D_80097C40, g_Status.relics[RELIC_LEAP_STONE]);
    // tests: the hands, their attack, the defence and the Saturn items owned
    Putf(",\"hpMax\":%d,\"lv\":%d,\"exp\":%u", g_Status.hpMax, g_Status.level,
         g_Status.exp);
    // tests: the magic and heart counts with their maxima
    Putf(",\"mp\":[%d,%d],\"hearts\":[%d,%d]", g_Status.mp, g_Status.mpMax,
         g_Status.hearts, g_Status.heartsMax);
    // tests: the player step and facing (slot 0 is not in /ents)
    Putf(",\"step\":[%d,%d],\"left\":%d", PLAYER.step, PLAYER.step_s,
         PLAYER.facingLeft);
    // tests: the room's fg flags (0x40: a CD loading room) and the map rooms
    Putf(",\"roomFlags\":%d,\"roomCount\":%u", D_8003C708.flags, g_RoomCount);
    Putf(",\"equip\":[%u,%u],\"atk\":[%d,%d],\"def\":%d,\"saturn\":[%d,%d,%d,%d]}",
         g_Status.equipment[0], g_Status.equipment[1],
         g_Status.attackHands[0], g_Status.attackHands[1],
         g_Status.defenseEquip, g_Status.equipHandCount[ITEM_ASTRAL_DAGGER],
         g_Status.equipHandCount[ITEM_KUSAI_MESHI],
         g_Status.equipHandCount[ITEM_WOODLAND_SHIELD],
         g_Status.equipHandCount[ITEM_DOUBLE_BLADE_AXE]);
}

static void Castle(void) {
    const struct CastleRoom* r;
    int i;
    Put("{\"stages\":[", 11);
    for (i = 0; i < g_CastleStageCount; i++) {
        Putf("%s[%d,", i ? "," : "", g_CastleStages[i].id);
        PutJsonString(g_CastleStages[i].name);
        Put("]", 1);
    }
    Put("],\"rooms\":[", 11);
    for (i = 0; i < g_CastleRoomCount; i++) {
        r = &g_CastleRooms[i];
        Putf("%s[%d,%d,%d,%d,%d,%d]", i ? "," : "", r->stage, r->room,
             r->left, r->top, r->right, r->bottom);
    }
    Put("]}", 2);
}

// room.bin: u16 header[16], the fg and bg layouts (u16), then per layer
// the tile tables gfxPage, gfxIndex, clut (4096 bytes each).
static void PutLayer(const u16* layout, int w, int h) {
    if (layout && w > 0 && h > 0) {
        Put(layout, w * h * 2);
    }
}

static void PutTileDef(const TileDefinition* t) {
    static const u8 zero[4096];
    Put(t ? t->gfxPage : zero, 4096);
    Put(t ? t->gfxIndex : zero, 4096);
    Put(t ? t->clut : zero, 4096);
}

static void Room(void) {
    const TileDefinition* ft = g_Tilemap.tileDef;
    const TileDefinition* bt = g_BgLayers[0].tileDef;
    u16 head[16] = {0};
    head[0] = 0x5253; // "SR"
    head[1] = 1;      // version
    head[2] = g_StageId;
    head[3] = g_ApronLayer;
    if (ft && g_Tilemap.fg) {
        head[4] = g_Tilemap.hSize * 16;
        head[5] = g_Tilemap.vSize * 16;
        head[8] = g_Tilemap.flags;
    }
    if (bt && g_BgLayers[0].layout) {
        head[6] = g_BgLayers[0].w * 16;
        head[7] = g_BgLayers[0].h * 16;
        head[9] = g_BgLayers[0].flags;
    }
    head[10] = 24; // apron margin left and right, src/pc/apron.c AX
    head[11] = 0;  // none above or below: the PS1 clip rows hide them
    Put(head, sizeof(head));
    PutLayer(g_Tilemap.fg, head[4], head[5]);
    PutLayer(g_BgLayers[0].layout, head[6], head[7]);
    PutTileDef(head[4] ? ft : NULL);
    PutTileDef(head[6] ? bt : NULL);
}

// native.bin: the planes a Saturn stage draws (g_PcStageNativeLayer).
// u16 "SN", version 1, layer count; per layer u16 w, h (bit 15: the plane is
// in game px, not Saturn px), pages, palettes, then
// the map (w * h u16), the palettes (16 u16 each), the chars (32 KB a page).
// 0 (the page gets 404) while the game draws the tile tables.
static int Native(void) {
    static const u16 head[3] = {0x4E53, 1, 3};
    const PcNativeLayer* l;
    u16 d[4];
    int i;
    if (!g_PcStageNativeLayer || !g_PcStageNativeLayer(0)) {
        return 0;
    }
    Put(head, sizeof(head));
    for (i = 0; i < head[2]; i++) {
        l = g_PcStageNativeLayer(i);
        d[0] = l ? l->w : 0;
        d[1] = l ? l->h | (l->narrow ? 0x8000 : 0) : 0;
        d[2] = l ? l->pages : 0;
        d[3] = l ? l->paletteCount : 0;
        Put(d, sizeof(d));
        if (l) {
            Put(l->map, l->w * l->h * 2);
            Put(l->palettes, l->paletteCount * 16 * 2);
            Put(l->chars, l->pages * 256 * 256 / 2);
        }
    }
    return 1;
}

// The recorder uses these names; reject every other component before lookup.
static bool RecordingDate(const char* name) {
    for (int i = 0; i < 15; i++) {
        if (i == 8 ? name[i] != '_' : name[i] < '0' || name[i] > '9') {
            return false;
        }
    }
    return true;
}

static bool RingName(const char* name) {
    return !strcmp(name, "ring_home.bin") ||
           (strlen(name) == 24 && !strncmp(name, "ring_", 5) &&
            RecordingDate(name + 5) && !strcmp(name + 20, ".bin"));
}

// recordings/glitch_YYYYMMDD_HHMMSS (glitch_ring.c)
static bool GlitchName(const char* name) {
    return strlen(name) == 22 && !strncmp(name, "glitch_", 7) &&
           RecordingDate(name + 7);
}

// NNNN.png, or NN.png of the old sparse ring
static bool GlitchPng(const char* name) {
    size_t n = strspn(name, "0123456789");
    return (n == 4 || n == 2) && !strcmp(name + n, ".png");
}

static bool GlitchFile(const char* name) {
    return GlitchPng(name) || !strcmp(name, "frames.json") ||
           !strcmp(name, "info.txt");
}

// Switch recordings are on FAT. Linux also pins each directory and refuses
// symlinks, including if another local process renames an entry concurrently.
static DIR* RecordingsDir(const char* folder) {
#ifdef __SWITCH__
    char path[40];
    snprintf(path, sizeof(path), "recordings/%s", folder ? folder : "");
    return opendir(path);
#else
    int root = open("recordings", O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    if (root < 0) {
        return NULL;
    }
    if (folder) {
        int sub = openat(root, folder, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
        close(root);
        root = sub;
    }
    if (root < 0) {
        return NULL;
    }
    DIR* dir = fdopendir(root);
    if (!dir) {
        close(root);
    }
    return dir;
#endif
}

static void RecordingsList(int fd) {
    DIR* dir = RecordingsDir(NULL);
    struct dirent* entry;
    bool first = true;
    Put("[", 1);
    while (dir && (entry = readdir(dir))) {
        const char* name = entry->d_name;
        bool ring = RingName(name);
        struct stat st;
        if (!ring && !GlitchName(name)) {
            continue;
        }
#ifdef __SWITCH__
        char path[40];
        snprintf(path, sizeof(path), "recordings/%.*s", 24, name);
        if (stat(path, &st) != 0) {
#else
        if (fstatat(dirfd(dir), name, &st, AT_SYMLINK_NOFOLLOW) != 0) {
#endif
            continue;
        }
        if (ring ? !S_ISREG(st.st_mode) : !S_ISDIR(st.st_mode)) {
            continue;
        }
        Putf("%s{\"name\":\"%s\",\"size\":%lld,\"time\":%lld,\"kind\":\"%s\"}",
             first ? "" : ",", name, (long long)st.st_size,
             (long long)st.st_mtime, ring ? "ring" : "glitch");
        first = false;
    }
    if (dir) {
        closedir(dir);
    }
    Put("]", 1);
    ReplyOut(fd, 200, "application/json");
}

// The game hands the worker one transfer at a time. Only the worker
// touches the descriptors and buffer from RECORDING_ACTIVE until it goes idle.
enum RecordingState {
    RECORDING_IDLE,
    RECORDING_ACTIVE,
    RECORDING_CANCEL,
    RECORDING_STOP,
};
static SDL_AtomicInt s_recording_state;
static SDL_Thread* s_recording_worker;
static SDL_Semaphore* s_recording_tick;
static struct {
    int fd, file;     // file -1: from mem
    char* mem;        // freed at the close
    const char* from; // the next byte of mem
    off_t remaining;
    int at, end, idle;
    char buf[32 * 1024];
} s_recording = {.fd = -1};

static void RecordingClose(void) {
    if (s_recording.file >= 0) {
        close(s_recording.file);
    }
    free(s_recording.mem);
    s_recording.mem = NULL;
    close(s_recording.fd);
    s_recording.fd = -1;
}

static void RecordingPump(void) {
    struct pollfd p = {s_recording.fd, POLLOUT, 0};
    if (s_recording.fd < 0) {
        return;
    }
    if (++s_recording.idle >= 120 ||
        (poll(&p, 1, 0) > 0 && (p.revents & (POLLERR | POLLHUP | POLLNVAL)))) {
        RecordingClose();
        return;
    }
    if (!(p.revents & POLLOUT)) {
        return;
    }
    if (s_recording.at == s_recording.end && s_recording.remaining > 0) {
        int bytes = s_recording.remaining < (off_t)sizeof(s_recording.buf)
                        ? s_recording.remaining
                        : sizeof(s_recording.buf);
        int n = bytes;
        if (s_recording.mem) {
            memcpy(s_recording.buf, s_recording.from, n);
            s_recording.from += n;
        } else {
            n = read(s_recording.file, s_recording.buf, bytes);
        }
        if (n <= 0) {
            if (n == 0 || errno != EINTR) {
                RecordingClose();
            }
            return;
        }
        s_recording.remaining -= n;
        s_recording.at = 0;
        s_recording.end = n;
    }
    if (SDL_GetAtomicInt(&s_recording_state) != RECORDING_ACTIVE) {
        return;
    }
    int n = send(p.fd, s_recording.buf + s_recording.at,
                 s_recording.end - s_recording.at, 0);
    if (n > 0) {
        s_recording.idle = 0;
        s_recording.at += n;
        if (s_recording.at == s_recording.end && s_recording.remaining == 0) {
            RecordingClose();
        }
    } else if (
        n == 0 || (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK)) {
        RecordingClose();
    }
}

static int RecordingWorker(void* unused) {
    (void)unused;
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
    for (;;) {
        SDL_WaitSemaphore(s_recording_tick);
        int state = SDL_GetAtomicInt(&s_recording_state);
        if (state == RECORDING_STOP || state == RECORDING_CANCEL) {
            if (s_recording.fd >= 0) {
                RecordingClose();
            }
            if (state == RECORDING_STOP) {
                return 0;
            }
        } else if (state == RECORDING_ACTIVE) {
            RecordingPump();
        }
        if (state != RECORDING_IDLE && s_recording.fd < 0) {
            SDL_CompareAndSwapAtomicInt(
                &s_recording_state, state, RECORDING_IDLE);
        }
    }
}

static bool RecordingStartWorker(void) {
    if (!s_recording_worker) {
        s_recording_tick = SDL_CreateSemaphore(0);
        if (!s_recording_tick) {
            return false;
        }
        s_recording_worker =
            SDL_CreateThread(RecordingWorker, "editor-recording", NULL);
        if (!s_recording_worker) {
            SDL_DestroySemaphore(s_recording_tick);
            return false;
        }
    }
    return true;
}

// Allow one outstanding wake. Slow disk or Wi-Fi stays off the game thread.
static void RecordingWake(void) {
    if (SDL_GetSemaphoreValue(s_recording_tick) == 0) {
        SDL_SignalSemaphore(s_recording_tick);
    }
}

static void CancelRecording(void) {
    if (SDL_CompareAndSwapAtomicInt(&s_recording_state, RECORDING_ACTIVE,
                                    RECORDING_CANCEL)) {
        RecordingWake();
    }
}

// The waiting clients are the watcher's own: no other thread sees them.
static int Watcher(void* unused) {
    struct pollfd p[1 + MAX_WAIT];
    Uint64 since[MAX_WAIT];
    int fd[MAX_WAIT], n = 0, i, c;
    char byte;
    (void)unused;
#ifdef __SWITCH__
    svcSetThreadPriority(0xFFFF8000, 0x3B); // this thread, below the game's
#endif
    while (!SDL_GetAtomicInt(&s_stop)) {
        bool empty = SDL_GetAtomicInt(&s_ready) == SLOT_FREE;
        // fd -1: poll skips it (no room, or nowhere to hand a request)
        p[0] = (struct pollfd){n < MAX_WAIT ? s_listen : -1, POLLIN, 0};
        for (i = 0; i < n; i++) {
            p[1 + i] = (struct pollfd){empty ? fd[i] : -1, POLLIN, 0};
        }
        // a full slot empties at the next vsync: look again soon
        if (poll(p, 1 + n, empty ? POLL_MS : 10) < 0) {
            SDL_Delay(POLL_MS);
            continue;
        }
        Uint64 now = SDL_GetTicks();
        for (i = n - 1; i >= 0 && empty; i--) {
            c = p[1 + i].revents;
            if (!c && now - since[i] < IDLE_MS) {
                continue;
            }
            // a closed connection is readable too: it stays here
            if ((c & POLLIN) && recv(fd[i], &byte, 1, MSG_PEEK) > 0) {
                SDL_SetAtomicInt(&s_ready, fd[i]);
                empty = false;
            } else {
                close(fd[i]);
            }
            fd[i] = fd[--n];
            since[i] = since[n];
        }
        if (p[0].revents && n < MAX_WAIT) {
            c = accept(s_listen, NULL, NULL);
            if (c >= 0) {
                fd[n] = c;
                since[n++] = now;
            } else {
                SDL_Delay(POLL_MS); // a broken listener: no busy loop
            }
        }
    }
    while (n > 0) {
        close(fd[--n]);
    }
    return 0;
}

// Also joins the watcher first (2 x POLL_MS at most, on the calling thread).
static bool CloseSockets(void) {
    if (s_listen < 0) {
        return false;
    }
    SDL_SetAtomicInt(&s_stop, 1);
    SDL_WaitThread(s_watcher, NULL);
    s_watcher = NULL;
    int fd = SDL_SetAtomicInt(&s_ready, SLOT_FREE);
    if (fd >= 0) {
        close(fd);
    }
    close(s_listen);
    s_listen = -1;
    return true;
}

#ifdef __SWITCH__
void SwitchNx_NetExit(void);
bool SwitchNx_EditorForeground(void);

enum { RESUME_ATTEMPTS = 8, RESUME_INTERVAL_MS = 1000 };
static bool s_resumePending;
static int s_resumeAttempts;
static Uint64 s_resumeAt;

// libnx calls this on the SDL event thread, which also owns the listener.
// The FTP server stops too: its sockets die with the BSD client that
// Editor_OnFrame closes; it starts again after that (Ftp_OnFrame there).
void Editor_Suspend(const char* reason) {
    Ftp_Suspend();
    if (s_resumePending) {
        return;
    }
    if (g_EditorOn || s_listen >= 0) {
        fprintf(stderr, "[editor] %s: closing listener and clients\n", reason);
    }
    s_resumePending = true;
    s_resumeAttempts = 0;
    CancelRecording();
    CloseSockets();
}
#endif

// At exit (main.c PortShutdown): the worker ends, every socket closes, then
// the Switch BSD client. A Switch NRO returns into hbloader: anything left
// open or running lives on into the next homebrew (C165). Safe to call twice.
void Editor_Shutdown(void) {
    if (s_recording_worker) {
        SDL_SetAtomicInt(&s_recording_state, RECORDING_STOP);
        RecordingWake();
        SDL_WaitThread(s_recording_worker, NULL);
        SDL_DestroySemaphore(s_recording_tick);
        s_recording_worker = NULL;
        s_recording_tick = NULL;
        fprintf(stderr, "[exit] editor recording worker joined\n");
    }
    if (CloseSockets()) {
        fprintf(stderr, "[exit] editor port closed\n");
    }
    Ftp_Stop(); // its thread and sockets, before the BSD client closes
#ifdef __SWITCH__
    SwitchNx_NetExit();
#endif
}

static bool StreamFile(int fd, int file, const char* type);
void PerfLog_Flush(void); // perf_log.c

static bool RecordingServe(int fd, char* name) {
    char* folder = NULL;
    char* slash = strchr(name, '/');
    const char* type = "application/octet-stream";
    int file = -1;
    if (slash) {
        *slash = '\0';
        folder = name;
        name = slash + 1;
        if (!GlitchName(folder) || !GlitchFile(name)) {
            Reply(fd, 404, "text/plain", "not found", 9);
            return false;
        }
        type = GlitchPng(name)               ? "image/png"
               : !strcmp(name, "info.txt") ? "text/plain; charset=utf-8"
                                           : "application/json";
    } else if (!RingName(name)) {
        Reply(fd, 404, "text/plain", "not found", 9);
        return false;
    }
    if (SDL_GetAtomicInt(&s_recording_state) != RECORDING_IDLE) {
        Reply(fd, 503, "text/plain", "recording transfer in progress", 30);
        return false;
    }
#ifdef __SWITCH__
    char path[48];
    if (folder) {
        snprintf(path, sizeof(path), "recordings/%s/%s", folder, name);
    } else {
        snprintf(path, sizeof(path), "recordings/%s", name);
    }
    file = open(path, O_RDONLY);
#else
    DIR* dir = RecordingsDir(folder);
    if (dir) {
        file = openat(dirfd(dir), name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
        closedir(dir);
    }
#endif
    return StreamFile(fd, file, type);
}

// the header of a transfer; the worker sends it, then the body
static void StreamStart(int fd, long long size, const char* type) {
    s_recording.fd = fd;
    s_recording.remaining = size;
    s_recording.at = s_recording.idle = 0;
    s_recording.end = snprintf(
        s_recording.buf, sizeof(s_recording.buf),
        "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %lld\r\n"
        "Connection: close\r\nCache-Control: no-store\r\n\r\n",
        type, size);
    SDL_SetAtomicInt(&s_recording_state, RECORDING_ACTIVE);
}

// a regular file to the client, by the recording worker; closes file
static bool StreamFile(int fd, int file, const char* type) {
    struct stat st;
    if (file < 0 || fstat(file, &st) != 0 || !S_ISREG(st.st_mode) ||
        st.st_size < 0 || fcntl(fd, F_SETFL, O_NONBLOCK) < 0) {
        if (file >= 0) {
            close(file);
        }
        Reply(fd, 404, "text/plain", "not found", 9);
        return false;
    }
    if (!RecordingStartWorker()) {
        close(file);
        Reply(fd, 503, "text/plain", "recording worker unavailable", 28);
        return false;
    }
    s_recording.file = file;
    StreamStart(fd, st.st_size, type);
    return true;
}

// one transfer at a time (503: the client tries again)
static bool Busy(int fd) {
    if (SDL_GetAtomicInt(&s_recording_state) == RECORDING_IDLE) {
        return false;
    }
    Reply(fd, 503, "text/plain", "recording transfer in progress", 30);
    return true;
}

// malloc'd bytes to the client, as StreamFile; mem is freed here or later.
// Only when not Busy
static bool StreamMem(int fd, void* mem, int size, const char* type) {
#ifdef __EMSCRIPTEN__
    static void* kept; // Reply keeps only the pointer
    free(kept);
    kept = mem;
    Reply(fd, 200, type, mem, size);
    return false;
#else
    if (fcntl(fd, F_SETFL, O_NONBLOCK) < 0 || !RecordingStartWorker()) {
        free(mem);
        Reply(fd, 503, "text/plain", "recording worker unavailable", 28);
        return false;
    }
    s_recording.file = -1;
    s_recording.mem = mem;
    s_recording.from = mem;
    StreamStart(fd, size, type);
    return true;
#endif
}

// a file by its path; one transfer at a time (503: the client tries again)
static bool StreamPath(int fd, const char* path, const char* type) {
    if (Busy(fd)) {
        return false;
    }
    return StreamFile(fd, open(path, O_RDONLY), type);
}

// a page built into the program (tools/editor, CMakeLists.txt g_EditorPage)
static void Page(int fd, const char* name, const char* type) {
    for (int i = 0; i < g_EditorPageCount; i++) {
        if (!strcmp(g_EditorPage[i].name, name)) {
            Reply(fd, 200, type, g_EditorPage[i].text, g_EditorPage[i].len);
            return;
        }
    }
    Reply(fd, 404, "text/plain", "not found", 9);
}

// ---- GET /shots: the console album (Switch) and the L3 frame PNGs ----
// The Switch album is Album/<YYYY>/<MM>/<DD>/<YYYYMMDDHHMMSSxx>-<id>.jpg on
// the SD card: Nintendo/ (sysMMC) and emuMMC/<name>/Nintendo/ (emuMMC).
// The PC port has no screenshot folder of its own: only the PNGs.
enum { MAX_SHOTS = 200, SHOT_CAP = 1024, MAX_NAMES = 1024 };
typedef struct {
    char key[19];   // YYYYMMDDHHMMSSxx[xx]: the newest sorts first
    char url[176];  // the link on this server
    char path[160]; // the file
} Shot;
static Shot* s_shots;
static int s_shotCount;
typedef char Name[64];

static int NameDesc(const void* a, const void* b) {
    return strcmp((const char*)b, (const char*)a);
}
static int ShotDesc(const void* a, const void* b) {
    return strcmp(((const Shot*)b)->key, ((const Shot*)a)->key);
}

// the names in dir, largest first: `digits` digits (a folder), else
// letters, digits, '-' and '_' ending in ext. Closes dir.
static int Names(DIR* dir, int digits, const char* ext, Name* out) {
    struct dirent* e;
    int n = 0, len;
    while (dir && n < MAX_NAMES && (e = readdir(dir))) {
        const char* s = e->d_name;
        len = strlen(s);
        if (digits ? len != digits || (int)strspn(s, "0123456789") != len
                   : len >= (int)sizeof(Name) || len <= (int)strlen(ext) ||
                         strcmp(s + len - strlen(ext), ext) ||
                         (int)strspn(s, "0123456789-_"
                                        "abcdefghijklmnopqrstuvwxyz"
                                        "ABCDEFGHIJKLMNOPQRSTUVWXYZ") !=
                             len - (int)strlen(ext)) {
            continue;
        }
        memcpy(out[n++], s, len + 1);
    }
    if (dir) {
        closedir(dir);
    }
    qsort(out, n, sizeof(Name), NameDesc);
    return n;
}

static void AddShot(const char* key, const char* url, const char* path) {
    if (s_shotCount < SHOT_CAP) {
        Shot* s = &s_shots[s_shotCount++];
        snprintf(s->key, sizeof(s->key), "%s", key);
        snprintf(s->url, sizeof(s->url), "%s", url);
        snprintf(s->path, sizeof(s->path), "%s", path);
    }
}

#ifdef __SWITCH__
#define ALBUM_SD "sdmc:/Nintendo/Album"
#define ALBUM_EMU "sdmc:/emuMMC"

// the newest MAX_SHOTS JPGs of one album, year, month, day, name: newest first
static void AlbumRoot(const char* root, const char* base, Name* y, Name* m,
                      Name* d, Name* f) {
    char dir[160], key[17], url[176];
    int ny, nm, nd, nf, a, b, c, i, added = 0;
    ny = Names(opendir(base), 4, NULL, y);
    for (a = 0; a < ny && added < MAX_SHOTS; a++) {
        snprintf(dir, sizeof(dir), "%s/%s", base, y[a]);
        nm = Names(opendir(dir), 2, NULL, m);
        for (b = 0; b < nm && added < MAX_SHOTS; b++) {
            snprintf(dir, sizeof(dir), "%s/%s/%s", base, y[a], m[b]);
            nd = Names(opendir(dir), 2, NULL, d);
            for (c = 0; c < nd && added < MAX_SHOTS; c++) {
                snprintf(dir, sizeof(dir), "%s/%s/%s/%s", base, y[a], m[b],
                         d[c]);
                nf = Names(opendir(dir), 0, ".jpg", f);
                for (i = 0; i < nf && added < MAX_SHOTS; i++, added++) {
                    // the name starts with the time; else the folder date
                    if (strspn(f[i], "0123456789") >= 16) {
                        snprintf(key, sizeof(key), "%.16s", f[i]);
                    } else {
                        snprintf(key, sizeof(key), "%s%s%s00000000", y[a],
                                 m[b], d[c]);
                    }
                    snprintf(url, sizeof(url), "/shots/a/%s/%s/%s/%s/%s", root,
                             y[a], m[b], d[c], f[i]);
                    snprintf(dir, sizeof(dir), "%s/%s/%s/%s/%s", base, y[a],
                             m[b], d[c], f[i]);
                    AddShot(key, url, dir);
                }
            }
        }
    }
}
#endif

// the L3 frame PNGs: recordings/glitch_YYYYMMDD_HHMMSS/NNNN.png, every 15th
// (0.5 s at 30 fps): one dense save would push out every album picture.
// Old sparse folders (NN.png) show every frame.
static void GlitchShots(Name* folders, Name* files) {
    char key[19], url[176], path[160];
    int nf = 0, n, i, j, added = 0;
    DIR* dir = RecordingsDir(NULL);
    struct dirent* e;
    while (dir && nf < MAX_NAMES && (e = readdir(dir))) {
        if (GlitchName(e->d_name)) {
            snprintf(folders[nf++], sizeof(Name), "%s", e->d_name);
        }
    }
    if (dir) {
        closedir(dir);
    }
    qsort(folders, nf, sizeof(Name), NameDesc);
    for (i = 0; i < nf && added < MAX_SHOTS; i++) {
        n = Names(RecordingsDir(folders[i]), 0, ".png", files);
        for (j = 0; j < n && added < MAX_SHOTS; j++) {
            int frame = atoi(files[j]);
            if (!GlitchPng(files[j]) ||
                (strlen(files[j]) == 8 && frame % 15)) {
                continue;
            }
            // glitch_20261217_143021: the date, the time, the frame number
            snprintf(key, sizeof(key), "%.8s%.6s%04d", folders[i] + 7,
                     folders[i] + 16, frame);
            snprintf(url, sizeof(url), "/recordings/%s/%s", folders[i],
                     files[j]);
            snprintf(path, sizeof(path), "recordings/%s/%s", folders[i],
                     files[j]);
            AddShot(key, url, path);
            added++;
        }
    }
}

// s_shots: the newest MAX_SHOTS pictures of all sources, newest first.
// ponytail: runs on the game thread, a few directory reads per request.
static void CollectShots(void) {
    Name* names = malloc(5 * MAX_NAMES * sizeof(Name));
    if (!s_shots) {
        s_shots = malloc(SHOT_CAP * sizeof(Shot));
    }
    s_shotCount = 0;
    if (!names || !s_shots) {
        free(names);
        return;
    }
#ifdef __SWITCH__
    AlbumRoot("sd", ALBUM_SD, names, names + MAX_NAMES, names + 2 * MAX_NAMES,
              names + 3 * MAX_NAMES);
    // emuMMC/<name>/Nintendo/Album: the album of each emuMMC on the card
    Name* emu = names + 4 * MAX_NAMES;
    char base[160];
    int n = Names(opendir(ALBUM_EMU), 0, "", emu); // "" ext: any plain name
    for (int i = 0; i < n && i < 16; i++) {
        if (strlen(emu[i]) <= 16 && strcmp(emu[i], "sd")) {
            snprintf(base, sizeof(base), ALBUM_EMU "/%s/Nintendo/Album",
                     emu[i]);
            AlbumRoot(emu[i], base, names, names + MAX_NAMES,
                      names + 2 * MAX_NAMES, names + 3 * MAX_NAMES);
        }
    }
#endif
    GlitchShots(names, names + MAX_NAMES);
    free(names);
    qsort(s_shots, s_shotCount, sizeof(Shot), ShotDesc);
    if (s_shotCount > MAX_SHOTS) {
        s_shotCount = MAX_SHOTS;
    }
}

// /shots/a/<root>/<YYYY>/<MM>/<DD>/<name>.jpg to the album file, or false.
// Only letters, digits, '-' and '_' pass: no "..", no other folder.
static bool AlbumPath(const char* rest, char* path, int size) {
#ifdef __SWITCH__
    char root[17], y[5], m[3], d[3], name[64];
    int n = 0;
    if (sscanf(rest, "%16[A-Za-z0-9_]/%4[0-9]/%2[0-9]/%2[0-9]/%59[A-Za-z0-9_-]"
                     ".jpg%n",
               root, y, m, d, name, &n) != 5 ||
        n == 0 || rest[n] || strlen(y) != 4 || strlen(m) != 2 ||
        strlen(d) != 2) {
        return false;
    }
    if (!strcmp(root, "sd")) {
        snprintf(path, size, ALBUM_SD "/%s/%s/%s/%s.jpg", y, m, d, name);
    } else {
        snprintf(path, size, ALBUM_EMU "/%s/Nintendo/Album/%s/%s/%s/%s.jpg",
                 root, y, m, d, name);
    }
    return true;
#else
    (void)rest;
    (void)path;
    (void)size;
    return false;
#endif
}

static void ShotsJson(void) {
    struct stat st;
    CollectShots();
    Put("[", 1);
    for (int i = 0; i < s_shotCount; i++) {
        const Shot* s = &s_shots[i];
        const char* name = strrchr(s->path, '/') + 1;
        long long size = stat(s->path, &st) == 0 ? (long long)st.st_size : -1;
        Putf("%s{\"name\":\"%s\",\"url\":\"%s\",\"size\":%lld,"
             "\"time\":\"%.4s-%.2s-%.2s %.2s:%.2s:%.2s\",\"kind\":\"%s\"}",
             i ? "," : "", name, s->url, size, s->key, s->key + 4, s->key + 6,
             s->key + 8, s->key + 10, s->key + 12,
             strncmp(s->url, "/shots/", 7) ? "png" : "album");
    }
    Put("]", 1);
}

// GET /shots/latest: the newest picture itself
static bool ShotLatest(int fd) {
    CollectShots();
    if (!s_shotCount) {
        Reply(fd, 404, "text/plain", "no pictures", 11);
        return false;
    }
    if (!strncmp(s_shots[0].url, "/recordings/", 12)) {
        char name[64];
        snprintf(name, sizeof(name), "%s", s_shots[0].url + 12);
        return RecordingServe(fd, name);
    }
    return StreamPath(fd, s_shots[0].path, "image/jpeg");
}

// ---- GET /layers.json: the layers of the current room (layer inspector) ----
static void LayerJson(const char* name, int bit, int index, u32 flags,
                      bool tiles, int order, int w, int h, int sx, int sy,
                      int hideTimer, int kind) {
    Putf("%s{\"name\":\"%s\",\"bit\":%d,\"index\":%d,\"flags\":%u,"
         "\"tiles\":%d,\"show\":%d,\"semi\":%d,\"abr\":%d,\"wrap\":%d,"
         "\"order\":%d,\"w\":%d,\"h\":%d,\"scroll\":[%d,%d],"
         "\"hideTimer\":%d,\"scrollKind\":%d,\"hidden\":%d}",
         bit ? "," : "", name, bit, index, flags, tiles,
         (flags & LAYER_SHOW) != 0, (flags & LAYER_SEMI_TRANS) != 0,
         (flags >> 5) & 3, (flags & LAYER_WRAP_BG) != 0, order, w, h, sx, sy,
         hideTimer, kind, (g_PcLayerHide >> bit) & 1);
}

static void Layers(void) {
    const Tilemap* t = &g_Tilemap;
    const PcNativeLayer* n;
    char name[8];
    int i, k = 0;
    Putf("{\"stage\":%d,\"name\":", g_StageId);
    PutJsonString(Castle_StageName(g_StageId));
    Putf(",\"layer\":%d,\"room\":[%d,%d,%d,%d],\"cell\":[%d,%d]", g_ApronLayer,
         t->left, t->top, t->right, t->bottom, D_8009791C.x, D_8009791C.y);
    Putf(",\"camera\":[%d,%d],\"offset\":[%d,%d],\"wide\":[%d,%d]",
         t->scrollX.i.hi, t->scrollY.i.hi, g_cameraOffsetX, g_cameraOffsetY,
         g_WideX, g_WideY);
    Putf(",\"apron\":[%d,%d],\"saturn\":%d,\"hide\":%u,\"entHide\":[%d,%d]",
         Apron_Has(0), Apron_Has(1), g_PcStageLayerRenderer != NULL,
         g_PcLayerHide, g_PcEntityHideId, g_PcEntityHideParams);
    Put(",\"layers\":[", 11);
    LayerJson("fg", 0, 0, t->flags, t->tileDef && t->fg, t->order,
              t->hSize * 16, t->vSize * 16, t->scrollX.i.hi, t->scrollY.i.hi,
              t->hideTimer, 0);
    for (i = 0; i < MAX_BG_LAYER_COUNT; i++) {
        const BgLayer* b = &g_BgLayers[i];
        if (b->tileDef || b->flags) {
            snprintf(name, sizeof(name), "bg%d", i);
            LayerJson(name, 1 + i, i, b->flags, b->tileDef && b->layout,
                      b->order, b->w * 16, b->h * 16, b->scrollX.i.hi,
                      b->scrollY.i.hi, b->hideTimer, b->scrollKind);
        }
    }
    Put("],\"native\":[", 12);
    for (i = 0; i < 3 && g_PcStageNativeLayer; i++) {
        static const char* names[] = {"front", "sky", "back"};
        if ((n = g_PcStageNativeLayer(i))) {
            Putf("%s{\"name\":\"saturn %s\",\"bit\":%d,\"w\":%d,\"h\":%d,"
                 "\"hidden\":%d}",
                 k++ ? "," : "", names[i], 17 + i, n->w, n->h,
                 (g_PcLayerHide >> (17 + i)) & 1);
        }
    }
    // slot, id, params, x, y, animSet, frame, z, blendMode, drawFlags,
    // prims (FLAG_HAS_PRIMS), primIndex
    Put("],\"ents\":[", 10);
    for (i = 0, k = 0; i < TOTAL_ENTITY_COUNT; i++) {
        const Entity* e = &g_Entities[i];
        if (e->entityId) {
            Putf("%s[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d]", k++ ? "," : "", i,
                 e->entityId, e->params, e->posX.i.hi, e->posY.i.hi,
                 e->animSet, e->animCurFrame, e->zPriority, e->blendMode,
                 e->drawFlags, (e->flags & FLAG_HAS_PRIMS) != 0,
                 e->primIndex);
        }
    }
    Put("]}", 2);
}

// The hides last for one room (the layers) or one stage (the entity id), and
// end when the Server stops: a later room must not lose a layer unseen.
static void LayersFrame(bool on) {
    static int room = -1, stage = -1;
    int now = g_Tilemap.left << 8 | g_Tilemap.top;
    if (!on || stage != g_StageId) {
        g_PcEntityHideId = 0;
        g_PcEntityHideParams = -1;
    }
    if (!on || stage != g_StageId || room != now) {
        g_PcLayerHide = 0;
    }
    stage = g_StageId;
    room = now;
}

// ---- /light: the sliders of the light (light_tune.c) ----
static const char* const s_lightScopes[TUNE_SCOPES] = {"all", "save", "stage",
                                                       "room"};

static bool LightSaveRoom(void) {
    return D_8003C708.flags & LAYOUT_RECT_PARAMS_UNKNOWN_20;
}

// the text of key= in the query, "" if none
static void Word(const char* query, const char* key, char* out, int size) {
    int n = strlen(key);
    const char* p = query;
    out[0] = 0;
    for (; p && (p = strstr(p, key)); p += n) {
        if ((p == query || p[-1] == '&') && p[n] == '=') {
            p += n + 1;
            snprintf(out, size, "%.*s", (int)strcspn(p, "&"), p);
            return;
        }
    }
}

// "values": the numbers of each scope; "base": the built-in ones
static void LightLines(bool base, int left, int top, bool save) {
    int w, s, i;
    Putf("\"%s\":{", base ? "base" : "values");
    for (w = 0; w < TUNE_WHATS; w++) {
        Putf("%s\"%s\":{", w ? "," : "", LightTune_Name(w));
        // the look, dark and wall are for the whole game only
        for (s = w == TUNE_LOOK || w >= TUNE_DARK ? TUNE_ALL : TUNE_ROOM;
             s >= 0; s--) {
            const short* v =
                s == TUNE_SAVE && !save ? NULL
                : base ? LightTune_Base(s, g_StageId, left, top, w)
                       : LightTune_Get(s, g_StageId, left, top, w);
            Putf("\"%s\":%s", s_lightScopes[s], v ? "[" : "null");
            for (i = 0; v && i < LightTune_Count(w); i++) {
                Putf("%s%d", i ? "," : "", v[i]);
            }
            Putf("%s%s", v ? "]" : "", s ? "," : "");
        }
        Put("}", 1);
    }
    Put("},", 2);
}

static void LightJson(const char* error) {
    int left = g_Tilemap.left & 63, top = g_Tilemap.top & 63;
    bool save = LightSaveRoom();
    const char* why = Cheat_WarpRefusal();
    const LightDot* dot;
    const LightTune* t;
    int i, n;
    Putf("{\"stage\":%d,\"name\":", g_StageId);
    PutJsonString(Castle_StageName(g_StageId));
    Putf(",\"left\":%d,\"top\":%d,\"cell\":[%d,%d],\"why\":", left, top,
         D_8009791C.x, D_8009791C.y);
    PutJsonString(why ? why : "");
    Putf(",\"save\":%s,\"off\":%s,\"here\":[", save ? "true" : "false",
         g_LightTuneOff ? "true" : "false");
    for (i = 0; i < TUNE_KINDS; i++) {
        Putf("%s%d", i ? "," : "", g_LightTuneHere[i]);
    }
    Put("],", 2);
    LightLines(false, left, top, save);
    LightLines(true, left, top, save);
    n = LightPage_Sources(&dot);
    t = LightTune_At(g_StageId, left, top, save);
    Put("\"sources\":[", 11);
    for (i = 0; i < n; i++) {
        int x = dot[i].x, y = dot[i].y;
        bool own = dot[i].kind != TUNE_CRYSTAL;
        Putf("%s[%d,%d,%d,%d,%d]", i ? "," : "", x, y, dot[i].kind,
             own ? LightTune_One(t, x, y) : -1,
             own ? LightTune_OneBase(g_StageId, left, top, x, y) : -1);
    }
    Put("],\"error\":", 10);
    PutJsonString(error ? error : "");
    Put("}", 1);
}

// v= of the query: exactly count numbers; NULL or the error
static const char* LightNumbers(const char* query, long* v, int count) {
    char text[64], *p, *end;
    int n;
    Word(query, "v", text, sizeof(text));
    for (n = 0, p = text; *p && n <= count; n++) {
        long x = strtol(p, &end, 10);
        if (end == p || (*end && *end != ',')) {
            return "bad number";
        }
        if (n < count) {
            v[n] = x;
        }
        p = *end ? end + 1 : end;
    }
    return n == count ? NULL : "wrong count of numbers";
}

// POST /light?at=X,Y: one source of the room
static const char* LightChangeOne(const char* query) {
    char text[16];
    int left = g_Tilemap.left & 63, top = g_Tilemap.top & 63;
    int x, y, n = 0;
    const char* why;
    long v;
    Word(query, "at", text, sizeof(text));
    if (text[strspn(text, "0123456789,")] ||
        sscanf(text, "%d,%d%n", &x, &y, &n) != 2 || !n || text[n] || x < 0 ||
        x > 0x7FFF || y < 0 || y > 0x7FFF) {
        return "bad place";
    }
    if (Arg(query, "reset", 0)) {
        LightTune_ResetOne(g_StageId, left, top, x, y);
    } else {
        why = LightNumbers(query, &v, 1);
        if (!why) {
            why = LightTune_SetOne(g_StageId, left, top, x, y, v);
        }
        if (why) {
            return why;
        }
    }
    return Arg(query, "save", 0) ? LightTune_Save() : NULL;
}

// POST /light: returns NULL or the error
static const char* LightChange(const char* query) {
    char scope[8], what[16];
    int left = g_Tilemap.left & 63, top = g_Tilemap.top & 63;
    int off = Arg(query, "off", -1), s, w;
    const char* why = NULL;
    long v[5];
    if (off >= 0) {
        g_LightTuneOff = off != 0;
        return NULL;
    }
    if (query && (!strncmp(query, "at=", 3) || strstr(query, "&at="))) {
        return LightChangeOne(query);
    }
    Word(query, "scope", scope, sizeof(scope));
    Word(query, "what", what, sizeof(what));
    for (s = 0; s < TUNE_SCOPES && strcmp(scope, s_lightScopes[s]); s++) {
    }
    w = LightTune_What(what);
    if (s == TUNE_SCOPES) {
        return "unknown scope";
    }
    if (w < 0) {
        return "unknown name";
    }
    if (s == TUNE_SAVE && !LightSaveRoom()) {
        return "not a save room";
    }
    if ((w == TUNE_LOOK || w >= TUNE_DARK) && s != TUNE_ALL) {
        return "this one is for the whole game";
    }
    if (Arg(query, "reset", 0)) {
        LightTune_Reset(s, g_StageId, left, top, w);
    } else {
        why = LightNumbers(query, v, LightTune_Count(w));
        if (why) {
            return why;
        }
        why = LightTune_Set(s, g_StageId, left, top, w, v);
    }
    if (!why && Arg(query, "save", 0)) {
        why = LightTune_Save();
    }
    return why;
}

static bool Route(int fd, const char* method, char* path, char* query,
                  char* body, int len);

static bool Handle(int fd) {
    static char req[MAX_HEAD + 1];
    char method[8], path[256], *body, *query, *p;
    int n = 0, k, len = 0;
    bool transferred;
    struct timeval rtv = {0, 20000}, stv = {0, 300000};

    req[0] = 0;
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) & ~O_NONBLOCK);
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &rtv, sizeof(rtv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &stv, sizeof(stv));
    // Editor_OnFrame calls this only when the request has arrived, so the
    // 20 ms read timeout covers only a request that comes in parts.
    // ponytail: the 0.3 s send timeout stays: room.bin and gfx.bin (0.6 MB)
    // may wait for a slow Wi-Fi client after a click on the page; the small
    // /state replies fit the socket buffer. A thread if that ever matters.
    while (n < MAX_HEAD && !strstr(req, "\r\n\r\n")) {
        k = recv(fd, req + n, MAX_HEAD - n, 0);
        if (k <= 0) {
            return false;
        }
        n += k;
        req[n] = 0;
    }
    body = strstr(req, "\r\n\r\n");
    if (!body || sscanf(req, "%7s %255s", method, path) != 2) {
        return false;
    }
    body += 4;
    p = strstr(req, "Content-Length:");
    if (!p) {
        p = strstr(req, "content-length:");
    }
    if (p && p < body) {
        len = atoi(p + 15);
    }
    if (len < 0 || len > MAX_BODY) {
        Reply(fd, 400, "text/plain", "body too large", 14);
        return false;
    }
    if (len > 0) {
        k = n - (int)(body - req); // body bytes already read
        p = malloc(len + 1);
        memcpy(p, body, k < len ? k : len);
        while (k < len) {
            n = recv(fd, p + k, len - k, 0);
            if (n <= 0) {
                free(p);
                return false;
            }
            k += n;
        }
        body = p;
    } else {
        body = NULL;
    }
    query = strchr(path, '?');
    if (query) {
        *query++ = 0;
    }

    s_len = 0;
    transferred = Route(fd, method, path, query, body, len);
    if (body) {
        free(body);
    }
    return transferred;
}

// One request, already read: the socket server and the browser build
// (Web_Request) both end here.
static bool Route(int fd, const char* method, char* path, char* query,
                  char* body, int len) {
    char* p;
    int k, code = 200;
    const char* why;
    bool transferred = false;

    if (!strcmp(path, "/") || !strcmp(path, "/index.html")) {
        Page(fd, "index.html", "text/html; charset=utf-8");
    } else if (!strcmp(method, "GET") && !strcmp(path, "/ring")) {
        Page(fd, "ring.html", "text/html; charset=utf-8");
    } else if (!strcmp(method, "GET") && !strcmp(path, "/ring_decode.js")) {
        Page(fd, "ring_decode.js", "text/javascript");
    } else if (!strcmp(method, "GET") && !strcmp(path, "/shots")) {
        Page(fd, "shots.html", "text/html; charset=utf-8");
    } else if (!strcmp(method, "GET") && !strcmp(path, "/shots.json")) {
        ShotsJson();
        ReplyOut(fd, 200, "application/json");
    } else if (!strcmp(method, "GET") && !strcmp(path, "/shots/latest")) {
        transferred = ShotLatest(fd);
    } else if (!strcmp(method, "GET") && !strncmp(path, "/shots/a/", 9)) {
        char file[160];
        if (AlbumPath(path + 9, file, sizeof(file))) {
            transferred = StreamPath(fd, file, "image/jpeg");
        } else {
            Reply(fd, 404, "text/plain", "not found", 9);
        }
    } else if (!strcmp(method, "GET") && !strcmp(path, "/layers")) {
        Page(fd, "layers.html", "text/html; charset=utf-8");
    } else if (!strcmp(path, "/layers.json") ||
               (!strcmp(path, "/layers") && !strcmp(method, "POST"))) {
        if (!strcmp(method, "POST")) { // hide=<mask>&ent=<id>&params=<p>
            g_PcLayerHide = (u32)Arg(query, "hide", (int)g_PcLayerHide);
            g_PcEntityHideId = Arg(query, "ent", g_PcEntityHideId);
            g_PcEntityHideParams = Arg(query, "params", g_PcEntityHideParams);
            fprintf(stderr, "[editor] layers: hide 0x%x entity %d params %d\n",
                    g_PcLayerHide, g_PcEntityHideId, g_PcEntityHideParams);
        }
        Layers();
        ReplyOut(fd, 200, "application/json");
    } else if (!strcmp(method, "GET") && !strcmp(path, "/light")) {
        Page(fd, "light.html", "text/html; charset=utf-8");
    } else if (!strcmp(method, "GET") && !strcmp(path, "/light.txt")) {
        why = LightTune_Text();
        Reply(fd, 200, "text/plain; charset=utf-8", why, strlen(why));
    } else if (!strcmp(method, "GET") && !strcmp(path, "/light/frame")) {
        LightPage_Want(); // for the next request
        if (!Busy(fd)) {
            void* mem = LightPage_Take(&k);
            if (mem) {
                transferred =
                    StreamMem(fd, mem, k, "application/octet-stream");
            } else {
                Reply(fd, 503, "text/plain", "no picture yet", 14);
            }
        }
    } else if (!strcmp(method, "GET") &&
               (!strcmp(path, "/light/castle_1.png") ||
                !strcmp(path, "/light/castle_2.png"))) {
        if (!Busy(fd)) {
            size_t size = 0;
            void* mem = CastleView_File(path + 7, &size); // past "/light/"
            if (mem) {
                transferred = StreamMem(fd, mem, (int)size, "image/png");
            } else {
                Reply(fd, 404, "text/plain", "not found", 9);
            }
        }
    } else if ((!strcmp(path, "/light.json") && !strcmp(method, "GET")) ||
               (!strcmp(path, "/light") && !strcmp(method, "POST"))) {
        why = !strcmp(method, "POST") ? LightChange(query) : NULL;
        LightJson(why);
        ReplyOut(fd, why ? 409 : 200, "application/json");
    } else if (!strcmp(method, "GET") && !strcmp(path, "/recordings")) {
        RecordingsList(fd);
    } else if (!strcmp(method, "GET") && !strncmp(path, "/recordings/", 12)) {
        transferred = RecordingServe(fd, path + 12);
    } else if (!strcmp(method, "GET") && !strcmp(path, "/perf")) {
        // a running transfer may read the log: the write would fail
        if (SDL_GetAtomicInt(&s_recording_state) == RECORDING_IDLE) {
            PerfLog_Flush();
        }
        transferred =
            StreamPath(fd, "logs/perf.log", "text/plain; charset=utf-8");
    } else if (!strcmp(method, "GET") && !strcmp(path, "/bench")) {
        // bench.c writes one report per mode: the asked or the newest one
        static const char* const modes[] = {"handheld", "docked", "pc",
                                            "handheld_1080"};
        char file[40] = "", name[40];
        struct stat st;
        time_t newest = 0;
        for (k = 0; k < LEN(modes); k++) {
            snprintf(name, sizeof(name), "logs/bench_%s.txt", modes[k]);
            if ((!query || !strcmp(query, modes[k])) && !stat(name, &st) &&
                st.st_mtime >= newest) {
                newest = st.st_mtime;
                strcpy(file, name);
            }
        }
        transferred = StreamPath(fd, file, "text/plain; charset=utf-8");
    } else if (!strcmp(path, "/state")) {
        State();
        ReplyOut(fd, 200, "application/json");
    } else if (!strcmp(path, "/castle.json")) {
        Castle();
        ReplyOut(fd, 200, "application/json");
    } else if (!strcmp(path, "/room.bin")) {
        Room();
        ReplyOut(fd, 200, "application/octet-stream");
    } else if (!strcmp(path, "/native.bin")) {
        if (Native()) {
            ReplyOut(fd, 200, "application/octet-stream");
        } else {
            Reply(fd, 404, "text/plain", "no native planes", 16);
        }
    } else if (!strcmp(path, "/gfx.bin")) {
        // the VRAM copy of the stage tiles, then all palettes (g_Clut)
        Put(g_TileVram, sizeof(u16) * 512 * 512);
        Put(g_Clut, sizeof(u16) * 0x3000);
        ReplyOut(fd, 200, "application/octet-stream");
    } else if (!strcmp(path, "/patch") && !strcmp(method, "GET")) {
        why = Apron_Text();
        Reply(fd, 200, "text/plain; charset=utf-8", why, strlen(why));
    } else if (!strcmp(path, "/patch") && !strcmp(method, "POST")) {
        why = Apron_Save(body ? body : "", len);
        Putf("{\"ok\":%s,\"error\":", why ? "false" : "true");
        PutJsonString(why ? why : "");
        Put("}", 1);
        ReplyOut(fd, why ? 409 : 200, "application/json");
    } else if (!strcmp(path, "/warp") && !strcmp(method, "POST")) {
        why = Cheat_Warp(Arg(query, "stage", -1), Arg(query, "room", -1),
                         Arg(query, "cx", -1), Arg(query, "cy", -1));
        Putf("{\"ok\":%s,\"error\":", why ? "false" : "true");
        PutJsonString(why ? why : "");
        Put("}", 1);
        ReplyOut(fd, why ? 409 : 200, "application/json");
    } else if (!strcmp(path, "/apply_character") && !strcmp(method, "POST")) {
        why = Cheat_ApplyCharacter(); // the menu row APPLY NOW
        Putf("{\"ok\":%s,\"error\":", why ? "false" : "true");
        PutJsonString(why ? why : "");
        Put("}", 1);
        ReplyOut(fd, why ? 409 : 200, "application/json");
    } else if (!strcmp(path, "/cheat") && !strcmp(method, "POST")) {
        char name[24] = "";
        code = 400;
        if (query && (p = strstr(query, "name="))) {
            sscanf(p + 5, "%23[a-z_]", name);
        }
        for (k = 0; k < LEN(s_Cheats); k++) {
            if (!strcmp(name, s_Cheats[k].name)) {
                int v = Arg(query, "on", 1);
                if (!s_Cheats[k].max) {
                    v = Cheat_CharacterNext(v, 0);
                } else if (s_Cheats[k].max == 1) {
                    v = v != 0;
                } else {
                    v = v < 0 ? 0 : v > s_Cheats[k].max ? s_Cheats[k].max : v;
                }
                *s_Cheats[k].var = v;
                if (s_Cheats[k].max) {
                    PortIni_Save();
                }
                fprintf(stderr, "[cheat] editor: %s %d\n", name, v);
                code = 200;
            }
        }
        State();
        ReplyOut(fd, code, "application/json");
    } else if (!strcmp(path, "/candle") && !strcmp(method, "POST")) {
        // tests: a candle of the room moves next to the player and drops
        // this item (e_breakable.h, e_collect.h)
        Entity* e = NULL;
        int item = Arg(query, "item", -1), slot = Arg(query, "slot", -1);
        // slot=N moves that entity (an enemy) instead, items unchanged
        if (slot >= STAGE_ENTITY_START && slot < TOTAL_ENTITY_COUNT &&
            g_Entities[slot].entityId) {
            e = &g_Entities[slot];
            item = 0;
        }
        for (k = STAGE_ENTITY_START; k < TOTAL_ENTITY_COUNT && !e; k++) {
            if (g_Entities[k].entityId == 1 && g_Entities[k].step) {
                e = &g_Entities[k]; // E_BREAKABLE in every stage
            }
        }
        code = 409;
        if (e && item >= 0 && item < 0x80) {
            if (item) {
                e->params = (e->params & 0xF000) | item;
            }
            e->posX.i.hi = PLAYER.posX.i.hi + Arg(query, "dx", 24);
            e->posY.i.hi = PLAYER.posY.i.hi;
            g_Status.relics[RELIC_CUBE_OF_ZOE] |=
                RELIC_FLAG_FOUND | RELIC_FLAG_ACTIVE;
            code = 200;
        }
        fprintf(stderr, "[cheat] editor: candle item %d: %s\n", item,
                e ? "moved" : "none");
        State();
        ReplyOut(fd, code, "application/json");
    } else if (!strcmp(path, "/relic") && !strcmp(method, "POST")) {
        // tests: set one relic byte (RELIC_FLAG_FOUND 1, RELIC_FLAG_ACTIVE 2)
        k = Arg(query, "id", -1);
        code = k >= 0 && k < LEN(g_Status.relics) ? 200 : 400;
        if (code == 200) {
            g_Status.relics[k] = Arg(query, "v", 0);
        }
        State();
        ReplyOut(fd, code, "application/json");
    } else if (!strcmp(path, "/sub") && !strcmp(method, "POST")) {
        // tests: set the sub-weapon (Maria: 1 dagger, 3 holy water ... 9)
        // and, with mp=, the magic points
        g_Status.subWeapon = Arg(query, "id", 0);
        g_Status.mp = Arg(query, "mp", g_Status.mp); // and the magic points
        g_Status.hp = Arg(query, "hp", g_Status.hp); // and the hit points
        g_Status.hearts = Arg(query, "hearts", g_Status.hearts);
        State();
        ReplyOut(fd, 200, "application/json");
    } else if (!strcmp(path, "/pad") && !strcmp(method, "POST")) {
        Putf("{\"queued\":%d}", PadQueue(query));
        ReplyOut(fd, 200, "application/json");
    } else if (!strcmp(path, "/ents")) {
        // tests: the live entities (slot, id, screen x y, hp, hitbox, step,
        // params, enemy id, hitbox x y w h, facing left)
        Put("[", 1);
        for (k = 0, code = 0; k < TOTAL_ENTITY_COUNT; k++) {
            Entity* e = &g_Entities[k];
            if (e->entityId) {
                Putf("%s[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d]",
                     code++ ? "," : "", k, e->entityId, e->posX.i.hi,
                     e->posY.i.hi, e->hitPoints, e->hitboxState, e->step,
                     e->params, e->enemyId, e->hitboxOffX, e->hitboxOffY,
                     e->hitboxWidth, e->hitboxHeight, e->facingLeft);
            }
        }
        Put("]", 1);
        ReplyOut(fd, 200, "application/json");
    } else if (!strcmp(path, "/hp") && !strcmp(method, "POST")) {
        // tests: set the hit points of one entity (a boss to its next form)
        k = Arg(query, "slot", -1);
        code = k >= 0 && k < TOTAL_ENTITY_COUNT && g_Entities[k].entityId
                   ? 200
                   : 400;
        if (code == 200) {
            g_Entities[k].hitPoints = Arg(query, "v", 1);
            if (g_Entities[k].hitPoints <= 0) { // v=0: killed, as by a hit
                g_Entities[k].flags |= FLAG_DEAD;
            }
        }
        State();
        ReplyOut(fd, code, "application/json");
    } else if (!strcmp(path, "/castleflag") && !strcmp(method, "POST")) {
        // tests: g_CastleFlags[i] = v (the warp rooms: i 208, bits 0..5)
        int i = Arg(query, "i", -1);
        if (i >= 0 && i < LEN(g_CastleFlags)) {
            g_CastleFlags[i] = Arg(query, "v", 0);
        }
        State();
        ReplyOut(fd, 200, "application/json");
    } else if (!strcmp(path, "/gain") && !strcmp(method, "POST")) {
        // tests: a pick-up as the game does it: t 0x8000 life max up, 0x4000
        // heart max up, 0x2000 relic; or exp=N: set the experience (level up)
        extern s32 func_800FE044(s32 amount, s32 type);
        int e = Arg(query, "exp", -1);
        if (e >= 0) {
            g_Status.exp = e;
        } else if (Arg(query, "t", 0x8000) != 0x2000 ||
                   (Arg(query, "a", 1) >= 0 &&
                    Arg(query, "a", 1) < LEN(g_Status.relics))) {
            func_800FE044(Arg(query, "a", 1), Arg(query, "t", 0x8000));
        }
        State();
        ReplyOut(fd, 200, "application/json");
    } else if (!strcmp(path, "/stick") && !strcmp(method, "POST")) {
        // tests: a virtual gamepad; its left stick x, y, right stick rx, ry
        static SDL_Joystick* vj;
        if (!vj) {
            SDL_VirtualJoystickDesc d;
            SDL_INIT_INTERFACE(&d);
            d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
            d.naxes = SDL_GAMEPAD_AXIS_COUNT;
            d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
            d.name = "test pad";
            k = SDL_AttachVirtualJoystick(&d);
            vj = k ? SDL_OpenJoystick(k) : NULL;
        }
        code = vj ? 200 : 500;
        if (vj) {
            SDL_SetJoystickVirtualAxis(vj, SDL_GAMEPAD_AXIS_LEFTX,
                                       Arg(query, "x", 0));
            SDL_SetJoystickVirtualAxis(vj, SDL_GAMEPAD_AXIS_LEFTY,
                                       Arg(query, "y", 0));
            SDL_SetJoystickVirtualAxis(vj, SDL_GAMEPAD_AXIS_RIGHTX,
                                       Arg(query, "rx", 0));
            SDL_SetJoystickVirtualAxis(vj, SDL_GAMEPAD_AXIS_RIGHTY,
                                       Arg(query, "ry", 0));
        }
        State();
        ReplyOut(fd, code, "application/json");
    } else if (!strcmp(path, "/vram") && !strcmp(method, "GET")) {
        // tests: the 16 bit words of a VRAM rect (x, y, w, h in words)
        static u16 buf[1024 * 512];
        RECT r = {Arg(query, "x", 0), Arg(query, "y", 0), Arg(query, "w", 1),
                  Arg(query, "h", 1)};
        if (r.w > 0 && r.h > 0 && r.w * r.h <= LEN(buf)) {
            StoreImage(&r, (u_long*)buf);
            DrawSync(0);
            Put(buf, r.w * r.h * 2);
        }
        ReplyOut(fd, 200, "application/octet-stream");
    } else if (!strcmp(path, "/c40") && !strcmp(method, "POST")) {
        // tests: set D_80097C40 (Alucard's Muramasa counter, Maria's slot)
        g_Status.D_80097C40 = Arg(query, "v", 0);
        State();
        ReplyOut(fd, 200, "application/json");
    } else if (!strcmp(path, "/equip") && !strcmp(method, "POST")) {
        // tests: the same load as a menu close (src/dra/menu.c)
        int hand = Arg(query, "hand", 0), item = Arg(query, "item", -1);
        code = 400;
        if ((hand == 0 || hand == 1) && item >= 0 &&
            item < LEN(g_Status.equipHandCount) && g_GameState == Game_Play) {
            code = Cheat_Equip(hand, item) ? 200 : 409;
            fprintf(stderr, "[cheat] editor: equip hand %d item %d\n", hand,
                    item);
        }
        State();
        ReplyOut(fd, code, "application/json");
    } else if (!strcmp(path, "/save") && !strcmp(method, "POST")) {
        // tests: write the save of the loaded slot, as the save coffin does
        // (src/dra/62DEC.c steps 4-5)
        void MakeMemcardPath(char* dstSaveName, s32 block);
        void StoreSaveData(SaveData* save, s32 block, s32 cardIcon);
        s32 MemcardWriteFile(s32 nPort, s32 nCard, const char* name,
                             void* data, s32 flags, bool create);
        s32 MemcardClose(s32 nPort);
        int MemcardDetectSave(s32 nPort, u8* expectedSaveName, s32 block);
        char name[32];
        int slot = Arg(query, "slot", D_8006C378), wr = -9, cl = 0;
        int origin = -1;
        code = 409;
        if (g_GameState == Game_Play && slot >= 0 && slot < 15 &&
            Cheat_Used()) { // as the coffin: never over a clean file
            slot = CheatSave_Slot(
                D_80097924, MEMCARD_ID, slot, g_Status.saveName,
                g_CheatSaveChar >= 0 ? g_CheatSaveChar : g_PlayableCharacter,
                1, &origin);
        }
        if (g_GameState == Game_Play && slot >= 0 && slot < 15) {
            MakeMemcardPath(name, slot);
            StoreSaveData((SaveData*)g_Pix, slot, 0);
            CheatSave_Set(g_Pix, Cheat_Used(), origin);
            wr = MemcardWriteFile(D_80097924, 0, name, g_Pix, 1,
                                  MemcardDetectSave(D_80097924, name, 0) != 1);
            for (k = 0; !wr && k < 100 && !(cl = MemcardClose(D_80097924));
                 k++) {
            }
            code = !wr && cl == 1 ? 200 : 500;
        }
        Putf("{\"slot\":%d,\"port\":%d,\"write\":%d,\"close\":%d}", slot,
             D_80097924, wr, cl);
        ReplyOut(fd, code, "application/json");
    } else {
        Reply(fd, 404, "text/plain", "not found", 9);
    }
    return transferred;
}

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
// url: path and query. Returns the HTTP status; the body stays valid until
// the next request.
EMSCRIPTEN_KEEPALIVE int Web_Request(const char* method, const char* url,
                                     const char* body, int len) {
    char *path = strdup(url), *query; // a long query (pad sequences) is whole
    s_len = 0;
    s_webCode = 404;
    s_webLen = 0;
    s_webType = "text/plain";
    if (!path) {
        s_webCode = 500;
        return s_webCode;
    }
    query = strchr(path, '?');
    if (query) {
        *query++ = 0;
    }
    Route(-1, method, path, query, (char*)body, len);
    free(path);
    return s_webCode;
}
EMSCRIPTEN_KEEPALIVE const void* Web_ReplyBody(void) { return s_webBody; }
EMSCRIPTEN_KEEPALIVE int Web_ReplyLen(void) { return s_webLen; }
EMSCRIPTEN_KEEPALIVE const char* Web_ReplyType(void) { return s_webType; }
#endif

// The address line of the port menu: the URL, "NO NETWORK" or the error.
static char s_status[40];

#ifdef __SWITCH__
int SwitchNx_NetInit(void);
int SwitchNx_HostIp(char* ip, int size);
#else
#include <ifaddrs.h>
#include <net/if.h>
// the first IPv4 address of an interface that is up and not loopback
static int HostIp(char* ip, int size) {
    struct ifaddrs *list, *i;
    int ok = -1;
    if (getifaddrs(&list) != 0) {
        return -1;
    }
    for (i = list; i && ok; i = i->ifa_next) {
        if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET &&
            (i->ifa_flags & IFF_UP) && !(i->ifa_flags & IFF_LOOPBACK)) {
            snprintf(ip, size, "%s",
                     inet_ntoa(((struct sockaddr_in*)i->ifa_addr)->sin_addr));
            ok = 0;
        }
    }
    freeifaddrs(list);
    return ok;
}
#endif

// the console's or the PC's IPv4 address, -1 without a network (also for
// the FTP server's line, ftp_server.c)
int Net_HostIp(char* ip, int size) {
#ifdef __SWITCH__
    return SwitchNx_HostIp(ip, size);
#else
    return HostIp(ip, size);
#endif
}

static bool RefreshAddress(void) {
    char ip[16]; // IPv4
    int r = Net_HostIp(ip, sizeof(ip));
    if (r) {
        snprintf(s_status, sizeof(s_status), "NO NETWORK");
    } else {
        snprintf(s_status, sizeof(s_status), "HTTP://%s:%d/", ip, PORT);
    }
    return r == 0;
}

// The address to open on the PC. The port menu calls it when it opens.
void Editor_RefreshAddress(void) {
    if (s_listen >= 0) {
        RefreshAddress();
    }
    Ftp_RefreshAddress();
}

// NULL while the server is off.
const char* Editor_Status(void) {
    if (!g_EditorOn) {
        return NULL;
    }
    return s_status[0] ? s_status : "STARTING";
}

static bool Start(void) {
    struct sockaddr_in a;
    int one = 1;

#ifdef __SWITCH__
    if (SwitchNx_NetInit() != 0) {
        snprintf(s_status, sizeof(s_status), "NO NETWORK (SOCKETS)");
        s_failed = 1;
        return false;
    }
#else
    signal(SIGPIPE, SIG_IGN); // a closed browser tab must not end the game
#endif
    s_listen = socket(AF_INET, SOCK_STREAM, 0);
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(PORT);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    setsockopt(s_listen, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    if (s_listen < 0 || bind(s_listen, (struct sockaddr*)&a, sizeof(a)) < 0 ||
#ifdef __SWITCH__
        fcntl(s_listen, F_SETFL, O_NONBLOCK) < 0 ||
#endif
        listen(s_listen, 4) < 0) {
        fprintf(stderr, "[editor] port %d: %s\n", PORT, strerror(errno));
        if (s_listen >= 0) {
            close(s_listen);
        }
        s_listen = -1;
        snprintf(s_status, sizeof(s_status), "PORT %d IN USE", PORT);
        s_failed = 1;
        return false;
    }
#ifndef __SWITCH__
    fcntl(s_listen, F_SETFL, fcntl(s_listen, F_GETFL, 0) | O_NONBLOCK);
#endif
    SDL_SetAtomicInt(&s_stop, 0);
    s_watcher = SDL_CreateThread(Watcher, "editor-watch", NULL);
    if (!s_watcher) {
        close(s_listen);
        s_listen = -1;
        snprintf(s_status, sizeof(s_status), "NO THREAD");
        s_failed = 1;
        return false;
    }
    bool ready = RefreshAddress();
    fprintf(stderr, "[editor] listening port %d: %s\n", PORT, s_status);
    return ready;
}

#ifdef __SWITCH__
static void RetryResume(void) {
    Uint64 now = SDL_GetTicks();
    if (now < s_resumeAt) {
        return;
    }
    s_resumeAt = now + RESUME_INTERVAL_MS;
    s_resumeAttempts--;
    s_failed = 0;
    // A listener bound to any address can already accept when Wi-Fi returns.
    if (s_listen < 0 ? Start() : RefreshAddress()) {
        s_resumeAttempts = 0;
        fprintf(stderr, "[editor] resumed: %s\n", s_status);
    } else if (s_resumeAttempts == 0) {
        fprintf(stderr, "[editor] resume retries exhausted: %s\n", s_status);
    }
}
#endif

// Called on every vsync. The port menu switches g_EditorOn live: off closes
// the port, on opens it again.
void Editor_OnFrame(void) {
    static int boot = 180; // a start from sotn.ini waits 3 s: no boot delay
    int fd;
#ifdef __SWITCH__
    if (!SwitchNx_EditorForeground()) {
        return;
    }
    if (s_resumePending) {
        // The worker must close its own socket before libnx tears down BSD.
        if (SDL_GetAtomicInt(&s_recording_state) != RECORDING_IDLE) {
            return;
        }
        SwitchNx_NetExit();
        s_resumePending = false;
        s_failed = 0;
        s_status[0] = 0;
        s_resumeAttempts = g_EditorOn ? RESUME_ATTEMPTS : 0;
        s_resumeAt = 0;
    }
#endif
    LayersFrame(g_EditorOn);
    if (boot > 0) {
        boot--;
        return;
    }
    // here, after a resume closed the BSD client (Switch), not before it
    PERF_PART(PERF_SUB_FTP, Ftp_OnFrame());
    if (!g_EditorOn) {
#ifdef __SWITCH__
        s_resumeAttempts = 0;
#endif
        CancelRecording();
        if (CloseSockets()) {
            fprintf(stderr, "[editor] stopped\n");
        }
        s_failed = 0; // the next switch on tries again
        s_status[0] = 0;
        return;
    }
#ifdef __SWITCH__
    if (s_resumeAttempts > 0) {
        RetryResume();
        if (s_listen < 0) {
            return;
        }
    }
#endif
    if (s_failed) {
        return;
    }
    if (s_listen < 0) {
        Start();
        return;
    }
    if (SDL_GetAtomicInt(&s_recording_state) == RECORDING_ACTIVE) {
        RecordingWake();
    }
    // no socket call here without a request: the watcher does the waiting.
    // Handle stays on this thread, it reads the game state.
    fd = SDL_GetAtomicInt(&s_ready);
    if (fd >= 0) {
        SDL_SetAtomicInt(&s_ready, SLOT_BUSY);
        if (!Handle(fd)) {
            close(fd);
        }
        SDL_SetAtomicInt(&s_ready, SLOT_FREE);
    }
}
#endif
