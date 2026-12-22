// SPDX-License-Identifier: AGPL-3.0-or-later
// The RetroArch preset page of the port menu (PAGE_SHADER): the two presets,
// their parameters and the folder view. Only for port_menu.c, it uses its
// statics. File and folder names and the preset texts come from downloads.
#ifndef SHADER_PAGE_H
#define SHADER_PAGE_H
#include <dirent.h>
#include <sys/stat.h>

#define SH_REL 201 // the size of g_ShaderPreset
#define SH_ENTRIES 512
#define SH_NAME 96
// the order in the folder view; SH_UP: the only line of an empty folder
enum { SH_OFF, SH_DIR, SH_PRESET, SH_UP };
typedef struct {
    char name[SH_NAME];
    u8 type;
} ShaderEntry;
static ShaderEntry sh_ent[SH_ENTRIES];
static int sh_n;             // entries of the folder view
static char sh_dir[SH_REL];  // its folder under the root, "" the root
static int sh_folder;        // the folder view is open
static int sh_slot;          // the preset it picks: 0 or 1
static int sh_row;           // the menu row the page came from
static int sh_found;         // the root folder is there
static int sh_save;          // frames until a new choice goes to sotn.ini

static const char* ShaderRoot(void) {
#ifdef __SWITCH__
    struct stat st;
    if (stat("shaders", &st)) {
        return "sdmc:/retroarch/shaders/shaders_glsl";
    }
#endif
    return "shaders";
}

static void ShaderPath(char* out, int cap, const char* rel) {
    out[0] = 0;
    if (rel[0] && snprintf(out, cap, "%s/%s", ShaderRoot(), rel) >= cap) {
        out[0] = 0;
    }
}

// the stored settings to psyz; the preset loads at the next present
static void ShaderApply(void) {
    char first[1024], second[1024];
    ShaderPath(first, sizeof(first), g_ShaderPreset);
    ShaderPath(second, sizeof(second), g_ShaderPreset2);
    Psyz_ShaderPreset(first, second, g_ShaderParams);
}

void PortMenu_ShaderStart(void) { ShaderApply(); } // main.c, after sotn.ini

// sh_dir/name into out; 0: too long for the ini
static int ShaderRel(char* out, const char* name) {
    return snprintf(out, SH_REL, "%s%s%s", sh_dir, sh_dir[0] ? "/" : "",
                    name) < SH_REL;
}

static int ShaderCompare(const void* a, const void* b) {
    const ShaderEntry *x = a, *y = b;
    return x->type != y->type ? x->type - y->type
                              : SDL_strcasecmp(x->name, y->name);
}

static void ShaderAdd(const char* name, int type) {
    if (sh_n < SH_ENTRIES) {
        strcpy(sh_ent[sh_n].name, name);
        sh_ent[sh_n++].type = type;
    }
}

// reads sh_dir; the cursor on the entry `at`, else on the first one
static void ShaderList(const char* at) {
    char path[1024], full[1024 + SH_NAME + 1];
    struct dirent* e;
    DIR* dir;
    sh_n = sh_top = sel = 0;
    snprintf(path, sizeof(path), "%s%s%s", ShaderRoot(), sh_dir[0] ? "/" : "",
             sh_dir);
    if (!sh_dir[0]) {
        ShaderAdd("", SH_OFF);
    }
    dir = opendir(path);
    while (dir && (e = readdir(dir))) {
        const char* name = e->d_name;
        const size_t len = strlen(name);
        struct stat st;
        size_t i = 0;
        while ((u8)name[i] >= ' ') { // a line end would break sotn.ini
            i++;
        }
        // sotn.ini drops a space at the start of a value
        if (name[0] == '.' || name[0] == ' ' || len >= SH_NAME || i != len) {
            continue;
        }
        snprintf(full, sizeof(full), "%s/%s", path, name);
        if (stat(full, &st)) {
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            if (strcmp(name, "shaders") && strcmp(name, "shader-files") &&
                strcmp(name, "resources")) {
                ShaderAdd(name, SH_DIR);
            }
        } else if (len > 6 && !SDL_strcasecmp(name + len - 6, ".glslp")) {
            ShaderAdd(name, SH_PRESET);
        }
    }
    if (dir) {
        closedir(dir);
    }
    qsort(sh_ent, sh_n, sizeof(sh_ent[0]), ShaderCompare);
    if (!sh_n) {
        ShaderAdd("", SH_UP);
    }
    for (int i = 0; at && i < sh_n; i++) {
        if (!strcmp(sh_ent[i].name, at)) {
            sel = i;
        }
    }
}

// the folder view, in the folder of the current preset
static void ShaderFolder(int slot) {
    const char* cur = slot ? g_ShaderPreset2 : g_ShaderPreset;
    const char* name = strrchr(cur, '/');
    sh_slot = slot;
    sh_folder = 1;
    sh_dir[0] = 0;
    // a hand edit may hold "..": the view stays under the root
    if (name && !strstr(cur, "..") && cur[0] != '/' && !strchr(cur, ':')) {
        snprintf(sh_dir, sizeof(sh_dir), "%.*s", (int)(name - cur), cur);
    }
    ShaderList(name ? name + 1 : cur);
}

static void ShaderPageOpen(int row) {
    struct stat st;
    sh_row = row;
    sh_found = !stat(ShaderRoot(), &st) && S_ISDIR(st.st_mode);
    sh_folder = sh_top = 0;
    sel = 0;
    page = PAGE_SHADER;
}

static void ShaderPageClose(void) {
    if (sh_save) {
        sh_save = 0;
        PortIni_Save();
    }
    page = PAGE_MAIN;
    sel = sh_row;
}

// lines of the view, without the header
static int ShaderCount(void) {
    if (sh_folder) {
        return sh_n;
    }
    // no folder: the four text lines and Back
    return sh_found ? Psyz_ShaderParamCount() + 4 : 5;
}

// the parameter of line `line` of the main view, NULL: none
static PsyzShaderParam* ShaderLine(int line) {
    const int i = line - 3;
    return sh_found && !sh_folder && i >= 0 && i < Psyz_ShaderParamCount()
               ? Psyz_ShaderParam(i)
               : NULL;
}

static float ShaderSlack(const PsyzShaderParam* p) {
    return p->step > 0 ? p->step / 1000.0f : 1e-6f;
}

// g_ShaderParams from the values that are not the preset's own; then save
static void ShaderStore(void) {
    char one[96];
    size_t n = 0;
    g_ShaderParams[0] = 0;
    for (int i = 0; i < Psyz_ShaderParamCount(); i++) {
        const PsyzShaderParam* p = Psyz_ShaderParam(i);
        if (p->min == p->max || fabsf(p->value - p->def) <= ShaderSlack(p)) {
            continue;
        }
        const int len = snprintf(
            one, sizeof(one), "%s%s=%g", n ? ";" : "", p->id, p->value);
        if (len >= (int)sizeof(one) || n + len >= sizeof(g_ShaderParams)) {
            break; // whole entries only
        }
        memcpy(g_ShaderParams + n, one, len + 1);
        n += len;
    }
    ShaderApply();
    PortIni_Save();
}

// left and right on a parameter: one step on the grid min + k * step
static void ShaderPageChange(int dir) {
    PsyzShaderParam* p = ShaderLine(sel);
    if (!p || p->min == p->max || p->step <= 0) {
        return;
    }
    float v = p->min + (roundf((p->value - p->min) / p->step) + dir) * p->step;
    v = v < p->min ? p->min : v > p->max ? p->max : v;
    p->value = fabsf(v - p->def) <= ShaderSlack(p) ? p->def : v;
    ShaderStore();
}

static void ShaderChoose(const char* rel) {
    snprintf(sh_slot ? g_ShaderPreset2 : g_ShaderPreset, SH_REL, "%s", rel);
    g_ShaderParams[0] = 0;
    // the same preset again does not load: its own values here
    for (int i = 0; i < Psyz_ShaderParamCount(); i++) {
        Psyz_ShaderParam(i)->value = Psyz_ShaderParam(i)->def;
    }
    if (!sh_slot) {
        Psyz_Shader = rel[0] ? PSYZ_SHADER_PRESET : 0;
    }
    fprintf(stderr, "[menu] shader preset %d: %s\n", sh_slot + 1, rel);
    ShaderApply();
    // saved after its first frames: a preset that crashes the driver is not
    // there at the next start
    sh_save = 3;
}

static void ShaderPageActivate(void) {
    if (sel >= ShaderCount()) {
        return; // a tap under the last line
    }
    if (sh_folder) {
        char rel[SH_REL];
        if (sh_ent[sel].type == SH_UP) {
            ShaderPageBack();
        } else if (sh_ent[sel].type == SH_OFF) {
            ShaderChoose("");
        } else if (ShaderRel(rel, sh_ent[sel].name)) {
            if (sh_ent[sel].type == SH_DIR) {
                strcpy(sh_dir, rel);
                ShaderList(NULL);
            } else {
                ShaderChoose(rel);
            }
        }
        return;
    }
    PsyzShaderParam* p = ShaderLine(sel);
    if (sel == ShaderCount() - 1) { // Back
        if (keys_only) {
            Close();
        } else {
            ShaderPageClose();
        }
    } else if (p) {
        p->value = p->def;
        ShaderStore();
    } else if (!sh_found) {
        return; // the text lines
    } else if (sel == 0 || (sel == 1 && g_ShaderPreset[0])) {
        ShaderFolder(sel);
    } else if (sel == 2) {
        for (int i = 0; i < Psyz_ShaderParamCount(); i++) {
            Psyz_ShaderParam(i)->value = Psyz_ShaderParam(i)->def;
        }
        ShaderStore();
    }
}

static void ShaderPageBack(void) {
    if (!sh_folder) {
        if (keys_only) {
            Close();
        } else {
            ShaderPageClose();
        }
        return;
    }
    if (sh_dir[0]) { // the parent, the cursor on the folder we leave
        char left[SH_REL];
        char* cut = strrchr(sh_dir, '/');
        snprintf(left, sizeof(left), "%s", cut ? cut + 1 : sh_dir);
        *(cut ? cut : sh_dir) = 0;
        ShaderList(left);
    } else {
        sh_folder = sh_top = 0;
        sel = sh_slot;
    }
}

// L1, R1: a page up or down, no wrap
static void ShaderPageTurn(int dir) {
    sel = MAX(0, MIN(sel + dir * CTL_LINES, ShaderCount() - 1));
}

// a name or a text of a preset onto a line: plain ASCII only, as Add takes
// bytes under 32 as button marks. The serif font has no _ ( ) =.
static void ShaderText(char* line, const char* s) {
    char t[LINE_MAX];
    int i;
    for (i = 0; s[i] && i < LINE_MAX - 4; i++) {
        char c = s[i] < ' ' || s[i] > '~' ? '.' : s[i];
        if (uk) {
            c = c == '_'   ? ' '
                : c == '(' ? '['
                : c == ')' ? ']'
                : c == '=' ? '-'
                           : c;
        }
        t[i] = c;
    }
    t[i] = 0;
    Add(line, t);
}

// "Preset: name" with the file name without its folder and ending
static void ShaderName(char* line, int word, const char* en, const char* rel) {
    char name[SH_REL];
    const char* base = strrchr(rel, '/');
    char* dot;
    AddW(line, word, en);
    Add(line, ": ");
    if (!rel[0]) {
        AddW(line, P_OFF, "Off");
        return;
    }
    snprintf(name, sizeof(name), "%s", base ? base + 1 : rel);
    dot = strrchr(name, '.');
    if (dot && !SDL_strcasecmp(dot, ".glslp")) {
        *dot = 0;
    }
    ShaderText(line, name);
}

static void ShaderParamLine(char* line, const PsyzShaderParam* p, int w) {
    char value[LINE_MAX], tmp[48];
    int dec = 0;
    float s = fabsf(p->step);
    ShaderText(line, p->desc);
    if (p->min == p->max) { // a heading of the preset
        ClipTo(line, w);
        return;
    }
    while (dec < 4 && fabsf(s - roundf(s)) > 0.001f) {
        s *= 10;
        dec++;
    }
    snprintf(tmp, sizeof(tmp), "< %.*f >", dec, p->value);
    Clear(value);
    Add(value, tmp);
    ClipTo(line, w - Width(value) - (uk ? SERIF_W : CELL_W));
    PadTo(line, w - Width(value));
    Add(line, tmp);
}

static void DrawShaderPage(void) {
    char lines[CTL_LINES + 1][LINE_MAX];
    const int count = ShaderCount();
    const int cell = uk ? SERIF_W : CELL_W;
    const int w = (FbW() - 8 - BORDER * 2 - 6) / cell * cell; // whole letters
    const char* error = Psyz_ShaderError();
    int i, n;
    if (sh_save && !--sh_save) {
        PortIni_Save();
    }
    sel = MAX(0, MIN(sel, count - 1));
    if (sel < sh_top) {
        sh_top = sel;
    } else if (sel >= sh_top + CTL_LINES) {
        sh_top = sel - CTL_LINES + 1;
    }
    sh_top = MAX(0, MIN(sh_top, count - CTL_LINES));
    n = MIN(CTL_LINES, count - sh_top);
    Clear(lines[0]);
    if (error[0]) {
        AddW(lines[0], P_SHADER_ERROR, "Does not work");
        Add(lines[0], ": ");
        ShaderText(lines[0], error);
    } else if (sh_folder) {
        Add(lines[0], "shaders/");
        ShaderText(lines[0], sh_dir);
    } else if (ShaderLine(sel)) { // its full name, the line may cut it
        ShaderText(lines[0], ShaderLine(sel)->desc);
    } else {
        AddW(lines[0], P_SHADER_PAGE, "RetroArch shaders");
    }
    ClipTo(lines[0], w);
    for (i = 1; i <= n; i++) {
        const int k = sh_top + i - 1;
        const PsyzShaderParam* p = ShaderLine(k);
        Clear(lines[i]);
        if (sh_folder) {
            char name[SH_NAME];
            snprintf(name, sizeof(name), "%s", sh_ent[k].name);
            if (sh_ent[k].type == SH_OFF) {
                AddW(lines[i], P_OFF, "Off");
            } else if (sh_ent[k].type == SH_UP) {
                AddW(lines[i], P_BACK, "Back");
            } else if (sh_ent[k].type == SH_DIR) {
                ShaderText(lines[i], name);
                Add(lines[i], "/");
            } else {
                name[strlen(name) - 6] = 0; // .glslp
                ShaderText(lines[i], name);
            }
            ClipTo(lines[i], w - 2 * cell);
            // the mark of the chosen one
            char rel[SH_REL] = "";
            if ((sh_ent[k].type == SH_OFF ||
                 (sh_ent[k].type == SH_PRESET &&
                  ShaderRel(rel, sh_ent[k].name))) &&
                !strcmp(rel, sh_slot ? g_ShaderPreset2 : g_ShaderPreset)) {
                Add(lines[i], " <"); // both fonts have it, not *
            }
        } else if (p) {
            ShaderParamLine(lines[i], p, w);
        } else if (k == count - 1) {
            AddW(lines[i], P_BACK, "Back");
        } else if (!sh_found) {
            static const char* const none[] = {
                "No shaders folder.", "Put RetroArch's glsl-shaders",
                "into the shaders folder", "next to the game."};
            AddW(lines[i], P_SHADER_NONE + k, none[k]);
        } else if (k == 0) {
            ShaderName(lines[i], P_SHADER_FIRST, "Preset", g_ShaderPreset);
        } else if (k == 1) {
            ShaderName(
                lines[i], P_SHADER_SECOND, "Second preset", g_ShaderPreset2);
        } else {
            AddW(lines[i], P_SHADER_RESET, "Reset parameters");
        }
        ClipTo(lines[i], w);
    }
    box_min_w = w; // the box keeps its width while the lines scroll
    sb_first = 1;
    sb_total = count;
    sb_top = sh_top;
    Box(lines, n + 1, sel - sh_top + 1, 0);
    box_min_w = 0;
}

#endif
