// SPDX-License-Identifier: AGPL-3.0-or-later
// The translated languages (tools/lang, formats in tools/lang/FORMAT.md).
// sotn.ini `language = uk` or `es` turns one on; the language is fixed at
// boot. The Ukrainian pack g_LangPackUk is built into the program by CMake;
// the Spanish one is the files of lang/es/ in the working directory (on the
// Switch /switch/sotn-native/lang/es/), made by `SOTN_LANG=es sotn_lang.py
// pack`. With an empty, missing or cut short pack the game stays English.
// Under en only the serif Latin cells of the pause menu
// (tools/lang/serif_latin.py: letters, digits, marks and the stat arrows
// MENU_CELL_UP, MENU_CELL_DOWN) come from the built-in pack.
#include <game.h>
#include "elements.h"
#include "ini_keys.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../dra/dra.h"

extern const unsigned int g_LangPackUkSize;
extern const unsigned char g_LangPackUk[];
extern const char* g_MenuStr[];
extern const char* D_800A2D48[];
extern int g_MariaBoss; // the ini key maria_boss
extern int g_HdTextures;
int g_HdEsFiles; // Spanish HD pictures that main.c added
void Lang_SetStatusLabels(const char* glyphs, const char* att, const char* def);

int g_Lang;     // PCLANG_EN, PCLANG_UK or PCLANG_ES: the language of this run
int g_LangNext = INI_DEFAULT_language; // the sotn.ini value, used at the next boot
static int pack_lang; // the pack Lang_File reads: PCLANG_ES the files, else uk

enum {
    T_MENU,
    T_EQUIP_NAME,
    T_EQUIP_DESC,
    T_ACC_NAME,
    T_ACC_DESC,
    T_ENEMY,
    T_SPELL_NAME,
    T_SPELL_DESC,
    T_RELIC_NAME,
    T_RELIC_DESC,
    T_HELP,
    T_STATUS,
    T_SEL_AREA,
    T_ACTOR,
    T_BESTIARY,
    T_OTHER_CELL,
    T_OTHER_SJIS,
    T_ZONE, // the area names: the teleport list of the port menu (Lang_Zone)
    T_PORT
};
#define NO_INDEX 0xFFFF

typedef struct {
    u16 table, index;
    u32 hash;
    const char* text; // the pack bytes + two zero bytes
} LangEntry;

static LangEntry* entries;
static int n_entries;
static const u8* font8;  // n x {u8 code; u8 rows[8][4]}
static int n_font8;
static const u8* glyphs; // n x {u16 code, flags; u8 rows[30]}
static int n_glyphs;
static const u8* dfont[256]; // the dialogue font: 8x11 cells, 4 bytes a row
static int n_dfont;
static const u8* mfont[256]; // the pause menu's serif cells by 8x8 cell code
static u16 msjis[256]; // the 12x16 font code of an mfont cell (bytes 2, 3)
static int n_mfont;
typedef struct {
    RECT rect;
    u32 first, whole, hits;
    u16* texels;
    const char* name; // in the pack, after its length byte
} Art;
static Art* art; // art.bin records with a stock hash (as many as the file has)
static int n_art;
static Art gothic; // art.bin "gothic": the drawn gothic letters (no stock hash)

static u32 Rd32(const u8* p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
static u16 Rd16(const u8* p) { return p[0] | p[1] << 8; }

// A file of a pack on disk (lang/es/, lang/en/), read once and kept: the callers
// keep pointers into it.
#define ES_DIR "lang/es/"
// The English PSP cutscene text: Data Maker makes it from the player's PSP disc.
#define EN_DIR "lang/en/"
#define EN_PSP_TABLE "script_psp_en.bin"
#define ES_MAX_SIZE 0x100000
static const u8* DiskFile(const char* dir, const char* name, u32* len) {
    static struct {
        char path[40];
        u8* data;
        u32 len;
    } files[32];
    static int n_files;
    char path[64];
    FILE* f;
    long size;
    u8* data = NULL;
    int i;
    snprintf(path, sizeof(path), "%s%s", dir, name);
    for (i = 0; i < n_files; i++) {
        if (!strcmp(files[i].path, path)) {
            *len = files[i].len;
            return files[i].data;
        }
    }
    if (n_files >= LEN(files) || strlen(path) >= sizeof(files[0].path)) {
        return NULL;
    }
    f = fopen(path, "rb");
    size = 0;
    if (f) {
        if (!fseek(f, 0, SEEK_END) && (size = ftell(f)) > 0 &&
            size <= ES_MAX_SIZE && !fseek(f, 0, SEEK_SET)) {
            data = malloc(size);
            if (data && fread(data, 1, size, f) != (size_t)size) {
                free(data);
                data = NULL;
            }
        }
        fclose(f);
    }
    if (!data) {
        fprintf(stderr, "[lang] no %s\n", path);
        size = 0;
    }
    strcpy(files[n_files].path, path);
    files[n_files].data = data;
    files[n_files].len = size;
    n_files++;
    *len = size;
    return data;
}

const u8* Lang_File(const char* name, u32* len) {
    const u8* p = g_LangPackUk;
    u32 i, n;
    if (pack_lang == PCLANG_ES) {
        return DiskFile(ES_DIR, name, len);
    }
    // the player's own disc first; a build from source also has it inside
    if (!strcmp(name, EN_PSP_TABLE) && (p = DiskFile(EN_DIR, name, len))) {
        return p;
    }
    p = g_LangPackUk;
    if (g_LangPackUkSize < 12 || memcmp(p, "SOTNPACK", 8)) {
        return NULL;
    }
    n = Rd32(p + 8);
    for (i = 0; i < n; i++) {
        const u8* e = p + 12 + i * 24;
        if (!strncmp((const char*)e, name, 16)) {
            *len = Rd32(e + 20);
            return p + Rd32(e + 16);
        }
    }
    return NULL;
}

// The files of fixed-size records: magic[8], u32 count, the records.
#define FONT8_REC 33 // u8 code, 8 rows of 4 bytes
#define CELL_REC 48  // u8 code, flags, u16 sjis, 11 rows of 4 bytes
#define GLYPH_REC 34 // u16 code, flags, 30 bytes of rows
#define POPUP_REC 12 // a GuardTextControl (src/dra/7879C.c)
#define N_POPUPS 21

// a file that is there but does not hold what its header says
static void Damaged(const char* name) {
    fprintf(stderr, "[lang] %s: %s is damaged or cut short\n",
            pack_lang == PCLANG_ES ? "es" : "uk", name);
}

// The records of a file and their count, or NULL: not there, or not whole.
static const u8* Records(
    const char* name, const char* magic, u32 size, u32* n) {
    u32 len;
    const u8* p = Lang_File(name, &len);
    if (!p) {
        return NULL;
    }
    if (len < 12 || memcmp(p, magic, 8) || Rd32(p + 8) > (len - 12) / size) {
        Damaged(name);
        return NULL;
    }
    *n = Rd32(p + 8);
    return p + 12;
}

// text.bin, version 2: "SOTNLANG", u32 version, u32 n, n x 16-byte entries,
// the texts. NULL unless every entry and its text lie in the file.
static const u8* TextFile(u32* n) {
    u32 len, i, count, blob;
    const u8* p = Lang_File("text.bin", &len);
    if (!p) {
        return NULL;
    }
    if (len < 16 || memcmp(p, "SOTNLANG", 8) || Rd32(p + 8) != 2 ||
        (count = Rd32(p + 12)) > (len - 16) / 16) {
        Damaged("text.bin");
        return NULL;
    }
    blob = len - 16 - count * 16;
    for (i = 0; i < count; i++) {
        const u8* e = p + 16 + i * 16;
        u32 off = Rd32(e + 8), size = Rd16(e + 12);
        u16 index = Rd16(e + 14);
        if (off > blob || size > blob - off ||
            (Rd16(e) == T_MENU && index != NO_INDEX &&
             index >= LEN(g_MenuStr))) {
            Damaged("text.bin");
            return NULL;
        }
    }
    *n = count;
    return p;
}

// FNV-1a. Cell strings are hashed up to and with the 0xFF end mark,
// Shift-JIS strings up to the NUL.
static u32 Hash(const char* s, int cell) {
    u32 h = 0x811C9DC5;
    const u8* p = (const u8*)s;
    for (; cell ? 1 : *p != 0; p++) {
        h = (h ^ *p) * 0x01000193;
        if (cell && *p == 0xFF) {
            break;
        }
    }
    return h;
}

// entries are sorted by table, hash, index
static const char* Find(int table, u32 hash, int index) {
    int lo = 0, hi = n_entries;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        LangEntry* e = &entries[mid];
        if (e->table < table || (e->table == table && e->hash < hash)) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    for (; lo < n_entries && entries[lo].table == table && entries[lo].hash == hash; lo++) {
        if (entries[lo].index == index) {
            return entries[lo].text;
        }
    }
    return NULL;
}

static int n_swap, n_keep, keep_by[T_OTHER_SJIS + 1];

static void Swap(const char** p, int table, int cell) {
    const char* ua;
    if (!*p || !**p && !cell) {
        return;
    }
    ua = Find(table, Hash(*p, cell), NO_INDEX);
    if (ua) {
        *p = ua;
        n_swap++;
    } else {
        n_keep++;
        keep_by[table]++;
    }
}

// mfont.bin: the pause menu's serif cells; under en only the shared ones
// (byte 1 of a record = 1): the Latin letters, digits, marks, stat arrows
static void LoadMenuCells(bool sharedOnly) {
    u32 n, i;
    const u8* p = Records("mfont.bin", "SOTNMFN1", CELL_REC, &n);
    for (i = 0; p && i < n; i++, p += CELL_REC) {
        u8 c = p[0];
        if (!sharedOnly || (p[1] & 1)) {
            mfont[c] = p + 4;
            msjis[c] = sharedOnly ? 0 : p[2] << 8 | p[3];
            n_mfont++;
        }
    }
}

// art.bin: "SOTNART1", u32 n, n x {u16 x, y, w, h; u32 first, whole;
// u8 proven, name length; the name; w x h halfwords}. A record that does not
// fit the file or the 1024x512 VRAM ends the reading, as does a name over
// 127 bytes (its length is read back as a char).
#define ART_HEAD 18
static void LoadArt(void) {
    u32 len, i, n, left;
    const u8* p = Lang_File("art.bin", &len);
    if (!p) {
        return;
    }
    if (len < 12 || memcmp(p, "SOTNART1", 8)) {
        Damaged("art.bin");
        return;
    }
    n = Rd32(p + 8);
    p += 12;
    left = len - 12;
    // no fixed cap: a cap of 64 dropped the last records of the 0.8.156
    // pack (the game-over letters and the Now Loading logo)
    if (n > left / ART_HEAD) {
        Damaged("art.bin");
        return;
    }
    art = calloc(n, sizeof(Art));
    if (n && !art) {
        fprintf(stderr, "[lang] no memory for art.bin, no art\n");
        return;
    }
    for (i = 0; i < n; i++) {
        u32 x, y, w, h, nl, size;
        if (left < ART_HEAD) {
            Damaged("art.bin");
            return;
        }
        x = Rd16(p);
        y = Rd16(p + 2);
        w = Rd16(p + 4);
        h = Rd16(p + 6);
        nl = p[17];
        if (nl > 127 || !w || !h || x + w > 1024 || y + h > 512 ||
            nl + w * h * 2 > left - ART_HEAD) {
            Damaged("art.bin");
            return;
        }
        size = w * h * 2;
        // a stock hash proves the place on this run; the sheet records
        // are the 8x8 cells, which font8.bin already paints
        if (nl == 6 && !memcmp(p + ART_HEAD, "gothic", 6)) {
            gothic.rect.x = x;
            gothic.rect.y = y;
            gothic.rect.w = w;
            gothic.rect.h = h;
            gothic.texels = malloc(size);
            memcpy(gothic.texels, p + ART_HEAD + nl, size);
        }
        if (p[16] && Rd32(p + 12) &&
            !(nl >= 5 && !memcmp(p + ART_HEAD, "sheet", 5))) {
            Art* a = &art[n_art++];
            a->rect.x = x;
            a->rect.y = y;
            a->rect.w = w;
            a->rect.h = h;
            a->first = Rd32(p + 8);
            a->whole = Rd32(p + 12);
            a->name = (const char*)p + ART_HEAD;
            a->texels = malloc(size);
            memcpy(a->texels, p + ART_HEAD + nl, size);
        }
        p += ART_HEAD + nl + size;
        left -= ART_HEAD + nl + size;
    }
}

static bool LoadText(void) {
    u32 len, i, n;
    const u8* p = TextFile(&n);
    const u8* blob;
    if (!p) {
        return false;
    }
    n_entries = n;
    blob = p + 16 + n_entries * 16;
    entries = calloc(n_entries, sizeof(LangEntry));
    for (i = 0; i < (u32)n_entries; i++) {
        const u8* e = p + 16 + i * 16;
        u16 size = Rd16(e + 12);
        // 0 and 0xFF after the text: a text of a damaged pack without its own
        // end (0xFF cells, 0 Shift-JIS) stops there; strlen stays as it was
        char* s = calloc(size + 3, 1);
        memcpy(s, blob + Rd32(e + 8), size);
        s[size + 1] = (char)0xFF;
        entries[i].table = Rd16(e);
        entries[i].hash = Rd32(e + 4);
        entries[i].index = Rd16(e + 14);
        entries[i].text = s;
    }
    p = Records("font8.bin", "SOTNFNT8", FONT8_REC, &n);
    if (p) {
        font8 = p;
        n_font8 = n;
    }
    p = Records("dfont.bin", "SOTNDFN1", CELL_REC, &n);
    for (i = 0; p && i < n; i++, p += CELL_REC) {
        dfont[p[0]] = p + 4;
        n_dfont++;
    }
    LoadMenuCells(false);
    p = Records("bios.bin", "SOTNBIOS", GLYPH_REC, &n);
    if (p) {
        glyphs = p;
        n_glyphs = n;
    }
    LoadArt();
    return true;
}

// FNV-1a of h rows of w halfwords, stride halfwords apart
static u32 HashRows(const u8* p, int w, int h, int stride, u32 hash) {
    int x, y;
    for (y = 0; y < h; y++, p += stride * 2) {
        for (x = 0; x < w * 2; x++) {
            hash = (hash ^ p[x]) * 0x01000193;
        }
    }
    return hash;
}

int __real_LoadImage(RECT* rect, u_long* p);

// PSP Maria's HUD name plate lands on Richter's place with her own word. It is
// Richter's uk plate (the same ЖИТТЯ and counter) with МАРІЯ for РІХТЕР.
#define MARIA_PLATE_HASH 0xFB9BD115u // her stock rect
static void LoadMariaPlate(const Art* a) {
    static const char name[][25] = {
        "#...#..##..###..###..###",
        "##.##.#..#.#..#..#..#..#",
        "#.#.#.#..#.#..#..#..#..#",
        "#...#.####.###...#...###",
        "#...#.#..#.#.....#...#.#",
        "#...#.#..#.#....###.#..#",
    };
    static u8 plate[16 * 16 * 2]; // 64x16 texels, the left one in the low nibble
    int x, y;
    memcpy(plate, a->texels, sizeof(plate));
    for (y = 7; y < 13; y++) {
        for (x = 3; x < 39; x++) {
            const int col = x - 6;
            const int ink = col >= 0 && col < 24 && name[y - 7][col] == '#';
            u8* b = &plate[y * 32 + x / 2];
            *b = (*b & (x & 1 ? 0x0F : 0xF0)) | (ink ? 15 : 9) << (x & 1) * 4;
        }
    }
    __real_LoadImage((RECT*)&a->rect, (u_long*)plate);
}

// the uk "PAUSE PUSH START" plate (64x16 texels), NULL without it
const u8* Lang_PausePlate(void) {
    int i;
    for (i = 0; g_Lang == PCLANG_UK && i < n_art; i++) {
        if (art[i].rect.x == 720 && art[i].rect.y == 324) {
            return art[i].texels;
        }
    }
    return NULL;
}

// The pictures of the pack: after an upload that holds the stock pixels of an
// art.bin record at its VRAM place, upload the record over them.
int __real_LoadImage(RECT* rect, u_long* p);
int __wrap_LoadImage(RECT* rect, u_long* p) {
    int i, ret = __real_LoadImage(rect, p);
    for (i = 0; g_Lang && i < n_art; i++) {
        Art* a = &art[i];
        const u8* src;
        // The HD picture uses the stock VRAM hash; apply the 1x record only
        // without the Spanish HD pack. Both use the same Spanish artwork.
        if (g_Lang == PCLANG_ES && g_HdTextures && g_HdEsFiles &&
            a->name[-1] == 9 && !strncmp(a->name, "go_es_low", 9)) {
            continue;
        }
        if (a->rect.x < rect->x || a->rect.y < rect->y ||
            a->rect.x + a->rect.w > rect->x + rect->w ||
            a->rect.y + a->rect.h > rect->y + rect->h) {
            continue;
        }
        src = (const u8*)p +
              ((a->rect.y - rect->y) * rect->w + a->rect.x - rect->x) * 2;
        if (HashRows(src, a->rect.w, 1, rect->w, 0x811C9DC5) == a->first &&
            HashRows(src, a->rect.w, a->rect.h, rect->w, 0x811C9DC5) ==
                a->whole) {
            __real_LoadImage(&a->rect, (u_long*)a->texels);
            if (!a->hits++) {
                fprintf(stderr, "[lang] %s: picture %.*s placed\n",
                        g_Lang == PCLANG_ES ? "es" : "uk", a->name[-1], a->name);
            }
        } else if (a->rect.x == 720 && a->rect.y == 300 &&
                   a->rect.w == 16 && a->rect.h == 16 && // LoadMariaPlate size
                   HashRows(src, a->rect.w, a->rect.h, rect->w, 0x811C9DC5) ==
                       MARIA_PLATE_HASH) {
            LoadMariaPlate(a);
        }
    }
    return ret;
}

// Translated status popup words (src/dra/7879C.c): true when every popup_*
// record of art.bin was placed (at least one exists), so their table has its
// texels. Without them (no disc at pack time, another F_GAME) the English
// table stays.
int Lang_Popups(void) {
    int i, n = 0;
    for (i = 0; i < n_art; i++) {
        if (art[i].name[-1] >= 6 && !strncmp(art[i].name, "popup_", 6)) {
            if (!art[i].hits) {
                return 0;
            }
            n++;
        }
    }
    return n > 0;
}

// "АТК" and "ЗАХ" from the five glyphs func_800F98AC loads for the status
// page: А Т К З Х (Shift-JIS 8440 8453 844B 8448 8456).
static const char status_glyphs[] = "\x84\x40\x84\x53\x84\x4B\x84\x48\x84\x56";
// es "ATQ" and "DEF": A T Q D E F (8260 8273 8270 8263 8264 8265)
static const char status_glyphs_es[] =
    "\x82\x60\x82\x73\x82\x70\x82\x63\x82\x64\x82\x65";

// The files without which text or letters would be missing or wrong on screen:
// each must be there and whole. Without popup.bin the pictures of the status
// popup words would be drawn with the stock table. Without art.bin,
// prologue.bin or a script file only that part stays English.
static bool EsComplete(void) {
    u32 n;
    return TextFile(&n) && Records("font8.bin", "SOTNFNT8", FONT8_REC, &n) &&
           Records("dfont.bin", "SOTNDFN1", CELL_REC, &n) &&
           Records("mfont.bin", "SOTNMFN1", CELL_REC, &n) &&
           Records("bios.bin", "SOTNBIOS", GLYPH_REC, &n) &&
           Records("popup.bin", "SOTNPOP1", POPUP_REC, &n) && n == N_POPUPS;
}

void Lang_Init(void) {
    const char* code;
    int i;
    g_Lang = PCLANG_EN;
    if (g_MariaBoss) {
        // Maria's ribbon, on the floor after the PSP fight (she lost it:
        // src/st/cen/e_chamber.c): the Felt hat, a rare drop of one enemy,
        // with the Bandanna's icon. Saves keep the item number. The uk and es
        // names are in tools/lang/<lang>/*_items.json, keyed by this English.
        Accessory* hat = &g_AccessoryDefs[ITEM_FELT_HAT];
        hat->name = _S("Maria's ribbon"); // cells, 0xFF end (sotn_str)
        // Shift-JIS ’ and ． (the menu font draws ASCII ' and . as stars)
        hat->description =
            "Maria\x81\x66s ribbon\x81\x44 She must have lost it\x81\x44";
        hat->icon = g_AccessoryDefs[ITEM_BANDANNA].icon;
        hat->iconPalette = g_AccessoryDefs[ITEM_BANDANNA].iconPalette;
    }
    if (g_LangNext == PCLANG_EN) {
        LoadMenuCells(true);
        return;
    }
    pack_lang = g_LangNext;
    code = pack_lang == PCLANG_ES ? "es" : "uk";
    if ((pack_lang == PCLANG_ES && !EsComplete()) || !LoadText()) {
        fprintf(stderr,
                "[lang] %s: the pack is missing or damaged, English stays\n",
                code);
        pack_lang = PCLANG_EN; // the Latin menu cells of the built-in pack
        LoadMenuCells(true);
        return;
    }
    g_Lang = pack_lang;
    for (i = 0; i < n_entries; i++) {
        LangEntry* e = &entries[i];
        if (e->table == T_MENU && e->index < LEN(g_MenuStr) &&
            Hash(g_MenuStr[e->index], 1) == e->hash) {
            g_MenuStr[e->index] = e->text;
            n_swap++;
        }
    }
    for (i = 0; i < LEN(g_EquipDefs); i++) {
        Swap(&g_EquipDefs[i].name, T_EQUIP_NAME, 1);
        Swap(&g_EquipDefs[i].description, T_EQUIP_DESC, 0);
    }
    for (i = 0; i < LEN(g_AccessoryDefs); i++) {
        Swap(&g_AccessoryDefs[i].name, T_ACC_NAME, 1);
        Swap(&g_AccessoryDefs[i].description, T_ACC_DESC, 0);
    }
    for (i = 0; i < LEN(g_EnemyDefs); i++) {
        Swap(&g_EnemyDefs[i].name, T_ENEMY, 1);
    }
    for (i = 0; i < LEN(g_SpellDefs); i++) {
        Swap(&g_SpellDefs[i].name, T_SPELL_NAME, 0);
        Swap((const char**)&g_SpellDefs[i].description, T_SPELL_DESC, 0);
    }
    for (i = 0; i < LEN(g_RelicDefs); i++) {
        const char* name = g_RelicDefs[i].name;
        Swap(&g_RelicDefs[i].name, T_RELIC_NAME, 0);
        // func_800F9E18 (dra/menu.c) copies a name into 64 bytes
        if (g_RelicDefs[i].name && strlen(g_RelicDefs[i].name) >= 64) {
            g_RelicDefs[i].name = name;
        }
        Swap((const char**)&g_RelicDefs[i].desc, T_RELIC_DESC, 0);
    }
    for (i = 1; i < 7; i++) {
        Swap(&D_800A2D48[i], T_HELP, 0);
    }
    if (g_Lang == PCLANG_ES) {
        Lang_SetStatusLabels(
            status_glyphs_es, "\x00\x01\x02\xFF", "\x03\x04\x05\xFF");
    } else {
        Lang_SetStatusLabels(
            status_glyphs, "\x00\x01\x02\xFF", "\x03\x00\x04\xFF");
    }
    fprintf(
        stderr,
        "[lang] %s: %d texts, %d strings swapped, %d kept, %d 8x8 cells, "
        "%d glyphs, %d dialogue cells, %d menu cells, %d pictures\n",
        code, n_entries, n_swap, n_keep, n_font8, n_glyphs, n_dfont, n_mfont,
        n_art);
    fprintf(stderr, "[lang] %s: kept by table:", code);
    for (i = 0; i < LEN(keep_by); i++) {
        fprintf(stderr, " %d", keep_by[i]);
    }
    fprintf(stderr, "\n");
}

// Draw-time lookups for strings that live outside the DRA tables.
const char* Lang_Cell(const char* s) {
    const char* ua;
    if (!g_Lang || !s) {
        return s;
    }
    ua = Find(T_OTHER_CELL, Hash(s, 1), NO_INDEX);
    return ua ? ua : s;
}

const char* Lang_Sjis(const char* s) {
    const char* ua;
    u32 h;
    if (!g_Lang || !s) {
        return s;
    }
    h = Hash(s, 0);
    ua = Find(T_OTHER_SJIS, h, NO_INDEX);
    if (!ua) {
        ua = Find(T_BESTIARY, h, NO_INDEX);
    }
    return ua ? ua : s;
}

// A row of a positional table (SEL_AREA: index 2 * stage + line).
const char* Lang_Row(int table, int index, const char* s) {
    const char* ua;
    if (!g_Lang || !s) {
        return s;
    }
    ua = Find(table, Hash(s, 1), index);
    return ua ? ua : s;
}

// The gothic words of the file select (src/st/sel/utils.c DrawString16x16),
// the owner's choice in the Xbox 360 port (ps1_code.GOTHIC_WORDS). A letter
// with a Latin look-alike is the stock lowercase cell; 'A' + k is the k-th
// cell of the drawn page (art.bin "gothic", GOTHIC_LETTERS).
static const char* const gothic_words[][2] = {
    {"select", "oAepF"},      // ОБЕРИ
    {"your", "cboK"},         // СВОЮ
    {"destiny", "CoHK"},      // ДОЛЮ
    {"new game", "hoba Bpa"}, // НОВА ГРА
    {"used", "EaGhLto"},      // ЗАЙНЯТО
    {"no data", "IopoDhJo"},  // ПОРОЖНЬО
    {"no", "AeE"},            // БЕЗ
    {"card", "hociL"},        // НОСІЯ
    // port words ('#': no stock string or typed name starts so): the plate
    // captions of the file select and the names of the player select
    {"#card", "hociG"},     // НОСІЙ
    {"#1", "M"},            // 1
    {"#2", "N"},            // 2
    {"#name", "im'L"},      // ІМ'Я
    {"#alucard", "aHykapC"}, // АЛУКАРД
    {"#richter", "pixtep"},  // РІХТЕР
    {"#maria", "mapiL"},     // МАРІЯ
    {"#psp", "psp"},         {"#saturn", "saturn"}, {"#psx", "psx"},
};
// the cells of the drawn page, 8 a row: Б Г Д Ж З И Й Л П Ь Ю Я 1 2

// es: stock lowercase letters (no accents there); the digits as under en
static const char* const gothic_words_es[][2] = {
    {"select", "elige"},       {"your", "tu"},
    {"destiny", "destino"},    {"new game", "juego nuevo"},
    {"used", "en uso"},        {"no data", "sin datos"},
    {"no", "sin"},             {"card", "tarj."},
    {"#card", "datos"},        {"#1", "M"},
    {"#2", "N"},               {"#name", "nom."},
    {"#alucard", "alucard"},   {"#richter", "richter"},
    {"#maria", "maria"},       {"#psp", "psp"},
    {"#saturn", "saturn"}, {"#psx", "psx"},
};

// en: only the port words, in the stock cells; the digits 1 and 2 (cells 12
// and 13 of the drawn page, from tools/lang/uk/labels/gothic.png) on an
// otherwise empty page, so its HD file has one fixed content
static const char* const gothic_words_en[][2] = {
    {"#card", "card"},       {"#1", "M"},
    {"#2", "N"},             {"#name", "name"},
    {"#alucard", "alucard"}, {"#richter", "richter"},
    {"#maria", "maria"},     {"#player", "player select"},
    {"#psp", "psp"},         {"#saturn", "saturn"}, {"#psx", "psx"},
};
static const u16 gothic_digits[16][8] = {
    {0x0000, 0x0000, 0x0032, 0x0000, 0x0000, 0x2000, 0x0000, 0x0000},
    {0x0000, 0x4300, 0x0245, 0x0000, 0x0000, 0x5430, 0x0045, 0x0000},
    {0x0000, 0x5543, 0x0035, 0x0000, 0x0000, 0x5553, 0x2455, 0x0000},
    {0x0000, 0x5423, 0x0034, 0x0000, 0x0000, 0x4344, 0x3555, 0x0000},
    {0x0000, 0x5400, 0x0034, 0x0000, 0x3000, 0x2024, 0x3554, 0x0000},
    {0x0000, 0x5400, 0x0034, 0x0000, 0x0000, 0x0003, 0x3453, 0x0000},
    {0x0000, 0x5400, 0x0034, 0x0000, 0x0000, 0x0000, 0x2453, 0x0000},
    {0x0000, 0x5400, 0x0034, 0x0000, 0x0000, 0x0000, 0x0344, 0x0000},
    {0x0000, 0x5400, 0x0034, 0x0000, 0x0000, 0x3000, 0x0034, 0x0000},
    {0x0000, 0x5400, 0x0034, 0x0000, 0x0000, 0x4300, 0x0002, 0x0003},
    {0x0000, 0x5400, 0x0034, 0x0000, 0x0000, 0x2430, 0x3222, 0x0024},
    {0x0000, 0x5520, 0x0245, 0x0000, 0x0000, 0x5553, 0x5555, 0x0003},
    {0x0000, 0x5542, 0x2455, 0x0000, 0x3000, 0x5555, 0x4555, 0x0003},
    {0x0000, 0x3442, 0x2343, 0x0000, 0x4200, 0x3334, 0x4333, 0x0002},
    {0x0000, 0x2220, 0x0222, 0x0000, 0x0000, 0x0022, 0x2000, 0x0000},
    {0},
};

// the drawn page with only the digits
static void LoadGothicDigits(void) {
    static u16 page[32 * 32];
    RECT r = {832, 256, 32, 32};
    int y;
    if (!page[16 * 32 + 18]) {
        for (y = 0; y < 16; y++) {
            memcpy(page + (16 + y) * 32 + 16, gothic_digits[y], 16);
        }
    }
    LoadImage(&r, (u_long*)page);
}

static const char* Lang_GothicEn(const char* word) {
    int i;
    if (word[0] != '#') {
        return NULL;
    }
    for (i = 0; i < LEN(gothic_words_en); i++) {
        if (!strcmp(word, gothic_words_en[i][0])) {
            LoadGothicDigits();
            return gothic_words_en[i][1];
        }
    }
    return NULL;
}

const char* Lang_Gothic(const char* word) {
    int i;
    if (!g_Lang) {
        return Lang_GothicEn(word);
    }
    if (g_Lang == PCLANG_ES) {
        for (i = 0; i < LEN(gothic_words_es); i++) {
            if (!strcmp(word, gothic_words_es[i][0])) {
                if (word[0] == '#') {
                    LoadGothicDigits();
                }
                return gothic_words_es[i][1];
            }
        }
        return NULL;
    }
    if (!gothic.texels) {
        return NULL;
    }
    for (i = 0; i < LEN(gothic_words); i++) {
        if (!strcmp(word, gothic_words[i][0])) {
            // the page is free on the file select: write it before a draw,
            // as nothing restores it after a stage used that VRAM
            LoadImage(&gothic.rect, (u_long*)gothic.texels);
            return gothic_words[i][1];
        }
    }
    return NULL;
}

// The name entry shows the file-select cancel label, but there the button
// deletes a letter: row 1 of that cell has the word (sotn_lang.py pack).
const char* Lang_NameDelete(const char* s) {
    return Lang_Row(T_OTHER_CELL, 1, s);
}

// One dialogue character into the line buffer: the stage code moves the
// 8x8 cell `rect` of the sheet to x, y. In a translation a byte is a cell of
// the dialogue font (8x11, baseline row 9), and the 8x8 cells (baseline
// row 6) go 3 rows down to the same baseline. The line slots are 12 rows.
// Under en an ASCII byte takes the serif cell of the menu (mfont.bin shared
// cells, sheet cell b - 0x20), as the shop and the status page do.
void Lang_DialogueGlyph(RECT* rect, s32 x, s32 y) {
    u8 b;
    RECT r;
    u16 buf[22];
    const u8* cell;
    b = ((rect->y - 240) / 8) << 4 | ((rect->x - 896) / 2 & 15);
    if (g_Lang) {
        cell = dfont[b];
    } else {
        cell = NULL;
    }
    if (!cell && b > 0x20 && b < 0x80 && b - 0x20 != MENU_CELL_LT &&
        b - 0x20 != MENU_CELL_GT) {
        cell = mfont[b - 0x20];
    }
    if (!cell) {
        MoveImage(rect, x, y + 3);
        return;
    }
    memcpy(buf, cell, 44);
    r.x = x;
    r.y = y;
    r.w = 2;
    r.h = 11;
    LoadImage(&r, (u_long*)buf);
}

// The right edge (exclusive x) of the blue cutscene box, stock 248. A
// translated line has up to 23 cells: its ink ends at x 254 (text sprite at 64,
// first cell at 72, 8 px a cell). The translated box ends at 257, so 2 px of
// blue follow the text, as 2 px lie between the box and the portrait (x 6). Its
// border tile (x 3, width = edge - 2, 255 at most) keeps 3 px off the view
// edge, as on the left: a 256 px view gets 252, and the text there still
// passes. The en scripts of the JP and PSP EN voice sets (PSP EN and JP-en
// text) have lines of up to 24 cells (tools/lang/sotn_lang.py DLG_LINE_CELLS):
// the box takes the same width (the border tile width is a u8, so 257 at most).
s32 Lang_DialogueBoxRight(void) {
    return g_Lang || g_VoiceSet != VOICE_PS1 ? MIN(257, 252 + g_WideX) : 248;
}

// px the text line sprite moves left, so 24 cells end at the box edge: the
// line at x 60 + 4 - shift, its first cell 8 px on, 24 cells of 8 px end
// at 264 - shift. 8 in a box to 257, 12 in a 256 px view (box to 252). The
// portrait (x 6..54) keeps its place; the ink starts 10 or 6 px after it.
s32 Lang_DialogueTextShift(void) {
    return g_Lang || g_VoiceSet == VOICE_PS1
               ? 0
               : MIN(12, 265 - Lang_DialogueBoxRight());
}

// The owner's serif 12x16 design for a stock Cyrillic code, or NULL.
const u8* Lang_Glyph(u16 ch) {
    int i;
    if (!g_Lang) {
        return NULL;
    }
    for (i = 0; i < n_glyphs; i++) {
        const u8* g = glyphs + i * 34;
        if (Rd16(g) == ch && Rd16(g + 2) == 1) {
            return g + 4;
        }
    }
    return NULL;
}

#include "latin12.h"
// The crisp one-ink Latin glyph (and the quote marks) of the A font for a Shift-JIS code, or NULL.
// 30 bytes, 15 rows of a big-endian u16, MSB = left: the layout of Lang_Glyph. All languages.
const u8* Lang_LatinGlyph(u16 ch) {
    static u8 rec[30];
    int lo = 0, hi = LEN(latin12) - 1, i;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (latin12[mid].code == ch) {
            for (i = 0; i < 15; i++) {
                rec[i * 2] = latin12[mid].rows[i] >> 8;
                rec[i * 2 + 1] = latin12[mid].rows[i] & 0xFF;
            }
            return rec;
        }
        if (latin12[mid].code < ch) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return NULL;
}

// The pack's 8x8 letters (cells from 0x66 up) over the font sheet at
// VRAM 896,256 (cell c at x 896 + (c & 15) * 2, y 256 + (c >> 4) * 8).
void Lang_PaintFont8(void) {
    int i;
    u16 buf[16];
    RECT rect;
    if (!g_Lang) {
        return;
    }
    for (i = 0; i < n_font8; i++) {
        const u8* c = font8 + i * 33;
        memcpy(buf, c + 1, 32);
        rect.x = 896 + (c[0] & 15) * 2;
        rect.y = 256 + (c[0] >> 4) * 8;
        rect.w = 2;
        rect.h = 8;
        LoadImage(&rect, (u_long*)buf);
    }
    // cell 0x98: З of the pause menu strings (the menu digit 3 is serif
    // there), the stock 3 for the other 8x8 drawers (the pick-up line)
    rect.x = 896 + (CH('3') & 15) * 2;
    rect.y = 256 + (CH('3') >> 4) * 8;
    rect.w = 2;
    rect.h = 8;
    MoveImage(&rect, 896 + (0x98 & 15) * 2, 256 + (0x98 >> 4) * 8);
    while (DrawSync(1)) {
    }
}

// The pause menu (translated; en with the Latin cells) draws its cells 8x11
// from an atlas: the serif cells of mfont.bin, and the sheet's own 8x8 cell 3
// rows down for the rest (the baselines meet). Cell c is at u (c & 15) * 8, v
// (c >> 4) * 11 of texture page 0x1D; the button marks of src/pc/buttons.c
// follow from v BUTTON_MARKS_V, a dotted row at v MENU_DOTS_V, the element
// icons at v ELEM_ICONS_V. The menu opens
// over that VRAM, which a stage may use: it is saved on open and put back on
// close.
#define MENU_FONT_X 832
#define MENU_FONT_Y 256
#define MENU_FONT_H (ELEM_ICONS_V + 8)
_Static_assert(MENU_FONT_H <= 256 && ELEM_COUNT * 8 <= 128, "atlas page");
static int menu_font_on;
static u16 atlas[32 * MENU_FONT_H];
// the mark CLUT (16 halfwords from u BUTTON_CLUT_U) lies where no mark is
_Static_assert(BUTTON_SETS * BUTTON_MARKS % 8 &&
                   BUTTON_SETS * BUTTON_MARKS % 8 * 16 <= BUTTON_CLUT_U &&
                   (MENU_FONT_X * 4 + BUTTON_CLUT_U) % 64 == 0,
               "mark CLUT spot");

int Lang_MenuFont(int on) {
    static u16 saved[32 * MENU_FONT_H];
    static u16 sheet[32 * 128];
    RECT r = {MENU_FONT_X, MENU_FONT_Y, 32, MENU_FONT_H};
    RECT s = {896, 256, 32, 128};
    int c, y;
    if (!n_mfont || on == menu_font_on) {
        return menu_font_on;
    }
    if (on) {
        StoreImage(&r, (u_long*)saved);
        StoreImage(&s, (u_long*)sheet);
        DrawSync(0);
        memset(atlas, 0, sizeof(atlas));
        for (c = 0; c < 256; c++) {
            u16* dst = atlas + (c >> 4) * 11 * 32 + (c & 15) * 2;
            for (y = 0; y < 11; y++) {
                if (mfont[c]) {
                    memcpy(dst + y * 32, mfont[c] + y * 4, 4);
                } else if (y >= 3) {
                    memcpy(dst + y * 32,
                           sheet + ((c >> 4) * 8 + y - 3) * 32 + (c & 15) * 2,
                           4);
                }
            }
        }
        // the dots take the white of the stock arrows (cell 0xE0): its most
        // frequent ink; the serif cells' ink 6 is a light grey. The marks
        // have their own CLUT: 1 that white, then g_ButtonRgb.
        {
            int n[16] = {0}, ink = 6;
            u16 font_clut[16], *mark_clut;
            RECT f = {(g_ClutIds[0x196] & 0x3F) << 4, g_ClutIds[0x196] >> 6,
                      16, 1};
            for (y = 0; y < 16; y++) { // 8 rows of 2 halfwords
                c = sheet[((0xE0 >> 4) * 8 + (y >> 1)) * 32 + (y & 1)];
                for (; c; c >>= 4) {
                    n[c & 15]++;
                }
            }
            for (c = 1; c < 16; c++) {
                ink = n[c] > n[ink] ? c : ink;
            }
            Buttons_Paint(atlas + BUTTON_MARKS_V * 32, 32);
            // the element icons in the light grey ink of the letters
            for (c = 0; c < ELEM_COUNT * 64; c++) {
                if (g_ElemIcon[c / 64][c / 8 % 8] & 0x80 >> c % 8) {
                    const int u = c / 64 * 8 + c % 8;
                    atlas[(ELEM_ICONS_V + c / 8 % 8) * 32 + u / 4] |=
                        6 << (u & 3) * 4;
                }
            }
            for (c = 0; c < 32; c++) { // a dot every other texel
                atlas[MENU_DOTS_V * 32 + c] = ink | ink << 8;
            }
            StoreImage(&f, (u_long*)font_clut);
            DrawSync(0);
            mark_clut = atlas + BUTTON_CLUT_V * 32 + BUTTON_CLUT_U / 4;
            mark_clut[1] = font_clut[ink];
            for (c = 2; c < BUTTON_INKS; c++) { // the bit 15 of the white
                mark_clut[c] = (font_clut[ink] & 0x8000) |
                               g_ButtonRgb[c][0] >> 3 |
                               g_ButtonRgb[c][1] >> 3 << 5 |
                               g_ButtonRgb[c][2] >> 3 << 10;
            }
            g_ClutIds[BUTTON_CLUT] =
                GetClut(MENU_FONT_X + BUTTON_CLUT_U / 4,
                        MENU_FONT_Y + BUTTON_CLUT_V);
        }
        LoadImage(&r, (u_long*)atlas);
    } else {
        LoadImage(&r, (u_long*)saved);
    }
    DrawSync(0);
    menu_font_on = on;
    return on;
}

// The parse is the one of the shop text: a letter or a space is one byte, any
// other code two bytes, the stock 0x8168 pair is one mark.
void Lang_SjisName(const char* sjis, char cells[SPELL_NAME_CELLS + 2]) {
    int n = 0;
    while ((u8)*sjis >= 8 && n < SPELL_NAME_CELLS) {
        int ch = (u8)*sjis++;
        int c;
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              ch == ' ')) {
            if (!sjis[0]) {
                break;
            }
            ch = ch << 8 | (u8)*sjis++;
            if (ch == 0x8168 && sjis[0] && sjis[1]) {
                sjis += 2;
            }
        }
        c = Lang_SjisCell(ch);
        cells[n++] = (c > 0 && c < 0xFF) ? c : 0; // no cell: a blank cell
    }
    cells[n++] = (char)0xFF;
    cells[n] = 0;
}

int Lang_MenuFontOn(void) { return menu_font_on; }

// translated: the 11 rows (4 bytes, 4 bits a pixel) of a serif menu cell,
// or NULL
const u8* Lang_MenuCell(int code) { return g_Lang ? mfont[code & 0xFF] : NULL; }

// the same under en too: there only the shared cells (the stat arrows)
const u8* Lang_MenuCellAny(int code) { return mfont[code & 0xFF]; }

void Lang_MenuCellRows(int code, u8 rows[44]) {
    int y;
    code &= 0xFF;
    for (y = 0; y < 11; y++) {
        memcpy(rows + y * 4,
               atlas + ((code >> 4) * 11 + y) * 32 + (code & 15) * 2, 4);
    }
}

// The speaker name of a cutscene box (src/st/cutscene_actor_name.h), the
// owner's mockup B of step 77: the serif 8x11 menu cells (mfont.bin; a cell
// with no record takes its 8x8 sheet cell 3 rows down), 8 px apart, a space
// 4 px; gold from light at the top to dark at the bottom, a dark shadow 1 px
// right and down. The name goes once into a 4bpp strip of 48x12 halfwords at
// NAME_X, NAME_Y with its CLUT at NAME_X + 48 (slot NAME_CLUT), one sprite
// shows it. Rows 496..507 at x 0..63 are free in every stage: below the
// line buffers (0,384..), outside all draw areas (240 rows high) and the CLUT
// rows 240..255; only the whole-screen g_Vram clears reach it, never while a
// box is open. A VRAM survey of all 56 stage ids found the rect empty.
#define NAME_X 0
#define NAME_Y 496
#define NAME_CLUT 0x3FE
_Static_assert(NAME_X % 64 == 0 && (NAME_Y & 255) + 12 <= 256,
               "the strip and its CLUT in one texture page");
#define NAME_TEXELS 192 // 48 halfwords
static const u8 name_gold[11][3] = {
    {248, 224, 160}, {240, 216, 152}, {232, 208, 144}, {232, 200, 136},
    {224, 192, 120}, {224, 184, 112}, {216, 176, 104}, {208, 168, 88},
    {208, 160, 80},  {200, 152, 72},  {200, 144, 64}};
#define NAME_SHADOW 15 // ink 1 + row: gold; 15: the shadow (16, 8, 32)

void Lang_ActorName(const char* s, Primitive* prim) {
    static u8 tx[12][NAME_TEXELS + 1];
    static u16 strip[48 * 12];
    u16 clut[16] = {0};
    RECT r = {NAME_X, NAME_Y, 48, 12};
    RECT c = {NAME_X + 48, NAME_Y, 16, 1};
    u8 cell[44];
    int x = 0, y, i;
    u8 ch;
    memset(tx, 0, sizeof(tx));
    for (;;) {
        ch = *s++;
        if (ch == DIAG_EOL && (ch = *s++) == DIAG_EOS) {
            break;
        }
        if (ch == CH(' ')) {
            x += FONT_SPACE;
            continue;
        }
        if (x + 9 > NAME_TEXELS) {
            break;
        }
        if (mfont[ch]) {
            memcpy(cell, mfont[ch], 44);
        } else { // the sheet cell (VRAM 896,256) 3 rows down
            RECT k = {896 + (ch & 15) * 2, 256 + (ch >> 4) * 8, 2, 8};
            memset(cell, 0, 12);
            StoreImage(&k, (u_long*)(cell + 12));
            DrawSync(0);
        }
        for (y = 0; y < 11; y++) {
            for (i = 0; i < 8; i++) {
                if (cell[y * 4 + i / 2] >> (i & 1) * 4 & 15) {
                    tx[y][x + i] = 1 + y;
                }
            }
        }
        x += FONT_GAP;
    }
    for (y = 11; y > 0; y--) { // bottom up: only gold casts a shadow
        for (i = NAME_TEXELS; i > 0; i--) {
            if (!tx[y][i] && tx[y - 1][i - 1]) {
                tx[y][i] = NAME_SHADOW;
            }
        }
    }
    for (y = 0; y < 12; y++) {
        for (i = 0; i < 48; i++) {
            u8* t = &tx[y][i * 4];
            strip[y * 48 + i] = t[0] | t[1] << 4 | t[2] << 8 | t[3] << 12;
        }
    }
    for (i = 0; i < 11; i++) {
        clut[1 + i] = name_gold[i][0] >> 3 | name_gold[i][1] >> 3 << 5 |
                      name_gold[i][2] >> 3 << 10;
    }
    clut[NAME_SHADOW] = 16 >> 3 | 8 >> 3 << 5 | 32 >> 3 << 10;
    LoadImage(&r, (u_long*)strip);
    LoadImage(&c, (u_long*)clut);
    DrawSync(0);
    g_ClutIds[NAME_CLUT] = GetClut(c.x, c.y);
    prim->type = PRIM_SPRT;
    prim->tpage = (NAME_Y & 0x100) >> 4 | NAME_X >> 6; // 4bpp
    prim->clut = NAME_CLUT;
    prim->u0 = (NAME_X & 63) * 4;
    prim->v0 = NAME_Y & 255;
    prim->u1 = x + 1;
    prim->v1 = 12;
}

// The bottom-corner plate under uk (src/st/popup.h: enemy names on the right,
// picked-up items and gold on the left): the text (8x8 cell codes, FF 00 end)
// in the serif cells of the dialogue design (mfont.bin; a cell with no record
// takes its 8x8 sheet cell 3 rows down, as Lang_ActorName), each letter as
// wide as its ink plus 1 px, a space 4 px. The text goes into a 4bpp strip of
// PLATE_W x 11 halfwords at PLATE_X, PLATE_Y and one sprite shows it with the
// stock plate CLUT (PAL_UNK_196: the cells use ink 6 of the 8x8 sheet). The
// strip: rows 480..490 at x 768..831 (texture page 12, v 0xE0..0xEA). Page 12
// rows 256..511 come from F_GAME/F_GAME2 (LoadStageTileset at y 256): their
// texels at x 768..831 end at row 478, rows 479..511 are 0. The only other
// writers there are the Cross / Hellfire crash lines (84B88.c D_800B0788,
// ric pl_subweapon_cross.c, bo6): 15 bpp rows 504 and 508 at x 769..816,
// sampled with tpage 0x11C at v 0xF8. No GFX_ENTRY, stage gfx bank or uk
// art.bin rect reaches row 384 of this page; the 0x1C prims sample v <= 0x70.
// Not free in the prologue: F_PROLO1 fills the page (the bridge), no plate there.
#define PLATE_X 768
#define PLATE_Y 480
#define PLATE_W 64 // halfwords: 256 texels
#define PLATE_MAX 200 // px: the plate stays inside the 256 px frame
_Static_assert(PLATE_X % 64 == 0 && PLATE_X + PLATE_W <= 832 &&
                   PLATE_Y >= 479 && PLATE_Y + 11 <= 504,
               "the plate strip in page 12, clear of F_GAME and the Cross rows");
static s32 plate_w;

// the width in px of the text, or -1 under en (the stock 8x8 plate stays)
s32 Lang_PlateText(const u8* s) {
    static u8 tx[11][PLATE_W * 4];
    static u16 strip[PLATE_W * 11];
    RECT r = {PLATE_X, PLATE_Y, PLATE_W, 11};
    u8 cell[44];
    int x = 0, y, i, l, rt;
    u8 ch;
    if (!g_Lang) {
        return -1;
    }
    memset(tx, 0, sizeof(tx));
    for (;;) {
        ch = *s++;
        if (ch == DIAG_EOL && (ch = *s++) == DIAG_EOS) {
            break;
        }
        if (ch == CH(' ')) {
            x += FONT_SPACE;
            continue;
        }
        if (mfont[ch]) {
            memcpy(cell, mfont[ch], 44);
        } else {
            RECT k = {896 + (ch & 15) * 2, 256 + (ch >> 4) * 8, 2, 8};
            memset(cell, 0, 12);
            StoreImage(&k, (u_long*)(cell + 12));
            DrawSync(0);
        }
        for (l = 8, rt = -1, y = 0; y < 11; y++) {
            for (i = 0; i < 8; i++) {
                if (cell[y * 4 + i / 2] >> (i & 1) * 4 & 15) {
                    l = MIN(l, i);
                    rt = MAX(rt, i);
                }
            }
        }
        if (rt < 0) { // a blank cell
            x += FONT_SPACE;
            continue;
        }
        if (x + rt - l + 1 > PLATE_MAX) {
            break;
        }
        for (y = 0; y < 11; y++) {
            for (i = l; i <= rt; i++) {
                tx[y][x + i - l] = cell[y * 4 + i / 2] >> (i & 1) * 4 & 15;
            }
        }
        x += rt - l + 2;
    }
    for (y = 0; y < 11; y++) {
        for (i = 0; i < PLATE_W; i++) {
            u8* t = &tx[y][i * 4];
            strip[y * PLATE_W + i] = t[0] | t[1] << 4 | t[2] << 8 | t[3] << 12;
        }
    }
    LoadImage(&r, (u_long*)strip);
    DrawSync(0);
    plate_w = x ? x - 1 : 0;
    return plate_w;
}

// the sprite of the last Lang_PlateText: type, tpage, clut, u0, v0, u1, v1
void Lang_PlateSprite(Primitive* prim) {
    prim->type = PRIM_SPRT;
    prim->tpage = (PLATE_Y & 0x100) >> 4 | PLATE_X >> 6; // 4bpp
    prim->clut = PAL_UNK_196;
    prim->u0 = (PLATE_X & 63) * 4;
    prim->v0 = PLATE_Y & 255;
    prim->u1 = plate_w;
    prim->v1 = 11;
}

// the Shift-JIS marks with an ASCII cell (― ‐ ‘ ’ “ ” × as the nearest)
static const u16 jis_marks[][2] = {
    {0x8140, ' '}, {0x8143, ','}, {0x8144, '.'},  {0x8146, ':'},
    {0x8147, ';'}, {0x8148, '?'}, {0x8149, '!'},  {0x814D, '`'},
    {0x814F, '^'}, {0x8151, '_'}, {0x815C, '-'},  {0x815D, '-'},
    {0x815E, '/'}, {0x815F, '\\'}, {0x8160, '~'}, {0x8162, '|'},
    {0x8165, '\''}, {0x8166, '\''}, {0x8167, '"'}, {0x8168, '"'},
    {0x8169, '('}, {0x816A, ')'}, {0x816D, '['},  {0x816E, ']'},
    {0x816F, '{'}, {0x8170, '}'}, {0x817B, '+'},  {0x817C, '-'},
    {0x817E, 'x'}, {0x8181, '='}, {0x8183, '<'},  {0x8184, '>'},
    {0x8190, '$'}, {0x8193, '%'}, {0x8194, '#'},  {0x8195, '&'},
    {0x8196, '*'}, {0x8197, '@'}};

int Lang_SjisCell(int sj) {
    int c;
    if (sj < 0x80) { // the one-byte ASCII letters and space
        return sj == ' ' ? 0 : sj - 0x20;
    }
    for (c = 0; c < 256; c++) { // the pack's letters and marks
        if (msjis[c] == sj && mfont[c]) {
            return c;
        }
    }
    c = 0;
    if (sj < 0x8200) {
        int i;
        for (i = 0; i < LEN(jis_marks); i++) {
            if (jis_marks[i][0] == sj) {
                c = jis_marks[i][1];
            }
        }
    } else if (sj >= 0x824F && sj <= 0x8258) {
        c = '0' + sj - 0x824F;
    } else if (sj >= 0x8260 && sj <= 0x8279) {
        c = 'A' + sj - 0x8260;
    } else if (sj >= 0x8281 && sj <= 0x829A) {
        c = 'a' + sj - 0x8281;
    }
    return c ? c - 0x20 : -1;
}

// A serif menu cell of Lang_SjisCell as a 12x16 glyph of the BIOS font format
// (6 bytes a row, 16 rows, 4 bits a pixel): one ink (the full shade 8 of the
// BIOS glyphs), the 11 rows of the cell at rows 2..12. The save box and the
// banner and message boxes of the stages draw their text with it (the shop
// and the dialogue use the cells themselves). NULL for a code with no cell:
// the caller takes the BIOS glyph.
u8* Lang_SerifGlyph(int sj) {
    static u8 glyph[16 * 6];
    const u8* cell = NULL;
    int c = Lang_SjisCell(sj);
    int y, i, ink = 0;

    // < and > are the port menu's cells, as in Lang_DialogueGlyph
    if (sj == '<' || sj == '>' || c < 0 || (c && !(cell = mfont[c & 0xFF]))) {
        return NULL;
    }
    memset(glyph, 0, sizeof(glyph));
    for (y = 0; c && y < 11; y++) {
        for (i = 0; i < 8; i++) {
            if (cell[y * 4 + i / 2] >> (i & 1) * 4 & 15) {
                glyph[(y + 2) * 6 + i / 2] |= 8 << (i & 1) * 4;
                ink = 1;
            }
        }
    }
    // a blank non-space cell would not end the left-shift loop of the callers
    return ink || !c ? glyph : NULL;
}

u8* Lang_CreditsScript(u8* stock) {
    u32 size;
    const u8* text = g_Lang ? Lang_File("credits.bin", &size) : NULL;
    // the script ends with END_CREDITS (0), as write_credits makes it
    return text && size && !text[size - 1] ? (u8*)text : stock;
}

u16* Lang_CreditsGlyph(u8 ch) {
    static const struct {
        u8 ascii;
        u16 sjis;
    } marks[] = {
        {',', 0x8143}, {'.', 0x8144}, {'/', 0x815E}, {'-', 0x817C},
        {'(', 0x8169}, {')', 0x816A}, {'\'', 0x8166}, {'&', 0x8195},
        {'"', 0x8168}, {':', 0x8146},
    };
    u16 sjis = 0x819A;
    if (ch == ' ') {
        return NULL;
    }
    if (ch >= 'A' && ch <= 'Z') {
        sjis = 0x8260 + ch - 'A';
    } else if (ch >= 'a' && ch <= 'z') {
        sjis = 0x8281 + ch - 'a';
    } else if (ch >= '0' && ch <= '9') {
        sjis = 0x824F + ch - '0';
    } else {
        for (int i = 0; i < LEN(marks); i++) {
            if (ch == marks[i].ascii) {
                sjis = marks[i].sjis;
                break;
            }
        }
    }
    return g_api.func_80106A28(sjis, 0);
}

const u8* Lang_EquipNameRanks(bool hand) {
    u32 len;
    const u8* ranks = g_Lang ? Lang_File("namerank.bin", &len) : NULL;
    if (!ranks || len != NUM_HAND_IDS + NUM_BODY_ITEMS) {
        return NULL;
    }
    return ranks + (hand ? 0 : NUM_HAND_IDS);
}

// translated: a word of the port's own screens (tools/lang/uk/ua_port.json,
// tools/lang/es/es_port.json) as menu cells (FF end), or NULL
const char* Lang_Port(int index) {
    return g_Lang ? Find(T_PORT, 0, index) : NULL;
}

// cmap.bin: "SOTNCMAP", u32 n, n x {u32 code point, u8 cell, 3 pad}, sorted
// by code point; the text of a menu translation file (menu_lang.c) is coded with it
#define CMAP_REC 8
const u8* Lang_CellMap(u32* n) {
    const u8* p = g_Lang ? Records("cmap.bin", "SOTNCMAP", CMAP_REC, n) : NULL;
    u32 i;
    for (i = 1; p && i < *n; i++) { // sorted, or the binary search lies
        if (Rd32(p + i * CMAP_REC) <= Rd32(p + (i - 1) * CMAP_REC)) {
            Damaged("cmap.bin");
            return NULL;
        }
    }
    return p;
}

// translated: the area name of a stage id (tools/lang/uk/ua_zones.json,
// tools/lang/es/es_zones.json) as menu cells (FF end), or NULL
const char* Lang_Zone(int stage) {
    return g_Lang ? Find(T_ZONE, 0, stage) : NULL;
}

