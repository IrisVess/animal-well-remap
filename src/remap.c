/*
 * AW-Remap v2: keyboard remapper for ANIMAL WELL, loaded as xinput9_1_0.dll.
 *
 * The game reads the keyboard once per frame with user32!GetKeyboardState
 * (single call site, through the import table). This DLL swaps that import
 * for its own function, which rewrites the 256-byte key table before the game
 * sees it - the same effect as MAXWELL's custom keys, nothing else.
 *
 * Config: keymap.ini next to this DLL, "action = KEY[, KEY...]" per line.
 * Log:    awremap.log next to this DLL.
 * XInput calls are forwarded to the real system DLL, so controllers work.
 *
 * Built without the CRT or Windows SDK headers (clang + lld-link).
 */

typedef unsigned char      BYTE;
typedef unsigned short     WORD;
typedef unsigned long      DWORD;
typedef int                BOOL;
typedef unsigned int       UINT;
typedef unsigned long long ULONG_PTR;
typedef long long          LONG_PTR;
typedef unsigned long long SIZE_T;
typedef unsigned long long QWORD;
typedef void              *HANDLE;
typedef void              *HMODULE;
typedef unsigned short     WCHAR;
typedef long long (*FARPROC)(void);
typedef DWORD (*THREADPROC)(void *);
typedef BOOL  (*GKS_FN)(BYTE *);

#define DLLIMPORT __declspec(dllimport)
#define DLLEXPORT __declspec(dllexport)

DLLIMPORT BOOL    DisableThreadLibraryCalls(HMODULE);
DLLIMPORT HANDLE  CreateThread(void *, SIZE_T, THREADPROC, void *, DWORD, DWORD *);
DLLIMPORT BOOL    CloseHandle(HANDLE);
DLLIMPORT DWORD   GetModuleFileNameW(HMODULE, WCHAR *, DWORD);
DLLIMPORT HMODULE GetModuleHandleW(const WCHAR *);
DLLIMPORT HANDLE  CreateFileW(const WCHAR *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
DLLIMPORT BOOL    ReadFile(HANDLE, void *, DWORD, DWORD *, void *);
DLLIMPORT BOOL    WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
DLLIMPORT UINT    GetSystemDirectoryW(WCHAR *, UINT);
DLLIMPORT HMODULE LoadLibraryW(const WCHAR *);
DLLIMPORT FARPROC GetProcAddress(HMODULE, const char *);
DLLIMPORT BOOL    VirtualProtect(void *, SIZE_T, DWORD, DWORD *);
DLLIMPORT void    Sleep(DWORD);
DLLIMPORT void   *VirtualAlloc(void *, SIZE_T, DWORD, DWORD);
DLLIMPORT BOOL    FlushInstructionCache(HANDLE, const void *, SIZE_T);
DLLIMPORT HANDLE  GetCurrentProcess(void);

#define DLL_PROCESS_ATTACH 1
#define GENERIC_READ       0x80000000UL
#define GENERIC_WRITE      0x40000000UL
#define FILE_SHARE_READ    1
#define CREATE_ALWAYS      2
#define OPEN_EXISTING      3
#define PAGE_READWRITE     4
#define PAGE_EXECUTE_READWRITE 0x40
#define MEM_COMMIT_RESERVE 0x3000
#define INVALID_HANDLE     ((HANDLE)(LONG_PTR)-1)
#define ERROR_DEVICE_NOT_CONNECTED 1167

void *memset(void *d, int c, SIZE_T n) {
    volatile BYTE *p = (volatile BYTE *)d;
    while (n--) *p++ = (BYTE)c;
    return d;
}
void *memcpy(void *d, const void *s, SIZE_T n) {
    volatile BYTE *p = (volatile BYTE *)d;
    const BYTE *q = (const BYTE *)s;
    while (n--) *p++ = *q++;
    return d;
}

int _fltused = 0;  /* needed when using float without the CRT */

static HMODULE g_self;

/* ---------------- log ---------------- */

static char g_log[8192];
static int  g_loglen;

static void logs(const char *s) {
    while (*s && g_loglen < (int)sizeof(g_log) - 1) g_log[g_loglen++] = *s++;
}
static void logn(const char *s, int n) {
    while (n-- > 0 && *s && g_loglen < (int)sizeof(g_log) - 1) g_log[g_loglen++] = *s++;
}
static void logd(int v) {
    char t[12]; int n = 0;
    if (v < 0) { logs("-"); v = -v; }
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) { char c[2] = {t[--n], 0}; logs(c); }
}

/* path of a file next to this DLL */
static void sibling_path(WCHAR *out, const WCHAR *name) {
    DWORD len = GetModuleFileNameW(g_self, out, 900);
    int i, slash = -1;
    if (!len || len >= 900) { out[0] = 0; return; }
    for (i = 0; i < (int)len; i++) if (out[i] == '\\' || out[i] == '/') slash = i;
    for (i = 0; name[i]; i++) out[slash + 1 + i] = name[i];
    out[slash + 1 + i] = 0;
}

static void flush_log(void) {
    static WCHAR path[1024];
    DWORD w;
    sibling_path(path, L"awremap.log");
    if (!path[0]) return;
    HANDLE f = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    if (f == INVALID_HANDLE) return;
    static const BYTE bom[3] = {0xEF, 0xBB, 0xBF};
    WriteFile(f, bom, 3, &w, 0);
    WriteFile(f, g_log, (DWORD)g_loglen, &w, 0);
    CloseHandle(f);
}

/* ---------------- keys ---------------- */

typedef struct { const char *name; BYTE vk; } KeyName;
static const KeyName g_names[] = {
    {"SPACE",0x20}, {"ENTER",0x0D}, {"RETURN",0x0D}, {"ESC",0x1B}, {"ESCAPE",0x1B},
    {"TAB",0x09}, {"BACKSPACE",0x08}, {"CAPSLOCK",0x14},
    {"SHIFT",0xA0}, {"LSHIFT",0xA0}, {"RSHIFT",0xA1},
    {"CTRL",0xA2}, {"LCTRL",0xA2}, {"RCTRL",0xA3},
    {"ALT",0xA4}, {"LALT",0xA4}, {"RALT",0xA5},
    {"LEFT",0x25}, {"UP",0x26}, {"RIGHT",0x27}, {"DOWN",0x28},
    {"INSERT",0x2D}, {"DELETE",0x2E}, {"HOME",0x24}, {"END",0x23},
    {"PGUP",0x21}, {"PAGEUP",0x21}, {"PGDN",0x22}, {"PAGEDOWN",0x22},
    {"NUM0",0x60}, {"NUM1",0x61}, {"NUM2",0x62}, {"NUM3",0x63}, {"NUM4",0x64},
    {"NUM5",0x65}, {"NUM6",0x66}, {"NUM7",0x67}, {"NUM8",0x68}, {"NUM9",0x69},
    {"NUMMUL",0x6A}, {"NUMADD",0x6B}, {"NUMSUB",0x6D}, {"NUMDOT",0x6E}, {"NUMDIV",0x6F},
    {"SEMICOLON",0xBA}, {";",0xBA}, {"EQUALS",0xBB}, {"COMMA",0xBC}, {",",0xBC},
    {"MINUS",0xBD}, {"-",0xBD}, {"PERIOD",0xBE}, {".",0xBE}, {"SLASH",0xBF}, {"/",0xBF},
    {"GRAVE",0xC0}, {"`",0xC0}, {"LBRACKET",0xDB}, {"[",0xDB}, {"BACKSLASH",0xDC}, {"\\",0xDC},
    {"RBRACKET",0xDD}, {"]",0xDD}, {"QUOTE",0xDE}, {"'",0xDE},
    {"MOUSE1",0x01}, {"MOUSE2",0x02}, {"MOUSE3",0x04}, {"MOUSE4",0x05}, {"MOUSE5",0x06},
};

static char upc(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c; }

static int eq_ci(const char *a, int alen, const char *b) {
    int i = 0;
    for (; i < alen; i++) if (!b[i] || upc(a[i]) != upc(b[i])) return 0;
    return b[i] == 0;
}

/* vk, or -1 if unknown */
static int parse_key(const char *s, int n) {
    if (n <= 0) return -1;
    if (n == 1) {
        char c = upc(s[0]);
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return c;
    }
    if ((n == 2 || n == 3) && upc(s[0]) == 'F') {
        int v = 0, i;
        for (i = 1; i < n; i++) {
            if (s[i] < '0' || s[i] > '9') { v = -1; break; }
            v = v * 10 + (s[i] - '0');
        }
        if (v >= 1 && v <= 24) return 0x70 + v - 1;
    }
    if (n > 2 && s[0] == '0' && upc(s[1]) == 'X') {
        int v = 0, i;
        for (i = 2; i < n; i++) {
            char c = upc(s[i]);
            int d = (c >= '0' && c <= '9') ? c - '0' : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
            if (d < 0) return -1;
            v = v * 16 + d;
        }
        return (v > 0 && v < 256) ? v : -1;
    }
    for (unsigned i = 0; i < sizeof(g_names) / sizeof(g_names[0]); i++)
        if (eq_ci(s, n, g_names[i].name)) return g_names[i].vk;
    return -1;
}

/* ---------------- game actions ----------------
 * Every key the game itself checks, per action (from the game's input code,
 * as documented by MAXWELL). primary = the key we press for the game.
 * Numpad keys are left alone, like MAXWELL does. */

#define MAXK 6
typedef struct {
    const char *en, *zh, *zh2;
    BYTE primary;
    BYTE alias[MAXK];
} Action;

static const Action g_act[] = {
    {"up",        "上",       "移动上",   0x26, {0x26, 'W'}},
    {"down",      "下",       "移动下",   0x28, {0x28, 'S'}},
    {"left",      "左",       "移动左",   0x25, {0x25, 'A'}},
    {"right",     "右",       "移动右",   0x27, {0x27, 'D'}},
    {"jump",      "跳",       "跳跃",     0x20, {0x20}},
    {"interact",  "互动",     "确认",     'Z',  {'Z', 'Q', 0x0D, 0x08}},
    {"item",      "使用物品", "使用",     'X',  {'X', 'E'}},
    {"inventory", "物品栏",   "背包",     'C',  {'C', '2', 'R', 'I'}},
    {"map",       "地图",     0,          'V',  {'V', 'M'}},
    {"prev",      "上一个物品", "切换物品左", '1', {'1'}},
    {"next",      "下一个物品", "切换物品右", '3', {'3'}},
    {"pause",     "暂停",     "暂停游戏", 0x1B, {0x1B, 'P'}},
    /* not configurable, but their keys count as "taken" */
    {0, 0, 0, 'H', {'H'}},
    {0, 0, 0, 'F', {'F'}},
};
#define NACT ((int)(sizeof(g_act) / sizeof(g_act[0])))

static BYTE g_bound[NACT];          /* action has a line in keymap.ini */
static BYTE g_keys[NACT][4];        /* user keys per action */
static BYTE g_nkeys[NACT];
static BYTE g_clear[256];           /* keys hidden from the game */
static WCHAR g_label[16][2];        /* per action: on-screen label override */
static int  g_active;
static BYTE g_warpkey[8];           /* 传送点 1..8 hotkeys */
static int  g_nwarp;
static BYTE g_markmod = 0xA0;       /* hold this + warp key = save the spot */
static BYTE g_stampkey = 0;         /* 印章传送 key (0 = off) */
static BYTE g_togglekey = 0;        /* 收集品标记 on/off key */
static int  g_mark_all = 0;         /* 标记范围 = 全部 */

static int find_action(const char *s, int n) {
    for (int i = 0; i < NACT; i++) {
        if (!g_act[i].en) continue;
        if (eq_ci(s, n, g_act[i].en) || eq_ci(s, n, g_act[i].zh) ||
            (g_act[i].zh2 && eq_ci(s, n, g_act[i].zh2)))
            return i;
    }
    return -1;
}

static int is_space(char c) { return c == ' ' || c == '\t' || c == '\r'; }

static void load_config(void) {
    static WCHAR path[1024];
    static char buf[65536];
    DWORD got = 0;
    int lineno = 0;

    sibling_path(path, L"keymap.ini");
    HANDLE f = path[0] ? CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0)
                       : INVALID_HANDLE;
    if (f == INVALID_HANDLE) { logs("没找到 keymap.ini，不改键。\r\n"); return; }
    ReadFile(f, buf, sizeof(buf) - 1, &got, 0);
    CloseHandle(f);
    buf[got] = 0;

    char *p = buf;
    if ((BYTE)p[0] == 0xFF || (BYTE)p[0] == 0xFE) {
        logs("keymap.ini 是 UTF-16 编码，请在记事本里“另存为”UTF-8。\r\n");
        return;
    }
    if ((BYTE)p[0] == 0xEF && (BYTE)p[1] == 0xBB && (BYTE)p[2] == 0xBF) p += 3;

    while (*p) {
        char *line = p;
        while (*p && *p != '\n') p++;
        char *end = p;
        if (*p) p++;
        lineno++;

        while (line < end && is_space(*line)) line++;
        if (line >= end || *line == ';' || *line == '#' || *line == '[') continue;

        char *eq = line;
        while (eq < end && *eq != '=') eq++;
        char *ae = eq;
        while (ae > line && is_space(ae[-1])) ae--;
        if (eq >= end) { logs("第 "); logd(lineno); logs(" 行没有等号，已跳过\r\n"); continue; }

        int alen = (int)(ae - line);
        if (eq_ci(line, alen, "传送点") || eq_ci(line, alen, "warp") ||
            eq_ci(line, alen, "记录键") || eq_ci(line, alen, "mark") ||
            eq_ci(line, alen, "印章传送") || eq_ci(line, alen, "stampwarp") ||
            eq_ci(line, alen, "地图传送") || eq_ci(line, alen, "mapwarp") ||
            eq_ci(line, alen, "收集品标记") || eq_ci(line, alen, "markers")) {
            int is_toggle = eq_ci(line, alen, "收集品标记") || eq_ci(line, alen, "markers");
            int is_mark = eq_ci(line, alen, "记录键") || eq_ci(line, alen, "mark");
            int is_stamp = eq_ci(line, alen, "印章传送") || eq_ci(line, alen, "stampwarp") ||
                           eq_ci(line, alen, "地图传送") || eq_ci(line, alen, "mapwarp");
            char *v = eq + 1, *ve = end;
            for (char *c = v; c < end; c++)
                if (*c == '#' || (*c == ';' && c > v && is_space(c[-1]))) { ve = c; break; }
            if (!is_mark && !is_stamp && !is_toggle) g_nwarp = 0;
            while (v < ve) {
                while (v < ve && (is_space(*v) || *v == ',')) v++;
                char *t = v;
                while (v < ve && !is_space(*v) && *v != ',') v++;
                if (v == t) continue;
                int k = parse_key(t, (int)(v - t));
                if (k <= 0) { logs("第 "); logd(lineno); logs(" 行：不认识的按键 \""); logn(t, (int)(v - t)); logs("\"\r\n"); continue; }
                if (is_toggle) g_togglekey = (BYTE)k;
                else if (is_stamp) g_stampkey = (BYTE)k;
                else if (is_mark) g_markmod = (BYTE)k;
                else if (g_nwarp < 8) g_warpkey[g_nwarp++] = (BYTE)k;
            }
            continue;
        }
        if (eq_ci(line, alen, "标记范围") || eq_ci(line, alen, "markrange")) {
            char *v = eq + 1;
            while (v < end && is_space(*v)) v++;
            g_mark_all = (end - v >= 6 && eq_ci(v, 6, "全部")) || (end - v >= 3 && eq_ci(v, 3, "all"));
            continue;
        }
        int a = find_action(line, alen);
        if (a < 0) {
            logs("第 "); logd(lineno); logs(" 行：不认识的动作 \"");
            logn(line, (int)(ae - line)); logs("\"\r\n");
            continue;
        }

        /* value: keys separated by commas/spaces, until ; or # comment */
        char *v = eq + 1, *ve = v;
        while (ve < end && *ve != '#' && !(*ve == ';' && (ve == v || is_space(ve[-1])))) ve++;
        g_bound[a] = 1;
        g_nkeys[a] = 0;
        while (v < ve) {
            while (v < ve && (is_space(*v) || *v == ',')) v++;
            char *t = v;
            while (v < ve && !is_space(*v) && !(*v == ',' && v > t)) v++;
            if (v == t) continue;
            if (*t == '@') {                       /* on-screen label override */
                const BYTE *u = (const BYTE *)t + 1;
                WCHAR ch = 0;
                if (u[0] < 0x80) ch = u[0];
                else if ((u[0] & 0xE0) == 0xC0) ch = (WCHAR)(((u[0] & 0x1F) << 6) | (u[1] & 0x3F));
                else if ((u[0] & 0xF0) == 0xE0) ch = (WCHAR)(((u[0] & 0x0F) << 12) | ((u[1] & 0x3F) << 6) | (u[2] & 0x3F));
                if (ch && (const char *)u < v) g_label[a][0] = ch;
                continue;
            }
            int k = parse_key(t, (int)(v - t));
            if (k < 0) {
                logs("第 "); logd(lineno); logs(" 行：不认识的按键 \"");
                logn(t, (int)(v - t)); logs("\"\r\n");
            } else if (g_nkeys[a] < 4) {
                g_keys[a][g_nkeys[a]++] = (BYTE)k;
            }
        }
    }

    /* Keys to hide from the game:
     *  - every default key of an action you rebound (so the old key stops),
     *  - every key you assigned, if the game uses it for something
     *    (so pressing it only does what you assigned). */
    for (int a = 0; a < NACT; a++) {
        if (!g_bound[a]) continue;
        g_active = 1;
        for (int j = 0; j < MAXK && g_act[a].alias[j]; j++) g_clear[g_act[a].alias[j]] = 1;
        for (int j = 0; j < g_nkeys[a]; j++) {
            BYTE k = g_keys[a][j];
            for (int b = 0; b < NACT; b++)
                for (int m = 0; m < MAXK && g_act[b].alias[m]; m++)
                    if (g_act[b].alias[m] == k) g_clear[k] = 1;
        }
    }

    for (int a = 0; a < NACT; a++) {
        if (!g_bound[a]) continue;
        logs(g_act[a].zh); logs(" (");  logs(g_act[a].en); logs(") = ");
        if (!g_nkeys[a]) logs("无（已禁用）");
        for (int j = 0; j < g_nkeys[a]; j++) { if (j) logs(", "); logs("0x");
            const char *hx = "0123456789ABCDEF";
            char h[3] = {hx[g_keys[a][j] >> 4], hx[g_keys[a][j] & 15], 0}; logs(h); }
        logs("\r\n");
    }
}

/* ---------------- the hook ---------------- */

static GKS_FN g_real_gks;

static void warp_tick(const BYTE *in);
static void map_tick(const BYTE *in);

static BOOL hook_gks(BYTE *state) {
    BOOL ok = g_real_gks(state);
    if (!ok || !state) return ok;

    BYTE in[256];
    memcpy(in, state, 256);

    for (int k = 0; k < 256; k++) if (g_clear[k]) state[k] = 0;

    for (int a = 0; a < NACT; a++) {
        if (!g_bound[a]) continue;
        for (int j = 0; j < g_nkeys[a]; j++)
            if (in[g_keys[a][j]] & 0x80) { state[g_act[a].primary] |= 0x80; break; }
    }
    map_tick(in);
    if (g_nwarp || g_stampkey) warp_tick(in);
    return ok;
}

/* Replace USER32!GetKeyboardState in the game's import table. */
static int patch_iat(void) {
    BYTE *base = (BYTE *)GetModuleHandleW(0);
    if (!base || base[0] != 'M' || base[1] != 'Z') return 0;
    BYTE *nt = base + *(DWORD *)(base + 0x3C);
    if (*(DWORD *)nt != 0x4550) return 0;                 /* "PE\0\0" */
    if (*(WORD *)(nt + 24) != 0x20B) return 0;            /* PE32+ */
    DWORD imp_rva = *(DWORD *)(nt + 24 + 112 + 8);        /* DataDirectory[1] */
    if (!imp_rva) return 0;

    int patched = 0;
    for (DWORD *d = (DWORD *)(base + imp_rva); d[3]; d += 5) {
        const char *dll = (const char *)(base + d[3]);
        if (!eq_ci(dll, 10, "USER32.dll") || dll[10]) continue;
        QWORD *names = (QWORD *)(base + (d[0] ? d[0] : d[4]));
        QWORD *slots = (QWORD *)(base + d[4]);
        for (int i = 0; names[i]; i++) {
            if (names[i] >> 63) continue;                 /* by ordinal */
            const char *fn = (const char *)(base + (DWORD)names[i] + 2);
            if (!eq_ci(fn, 16, "GetKeyboardState") || fn[16]) continue;
            DWORD old;
            if (!VirtualProtect(&slots[i], 8, PAGE_READWRITE, &old)) continue;
            g_real_gks = (GKS_FN)slots[i];
            slots[i] = (QWORD)(ULONG_PTR)hook_gks;
            VirtualProtect(&slots[i], 8, old, &old);
            patched++;
        }
    }
    return patched;
}

static void install_prompts(void);

static DWORD worker(void *unused) {
    (void)unused;
    logs("AW-Remap v2 已加载\r\n");
    load_config();
    if (!g_active) {
        logs("keymap.ini 里没有有效的改键，游戏按原样运行。\r\n");
        flush_log();
        return 0;
    }
    /* The loader fills the import table before the game starts running,
       but wait a little just in case. */
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    FARPROC want = u32 ? GetProcAddress(u32, "GetKeyboardState") : 0;
    for (int tries = 0; tries < 100; tries++) {
        if (patch_iat()) {
            if (want && (FARPROC)g_real_gks != want)
                logs("注意：原 GetKeyboardState 地址和系统的不一致（可能有别的 mod 也在改键）。\r\n");
            logs("改键已生效。\r\n");
            install_prompts();
            flush_log();
            return 0;
        }
        Sleep(50);
    }
    logs("失败：在游戏里没找到 GetKeyboardState，游戏可能更新过了。\r\n");
    flush_log();
    return 0;
}


/* ---------------- on-screen button prompts ----------------
 * Same trick as MAXWELL: the game draws each prompt as one glyph from its
 * font; there is a glyph for every default key (Z, X, C, space, 1, 3) but
 * none for other keys or mouse buttons. For those we draw the blank "Z"
 * key cap, paint the Z over in black and write our own label on top. */

typedef void (*DrawBtnFn)(int x, int y, BYTE icon);
typedef void (*DrawTextFn)(int x, int y, const WCHAR *text);
typedef void (*PushFn)(DWORD v);
typedef void (*PopFn)(void);

static BYTE      *g_base, *g_text_end, *g_text_start;
static QWORD     *g_slots;                 /* -> pointer to the game state */
static DrawTextFn g_draw_text;
static PushFn     g_push_color, g_push_shader;
static PopFn      g_pop_color, g_pop_shader;
static DrawBtnFn  g_btn_orig, g_abtn_orig; /* trampolines */

enum { ICON_JUMP = 1, ICON_ACTION = 2, ICON_ITEM = 3, ICON_INVENTORY = 4, ICON_LB = 8, ICON_RB = 9 };

/* action index (g_act) for an icon, -1 if none */
static int icon_action(BYTE icon) {
    switch (icon) {
    case ICON_JUMP: return 4;  case ICON_ACTION: return 5; case ICON_ITEM: return 6;
    case ICON_INVENTORY: return 7; case ICON_LB: return 9; case ICON_RB: return 10;
    }
    return -1;
}
/* the game's own icon that shows key vk, 0 if none */
static BYTE key_icon(BYTE vk) {
    switch (vk) {
    case 0x20: return ICON_JUMP; case 'Z': return ICON_ACTION; case 'X': return ICON_ITEM;
    case 'C': return ICON_INVENTORY; case '1': return ICON_LB; case '3': return ICON_RB;
    }
    return 0;
}


static void key_label(int a, BYTE vk, WCHAR *out) {
    out[1] = 0;
    if (g_label[a][0]) { out[0] = g_label[a][0]; return; }
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) { out[0] = vk; return; }
    switch (vk) {
    case 0x01: out[0] = 'L'; return;   /* mouse left  */
    case 0x02: out[0] = 'R'; return;   /* mouse right */
    case 0x04: out[0] = 'M'; return;   /* mouse middle */
    case 0x05: out[0] = '4'; return;   /* mouse side (back) */
    case 0x06: out[0] = '5'; return;   /* mouse side (forward) */
    case 0x60: case 0x61: case 0x62: case 0x63: case 0x64:
    case 0x65: case 0x66: case 0x67: case 0x68: case 0x69: out[0] = (WCHAR)('0' + vk - 0x60); return;
    case 0xBA: out[0] = ';'; return; case 0xBC: out[0] = ','; return; case 0xBE: out[0] = '.'; return;
    case 0xBF: out[0] = '/'; return; case 0xDB: out[0] = '['; return; case 0xDD: out[0] = ']'; return;
    case 0xDE: out[0] = '\''; return; case 0xBD: out[0] = '-'; return; case 0xBB: out[0] = '='; return;
    }
    out[0] = '?';
}

static int keyboard_prompts(void) {
    BYTE *st = g_slots ? (BYTE *)(ULONG_PTR)*g_slots : 0;
    return st && st[0x466b74] == 3;
}

static void text_small(int x, int y, const WCHAR *t, DWORD color) {
    g_push_color(color);
    g_push_shader(0x29);
    g_draw_text(x, y, t);
    g_pop_shader();
    g_pop_color();
}

/* What to draw for icon: returns icon to pass to the game, and *label (or 0). */
static BYTE prompt_for(BYTE icon, WCHAR *label) {
    label[0] = 0;
    int a = icon_action(icon);
    if (a < 0 || !g_bound[a] || !g_nkeys[a] || !keyboard_prompts()) return icon;
    BYTE vk = g_keys[a][0];
    if (!g_label[a][0]) {
        BYTE native = key_icon(vk);
        if (native) return native;
    }
    key_label(a, vk, label);
    return ICON_ACTION;
}

static void hook_draw_button(int x, int y, BYTE icon) {
    WCHAR label[2];
    BYTE use = prompt_for(icon, label);
    g_btn_orig(x, y, use);
    if (label[0]) {
        text_small(x + 2, y + 2, L"Z", 0xff000000);
        text_small(x + 2, y + 2, label, 0xffffffff);
    }
}

static void hook_draw_action_button(int x, int y, BYTE icon) {
    WCHAR label[2];
    BYTE use = prompt_for(icon, label);
    g_abtn_orig(x, y, use);
    if (label[0]) {
        text_small(x - 7, y + 2, L"Z", 0xff000000);
        text_small(x - 7, y + 2, label, 0xffffffff);
    }
}

/* -- pattern search in the game's .text -- */

static BYTE *find(const char *hex) {
    BYTE pat[64]; BYTE any[64]; int n = 0;
    for (const char *p = hex; *p && n < 64;) {
        if (*p == ' ') { p++; continue; }
        if (p[0] == '?') { any[n] = 1; pat[n++] = 0; p += 2; continue; }
        int hv = 0;
        for (int i = 0; i < 2; i++) {
            char c = upc(p[i]);
            hv = hv * 16 + ((c >= '0' && c <= '9') ? c - '0' : c - 'A' + 10);
        }
        any[n] = 0; pat[n++] = (BYTE)hv; p += 2;
    }
    for (BYTE *q = g_text_start; q + n <= g_text_end; q++) {
        int i = 0;
        while (i < n && (any[i] || q[i] == pat[i])) i++;
        if (i == n) return q;
    }
    return 0;
}

static BYTE *func_start(BYTE *p) {
    if (!p) return 0;
    BYTE *f = (BYTE *)((ULONG_PTR)p & ~(ULONG_PTR)0xF);
    for (int i = 0; i < 0x400 && f > g_text_start; i++, f -= 0x10)
        if (f[-1] == 0xCC) return f;
    return 0;
}

static const BYTE g_prologue[16] = {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,
                                    0x56,0x57,0x55,0x53,0x48,0x83,0xEC,0x58};

/* Replace the first len (>=14) bytes of fn, which must equal expect and hold
   only position-independent instructions, with a jump to hook. Returns a
   trampoline that runs the original bytes and jumps back. */
static void *detour_n(BYTE *fn, void *hook, const BYTE *expect, int len) {
    if (!fn || len < 14 || len > 32) return 0;
    for (int i = 0; i < len; i++) if (fn[i] != expect[i]) return 0;
    BYTE *tr = (BYTE *)VirtualAlloc(0, 64, MEM_COMMIT_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) return 0;
    memcpy(tr, fn, len);
    tr[len] = 0xFF; tr[len + 1] = 0x25; tr[len + 2] = tr[len + 3] = tr[len + 4] = tr[len + 5] = 0;
    *(QWORD *)(tr + len + 6) = (QWORD)(ULONG_PTR)(fn + len);

    BYTE patch[32];
    patch[0] = 0xFF; patch[1] = 0x25; patch[2] = patch[3] = patch[4] = patch[5] = 0;
    *(QWORD *)(patch + 6) = (QWORD)(ULONG_PTR)hook;
    for (int i = 14; i < len; i++) patch[i] = 0x90;
    DWORD old;
    if (!VirtualProtect(fn, len, PAGE_EXECUTE_READWRITE, &old)) return 0;
    memcpy(fn, patch, len);
    VirtualProtect(fn, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, len);
    return tr;
}
static void *detour16(BYTE *fn, void *hook) { return detour_n(fn, hook, g_prologue, 16); }

static void install_warps(void);
static void install_map(void);

static void install_prompts(void) {
    g_base = (BYTE *)GetModuleHandleW(0);
    BYTE *nt = g_base + *(DWORD *)(g_base + 0x3C);
    WORD nsec = *(WORD *)(nt + 6), optsz = *(WORD *)(nt + 20);
    BYTE *sec = nt + 24 + optsz;
    for (int i = 0; i < nsec; i++, sec += 40) {
        if (sec[0] == '.' && sec[1] == 't' && sec[2] == 'e' && sec[3] == 'x' && sec[4] == 't') {
            g_text_start = g_base + *(DWORD *)(sec + 12);
            g_text_end = g_text_start + *(DWORD *)(sec + 8);
        }
    }
    if (!g_text_start) { logs("找不到游戏代码段，按键提示和传送点都没启用。\r\n"); return; }

    BYTE *s = find("48 8b 05 ?? ?? ?? ?? 48 8b ?? ?? ?? ?? ?? 48 89 8c 1f ec 05 00 00");
    if (s) g_slots = (QWORD *)(s + 7 + *(int *)(s + 3));
    g_draw_text   = (DrawTextFn)func_start(find("48 83 ec 58 89 4c 24 54"));
    g_push_color  = (PushFn)func_start(find("4c 63 80 8c dc 89 00 49 8d 50 01"));
    g_pop_color   = (PopFn)func_start(find("83 80 8c dc 89 00 ff c3"));
    g_push_shader = (PushFn)func_start(find("42 89 8c 80 4c dc 89 00 c3"));
    g_pop_shader  = (PopFn)func_start(find("83 80 68 dc 89 00 ff c3"));
    BYTE *btn  = func_start(find("48 83 ec 58 44 89 c5 41 89 d5"));
    BYTE *abtn = func_start(find("48 83 ec 58 44 89 c5 89 d6"));
    install_warps();
    install_map();

    if (!g_slots || !g_draw_text || !g_push_color || !g_pop_color || !g_push_shader ||
        !g_pop_shader || !btn || !abtn) {
        logs("按键提示：游戏版本不匹配，提示图标保持原样（改键不受影响）。\r\n");
        return;
    }
    g_btn_orig  = (DrawBtnFn)detour16(btn, (void *)hook_draw_button);
    g_abtn_orig = (DrawBtnFn)detour16(abtn, (void *)hook_draw_action_button);
    if (g_btn_orig && g_abtn_orig) logs("按键提示已改成你的键位。\r\n");
    else logs("按键提示：部分函数无法挂钩，可能有别的 mod 已经改过。\r\n");
}

/* ---------------- custom waypoints ----------------
 * Hold the mark key (Shift) + F1..F4 to remember where you stand,
 * F1..F4 to go back. Uses the game's own pending-warp fields in player
 * data (target map/room/position + flag bit 0x08), i.e. the same path the
 * game's own teleports use. Runs on the game thread, inside the keyboard
 * read, so nothing races the game. Saved per save slot in awwarp.txt. */

typedef int (*CurMapFn)(void);
static CurMapFn g_cur_map;
static int  g_warp_ready;
static BYTE g_prev[256];

typedef struct { int used, map, rx, ry, x, y; } Waypoint;
static Waypoint g_wp[4][8];               /* [save slot][waypoint] */

static int parse_int(const char **pp) {
    const char *p = *pp; int neg = 0, v = 0;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '-') { neg = 1; p++; }
    while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
    *pp = p;
    return neg ? -v : v;
}

static void load_waypoints(void) {
    static WCHAR path[1024];
    static char buf[4096];
    DWORD got = 0;
    sibling_path(path, L"awwarp.txt");
    HANDLE f = path[0] ? CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0) : INVALID_HANDLE;
    if (f == INVALID_HANDLE) return;
    ReadFile(f, buf, sizeof(buf) - 1, &got, 0);
    CloseHandle(f);
    buf[got] = 0;
    const char *p = buf;
    while (*p) {
        int sl = parse_int(&p), i = parse_int(&p);
        Waypoint w; w.used = 1;
        w.map = parse_int(&p); w.rx = parse_int(&p); w.ry = parse_int(&p);
        w.x = parse_int(&p); w.y = parse_int(&p);
        if (sl >= 0 && sl < 4 && i >= 0 && i < 8) g_wp[sl][i] = w;
        while (*p && *p != '\n') p++;
        if (*p) p++;
    }
}

static void put_int(char *b, int *n, int v) {
    char t[12]; int k = 0;
    if (v < 0) { b[(*n)++] = '-'; v = -v; }
    do { t[k++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (k) b[(*n)++] = t[--k];
    b[(*n)++] = ' ';
}

static void save_waypoints(void) {
    static WCHAR path[1024];
    static char buf[4096];
    int n = 0;
    for (int sl = 0; sl < 4; sl++)
        for (int i = 0; i < 8; i++) {
            Waypoint *w = &g_wp[sl][i];
            if (!w->used) continue;
            put_int(buf, &n, sl); put_int(buf, &n, i); put_int(buf, &n, w->map);
            put_int(buf, &n, w->rx); put_int(buf, &n, w->ry); put_int(buf, &n, w->x); put_int(buf, &n, w->y);
            buf[n - 1] = '\r'; buf[n++] = '\n';
        }
    sibling_path(path, L"awwarp.txt");
    if (!path[0]) return;
    HANDLE f = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    if (f == INVALID_HANDLE) return;
    DWORD w;
    WriteFile(f, buf, (DWORD)n, &w, 0);
    CloseHandle(f);
}

typedef unsigned short (*TileFlagsFn)(int x, int y, unsigned short mask);
static TileFlagsFn g_tile_flags;

#define SLOT_SIZE   0x27010
#define ICON_DIAMOND 3
#define ICON_QUESTION 7

/* pending landing fix-up after a map-stamp warp */
static int g_pend, g_pend_frames, g_pend_rx, g_pend_ry, g_pend_tx, g_pend_ty;

/* The game's warp code is gated by "test al,8 / jne do_warp". The flag byte is
   rewritten every frame, so (like MAXWELL) we turn that jne into a jmp until
   the player has arrived, then put it back. */
static BYTE *g_warp_jne;
/* read by our stub inside the game's warp check: {active, pad, room x,y, pos x,y, map} */
static volatile int g_req[8];
static int   g_diag;   /* frames left to log after a warp */
static int   g_armed, g_armed_frames, g_arm_rx, g_arm_ry, g_arm_x, g_arm_y;

static void set_gate(BYTE op) {
    DWORD old;
    if (!g_warp_jne || *g_warp_jne == op) return;
    if (!VirtualProtect(g_warp_jne, 1, PAGE_EXECUTE_READWRITE, &old)) return;
    *g_warp_jne = op;
    VirtualProtect(g_warp_jne, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), g_warp_jne, 1);
}

static BYTE *save_slot(BYTE *S) { return S + 0x418 + SLOT_SIZE * S[0x40c]; }

static int revealed(BYTE *sv, int mx, int my) {
    if (mx < 0 || my < 0 || mx >= 800 || my >= 528) return 0;
    int i = my * 800 + mx;
    return (sv[0x3ec + (i >> 3)] >> (i & 7)) & 1;
}

/* stamps: count u8 @0x225, entries {s16 x, s16 y, u16 icon} @0x228 */
static void stamp_remove(BYTE *sv, int idx) {
    int n = sv[0x225];
    if (idx < 0 || idx >= n) return;
    short *e = (short *)(sv + 0x228);
    e[idx * 3 + 0] = e[(n - 1) * 3 + 0];
    e[idx * 3 + 1] = e[(n - 1) * 3 + 1];
    e[idx * 3 + 2] = e[(n - 1) * 3 + 2];
    sv[0x225] = (BYTE)(n - 1);
}
static int stamp_find(BYTE *sv, int x, int y, int icon) {
    short *e = (short *)(sv + 0x228);
    for (int i = 0; i < sv[0x225]; i++)
        if (e[i * 3] == x && e[i * 3 + 1] == y && (e[i * 3 + 2] & 0xFF) == icon) return i;
    return -1;
}
static void stamp_add(BYTE *sv, int x, int y, int icon) {
    int n = sv[0x225];
    if (n >= 64) return;
    short *e = (short *)(sv + 0x228);
    e[n * 3] = (short)x; e[n * 3 + 1] = (short)y; e[n * 3 + 2] = (short)icon;
    sv[0x225] = (BYTE)(n + 1);
}

static int is_wp_stamp(BYTE slot, int sx, int sy, int icon) {
    if (icon != ICON_DIAMOND || slot >= 4) return 0;
    for (int i = 0; i < 8; i++) {
        Waypoint *w = &g_wp[slot][i];
        if (w->used && w->map == 0 && w->rx * 40 + w->x / 8 - 3 == sx && w->ry * 22 + w->y / 8 - 3 == sy) return 1;
    }
    return 0;
}

static void start_warp(BYTE *S, int map, int rx, int ry, int x, int y) {
    (void)S;
    g_req[2] = rx; g_req[3] = ry; g_req[4] = x; g_req[5] = y; g_req[6] = map;
    __asm__ volatile("" ::: "memory");
    g_req[0] = 1;                    /* the stub consumes it on the game thread */
    g_diag = 9;
    logs("传送请求: 图层 "); logd(map); logs(" 房间 "); logd(rx); logs(","); logd(ry);
    logs(" 坐标 "); logd(x); logs(","); logd(y); logs("\r\n");
}

static int solid(int x, int y) {
    if (x < 0 || x > 39 || y < 0 || y > 21) return 1;
    return (g_tile_flags(x, y, 0x0F) & 0x0F) != 0;
}

/* After arriving: move the player to the nearest free tile with floor under it. */
static void fix_landing(BYTE *S) {
    BYTE *pl = S + 0x93670;
    float *pos = (float *)pl, *vel = (float *)(pl + 8);
    int bx = -1, by = -1;
    for (int r = 0; r <= 40 && bx < 0; r++)
        for (int dy = -r; dy <= r && bx < 0; dy++)
            for (int dx = -r; dx <= r; dx++) {
                if ((dx < 0 ? -dx : dx) != r && (dy < 0 ? -dy : dy) != r) continue;
                int x = g_pend_tx + dx, y = g_pend_ty + dy;
                if (x < 0 || x > 39 || y < 0 || y > 21) continue;
                if (!solid(x, y) && solid(x, y + 1)) { bx = x; by = y; break; }
            }
    if (bx < 0) return;                       /* nothing better: stay put */
    pos[0] = (float)(bx * 8); pos[1] = (float)(by * 8);
    vel[0] = vel[1] = 0;
}

static int map_is_open(void);

static void warp_tick(const BYTE *in) {
    if (!g_warp_ready) return;
    BYTE *S = (BYTE *)(ULONG_PTR)*g_slots;
    if (!S || S[0x40c] >= 4) { for (int k = 0; k < 256; k++) g_prev[k] = in[k] & 0x80; return; }

    BYTE  slot = S[0x40c];
    BYTE *sv   = save_slot(S);
    BYTE *pl   = S + 0x93670;
    float *pos = (float *)(pl + 0x00);
    int   *room = (int *)(pl + 0x20);
    int mod = (in[g_markmod] & 0x80) != 0;

    if (g_diag > 0) {
        int *w = (int *)(pl + 0x34);
        logs("  帧"); logd(9 - g_diag); logs(": 房间 "); logd(room[0]); logs(","); logd(room[1]);
        logs(" 坐标 "); logd((int)pos[0]); logs(","); logd((int)pos[1]);
        logs(" 目标 "); logd(w[0]); logs(","); logd(w[1]); logs(" / "); logd(w[2]); logs(","); logd(w[3]);
        logs(" 图层 "); logd(w[4]); logs("/"); logd(g_cur_map());
        logs(" 标志 "); logd(pl[0x8955]); logs(" 请求 "); logd(g_req[0]); logs("\r\n");
        if (--g_diag == 0) flush_log();
    }


    /* landing fix-up, a couple of frames after the room changed */
    if (g_pend && !g_armed) {
        if (room[0] == g_pend_rx && room[1] == g_pend_ry) {
            if (++g_pend_frames >= 2) { if (g_tile_flags) fix_landing(S); g_pend = 0; }
        } else if (++g_pend_frames > 240) g_pend = 0;
    }

    for (int i = 0; i < g_nwarp; i++) {
        BYTE k = g_warpkey[i];
        if (!(in[k] & 0x80) || g_prev[k]) continue;
        Waypoint *w = &g_wp[slot][i];
        if (mod) {
            int map = g_cur_map();
            if (w->used && w->map == 0) {          /* move its map marker */
                int j = stamp_find(sv, w->rx * 40 + w->x / 8 - 3, w->ry * 22 + w->y / 8 - 3, ICON_DIAMOND);
                if (j >= 0) stamp_remove(sv, j);
            }
            w->used = 1; w->map = map; w->rx = room[0]; w->ry = room[1];
            w->x = (int)pos[0]; w->y = (int)pos[1];
            if (map == 0)
                stamp_add(sv, w->rx * 40 + w->x / 8 - 3, w->ry * 22 + w->y / 8 - 3, ICON_DIAMOND);
            save_waypoints();
        } else if (w->used) {
            start_warp(S, w->map, w->rx, w->ry, w->x, w->y);
        }
    }

    if (g_stampkey && (in[g_stampkey] & 0x80) && !g_prev[g_stampkey] && !map_is_open()) {
        short *e = (short *)(sv + 0x228);
        int found = 0;
        for (int j = sv[0x225] - 1; j >= 0; j--) {          /* newest stamp */
            int icon = e[j * 3 + 2] & 0xFF;
            if (is_wp_stamp(slot, e[j * 3], e[j * 3 + 1], icon)) continue;
            int mx = e[j * 3] + 3, my = e[j * 3 + 1] + 3;
            found = 1;
            logs("印章传送: 印章 "); logd(mx); logs(","); logd(my);
            if (!revealed(sv, mx, my)) { logs(" 未探索，不传送\r\n"); break; }
            int rx = mx / 40, ry = my / 22, tx = mx % 40, ty = my % 22;
            if (icon == ICON_QUESTION) stamp_remove(sv, j);
            start_warp(S, 0, rx, ry, tx * 8, ty * 8);
            g_pend = 1; g_pend_frames = 0; g_pend_rx = rx; g_pend_ry = ry; g_pend_tx = tx; g_pend_ty = ty;
            break;
        }
        if (!found) logs("印章传送: 地图上没有可用的印章\r\n");
        flush_log();
    }

    for (int i = 0; i < g_nwarp; i++) g_prev[g_warpkey[i]] = in[g_warpkey[i]] & 0x80;
    if (g_stampkey) g_prev[g_stampkey] = in[g_stampkey] & 0x80;
}

/* Replace the game's
 *   mov al,[rsi+0x26b1d]; test al,8; jne WARP; test r15b,r15b; jne MOVED; jmp NONE
 * (24 bytes at g) with a jump to a stub that first applies a pending request
 * from g_req to the player data (rsi = game state), then does the same tests. */
static BYTE *emit_jmp(BYTE *p, BYTE *to) {
    p[0] = 0xFF; p[1] = 0x25; p[2] = p[3] = p[4] = p[5] = 0;
    *(QWORD *)(p + 6) = (QWORD)(ULONG_PTR)to;
    return p + 14;
}

static int install_warp_stub(BYTE *g) {
    BYTE *t_warp  = g + 10 + (signed char)g[9];
    BYTE *t_moved = g + 19 + *(int *)(g + 15);
    BYTE *t_none  = g + 24 + *(int *)(g + 20);
    BYTE *st = (BYTE *)VirtualAlloc(0, 256, MEM_COMMIT_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!st) return 0;
    BYTE *p = st, *je_fix;
    *p++ = 0x50;                                     /* push rax */
    *p++ = 0x51;                                     /* push rcx */
    *p++ = 0x48; *p++ = 0xB8;                        /* movabs rax, &g_req */
    *(QWORD *)p = (QWORD)(ULONG_PTR)g_req; p += 8;
    *p++ = 0x83; *p++ = 0x38; *p++ = 0x00;           /* cmp dword [rax], 0 */
    *p++ = 0x74; je_fix = p++;                       /* je no_req */
    *p++ = 0xC7; *p++ = 0x00; *(DWORD *)p = 0; p += 4;          /* mov dword [rax], 0 */
    *p++ = 0x48; *p++ = 0x8B; *p++ = 0x48; *p++ = 0x08;          /* mov rcx,[rax+8]  */
    *p++ = 0x48; *p++ = 0x89; *p++ = 0x8E; *(DWORD *)p = 0x1e1fc; p += 4;  /* mov [rsi+warp_room],rcx */
    *p++ = 0x48; *p++ = 0x8B; *p++ = 0x48; *p++ = 0x10;          /* mov rcx,[rax+16] */
    *p++ = 0x48; *p++ = 0x89; *p++ = 0x8E; *(DWORD *)p = 0x1e204; p += 4;  /* mov [rsi+warp_pos],rcx */
    *p++ = 0x8B; *p++ = 0x48; *p++ = 0x18;                       /* mov ecx,[rax+24] */
    *p++ = 0x89; *p++ = 0x8E; *(DWORD *)p = 0x1e20c; p += 4;     /* mov [rsi+warp_map],ecx */
    *p++ = 0x80; *p++ = 0x8E; *(DWORD *)p = 0x26b1d; p += 4; *p++ = 0x08;  /* or byte [rsi+flags],8 */
    *je_fix = (BYTE)(p - (je_fix + 1));
    *p++ = 0x59;                                     /* pop rcx */
    *p++ = 0x58;                                     /* pop rax */
    *p++ = 0x8A; *p++ = 0x86; *(DWORD *)p = 0x26b1d; p += 4;     /* mov al,[rsi+flags] */
    *p++ = 0xA8; *p++ = 0x08;                        /* test al,8 */
    *p++ = 0x74; *p++ = 14;                          /* je +14 */
    p = emit_jmp(p, t_warp);
    *p++ = 0x45; *p++ = 0x84; *p++ = 0xFF;           /* test r15b,r15b */
    *p++ = 0x74; *p++ = 14;                          /* je +14 */
    p = emit_jmp(p, t_moved);
    p = emit_jmp(p, t_none);

    BYTE patch[24];
    emit_jmp(patch, st);
    for (int i = 14; i < 24; i++) patch[i] = 0xCC;
    DWORD old;
    if (!VirtualProtect(g, 24, PAGE_EXECUTE_READWRITE, &old)) return 0;
    memcpy(g, patch, 24);
    VirtualProtect(g, 24, old, &old);
    FlushInstructionCache(GetCurrentProcess(), g, 24);
    return 1;
}

static void install_warps(void) {
    if (!g_nwarp && !g_stampkey) return;
    /* "mov ebx,[rsi+0x1e20c]; call current_map" inside the game's warp code */
    BYTE *p = find("8b 9e 0c e2 01 00 e8 ?? ?? ?? ?? 39 c3");
    BYTE *chk = find("8a 86 1d 6b 02 00 a8 08 75 0e 45 84 ff 0f 85 ?? ?? ?? ?? e9");
    if (chk && !install_warp_stub(chk)) chk = 0;
    if (p) g_cur_map = (CurMapFn)(p + 11 + *(int *)(p + 7));
    if (!p || !chk || !g_slots) { logs("自定义传送点：游戏版本不匹配，没有启用。\r\n"); return; }
    g_tile_flags = (TileFlagsFn)find("44 89 c0 83 fa 15 41 b8 15 00 00 00");
    if (!g_tile_flags) logs("找不到地形检测函数，印章传送落地时不会自动避开墙。\r\n");
    load_waypoints();
    g_warp_ready = 1;
    if (g_stampkey) logs("地图印章传送已启用。\r\n");
    logs("自定义传送点已启用（"); logd(g_nwarp); logs(" 个）。\r\n");
}

/* ---------------- map screen: markers + cursor teleport ----------------
 * The game's map screen function (one call per frame while the map is open)
 * gets: rdx = view {+4 pan x, +8 pan y, +0xc zoom}, r8 = cursor {+8 x, +0xc y}
 * in 320x180 screen pixels, r9 = current save slot. It also draws the map,
 * so anything we draw after it lands on top.
 * Map space: 1 map pixel = 1 tile; room = 40 x 22 map pixels; 800 x 528. */

typedef ULONG_PTR (*MapFn)(void *, void *, void *, void *);
static MapFn  g_map_orig;
static float *g_view, *g_cursor;
static int    g_frame, g_map_frame = -100;
static int    g_show = 1;
static int    g_map_ready;
static QWORD *g_layer_base;

static int map_is_open(void) { return g_map_ready && g_frame - g_map_frame <= 2; }

enum { CAT_EGG, CAT_EGG65, CAT_EQUIP, CAT_ITEM, CAT_BUNNY, CAT_HEAD, CAT_SQUIRREL,
       CAT_CANDLE, CAT_SECRET, NCAT };
/* colors are 0xAABBGGRR; icons are the game's own map-stamp icons:
   0 chest 1 heart 2 skull 3 diamond 4 spiral 5 flame 6 grid 7 question */
static const DWORD g_cat_color[NCAT] = {
    0xff30d0ff, 0xffffffff, 0xff3090ff, 0xff3090ff, 0xffc080ff,
    0xff60ff60, 0xff4080c0, 0xffffff80, 0xffc0c0c0 };
static const BYTE g_cat_icon[NCAT] = { 0, 0, 3, 3, 1, 2, 4, 5, 6 };

typedef void (*SpriteFn)(QWORD xy, WORD id, int a, BYTE b, BYTE c, BYTE d);
static SpriteFn g_draw_sprite;
static WORD    *g_stamp_sprites;
static BYTE     g_room_seen[24][20];

static void draw_icon(int x, int y, int icon, DWORD color) {
    union { float f[2]; QWORD q; } p;
    p.f[0] = (float)x; p.f[1] = (float)y;
    g_push_color(color);
    g_draw_sprite(p.q, g_stamp_sprites[icon], 0, 0, 0, 0);
    g_pop_color();
}

static void calc_room_seen(BYTE *sv) {
    for (int ry = 0; ry < 24; ry++)
        for (int rx = 0; rx < 20; rx++) {
            int any = 0;
            for (int y = 0; y < 22 && !any; y++) {
                BYTE *row = sv + 0x3ec + (ry * 22 + y) * 100 + rx * 5;
                any = row[0] | row[1] | row[2] | row[3] | row[4];
            }
            g_room_seen[ry][rx] = (BYTE)(any != 0);
        }
}


typedef struct { BYTE cat, bit; short mx, my; } Marker;
static Marker g_mk[600];
static int    g_nmk;

#define MAP_SIZE   0x1b8f84
#define ROOM_SIZE  0x1b88

/* Collect every tile with this id on map 0 in MAXWELL's order:
   room y, room x, tile y, tile x, layer. Writes up to max map positions. */
static int collect_tiles(BYTE *map, WORD id, short *mx, short *my, int max) {
    int n = 0;
    WORD rooms = *(WORD *)map;
    int *lookup = (int *)(map + 4 + 256 * ROOM_SIZE);
    for (int ry = 0; ry < 24; ry++)
        for (int rx = 0; rx < 20; rx++) {
            int r = lookup[ry * 20 + rx];
            if (r < 0 || r >= rooms) continue;
            BYTE *room = map + 4 + r * ROOM_SIZE;
            if (room[0] != rx || room[1] != ry) continue;
            for (int y = 0; y < 22; y++)
                for (int x = 0; x < 40; x++)
                    for (int l = 0; l < 2; l++) {
                        WORD t = *(WORD *)(room + 8 + ((l * 22 + y) * 40 + x) * 4);
                        if (t != id) continue;
                        if (n < max) { mx[n] = (short)(rx * 40 + x); my[n] = (short)(ry * 22 + y); }
                        n++;
                    }
        }
    return n;
}

static void add_marker(int cat, int bit, int mx, int my) {
    if (g_nmk >= (int)(sizeof(g_mk) / sizeof(g_mk[0]))) return;
    g_mk[g_nmk].cat = (BYTE)cat; g_mk[g_nmk].bit = (BYTE)bit;
    g_mk[g_nmk].mx = (short)mx;  g_mk[g_nmk].my = (short)my;
    g_nmk++;
}

static void add_nth(int cat, int bit, BYTE *map, WORD id, int n, int dx, int dy) {
    static short xs[128], ys[128];
    int c = collect_tiles(map, id, xs, ys, 128);
    if (n < c && n < 128) add_marker(cat, bit, xs[n] + dx, ys[n] + dy);
}

static void build_markers(void) {
    BYTE *lb = (BYTE *)(ULONG_PTR)*g_layer_base;
    if (!lb) return;
    BYTE *map = lb + 0x2d0;                       /* map 0 = the main world */
    static short xs[128], ys[128];
    g_nmk = 0;

    int c = collect_tiles(map, 90, xs, ys, 128);   /* eggs, in bit order */
    for (int i = 0; i < c && i < 64; i++) add_marker(CAT_EGG, i, xs[i], ys[i]);
    add_nth(CAT_EGG65, 20, map, 711, 0, 0, 0);

    static const WORD equip[13] = {0, 383, 169, 109, 634, 381, 162, 334, 417, 466, 637, 643, 323};
    for (int b = 1; b < 13; b++) add_nth(CAT_EQUIP, b, map, equip[b], 0, 0, 0);
    static const WORD items[8] = {382, 469, 32, 257, 617, 618, 679, 780};
    for (int b = 0; b < 8; b++) add_nth(CAT_ITEM, b, map, items[b], 0, 0, 0);

    static const struct { WORD t; BYTE n, bit; } bun[] = {
        {550,11,0},{550,3,2},{550,0,3},{117,10,4},{550,10,6},{550,5,7},{482,0,8},
        {797,0,9},{550,13,10},{550,9,11},{293,0,15},{580,0,22},{798,0,25},
        {550,4,30},{550,2,31} };
    for (unsigned i = 0; i < sizeof(bun) / sizeof(bun[0]); i++)
        add_nth(CAT_BUNNY, bun[i].bit, map, bun[i].t, bun[i].n, 0, 0);

    /* animal heads: bit (i+1) of "seen" byte; tile 425 nth, squirrel head = 779 */
    static const signed char head_n[8] = {-1, 5, 3, 1, 0, 2, -2, 4};
    for (int i = 0; i < 8; i++) {
        if (head_n[i] == -1) continue;
        if (head_n[i] == -2) add_nth(CAT_HEAD, i + 1, map, 779, 0, 0, 0);
        else add_nth(CAT_HEAD, i + 1, map, 425, head_n[i], 0, 0);
    }

    c = collect_tiles(map, 583, xs, ys, 128);
    for (int i = 0; i < c && i < 16; i++) add_marker(CAT_SQUIRREL, i, xs[i], ys[i]);
    c = collect_tiles(map, 37, xs, ys, 128);
    for (int i = 0; i < c && i < 16; i++) add_marker(CAT_CANDLE, i, xs[i], ys[i]);

    /* hidden passages: tiles whose UV flags have "hidden" (bit 10);
       one marker per connected patch per room */
    BYTE *uvs = (BYTE *)(ULONG_PTR)*(QWORD *)(lb + 0x89d068);
    if (uvs) {
        WORD rooms = *(WORD *)map;
        static BYTE hid[22][40], seen[22][40];
        static BYTE qx[880], qy[880];
        for (int r = 0; r < rooms; r++) {
            BYTE *room = map + 4 + r * ROOM_SIZE;
            int rx = room[0], ry = room[1], any = 0;
            for (int y = 0; y < 22; y++)
                for (int x = 0; x < 40; x++) {
                    hid[y][x] = 0; seen[y][x] = 0;
                    for (int l = 0; l < 2; l++) {
                        WORD t = *(WORD *)(room + 8 + ((l * 22 + y) * 40 + x) * 4);
                        if (t && (*(WORD *)(uvs + t * 10 + 8) & 0x400)) { hid[y][x] = 1; any = 1; }
                    }
                }
            if (!any) continue;
            for (int y = 0; y < 22; y++)
                for (int x = 0; x < 40; x++) {
                    if (!hid[y][x] || seen[y][x]) continue;
                    int h = 0, t = 0, sx = 0, sy = 0;
                    qx[t] = (BYTE)x; qy[t++] = (BYTE)y; seen[y][x] = 1;
                    while (h < t) {
                        int cx = qx[h], cy = qy[h++];
                        sx += cx; sy += cy;
                        static const int dx4[4] = {1, -1, 0, 0}, dy4[4] = {0, 0, 1, -1};
                        for (int k = 0; k < 4; k++) {
                            int nx = cx + dx4[k], ny = cy + dy4[k];
                            if (nx < 0 || nx > 39 || ny < 0 || ny > 21) continue;
                            if (!hid[ny][nx] || seen[ny][nx]) continue;
                            seen[ny][nx] = 1; qx[t] = (BYTE)nx; qy[t++] = (BYTE)ny;
                        }
                    }
                    if (t >= 2) add_marker(CAT_SECRET, 0, rx * 40 + sx / t, ry * 22 + sy / t);
                }
        }
    }
}

/* still to find? (reads the save slot the game is using right now) */
static int marker_open(const Marker *m, BYTE *sv) {
    switch (m->cat) {
    case CAT_EGG:      return !((*(QWORD *)(sv + 0x188) >> m->bit) & 1);
    case CAT_EGG65:    return !((*(DWORD *)(sv + 0x1ec) >> 20) & 1);
    case CAT_EQUIP:    return !((*(WORD *)(sv + 0x1dc) >> m->bit) & 1);
    case CAT_ITEM:     return !((sv[0x1de] >> m->bit) & 1);
    case CAT_BUNNY:    return !((*(DWORD *)(sv + 0x198) >> m->bit) & 1);
    case CAT_HEAD:     return !((sv[0x223] >> m->bit) & 1);
    case CAT_SQUIRREL: return !((*(WORD *)(sv + 0x19c) >> m->bit) & 1);
    case CAT_CANDLE:   return !((*(WORD *)(sv + 0x1e0) >> m->bit) & 1);
    case CAT_SECRET:   return !revealed(sv, m->mx, m->my);
    }
    return 0;
}

static void map_to_screen(float mx, float my, float *sx, float *sy) {
    float zoom = g_view[3];
    *sx = (mx - 160.0f + g_view[1]) * zoom + 160.0f;
    *sy = (my - 90.0f + g_view[2]) * zoom + 90.0f;
}

static ULONG_PTR hook_map(void *ui, void *view, void *cursor, void *slot) {
    ULONG_PTR r = g_map_orig(ui, view, cursor, slot);
    g_view = (float *)view; g_cursor = (float *)cursor;
    int just_opened = g_frame - g_map_frame > 2;
    static int built;
    if (!built) { build_markers(); built = 1;               /* map data never changes */
                  logs("收集品标记: 共 "); logd(g_nmk); logs(" 个\r\n"); flush_log(); }
    g_map_frame = g_frame;
    if (just_opened) { BYTE *S = (BYTE *)(ULONG_PTR)*g_slots; if (S) calc_room_seen(save_slot(S)); }
    return r;
}

/* The map is actually drawn later in the frame by its own function; draw our
   markers right after it so they end up on top. It takes 5 arguments. */
typedef ULONG_PTR (*MapRenderFn)(void *, void *, void *, void *, void *);
static MapRenderFn g_render_orig;

static ULONG_PTR hook_map_render(void *a, void *b, void *c, void *d, void *e) {
    ULONG_PTR r = g_render_orig(a, b, c, d, e);
    if (!g_show || !map_is_open() || !g_view || !g_draw_sprite || !g_stamp_sprites) return r;
    BYTE *S = (BYTE *)(ULONG_PTR)*g_slots;
    if (!S) return r;
    BYTE *sv = save_slot(S);
    for (int i = 0; i < g_nmk; i++) {
        const Marker *m = &g_mk[i];
        if (!g_mark_all && !g_room_seen[m->my / 22][m->mx / 40]) continue;
        if (!marker_open(m, sv)) continue;
        float x, y;
        map_to_screen(m->mx + 0.5f, m->my + 0.5f, &x, &y);
        if (x < 12 || x > 308 || y < 13 || y > 152) continue;   /* inside the map frame */
        draw_icon((int)x - 3, (int)y - 3, g_cat_icon[m->cat], g_cat_color[m->cat]);
    }
    return r;
}

static int g_defer, g_defer_mx, g_defer_my;

static void map_tick(const BYTE *in) {
    static BYTE prev_toggle, prev_go;
    g_frame++;
    if (!g_map_ready) return;
    /* cursor warp: wait until the map is closed and the game is running again */
    if (g_defer && g_frame - g_map_frame > 10) {
        BYTE *S = (BYTE *)(ULONG_PTR)*g_slots;
        g_defer = 0;
        if (S && !g_armed) {
            int rx = g_defer_mx / 40, ry = g_defer_my / 22, tx = g_defer_mx % 40, ty = g_defer_my % 22;
            start_warp(S, 0, rx, ry, tx * 8, ty * 8);
            g_pend = 1; g_pend_frames = 0; g_pend_rx = rx; g_pend_ry = ry; g_pend_tx = tx; g_pend_ty = ty;
        }
    }
    if (g_togglekey) {
        int d = (in[g_togglekey] & 0x80) != 0;
        if (d && !prev_toggle) g_show = !g_show;
        prev_toggle = (BYTE)d;
    }
    if (g_stampkey) {
        int d = (in[g_stampkey] & 0x80) != 0;
        if (d && !prev_go && map_is_open() && g_view && g_cursor && g_warp_ready) {
            BYTE *S = (BYTE *)(ULONG_PTR)*g_slots;
            if (S && S[0x40c] < 4) {
                BYTE *sv = save_slot(S);
                float zoom = g_view[3];
                int cx = (int)g_cursor[2], cy = (int)g_cursor[3];
                int mx = (int)((cx - 160.0f) / zoom + 160.0f - g_view[1]);
                int my = (int)((cy - 90.0f) / zoom + 90.0f - g_view[2]);
                logs("地图传送: 光标 "); logd(cx); logs(","); logd(cy);
                logs(" 视角 "); logd((int)(g_view[1] * 100)); logs(","); logd((int)(g_view[2] * 100));
                logs(" 缩放x100 "); logd((int)(zoom * 100)); logs(" -> 地图 "); logd(mx); logs(","); logd(my);
                {
                    short *e = (short *)(sv + 0x228);
                    int best = -1, bd = 99;
                    for (int j = 0; j < sv[0x225]; j++) {
                        int dx = e[j * 3] + 3 - mx, dy = e[j * 3 + 1] + 3 - my;
                        int d = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
                        if (d <= 5 && d < bd) { bd = d; best = j; }
                    }
                    if (best >= 0) {
                        mx = e[best * 3] + 3; my = e[best * 3 + 1] + 3;
                        logs(" | 对准印章 "); logd(mx); logs(","); logd(my);
                    }
                }
                if (revealed(sv, mx, my)) {
                    g_defer = 1; g_defer_mx = mx; g_defer_my = my;
                    logs(" 关地图后传送\r\n");
                } else logs(" 未探索，不传送\r\n");
                flush_log();
            }
        }
        prev_go = (BYTE)d;
    }
}

static void install_map(void) {
    static const BYTE pro[19] = {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,
                                 0x55,0x53,0x48,0x81,0xEC,0xF8,0x00,0x00,0x00};
    if (!g_warp_ready || !g_draw_text || !g_push_color || !g_pop_color || !g_push_shader || !g_pop_shader) {
        logs("地图功能：缺少依赖，没有启用。\r\n"); return; }
    if (!g_cur_map || ((BYTE *)g_cur_map)[0] != 0x48 || ((BYTE *)g_cur_map)[1] != 0x8B ||
        ((BYTE *)g_cur_map)[2] != 0x05) { logs("地图功能：游戏版本不匹配，没有启用。\r\n"); return; }
    g_layer_base = (QWORD *)((BYTE *)g_cur_map + 7 + *(int *)((BYTE *)g_cur_map + 3));
    g_draw_sprite = (SpriteFn)find("48 83 ec 38 44 89 c0 41 89 d0 44 8a 54 24 60");
    BYTE *t = find("4c 8d 35 ?? ?? ?? ?? 31 ed eb");
    if (t) g_stamp_sprites = (WORD *)(t + 7 + *(int *)(t + 3));
    if (!g_draw_sprite || !g_stamp_sprites) logs("收集品标记：找不到图标函数，标记不会显示。\r\n");
    BYTE *fn = func_start(find("41 80 bf 25 02 00 00 3f"));
    g_map_orig = (MapFn)detour_n(fn, (void *)hook_map, pro, 19);
    if (!g_map_orig) { logs("地图功能：挂钩失败，没有启用。\r\n"); return; }
    static const BYTE rpro[19] = {0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,
                                  0x55,0x53,0x48,0x81,0xEC,0x28,0x01,0x00,0x00};
    BYTE *rs = find("49 8d bd 2c 02 00 00");      /* inside the stamp drawing loop */
    BYTE *rf = 0;
    for (BYTE *q = rs; q && q > rs - 0x4000 && q > g_text_start; q--) {
        int ok = q[-1] == 0xCC;
        for (int i = 0; ok && i < 19; i++) ok = q[i] == rpro[i];
        if (ok) { rf = q; break; }
    }
    g_render_orig = (MapRenderFn)detour_n(rf, (void *)hook_map_render, rpro, 19);
    if (!g_render_orig) logs("收集品标记：找不到地图绘制函数，标记不会显示。\r\n");
    g_map_ready = 1;
    logs("地图光标传送和收集品标记已启用。\r\n");
}

/* ---------------- XInput forwarding ---------------- */

static HMODULE g_real;
static FARPROC real_fn(const char *name) {
    if (!g_real) {
        static WCHAR path[600];
        const WCHAR *dll = L"\\xinput9_1_0.dll";
        UINT n = GetSystemDirectoryW(path, 520), i;
        if (!n || n >= 520) return 0;
        for (i = 0; dll[i]; i++) path[n + i] = dll[i];
        path[n + i] = 0;
        g_real = LoadLibraryW(path);
        if (!g_real) return 0;
    }
    return GetProcAddress(g_real, name);
}

typedef DWORD (*fn2)(DWORD, void *);
typedef DWORD (*fn3)(DWORD, DWORD, void *);
typedef DWORD (*fn3p)(DWORD, void *, void *);

DLLEXPORT DWORD XInputGetState(DWORD i, void *s) {
    static fn2 f; if (!f) f = (fn2)real_fn("XInputGetState");
    return f ? f(i, s) : ERROR_DEVICE_NOT_CONNECTED;
}
DLLEXPORT DWORD XInputSetState(DWORD i, void *v) {
    static fn2 f; if (!f) f = (fn2)real_fn("XInputSetState");
    return f ? f(i, v) : ERROR_DEVICE_NOT_CONNECTED;
}
DLLEXPORT DWORD XInputGetCapabilities(DWORD i, DWORD fl, void *c) {
    static fn3 f; if (!f) f = (fn3)real_fn("XInputGetCapabilities");
    return f ? f(i, fl, c) : ERROR_DEVICE_NOT_CONNECTED;
}
DLLEXPORT DWORD XInputGetDSoundAudioDeviceGuids(DWORD i, void *a, void *b) {
    static fn3p f; if (!f) f = (fn3p)real_fn("XInputGetDSoundAudioDeviceGuids");
    return f ? f(i, a, b) : ERROR_DEVICE_NOT_CONNECTED;
}

BOOL DllMain(HMODULE h, DWORD reason, void *reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = h;
        DisableThreadLibraryCalls(h);
        HANDLE t = CreateThread(0, 0, worker, 0, 0, 0);
        if (t) CloseHandle(t);
    }
    return 1;
}
