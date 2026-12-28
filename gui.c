#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <commctrl.h>
#include <tlhelp32.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <wchar.h>
#include <wctype.h>
#include "injectlib.h"
#include "rx.h"

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif
#ifndef PROCESS_QUERY_LIMITED_INFORMATION
#define PROCESS_QUERY_LIMITED_INFORMATION 0x1000
#endif

#define ARCH_BITS (IL_SELF_32BIT ? 32 : 64)
#define ARCH_LABEL (IL_SELF_32BIT ? L"32-bit" : L"64-bit")
#define CLASS_NAME (IL_SELF_32BIT ? L"SpeedhackGuiWindow32" : L"SpeedhackGuiWindow64")
#define MUTEX_NAME (IL_SELF_32BIT ? L"Local\\SpeedhackGuiMutex32" : L"Local\\SpeedhackGuiMutex64")
#define RUN_VALUE (IL_SELF_32BIT ? L"Speedhack32" : L"Speedhack64")
#define INI_NAME (IL_SELF_32BIT ? L"speedhack32.ini" : L"speedhack64.ini")
#define INI_SECTION L"speedhack"
#define RUN_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define PERSONALIZE_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"

#define WM_APP_TRAY (WM_APP + 1)
#define WM_APP_HOTKEY (WM_APP + 2)
#define WM_APP_HOOKFAIL (WM_APP + 3)
#define TRAY_ID 1

#define IDC_FILTER 101
#define IDC_LIST 102
#define IDC_REFRESH 103
#define IDC_ATTACH 104
#define IDC_DETACH 105
#define IDC_ON 106
#define IDC_SPEED 107
#define IDC_APPLY 108
#define IDC_PRESET0 110
#define IDC_STATUS 120
#define IDC_AH_ENABLE 130
#define IDC_AH_PATTERNS 131
#define IDC_AH_FULLPATH 132
#define IDC_AH_ICASE 133
#define IDC_AH_DELAY 134
#define IDC_AH_APPLY 135
#define IDC_HK_ENABLE 140
#define IDC_HK_FG 141
#define IDC_HK_CTRL0 150
#define IDC_HK_STEP_DOWN 160
#define IDC_HK_DEFAULT 161
#define IDC_HK_PRESET 162
#define IDC_HK_APPLY 163
#define IDC_HK_STEP_UP 164
#define IDC_ST_AUTOSTART 170
#define IDC_ST_TRAYCLOSE 171
#define IDC_ST_NOTIFY 172
#define IDC_LOG 180
#define IDC_CLEAR 181
#define IDC_ELEVATE 190
<<<<<<< HEAD
#define IDC_CLR_FILTER 191
#define IDC_CLR_SPEED 192
#define IDC_JUMP 193
#define IDC_HK_JUMP 194
=======
>>>>>>> 43da07bd1ac6f66817ae3fc75871ba866296903a
#define IDC_TAB0 300
#define IDC_THEME0 310

#define M_SHOW 201
#define M_TOGGLE 202
#define M_AUTOHOOK 203
#define M_RESET 204
#define M_EXIT 205

#define IDT_POLL 1
#define IDT_AUTOHOOK 2
#define POLL_MS 500
#define AUTOHOOK_MS 1000

#define MAX_PROCS 2048
#define MAX_TARGETS 16
#define MAX_PATTERNS 32
#define MAX_FRAMES 16
#define SEEN_MAX 4096
#define NAME_LEN 64
#define LOG_CHUNK 65536
#define LOG_TRIM_AT 600000
#define PATTERN_TEXT 8192
#define PRESET_COUNT 5
#define PAGE_MAX 40
#define MIN_SPEED 0.1
#define THEME_COUNT 3

enum { PAGE_MAIN, PAGE_AUTO, PAGE_HOTKEYS, PAGE_SETTINGS, PAGE_COUNT };
enum { HK_TOGGLE, HK_DOWN, HK_UP, HK_RESET, HK_PRESET, HK_COUNT };
enum { THEME_SYSTEM, THEME_LIGHT, THEME_DARK };

typedef struct {
    DWORD pid;
    int arch;
    wchar_t name[NAME_LEN];
} ProcEntry;

typedef struct {
    DWORD pid;
    HANDLE proc;
    BYTE *fn;
    wchar_t name[NAME_LEN];
} Target;

typedef struct {
    UINT vk;
    UINT mods;
} HotKey;

typedef struct {
    COLORREF bg;
    COLORREF panel;
    COLORREF text;
    COLORREF muted;
    COLORREF border;
    COLORREF btn;
    COLORREF btn_down;
    COLORREF accent;
    COLORREF disabled;
} Palette;

typedef struct {
    HWND h;
    RECT rc;
} Frame;

static const Palette pal_light = { RGB(247, 247, 247), RGB(255, 255, 255), RGB(28, 28, 28), RGB(100, 100, 100),
                                   RGB(190, 190, 190), RGB(236, 236, 236), RGB(214, 214, 214), RGB(37, 99, 235),
                                   RGB(150, 150, 150) };
static const Palette pal_dark = { RGB(32, 32, 32), RGB(44, 44, 44), RGB(238, 238, 238), RGB(165, 165, 165),
                                  RGB(88, 88, 88), RGB(58, 58, 58), RGB(80, 80, 80), RGB(75, 140, 255),
                                  RGB(120, 120, 120) };

static const wchar_t *preset_text[PRESET_COUNT] = { L"0.5", L"1", L"2", L"5", L"10" };
static const wchar_t *preset_label[PRESET_COUNT] = { L"0.5x", L"1x", L"2x", L"5x", L"10x" };
static const wchar_t *tab_names[PAGE_COUNT] = { L"Processes", L"Auto-hook", L"Hotkeys", L"Settings" };
static const wchar_t *theme_names[THEME_COUNT] = { L"System", L"Light", L"Dark" };
static const wchar_t *hk_labels[HK_COUNT] = { L"Turn speedhack on / off", L"Decrease speed", L"Increase speed",
                                              L"Reset to default / restore", L"Jump to preset speed" };
static const wchar_t *blocked_names[] = {
    L"csrss.exe", L"lsass.exe", L"winlogon.exe", L"services.exe", L"smss.exe", L"wininit.exe",
    L"svchost.exe", L"dwm.exe", L"explorer.exe", L"conhost.exe", L"fontdrvhost.exe", L"sihost.exe",
    L"taskhostw.exe", L"RuntimeBroker.exe", L"MsMpEng.exe", L"SecurityHealthService.exe",
    L"ShellExperienceHost.exe", L"StartMenuExperienceHost.exe", L"SearchHost.exe", L"TextInputHost.exe",
    L"vgc.exe", L"vgtray.exe", L"BEService.exe", L"BEServices.exe", L"faceit.exe", L"FACEITService.exe"
};

static ProcEntry procs[MAX_PROCS];
static int proc_count;
static Target targets[MAX_TARGETS];
static int target_count;
static DWORD seen[SEEN_MAX];
static int seen_count;
static void *rx_list[MAX_PATTERNS];
static int rx_count;
static Frame frames[MAX_FRAMES];
static int frame_count;

static HWND hwnd_main;
static HWND h_tabs[PAGE_COUNT];
static HWND h_themes[THEME_COUNT];
static HWND h_log, h_clear, h_elevate, h_tip;
static HWND h_filter, h_list, h_refresh, h_attach, h_detach, h_on, h_speed, h_apply, h_status;
static HWND h_presets[PRESET_COUNT];
static HWND h_clr_filter, h_clr_speed, h_jump, h_hk_jump;
static HWND h_ah_enable, h_ah_patterns, h_ah_fullpath, h_ah_icase, h_ah_delay, h_ah_apply;
static HWND h_hk_enable, h_hk_fg, h_hk_step_down, h_hk_step_up, h_hk_default, h_hk_preset, h_hk_apply;
static HWND h_hk_ctrl[HK_COUNT];
static HWND h_st_autostart, h_st_trayclose, h_st_notify;
static HWND page_ctrls[PAGE_COUNT][PAGE_MAX];
static int page_n[PAGE_COUNT];
static HWND h_labels_hk[HK_COUNT];
static HWND h_lbl_filter, h_lbl_speed, h_lbl_ah_help, h_lbl_ah_delay, h_lbl_hk_step_down, h_lbl_hk_step_up;
static HWND h_lbl_hk_default, h_lbl_hk_preset, h_lbl_hk_hint, h_lbl_st_info, h_lbl_theme;

static HFONT ui_font;
static HFONT log_font;
static UINT g_dpi = 96;
static RECT page_area;
static int strip_bottom;
static int current_page;
static UINT taskbar_msg;
static HICON icon_big;
static HICON icon_small;
static BOOL tray_added;
static BOOL quitting;
static HINSTANCE g_inst;

static Palette pal;
static HBRUSH br_bg;
static HBRUSH br_panel;
static BOOL is_dark;
static int theme_choice = THEME_SYSTEM;

static wchar_t g_dll_path[1024];
static wchar_t g_log_path[1040];
static wchar_t g_ini_path[1040];
static LONGLONG g_log_off;

static double speed_value = 1.0;
static double speed_step_down = 0.5;
static double speed_step_up = 0.5;
static double speed_default = 1.0;
static double speed_preset = 5.0;
static double prev_speed = 1.0;
static BOOL reset_active;
static BOOL speed_on = TRUE;
static BOOL cfg_hk_enabled = TRUE;
static BOOL cfg_hk_fg_only = TRUE;
static BOOL cfg_jump_preset;
static BOOL cfg_close_tray = TRUE;
static BOOL cfg_notify = TRUE;
static BOOL cfg_ah_enabled = FALSE;
static BOOL cfg_ah_fullpath = FALSE;
static BOOL cfg_ah_icase = TRUE;
static int cfg_ah_delay = 3;
static wchar_t cfg_alt_user[128];
static wchar_t cfg_alt_pass[128];
static BOOL g_debug_priv;
static BOOL g_elevated;
static BOOL elevate_offered;
static HANDLE g_mutex;
static HICON g_shield;
static wchar_t cfg_patterns[PATTERN_TEXT];
static HotKey hk[HK_COUNT] = { { VK_OEM_7, 0 }, { VK_OEM_4, 0 }, { VK_OEM_6, 0 }, { VK_OEM_5, 0 }, { VK_OEM_1, 0 } };
static HotKey hk_edit[HK_COUNT];
static int g_capture = -1;

static volatile ULONG hk_code[HK_COUNT];
static volatile LONG hk_active;
static volatile LONG hk_fg_flag;
static volatile DWORD hooked_pids[MAX_TARGETS];
static BOOL key_swallowed[256];
static HANDLE hook_thread;
static DWORD hook_thread_id;

static char chunk[LOG_CHUNK + 1];
static wchar_t wchunk[LOG_CHUNK + 1];

static int S(int v)
{
    return MulDiv(v, (int)g_dpi, 96);
}

static int U(int px)
{
    return MulDiv(px, 96, (int)g_dpi);
}

static UINT query_window_dpi(HWND hwnd)
{
    typedef UINT (WINAPI *GetDpiForWindowFn)(HWND);
    GetDpiForWindowFn fn = (GetDpiForWindowFn)(void *)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    HDC dc;
    int d;

    if (fn) {
        UINT v = fn(hwnd);
        if (v) return v;
    }
    dc = GetDC(NULL);
    d = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(NULL, dc);
    return d > 0 ? (UINT)d : 96;
}

static void set_dpi_awareness(void)
{
    typedef BOOL (WINAPI *SetContextFn)(void *);
    typedef BOOL (WINAPI *SetAwareFn)(void);
    HMODULE u = GetModuleHandleW(L"user32.dll");
    SetContextFn ctx = (SetContextFn)(void *)GetProcAddress(u, "SetProcessDpiAwarenessContext");
    SetAwareFn aware;

    if (ctx && ctx((void *)(intptr_t)-4)) return;
    aware = (SetAwareFn)(void *)GetProcAddress(u, "SetProcessDPIAware");
    if (aware) aware();
}

static void fill_rect(HDC dc, const RECT *r, COLORREF c)
{
    SetBkColor(dc, c);
    ExtTextOutW(dc, 0, 0, ETO_OPAQUE, r, NULL, 0, NULL);
}

static void frame_rect(HDC dc, const RECT *r, COLORREF c)
{
    RECT t;

    t = *r;
    t.bottom = t.top + 1;
    fill_rect(dc, &t, c);
    t = *r;
    t.top = t.bottom - 1;
    fill_rect(dc, &t, c);
    t = *r;
    t.right = t.left + 1;
    fill_rect(dc, &t, c);
    t = *r;
    t.left = t.right - 1;
    fill_rect(dc, &t, c);
}

static BOOL system_prefers_dark(void)
{
    HKEY k;
    DWORD v = 1;
    DWORD size = sizeof v;
    DWORD type = 0;

    if (RegOpenKeyExW(HKEY_CURRENT_USER, PERSONALIZE_KEY, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return FALSE;
    if (RegQueryValueExW(k, L"AppsUseLightTheme", NULL, &type, (BYTE *)&v, &size) != ERROR_SUCCESS || type != REG_DWORD)
        v = 1;
    RegCloseKey(k);
    return v == 0;
}

static void set_window_theme_dyn(HWND h, const wchar_t *name)
{
    typedef LONG (WINAPI *SetWindowThemeFn)(HWND, LPCWSTR, LPCWSTR);
    HMODULE ux = LoadLibraryW(L"uxtheme.dll");
    SetWindowThemeFn fn;

    if (!ux || !h) return;
    fn = (SetWindowThemeFn)(void *)GetProcAddress(ux, "SetWindowTheme");
    if (fn) fn(h, name, NULL);
}

static void apply_title_bar_theme(BOOL dark)
{
    typedef LONG (WINAPI *DwmSetFn)(HWND, DWORD, const void *, DWORD);
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    DwmSetFn fn;
    BOOL v = dark;

    if (!dwm) return;
    fn = (DwmSetFn)(void *)GetProcAddress(dwm, "DwmSetWindowAttribute");
    if (!fn) return;
    if (fn(hwnd_main, 20, &v, sizeof v) != 0) fn(hwnd_main, 19, &v, sizeof v);
}

static void apply_menu_theme(BOOL dark)
{
    typedef int (WINAPI *SetModeFn)(int);
    typedef void (WINAPI *FlushFn)(void);
    HMODULE ux = LoadLibraryW(L"uxtheme.dll");
    SetModeFn set_mode;
    FlushFn flush;

    if (!ux) return;
    set_mode = (SetModeFn)(void *)GetProcAddress(ux, MAKEINTRESOURCEA(135));
    flush = (FlushFn)(void *)GetProcAddress(ux, MAKEINTRESOURCEA(136));
    if (set_mode) set_mode(dark ? 2 : 0);
    if (flush) flush();
}

static void apply_theme(void)
{
    const wchar_t *scroll_theme;

    is_dark = theme_choice == THEME_DARK || (theme_choice == THEME_SYSTEM && system_prefers_dark());
    pal = is_dark ? pal_dark : pal_light;
    if (br_bg) DeleteObject(br_bg);
    if (br_panel) DeleteObject(br_panel);
    br_bg = CreateSolidBrush(pal.bg);
    br_panel = CreateSolidBrush(pal.panel);

    scroll_theme = is_dark ? L"DarkMode_Explorer" : L"Explorer";
    set_window_theme_dyn(h_list, scroll_theme);
    set_window_theme_dyn(h_log, scroll_theme);
    set_window_theme_dyn(h_ah_patterns, scroll_theme);
    apply_title_bar_theme(is_dark);
    apply_menu_theme(is_dark);
    RedrawWindow(hwnd_main, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
}

static void append_text(const wchar_t *text)
{
    int len = GetWindowTextLengthW(h_log);
    if (len > LOG_TRIM_AT) {
        SendMessageW(h_log, EM_SETSEL, 0, LOG_TRIM_AT / 3);
        SendMessageW(h_log, EM_REPLACESEL, FALSE, (LPARAM)L"");
        len = GetWindowTextLengthW(h_log);
    }
    SendMessageW(h_log, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessageW(h_log, EM_REPLACESEL, FALSE, (LPARAM)text);
    SendMessageW(h_log, EM_SCROLLCARET, 0, 0);
}

static void ui_log(const wchar_t *fmt, ...)
{
    wchar_t buf[512];
    wchar_t line[560];
    va_list ap;

    va_start(ap, fmt);
    _vsnwprintf(buf, 511, fmt, ap);
    va_end(ap);
    buf[511] = 0;
    _snwprintf(line, 559, L"[gui] %ls\r\n", buf);
    line[559] = 0;
    append_text(line);
}

static LONGLONG file_size(const wchar_t *path)
{
    HANDLE f;
    LARGE_INTEGER size;
    LONGLONG result = 0;

    f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    if (GetFileSizeEx(f, &size)) result = size.QuadPart;
    CloseHandle(f);
    return result;
}

static void poll_log(void)
{
    HANDLE f;
    LARGE_INTEGER size;
    LARGE_INTEGER pos;
    DWORD got = 0;
    int wn;

    if (!g_log_path[0]) return;
    f = CreateFileW(g_log_path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    if (GetFileSizeEx(f, &size)) {
        if (size.QuadPart < g_log_off) g_log_off = 0;
        if (size.QuadPart > g_log_off) {
            pos.QuadPart = g_log_off;
            if (SetFilePointerEx(f, pos, NULL, FILE_BEGIN) && ReadFile(f, chunk, LOG_CHUNK, &got, NULL) && got) {
                wn = MultiByteToWideChar(CP_UTF8, 0, chunk, (int)got, wchunk, LOG_CHUNK);
                if (wn < 0) wn = 0;
                wchunk[wn] = 0;
                if (wn > 0) append_text(wchunk);
                g_log_off += got;
            }
        }
    }
    CloseHandle(f);
}

static BOOL is_check_id(int id)
{
    return id == IDC_ON || id == IDC_AH_ENABLE || id == IDC_AH_FULLPATH || id == IDC_AH_ICASE ||
           id == IDC_HK_ENABLE || id == IDC_HK_FG || id == IDC_ST_AUTOSTART || id == IDC_ST_TRAYCLOSE ||
           id == IDC_ST_NOTIFY || id == IDC_HK_JUMP;
}

static BOOL is_checked(HWND h)
{
    return GetWindowLongPtrW(h, GWLP_USERDATA) != 0;
}

static void set_checked(HWND h, BOOL on)
{
    SetWindowLongPtrW(h, GWLP_USERDATA, on ? 1 : 0);
    InvalidateRect(h, NULL, FALSE);
}

static void set_double_text(HWND h, double v)
{
    wchar_t b[64];
    _snwprintf(b, 63, L"%g", v);
    b[63] = 0;
    SetWindowTextW(h, b);
}

static BOOL read_double(HWND h, double *out)
{
    wchar_t b[64];
    GetWindowTextW(h, b, 64);
    return il_parse_speed(b, out);
}

static double clamp_speed(double v)
{
    v = floor(v * 100.0 + 0.5) / 100.0;
    if (v < MIN_SPEED) v = MIN_SPEED;
    if (v > IL_MAX_SPEED) v = IL_MAX_SPEED;
    return v;
}

static double effective_speed(void)
{
    return speed_on ? speed_value : 1.0;
}

static void ini_init(void)
{
    wchar_t *slash;
    DWORD n = GetModuleFileNameW(NULL, g_ini_path, 1024);
    if (!n || n >= 1024) {
        g_ini_path[0] = 0;
        return;
    }
    slash = wcsrchr(g_ini_path, L'\\');
    if (!slash) {
        g_ini_path[0] = 0;
        return;
    }
    wcscpy(slash + 1, INI_NAME);
    if (GetFileAttributesW(g_ini_path) == INVALID_FILE_ATTRIBUTES) {
        HANDLE f = CreateFileW(g_ini_path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            static const BYTE bom[2] = { 0xFF, 0xFE };
            DWORD w;
            WriteFile(f, bom, 2, &w, NULL);
            CloseHandle(f);
        }
    }
}

static void ini_put(const wchar_t *key, const wchar_t *val)
{
    if (g_ini_path[0]) WritePrivateProfileStringW(INI_SECTION, key, val, g_ini_path);
}

static void ini_put_int(const wchar_t *key, int v)
{
    wchar_t b[32];
    _snwprintf(b, 31, L"%d", v);
    b[31] = 0;
    ini_put(key, b);
}

static void ini_put_dbl(const wchar_t *key, double v)
{
    wchar_t b[64];
    _snwprintf(b, 63, L"%g", v);
    b[63] = 0;
    ini_put(key, b);
}

static int ini_int(const wchar_t *key, int def)
{
    if (!g_ini_path[0]) return def;
    return (int)GetPrivateProfileIntW(INI_SECTION, key, def, g_ini_path);
}

static double ini_dbl(const wchar_t *key, double def)
{
    wchar_t b[64];
    wchar_t *end;
    double v;

    if (!g_ini_path[0]) return def;
    GetPrivateProfileStringW(INI_SECTION, key, L"", b, 64, g_ini_path);
    if (!b[0]) return def;
    v = wcstod(b, &end);
    if (end == b || !(v > 0.0)) return def;
    return v;
}

static void read_alt_login(const wchar_t *key, wchar_t *out, DWORD cap)
{
    out[0] = 0;
    if (!g_ini_path[0]) return;
    GetPrivateProfileStringW(INI_SECTION, key, L"\x01", out, cap, g_ini_path);
    if (out[0] == 1) {
        out[0] = 0;
        ini_put(key, L"");
    }
}

static void load_config(void)
{
    wchar_t key[32];
    wchar_t line[600];
    double old_step;
    int i;
    int count;

    old_step = ini_dbl(L"step", 0.5);
    speed_step_down = ini_dbl(L"step_down", old_step);
    speed_step_up = ini_dbl(L"step_up", old_step);
    speed_default = ini_dbl(L"default_speed", 1.0);
    speed_preset = ini_dbl(L"preset_speed", 5.0);
    speed_value = clamp_speed(speed_default);
    speed_on = TRUE;
    theme_choice = ini_int(L"theme", THEME_SYSTEM);
    if (theme_choice < 0 || theme_choice >= THEME_COUNT) theme_choice = THEME_SYSTEM;
    cfg_hk_enabled = ini_int(L"hotkeys_enabled", 1) != 0;
    cfg_hk_fg_only = ini_int(L"hotkeys_foreground_only", 1) != 0;
    cfg_jump_preset = ini_int(L"jump_to_preset", 0) != 0;
    cfg_close_tray = ini_int(L"close_to_tray", 1) != 0;
    cfg_notify = ini_int(L"tray_notifications", 1) != 0;
    cfg_ah_enabled = ini_int(L"autohook_enabled", 0) != 0;
    cfg_ah_fullpath = ini_int(L"autohook_fullpath", 0) != 0;
    cfg_ah_icase = ini_int(L"autohook_ignore_case", 1) != 0;
    cfg_ah_delay = ini_int(L"autohook_delay", 3);
    if (cfg_ah_delay < 0) cfg_ah_delay = 0;
    if (cfg_ah_delay > 600) cfg_ah_delay = 600;
    read_alt_login(L"alt_user", cfg_alt_user, 128);
    read_alt_login(L"alt_pass", cfg_alt_pass, 128);

    for (i = 0; i < HK_COUNT; i++) {
        int def = (int)(hk[i].vk | (hk[i].mods << 8));
        int v;
        _snwprintf(key, 31, L"hotkey%d", i);
        key[31] = 0;
        v = ini_int(key, def);
        hk[i].vk = (UINT)(v & 0xFF);
        hk[i].mods = (UINT)((v >> 8) & 7);
    }
    memcpy(hk_edit, hk, sizeof hk_edit);

    cfg_patterns[0] = 0;
    count = ini_int(L"pattern_count", 0);
    if (count > MAX_PATTERNS) count = MAX_PATTERNS;
    for (i = 0; i < count; i++) {
        _snwprintf(key, 31, L"pattern%d", i);
        key[31] = 0;
        if (!g_ini_path[0]) break;
        GetPrivateProfileStringW(INI_SECTION, key, L"", line, 600, g_ini_path);
        if (!line[0]) continue;
        if (wcslen(cfg_patterns) + wcslen(line) + 3 >= PATTERN_TEXT) break;
        wcscat(cfg_patterns, line);
        wcscat(cfg_patterns, L"\r\n");
    }
}

static void save_config(void)
{
    wchar_t key[32];
    wchar_t line[600];
    wchar_t *p = cfg_patterns;
    int i;
    int n = 0;

    ini_put_dbl(L"step_down", speed_step_down);
    ini_put_dbl(L"step_up", speed_step_up);
    ini_put_dbl(L"default_speed", speed_default);
    ini_put_dbl(L"preset_speed", speed_preset);
    ini_put_int(L"theme", theme_choice);
    ini_put_int(L"hotkeys_enabled", cfg_hk_enabled);
    ini_put_int(L"hotkeys_foreground_only", cfg_hk_fg_only);
    ini_put_int(L"jump_to_preset", cfg_jump_preset);
    ini_put_int(L"close_to_tray", cfg_close_tray);
    ini_put_int(L"tray_notifications", cfg_notify);
    ini_put_int(L"autohook_enabled", cfg_ah_enabled);
    ini_put_int(L"autohook_fullpath", cfg_ah_fullpath);
    ini_put_int(L"autohook_ignore_case", cfg_ah_icase);
    ini_put_int(L"autohook_delay", cfg_ah_delay);
    for (i = 0; i < HK_COUNT; i++) {
        _snwprintf(key, 31, L"hotkey%d", i);
        key[31] = 0;
        ini_put_int(key, (int)(hk[i].vk | (hk[i].mods << 8)));
    }

    while (*p && n < MAX_PATTERNS) {
        size_t len = 0;
        while (p[len] && p[len] != L'\n') len++;
        if (len >= 600) len = 599;
        wcsncpy(line, p, len);
        line[len] = 0;
        while (len && (line[len - 1] == L'\r' || line[len - 1] == L' ' || line[len - 1] == L'\t')) line[--len] = 0;
        p += len;
        while (*p == L'\r' || *p == L' ' || *p == L'\t') p++;
        if (*p == L'\n') p++;
        if (!line[0]) continue;
        _snwprintf(key, 31, L"pattern%d", n);
        key[31] = 0;
        ini_put(key, line);
        n++;
    }
    ini_put_int(L"pattern_count", n);
}

static BOOL autostart_enabled(void)
{
    HKEY k;
    LONG r;
    DWORD type = 0;
    DWORD size = 0;

    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return FALSE;
    r = RegQueryValueExW(k, RUN_VALUE, NULL, &type, NULL, &size);
    RegCloseKey(k);
    return r == ERROR_SUCCESS && type == REG_SZ;
}

static BOOL autostart_set(BOOL on)
{
    HKEY k;
    wchar_t exe[1024];
    wchar_t value[1100];
    DWORD n;
    LONG r;

    if (RegCreateKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL) != ERROR_SUCCESS)
        return FALSE;
    if (on) {
        n = GetModuleFileNameW(NULL, exe, 1024);
        if (!n || n >= 1024) {
            RegCloseKey(k);
            return FALSE;
        }
        _snwprintf(value, 1099, L"\"%ls\" --tray", exe);
        value[1099] = 0;
        r = RegSetValueExW(k, RUN_VALUE, 0, REG_SZ, (const BYTE *)value, (DWORD)((wcslen(value) + 1) * sizeof(wchar_t)));
    } else {
        r = RegDeleteValueW(k, RUN_VALUE);
        if (r == ERROR_FILE_NOT_FOUND) r = ERROR_SUCCESS;
    }
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}

static void tray_tip(wchar_t *out, size_t cap)
{
    if (target_count > 0)
        _snwprintf(out, cap - 1, L"Speedhack %d-bit: %ls %gx, %d hooked", ARCH_BITS, speed_on ? L"ON" : L"OFF",
                   speed_value, target_count);
    else
        _snwprintf(out, cap - 1, L"Speedhack %d-bit: nothing hooked", ARCH_BITS);
    out[cap - 1] = 0;
}

static void tray_fill(NOTIFYICONDATAW *n)
{
    memset(n, 0, sizeof *n);
    n->cbSize = sizeof *n;
    n->hWnd = hwnd_main;
    n->uID = TRAY_ID;
}

static void tray_add(void)
{
    NOTIFYICONDATAW n;
    tray_fill(&n);
    n.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    n.uCallbackMessage = WM_APP_TRAY;
    n.hIcon = icon_small;
    tray_tip(n.szTip, 128);
    tray_added = Shell_NotifyIconW(NIM_ADD, &n) ? TRUE : FALSE;
}

static void tray_update(void)
{
    NOTIFYICONDATAW n;
    if (!tray_added) return;
    tray_fill(&n);
    n.uFlags = NIF_TIP;
    tray_tip(n.szTip, 128);
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

static void tray_remove(void)
{
    NOTIFYICONDATAW n;
    if (!tray_added) return;
    tray_fill(&n);
    Shell_NotifyIconW(NIM_DELETE, &n);
    tray_added = FALSE;
}

static void tray_notify(const wchar_t *title, const wchar_t *text)
{
    NOTIFYICONDATAW n;
    if (!tray_added || !cfg_notify) return;
    tray_fill(&n);
    n.uFlags = NIF_INFO;
    wcsncpy(n.szInfoTitle, title, 63);
    wcsncpy(n.szInfo, text, 255);
    n.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

static void update_status(void)
{
    wchar_t text[600];
    wchar_t names[400];
    int i;

    names[0] = 0;
    for (i = 0; i < target_count; i++) {
        wchar_t item[120];
        _snwprintf(item, 119, L"%ls%ls (pid %lu)", i ? L", " : L"", targets[i].name, targets[i].pid);
        item[119] = 0;
        if (wcslen(names) + wcslen(item) < 380) wcscat(names, item);
    }
    _snwprintf(text, 599, L"Speedhack %ls at %gx.    Hooked: %ls", speed_on ? L"ON" : L"OFF", speed_value,
               target_count ? names : L"nothing");
    text[599] = 0;
    SetWindowTextW(h_status, text);
    EnableWindow(h_detach, target_count > 0);
    set_checked(h_on, speed_on);
    tray_update();
}

static void publish_targets(void)
{
    int i;
    for (i = 0; i < MAX_TARGETS; i++) hooked_pids[i] = i < target_count ? targets[i].pid : 0;
}

static void publish_hotkeys(void)
{
    int i;
    for (i = 0; i < HK_COUNT; i++) hk_code[i] = hk[i].vk ? (hk[i].vk | (hk[i].mods << 8)) : 0;
    hk_fg_flag = cfg_hk_fg_only;
    hk_active = cfg_hk_enabled;
}

static int find_target(DWORD pid)
{
    int i;
    for (i = 0; i < target_count; i++) {
        if (targets[i].pid == pid) return i;
    }
    return -1;
}

static void remove_target(int idx)
{
    int i;
    if (idx < 0 || idx >= target_count) return;
    if (targets[idx].proc) CloseHandle(targets[idx].proc);
    for (i = idx; i < target_count - 1; i++) targets[i] = targets[i + 1];
    target_count--;
    memset(&targets[target_count], 0, sizeof targets[target_count]);
    publish_targets();
}

static void apply_effective(void)
{
    double v = effective_speed();
    int i;

    for (i = target_count - 1; i >= 0; i--) {
        if (WaitForSingleObject(targets[i].proc, 0) == WAIT_OBJECT_0) {
            ui_log(L"%ls exited", targets[i].name);
            remove_target(i);
            continue;
        }
        if (!il_send_speed(targets[i].proc, targets[i].fn, (float)v))
            ui_log(L"setting speed failed for %ls (error %lu)", targets[i].name, GetLastError());
    }
    update_status();
}

static void show_speed_in_ui(void)
{
    set_double_text(h_speed, speed_value);
    set_checked(h_on, speed_on);
}

static int proc_arch(DWORD pid)
{
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    int arch;
    if (!h) return 0;
    arch = il_target_is_32bit(h) ? 32 : 64;
    CloseHandle(h);
    return arch;
}

static BOOL contains_nocase(const wchar_t *hay, const wchar_t *needle)
{
    size_t hl = wcslen(hay);
    size_t nl = wcslen(needle);
    size_t i, j;

    if (!nl) return TRUE;
    if (nl > hl) return FALSE;
    for (i = 0; i + nl <= hl; i++) {
        for (j = 0; j < nl; j++) {
            if (towlower(hay[i + j]) != towlower(needle[j])) break;
        }
        if (j == nl) return TRUE;
    }
    return FALSE;
}

static void fill_list(void)
{
    wchar_t filter[128];
    wchar_t label[200];
    int i;

    GetWindowTextW(h_filter, filter, 128);
    SendMessageW(h_list, WM_SETREDRAW, FALSE, 0);
    SendMessageW(h_list, LB_RESETCONTENT, 0, 0);
    for (i = 0; i < proc_count; i++) {
        const wchar_t *arch = procs[i].arch == 32 ? L"32-bit" : procs[i].arch == 64 ? L"64-bit" : L"?";
        LRESULT idx;
        _snwprintf(label, 199, L"%ls  (pid %lu, %ls)", procs[i].name, procs[i].pid, arch);
        label[199] = 0;
        if (!contains_nocase(label, filter)) continue;
        idx = SendMessageW(h_list, LB_ADDSTRING, 0, (LPARAM)label);
        if (idx != LB_ERR) SendMessageW(h_list, LB_SETITEMDATA, (WPARAM)idx, (LPARAM)i);
    }
    SendMessageW(h_list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(h_list, NULL, TRUE);
}

static void refresh_procs(void)
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W pe;

    proc_count = 0;
    if (snap != INVALID_HANDLE_VALUE) {
        pe.dwSize = sizeof(pe);
        if (Process32FirstW(snap, &pe)) {
            do {
                ProcEntry *e;
                if (pe.th32ProcessID <= 4 || proc_count >= MAX_PROCS) continue;
                e = &procs[proc_count++];
                e->pid = pe.th32ProcessID;
                wcsncpy(e->name, pe.szExeFile, NAME_LEN - 1);
                e->name[NAME_LEN - 1] = 0;
                e->arch = proc_arch(e->pid);
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }
    fill_list();
}

static BOOL selected_process(DWORD *pid, wchar_t *name)
{
    LRESULT sel = SendMessageW(h_list, LB_GETCURSEL, 0, 0);
    LRESULT data;

    if (sel == LB_ERR) return FALSE;
    data = SendMessageW(h_list, LB_GETITEMDATA, (WPARAM)sel, 0);
    if (data == LB_ERR || data < 0 || data >= proc_count) return FALSE;
    *pid = procs[data].pid;
    wcsncpy(name, procs[data].name, NAME_LEN - 1);
    name[NAME_LEN - 1] = 0;
    return TRUE;
}

static BOOL is_elevated(void)
{
    HANDLE tok;
    TOKEN_ELEVATION e;
    DWORD n = 0;
    BOOL r = FALSE;

    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) {
        if (GetTokenInformation(tok, TokenElevation, &e, sizeof e, &n)) r = e.TokenIsElevated != 0;
        CloseHandle(tok);
    }
    return r;
}

static void sync_elevate_button(void)
{
    if (h_elevate) ShowWindow(h_elevate, current_page == PAGE_MAIN ? SW_SHOW : SW_HIDE);
}

static void offer_elevation(void)
{
    if (g_elevated || elevate_offered) return;
    elevate_offered = TRUE;
    ui_log(L"hooking failed. If the target runs as another user or is protected, use \"Run as administrator\" "
           L"on the Processes tab.");
}

static BOOL attach_pid(DWORD pid, const wchar_t *name, const wchar_t *tag)
{
    HANDLE proc;
    BYTE *base;
    SIZE_T off;
    Target *t;
    BOOL via_login = FALSE;

    if (find_target(pid) >= 0) {
        ui_log(L"%ls: %ls (pid %lu) is already hooked", tag, name, pid);
        return FALSE;
    }
    if (target_count >= MAX_TARGETS) {
        ui_log(L"%ls: too many hooked processes", tag);
        return FALSE;
    }
    if (GetFileAttributesW(g_dll_path) == INVALID_FILE_ATTRIBUTES) {
        ui_log(L"%ls: missing %ls next to this exe", tag, IL_DLL_NAME);
        return FALSE;
    }
    proc = il_open_process(pid, cfg_alt_user, cfg_alt_pass, &via_login);
    if (!proc) {
        DWORD err = GetLastError();
        ui_log(L"%ls: OpenProcess failed for %ls (pid %lu), error %lu. %ls", tag, name, pid, err,
               cfg_alt_user[0] ? L"Check alt_user / alt_pass in the ini file."
               : g_elevated    ? L"Fill in alt_user / alt_pass in the ini file."
                               : L"Use Run as administrator, or fill in alt_user / alt_pass in the ini file.");
        offer_elevation();
        return FALSE;
    }
    if (via_login) ui_log(L"%ls: opened %ls (pid %lu) as %ls", tag, name, pid, cfg_alt_user);
    if (il_target_is_32bit(proc) != IL_SELF_32BIT) {
        ui_log(L"%ls: %ls is %d-bit, use the %d-bit build", tag, name, IL_SELF_32BIT ? 64 : 32,
               IL_SELF_32BIT ? 64 : 32);
        CloseHandle(proc);
        return FALSE;
    }
    ui_log(L"%ls: attaching to %ls (pid %lu)", tag, name, pid);
    base = il_module_base(pid, IL_DLL_NAME);
    if (!base) {
        BOOL remote_fail = FALSE;
        if (!il_inject(proc, g_dll_path, &remote_fail)) {
            if (remote_fail) {
                wchar_t used_path[MAX_PATH];
                BOOL adj_fail = FALSE;
                ui_log(L"%ls: %ls could not load %ls directly (target user cannot read that path). "
                       L"Trying a copy next to the target's own exe instead.", tag, name, IL_DLL_NAME);
                if (il_inject_adjacent(proc, g_dll_path, &adj_fail, used_path, MAX_PATH)) {
                    ui_log(L"%ls: injected via a copy at %ls", tag, used_path);
                } else {
                    ui_log(L"%ls: fallback also failed%ls. No file permissions were changed; the target "
                           L"account cannot read this DLL from any location we tried.", tag,
                           adj_fail ? L" (target LoadLibraryW still returned NULL)" : L" (could not copy the DLL next to the target exe)");
                    offer_elevation();
                    CloseHandle(proc);
                    return FALSE;
                }
            } else {
                ui_log(L"%ls: injection failed (error %lu). Security software may be blocking it.", tag,
                       GetLastError());
                offer_elevation();
                CloseHandle(proc);
                return FALSE;
            }
        }
        base = il_module_base(pid, IL_DLL_NAME);
    }
    if (!base) {
        ui_log(L"%ls: %ls is not loaded in the target", tag, IL_DLL_NAME);
        CloseHandle(proc);
        return FALSE;
    }
    off = il_export_offset(g_dll_path);
    if (!off) {
        ui_log(L"%ls: SetSpeed export not found in %ls", tag, IL_DLL_NAME);
        CloseHandle(proc);
        return FALSE;
    }

    t = &targets[target_count++];
    t->pid = pid;
    t->proc = proc;
    t->fn = base + off;
    wcsncpy(t->name, name, NAME_LEN - 1);
    t->name[NAME_LEN - 1] = 0;
    publish_targets();

    if (il_send_speed(proc, t->fn, (float)effective_speed()))
        ui_log(L"%ls: hooked %ls, speed %gx", tag, name, effective_speed());
    else
        ui_log(L"%ls: hooked %ls, but setting the initial speed failed", tag, name);
    update_status();
    return TRUE;
}

static void detach_all(void)
{
    int i;
    if (!target_count) return;
    for (i = target_count - 1; i >= 0; i--) {
        BOOL ok = il_send_speed(targets[i].proc, targets[i].fn, 1.0f);
        ui_log(L"detached from %ls%ls", targets[i].name, ok ? L" (speed reset to 1x)" : L" (could not reset speed)");
        remove_target(i);
    }
    update_status();
}

static void do_attach(void)
{
    DWORD pid;
    wchar_t name[NAME_LEN];

    if (!selected_process(&pid, name)) {
        ui_log(L"select a process first");
        return;
    }
    attach_pid(pid, name, L"manual");
}

static void update_jump_label(void)
{
    wchar_t b[48];

    _snwprintf(b, 47, L"Jump to %gx", clamp_speed(cfg_jump_preset ? speed_preset : speed_default));
    b[47] = 0;
    SetWindowTextW(h_jump, b);
    InvalidateRect(h_jump, NULL, TRUE);
}

static BOOL delete_previous_word(HWND h)
{
    wchar_t cls[8];
    wchar_t *text;
    DWORD start = 0;
    DWORD end = 0;

    if (!GetClassNameW(h, cls, 8) || lstrcmpiW(cls, L"Edit")) return FALSE;
    if (GetWindowLongW(h, GWL_STYLE) & ES_READONLY) return TRUE;
    SendMessageW(h, EM_GETSEL, (WPARAM)&start, (LPARAM)&end);
    if (start == end) {
        int len = GetWindowTextLengthW(h);
        text = (wchar_t *)calloc((size_t)len + 1, sizeof *text);
        if (!text) return TRUE;
        GetWindowTextW(h, text, len + 1);
        while (start > 0 && iswspace(text[start - 1])) start--;
        while (start > 0 && !iswspace(text[start - 1])) start--;
        free(text);
        SendMessageW(h, EM_SETSEL, start, end);
    }
    SendMessageW(h, EM_REPLACESEL, TRUE, (LPARAM)L"");
    return TRUE;
}

static void do_apply_main(void)
{
    double v;

    if (!read_double(h_speed, &v)) {
        ui_log(L"invalid speed (use a number >0 and <=%.0f)", IL_MAX_SPEED);
        return;
    }
    speed_value = clamp_speed(v);
    speed_on = TRUE;
    reset_active = FALSE;
    show_speed_in_ui();
    apply_effective();
    ui_log(L"speed set to %gx", speed_value);
}

static void do_hotkey_action(int action)
{
    const wchar_t *note = L"";

    switch (action) {
    case HK_TOGGLE:
        speed_on = !speed_on;
        break;
    case HK_DOWN:
        reset_active = FALSE;
        speed_value = clamp_speed(speed_value - speed_step_down);
        speed_on = TRUE;
        break;
    case HK_UP:
        reset_active = FALSE;
        speed_value = clamp_speed(speed_value + speed_step_up);
        speed_on = TRUE;
        break;
    case HK_RESET:
        speed_on = TRUE;
        if (reset_active) {
            speed_value = clamp_speed(prev_speed);
            reset_active = FALSE;
            note = L" (previous speed restored)";
        } else if (speed_value != clamp_speed(speed_default)) {
            prev_speed = speed_value;
            reset_active = TRUE;
            speed_value = clamp_speed(speed_default);
            note = L" (default, press again to go back)";
        } else {
            note = L" (already at default)";
        }
        break;
    case HK_PRESET:
        reset_active = FALSE;
        speed_value = clamp_speed(speed_preset);
        speed_on = TRUE;
        break;
    default:
        return;
    }
    show_speed_in_ui();
    apply_effective();
    ui_log(L"hotkey: speedhack %ls at %gx%ls", speed_on ? L"ON" : L"OFF", speed_value, note);
}

static int hotkey_action(DWORD vk)
{
    UINT mods = 0;
    int i;

    if (GetAsyncKeyState(VK_SHIFT) & 0x8000) mods |= 1;
    if (GetAsyncKeyState(VK_CONTROL) & 0x8000) mods |= 2;
    if (GetAsyncKeyState(VK_MENU) & 0x8000) mods |= 4;
    for (i = 0; i < HK_COUNT; i++) {
        ULONG c = hk_code[i];
        if (c && (c & 0xFF) == vk && ((c >> 8) & 7) == mods) return i;
    }
    return -1;
}

static BOOL hotkeys_allowed(void)
{
    HWND fg;
    DWORD pid = 0;
    int i;

    if (!hk_active) return FALSE;
    fg = GetForegroundWindow();
    if (!fg) return FALSE;
    GetWindowThreadProcessId(fg, &pid);
    if (pid == GetCurrentProcessId()) return FALSE;
    if (!hk_fg_flag) return TRUE;
    for (i = 0; i < MAX_TARGETS; i++) {
        if (hooked_pids[i] && hooked_pids[i] == pid) return TRUE;
    }
    return FALSE;
}

static LRESULT CALLBACK ll_proc(int code, WPARAM wp, LPARAM lp)
{
    if (code == HC_ACTION) {
        const KBDLLHOOKSTRUCT *k = (const KBDLLHOOKSTRUCT *)lp;
        BOOL down = wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN;
        BOOL up = wp == WM_KEYUP || wp == WM_SYSKEYUP;

        if (!(k->flags & LLKHF_INJECTED) && k->vkCode < 256) {
            if (up && key_swallowed[k->vkCode]) {
                key_swallowed[k->vkCode] = FALSE;
                return 1;
            }
            if (down) {
                int action;
                if (key_swallowed[k->vkCode]) return 1;
                action = hotkey_action(k->vkCode);
                if (action >= 0 && hotkeys_allowed()) {
                    key_swallowed[k->vkCode] = TRUE;
                    PostMessageW(hwnd_main, WM_APP_HOTKEY, (WPARAM)action, 0);
                    return 1;
                }
            }
        }
    }
    return CallNextHookEx(NULL, code, wp, lp);
}

static DWORD WINAPI hook_thread_proc(LPVOID unused)
{
    MSG m;
    HHOOK h;

    (void)unused;
    PeekMessageW(&m, NULL, WM_USER, WM_USER, PM_NOREMOVE);
    h = SetWindowsHookExW(WH_KEYBOARD_LL, ll_proc, GetModuleHandleW(NULL), 0);
    if (!h) {
        PostMessageW(hwnd_main, WM_APP_HOOKFAIL, (WPARAM)GetLastError(), 0);
        return 1;
    }
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
    }
    UnhookWindowsHookEx(h);
    return 0;
}

static void hotkeys_start(void)
{
    if (hook_thread) return;
    hook_thread = CreateThread(NULL, 0, hook_thread_proc, NULL, 0, &hook_thread_id);
    if (!hook_thread) ui_log(L"could not start the hotkey thread (error %lu)", GetLastError());
}

static void hotkeys_stop(void)
{
    if (!hook_thread) return;
    PostThreadMessageW(hook_thread_id, WM_QUIT, 0, 0);
    WaitForSingleObject(hook_thread, 2000);
    CloseHandle(hook_thread);
    hook_thread = NULL;
    hook_thread_id = 0;
    memset(key_swallowed, 0, sizeof key_swallowed);
}

static void hotkeys_sync(void)
{
    publish_hotkeys();
    if (cfg_hk_enabled) hotkeys_start();
    else hotkeys_stop();
}

static void free_patterns(void)
{
    int i;
    for (i = 0; i < rx_count; i++) rx_free(rx_list[i]);
    rx_count = 0;
}

static void compile_patterns(void)
{
    wchar_t *p = cfg_patterns;
    int lineno = 0;

    free_patterns();
    while (*p && rx_count < MAX_PATTERNS) {
        wchar_t line[600];
        wchar_t err[128];
        size_t len = 0;
        void *r;

        while (p[len] && p[len] != L'\n') len++;
        if (len >= 600) len = 599;
        wcsncpy(line, p, len);
        line[len] = 0;
        p += len;
        while (*p && *p != L'\n') p++;
        if (*p == L'\n') p++;
        lineno++;
        while (len && (line[len - 1] == L'\r' || line[len - 1] == L' ' || line[len - 1] == L'\t')) line[--len] = 0;
        {
            wchar_t *s = line;
            while (*s == L' ' || *s == L'\t') s++;
            if (!*s || *s == L'#') continue;
            r = rx_compile(s, cfg_ah_icase, err, 128);
            if (!r) {
                ui_log(L"pattern on line %d is invalid: %ls", lineno, err);
                continue;
            }
            rx_list[rx_count++] = r;
        }
    }
}

static BOOL matches_any(const wchar_t *text)
{
    int i;
    for (i = 0; i < rx_count; i++) {
        if (rx_search(rx_list[i], text)) return TRUE;
    }
    return FALSE;
}

static BOOL query_path(HANDLE h, wchar_t *out, DWORD cap)
{
    DWORD n = cap;
    return QueryFullProcessImageNameW(h, 0, out, &n) ? TRUE : FALSE;
}

static BOOL is_protected(const wchar_t *name, const wchar_t *path)
{
    wchar_t windir[MAX_PATH];
    size_t i;
    UINT wl;

    for (i = 0; i < sizeof(blocked_names) / sizeof(blocked_names[0]); i++) {
        if (!_wcsicmp(name, blocked_names[i])) return TRUE;
    }
    if (!_wcsnicmp(name, L"EasyAntiCheat", 13)) return TRUE;
    wl = GetWindowsDirectoryW(windir, MAX_PATH);
    if (wl && wl < MAX_PATH && path && path[0] && !_wcsnicmp(path, windir, wl)) return TRUE;
    return FALSE;
}

static BOOL is_seen(const DWORD *list, int count, DWORD pid)
{
    int i;
    for (i = 0; i < count; i++) {
        if (list[i] == pid) return TRUE;
    }
    return FALSE;
}

static ULONGLONG proc_age_seconds(HANDLE h)
{
    FILETIME c, e, k, u, now;
    ULONGLONG cs, ns;

    if (!GetProcessTimes(h, &c, &e, &k, &u)) return 100000;
    GetSystemTimeAsFileTime(&now);
    cs = ((ULONGLONG)c.dwHighDateTime << 32) | c.dwLowDateTime;
    ns = ((ULONGLONG)now.dwHighDateTime << 32) | now.dwLowDateTime;
    if (ns < cs) return 0;
    return (ns - cs) / 10000000ULL;
}

static void autohook_scan(void)
{
    static DWORD next_seen[SEEN_MAX];
    int next_count = 0;
    HANDLE snap;
    PROCESSENTRY32W pe;
    DWORD self = GetCurrentProcessId();

    if (!rx_count) return;
    snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            wchar_t path[MAX_PATH];
            const wchar_t *subject;
            HANDLE h;
            BOOL have_path;
            DWORD pid = pe.th32ProcessID;

            if (pid <= 4 || pid == self) continue;
            if (is_seen(seen, seen_count, pid)) {
                if (next_count < SEEN_MAX) next_seen[next_count++] = pid;
                continue;
            }
            h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            path[0] = 0;
            have_path = h ? query_path(h, path, MAX_PATH) : FALSE;
            subject = cfg_ah_fullpath ? path : pe.szExeFile;
            if (!subject[0] || !matches_any(subject)) {
                if (h) CloseHandle(h);
                if (next_count < SEEN_MAX) next_seen[next_count++] = pid;
                continue;
            }
            if (h && proc_age_seconds(h) < (ULONGLONG)cfg_ah_delay) {
                CloseHandle(h);
                continue;
            }
            if (h) CloseHandle(h);
            if (next_count < SEEN_MAX) next_seen[next_count++] = pid;

            if (is_protected(pe.szExeFile, have_path ? path : NULL)) {
                ui_log(L"auto: skipping %ls (pid %lu), protected or system process", pe.szExeFile, pid);
                continue;
            }
            if (find_target(pid) >= 0) continue;
            if (attach_pid(pid, pe.szExeFile, L"auto")) {
                wchar_t msg[160];
                _snwprintf(msg, 159, L"%ls hooked at %gx", pe.szExeFile, effective_speed());
                msg[159] = 0;
                tray_notify(L"Speedhack", msg);
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    memcpy(seen, next_seen, sizeof(DWORD) * (size_t)next_count);
    seen_count = next_count;
}

static void apply_autohook_settings(void)
{
    wchar_t delay[16];
    int i;

    GetWindowTextW(h_ah_patterns, cfg_patterns, PATTERN_TEXT);
    GetWindowTextW(h_ah_delay, delay, 16);
    cfg_ah_delay = _wtoi(delay);
    if (cfg_ah_delay < 0) cfg_ah_delay = 0;
    if (cfg_ah_delay > 600) cfg_ah_delay = 600;
    cfg_ah_fullpath = is_checked(h_ah_fullpath);
    cfg_ah_icase = is_checked(h_ah_icase);
    cfg_ah_enabled = is_checked(h_ah_enable);
    compile_patterns();
    seen_count = 0;
    if (cfg_ah_enabled) SetTimer(hwnd_main, IDT_AUTOHOOK, AUTOHOOK_MS, NULL);
    else KillTimer(hwnd_main, IDT_AUTOHOOK);
    save_config();
    ui_log(L"auto-hook %ls, %d pattern(s) active, delay %d s", cfg_ah_enabled ? L"enabled" : L"disabled", rx_count,
           cfg_ah_delay);
    refresh_procs();
    for (i = 0; i < proc_count; i++) {
        wchar_t path[MAX_PATH];
        const wchar_t *subject = procs[i].name;
        if (cfg_ah_fullpath) {
            HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, procs[i].pid);
            path[0] = 0;
            if (h) {
                query_path(h, path, MAX_PATH);
                CloseHandle(h);
            }
            subject = path;
        }
        if (subject[0] && matches_any(subject))
            ui_log(L"  currently matches: %ls (pid %lu)%ls", procs[i].name, procs[i].pid,
                   is_protected(procs[i].name, NULL) ? L" [protected, will be skipped]" : L"");
    }
}

static BOOL is_extended_key(UINT vk)
{
    return (vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT || vk == VK_DELETE || vk == VK_NUMLOCK ||
           vk == VK_DIVIDE || vk == VK_RCONTROL || vk == VK_RMENU;
}

static void key_text(const HotKey *k, wchar_t *out, size_t cap)
{
    wchar_t name[64];
    wchar_t buf[160];
    UINT sc;
    LONG lparam;

    buf[0] = 0;
    if (!k->vk) {
        wcsncpy(out, L"(none)", cap - 1);
        out[cap - 1] = 0;
        return;
    }
    if (k->mods & 2) wcscat(buf, L"Ctrl + ");
    if (k->mods & 4) wcscat(buf, L"Alt + ");
    if (k->mods & 1) wcscat(buf, L"Shift + ");
    sc = MapVirtualKeyW(k->vk, 0);
    lparam = (LONG)(sc << 16);
    if (is_extended_key(k->vk)) lparam |= (LONG)1 << 24;
    if (!GetKeyNameTextW(lparam, name, 64)) _snwprintf(name, 63, L"Key %u", k->vk);
    name[63] = 0;
    wcsncat(buf, name, 60);
    wcsncpy(out, buf, cap - 1);
    out[cap - 1] = 0;
}

static void end_capture(void)
{
    int old = g_capture;
    g_capture = -1;
    if (old >= 0) InvalidateRect(h_hk_ctrl[old], NULL, FALSE);
}

static BOOL capture_key(UINT vk)
{
    UINT mods = 0;

    if (g_capture < 0) return FALSE;
    if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN) return TRUE;
    if (vk == VK_ESCAPE) {
        end_capture();
        return TRUE;
    }
    if (vk == VK_BACK || vk == VK_DELETE) {
        hk_edit[g_capture].vk = 0;
        hk_edit[g_capture].mods = 0;
        end_capture();
        return TRUE;
    }
    if (GetKeyState(VK_SHIFT) & 0x8000) mods |= 1;
    if (GetKeyState(VK_CONTROL) & 0x8000) mods |= 2;
    if (GetKeyState(VK_MENU) & 0x8000) mods |= 4;
    hk_edit[g_capture].vk = vk;
    hk_edit[g_capture].mods = mods;
    end_capture();
    return TRUE;
}

static void apply_hotkey_settings(void)
{
    double sd, su, def, preset;
    int i, j;

    for (i = 0; i < HK_COUNT; i++) {
        for (j = i + 1; j < HK_COUNT; j++) {
            if (hk_edit[i].vk && hk_edit[i].vk == hk_edit[j].vk && hk_edit[i].mods == hk_edit[j].mods) {
                ui_log(L"the same hotkey is assigned twice (%ls and %ls), not applied", hk_labels[i], hk_labels[j]);
                return;
            }
        }
    }
    if (!read_double(h_hk_step_down, &sd) || !read_double(h_hk_step_up, &su) || !read_double(h_hk_default, &def) ||
        !read_double(h_hk_preset, &preset)) {
        ui_log(L"steps, default and preset must be numbers >0 and <=%.0f", IL_MAX_SPEED);
        return;
    }
    memcpy(hk, hk_edit, sizeof hk);
    speed_step_down = sd;
    speed_step_up = su;
    speed_default = def;
    speed_preset = preset;
    cfg_hk_enabled = is_checked(h_hk_enable);
    cfg_hk_fg_only = is_checked(h_hk_fg);
    cfg_jump_preset = is_checked(h_hk_jump);
    update_jump_label();
    reset_active = FALSE;
    hotkeys_sync();
    save_config();
    ui_log(L"hotkeys %ls (%ls)", cfg_hk_enabled ? L"enabled" : L"disabled",
           cfg_hk_fg_only ? L"only while a hooked game is in front" : L"active everywhere");
}

static void show_main_window(void)
{
    ShowWindow(hwnd_main, SW_SHOW);
    ShowWindow(hwnd_main, SW_RESTORE);
    SetForegroundWindow(hwnd_main);
}

static void tray_menu(void)
{
    HMENU m = CreatePopupMenu();
    POINT pt;
    wchar_t label[80];

    if (!m) return;
    AppendMenuW(m, MF_STRING, M_SHOW, L"Show window");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    _snwprintf(label, 79, L"Speedhack on (%gx)", speed_value);
    label[79] = 0;
    AppendMenuW(m, MF_STRING | (speed_on ? MF_CHECKED : 0), M_TOGGLE, label);
    AppendMenuW(m, MF_STRING, M_RESET, L"Reset to default / restore");
    AppendMenuW(m, MF_STRING | (cfg_ah_enabled ? MF_CHECKED : 0), M_AUTOHOOK, L"Auto-hook");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, M_EXIT, L"Exit");
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd_main);
    TrackPopupMenu(m, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd_main, NULL);
    PostMessageW(hwnd_main, WM_NULL, 0, 0);
    DestroyMenu(m);
}

static BOOL is_segment_selected(int id)
{
    if (id >= IDC_TAB0 && id < IDC_TAB0 + PAGE_COUNT) return id - IDC_TAB0 == current_page;
    if (id >= IDC_THEME0 && id < IDC_THEME0 + THEME_COUNT) return id - IDC_THEME0 == theme_choice;
    return FALSE;
}

static void draw_check_mark(HDC dc, const RECT *b)
{
    int w = b->right - b->left;
    int h = b->bottom - b->top;
    HPEN pen = CreatePen(PS_SOLID, S(2), RGB(255, 255, 255));
    HGDIOBJ old = SelectObject(dc, pen);

    MoveToEx(dc, b->left + w * 22 / 100, b->top + h * 52 / 100, NULL);
    LineTo(dc, b->left + w * 42 / 100, b->top + h * 72 / 100);
    LineTo(dc, b->left + w * 78 / 100, b->top + h * 30 / 100);
    SelectObject(dc, old);
    DeleteObject(pen);
}

static void draw_checkbox(const DRAWITEMSTRUCT *d, const wchar_t *text)
{
    HDC dc = d->hDC;
    RECT rc = d->rcItem;
    RECT box;
    RECT tr;
    int size = S(18);
    BOOL on = is_checked(d->hwndItem);
    BOOL disabled = (d->itemState & ODS_DISABLED) != 0;

    fill_rect(dc, &rc, pal.bg);
    box.left = rc.left + S(2);
    box.top = rc.top + (rc.bottom - rc.top - size) / 2;
    box.right = box.left + size;
    box.bottom = box.top + size;
    fill_rect(dc, &box, on ? pal.accent : pal.panel);
    frame_rect(dc, &box, on ? pal.accent : pal.border);
    if (on) draw_check_mark(dc, &box);

    tr = rc;
    tr.left = box.right + S(10);
    SetTextColor(dc, disabled ? pal.disabled : pal.text);
    DrawTextW(dc, text, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (d->itemState & ODS_FOCUS) {
        RECT fr = tr;
        fr.left -= S(3);
        InflateRect(&fr, 0, -S(2));
        frame_rect(dc, &fr, pal.border);
    }
}

static void draw_button(const DRAWITEMSTRUCT *d, const wchar_t *text)
{
    HDC dc = d->hDC;
    RECT rc = d->rcItem;
    int id = (int)d->CtlID;
    BOOL selected = is_segment_selected(id);
    BOOL pressed = (d->itemState & ODS_SELECTED) != 0;
    BOOL disabled = (d->itemState & ODS_DISABLED) != 0;
    BOOL focus = (d->itemState & ODS_FOCUS) != 0;
    BOOL capturing = id >= IDC_HK_CTRL0 && id < IDC_HK_CTRL0 + HK_COUNT && g_capture == id - IDC_HK_CTRL0;
    COLORREF fill = pressed ? pal.btn_down : pal.btn;
    COLORREF border = pal.border;
    COLORREF fg = pal.text;
    wchar_t shown[160];

    if (id >= IDC_HK_CTRL0 && id < IDC_HK_CTRL0 + HK_COUNT) {
        if (capturing) wcscpy(shown, L"Press a key...");
        else key_text(&hk_edit[id - IDC_HK_CTRL0], shown, 160);
        text = shown;
        fill = pal.panel;
    }
    if (selected) {
        fill = pal.accent;
        border = pal.accent;
        fg = RGB(255, 255, 255);
    }
    if (capturing || (focus && !selected)) border = pal.accent;
    if (disabled) fg = pal.disabled;
    if (id == IDC_ELEVATE && g_elevated) {
        fill = pal.btn;
        fg = pal.disabled;
        border = pal.border;
    }

    fill_rect(dc, &rc, fill);
    frame_rect(dc, &rc, border);
    SetTextColor(dc, fg);
    InflateRect(&rc, -S(4), 0);
    if (id == IDC_ELEVATE && g_shield) {
        int isz = GetSystemMetrics(SM_CXSMICON);
        int gap = S(6);
        RECT tr = rc;
        int x;
        DrawTextW(dc, text, -1, &tr, DT_CALCRECT | DT_SINGLELINE);
        x = rc.left + ((rc.right - rc.left) - (isz + gap + (tr.right - tr.left))) / 2;
        if (x < rc.left) x = rc.left;
        if (g_elevated)
            DrawStateW(dc, NULL, NULL, (LPARAM)g_shield, 0, x, rc.top + ((rc.bottom - rc.top) - isz) / 2, isz, isz,
                       DST_ICON | DSS_DISABLED);
        else
            DrawIconEx(dc, x, rc.top + ((rc.bottom - rc.top) - isz) / 2, g_shield, isz, isz, 0, NULL, DI_NORMAL);
        rc.left = x + isz + gap;
        DrawTextW(dc, text, -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return;
    }
    DrawTextW(dc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void draw_item(const DRAWITEMSTRUCT *d)
{
    wchar_t text[200];
    HGDIOBJ old;

    GetWindowTextW(d->hwndItem, text, 200);
    old = SelectObject(d->hDC, ui_font);
    SetBkMode(d->hDC, TRANSPARENT);
    if (is_check_id((int)d->CtlID)) draw_checkbox(d, text);
    else draw_button(d, text);
    SelectObject(d->hDC, old);
}

static void draw_background(HDC dc, HWND hwnd)
{
    RECT rc;
    RECT line;
    int i;

    GetClientRect(hwnd, &rc);
    fill_rect(dc, &rc, pal.bg);
    line.left = page_area.left;
    line.right = page_area.right;
    line.top = strip_bottom;
    line.bottom = strip_bottom + 1;
    fill_rect(dc, &line, pal.border);
    for (i = 0; i < frame_count; i++) {
        if (!IsWindowVisible(frames[i].h)) continue;
        fill_rect(dc, &frames[i].rc, pal.panel);
        frame_rect(dc, &frames[i].rc, pal.border);
    }
}

static HWND make(int page, const wchar_t *cls, const wchar_t *text, DWORD style, int id)
{
    HWND h = CreateWindowExW(0, cls, text, WS_CHILD | style, 0, 0, 10, 10, hwnd_main, (HMENU)(INT_PTR)id, g_inst, NULL);
    if (page >= 0 && page_n[page] < PAGE_MAX) page_ctrls[page][page_n[page]++] = h;
    return h;
}

static HWND make_button(int page, const wchar_t *text, int id, DWORD extra)
{
    return make(page, L"BUTTON", text, WS_TABSTOP | BS_OWNERDRAW | extra, id);
}

static BOOL CALLBACK set_font_cb(HWND h, LPARAM lp)
{
    (void)lp;
    SendMessageW(h, WM_SETFONT, (WPARAM)(GetDlgCtrlID(h) == IDC_LOG ? log_font : ui_font), TRUE);
    return TRUE;
}

static void rebuild_fonts(void)
{
    HFONT old_ui = ui_font;
    HFONT old_log = log_font;

    ui_font = CreateFontW(-MulDiv(9, (int)g_dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
                          L"Segoe UI");
    log_font = CreateFontW(-MulDiv(9, (int)g_dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN,
                           L"Consolas");
    if (!ui_font) ui_font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    if (!log_font) log_font = ui_font;
    EnumChildWindows(hwnd_main, set_font_cb, 0);
    if (h_list) SendMessageW(h_list, LB_SETITEMHEIGHT, 0, S(24));
    if (old_ui && old_ui != ui_font) DeleteObject(old_ui);
    if (old_log && old_log != log_font && old_log != old_ui) DeleteObject(old_log);
}

static void set_frame(HWND h, const RECT *nominal)
{
    int i;
    for (i = 0; i < frame_count; i++) {
        if (frames[i].h == h) {
            frames[i].rc = *nominal;
            return;
        }
    }
    if (frame_count < MAX_FRAMES) {
        frames[frame_count].h = h;
        frames[frame_count].rc = *nominal;
        frame_count++;
    }
}

static void put_framed_px(HWND h, const RECT *nominal, int padx, int pady)
{
    set_frame(h, nominal);
    MoveWindow(h, nominal->left + padx, nominal->top + pady, (nominal->right - nominal->left) - 2 * padx,
               (nominal->bottom - nominal->top) - 2 * pady, TRUE);
}

static void put(HWND h, int x, int y, int w, int hh)
{
    MoveWindow(h, page_area.left + S(x), page_area.top + S(y), S(w), S(hh), TRUE);
}

static void put_framed(HWND h, int x, int y, int w, int hh, int padx, int pady)
{
    RECT nom;
    nom.left = page_area.left + S(x);
    nom.top = page_area.top + S(y);
    nom.right = nom.left + S(w);
    nom.bottom = nom.top + S(hh);
    put_framed_px(h, &nom, S(padx), S(pady));
}

static void put_edit(HWND h, int x, int y, int w, int hh)
{
    put_framed(h, x, y, w, hh, 8, (hh - 18) / 2);
}

static void layout_main(int uw)
{
    int i;
    int x;
    int y = 14;

    put(h_lbl_filter, 12, y + 5, 56, 22);
    put_edit(h_filter, 72, y, uw - 72 - 12 - 104 - 36, 30);
    put(h_clr_filter, uw - 12 - 96 - 8 - 30, y, 30, 30);
    put(h_refresh, uw - 12 - 96, y, 96, 30);
    y += 44;
    put_framed(h_list, 12, y, uw - 24, 176, 3, 3);
    y += 190;
    put(h_attach, 12, y, 120, 32);
    put(h_detach, 140, y, 170, 32);
    put(h_on, 330, y + 4, 220, 26);
    y += 48;
    put(h_lbl_speed, 12, y + 6, 60, 22);
    put_edit(h_speed, 76, y, 70, 30);
    put(h_clr_speed, 150, y, 28, 30);
    put(h_apply, 184, y, 64, 30);
    put(h_jump, 254, y, 96, 30);
    x = 362;
    for (i = 0; i < PRESET_COUNT; i++) {
        put(h_presets[i], x, y, 44, 30);
        x += 48;
    }
    y += 48;
    put(h_status, 12, y, uw - 24 - 208, 56);
    put(h_elevate, uw - 12 - 200, y, 200, 30);
}

static void layout_auto(int uw)
{
    int y = 14;

    put(h_ah_enable, 12, y, uw - 24, 26);
    y += 36;
    put(h_lbl_ah_help, 12, y, uw - 24, 40);
    y += 46;
    put_framed(h_ah_patterns, 12, y, uw - 24, 150, 8, 6);
    y += 162;
    put(h_ah_fullpath, 12, y, uw - 24, 26);
    y += 32;
    put(h_ah_icase, 12, y, uw - 24, 26);
    y += 38;
    put(h_lbl_ah_delay, 12, y + 5, 290, 22);
    put_edit(h_ah_delay, 306, y, 70, 30);
    put(h_ah_apply, uw - 12 - 220, y, 220, 32);
}

static void layout_hotkeys(int uw)
{
    int y = 14;
    int i;
    int row0;
    HWND edits[HK_COUNT] = { NULL, h_hk_step_down, h_hk_step_up, h_hk_default, h_hk_preset };
    HWND labels[HK_COUNT] = { NULL, h_lbl_hk_step_down, h_lbl_hk_step_up, h_lbl_hk_default, h_lbl_hk_preset };

    put(h_hk_enable, 12, y, uw - 24, 26);
    y += 32;
    put(h_hk_fg, 12, y, uw - 24, 26);
    y += 44;
    row0 = y;
    for (i = 0; i < HK_COUNT; i++) {
        put(h_labels_hk[i], 12, y + 5, 200, 22);
        put(h_hk_ctrl[i], 216, y, 180, 30);
        if (edits[i]) {
            put(labels[i], 416, y + 5, 64, 22);
            put_edit(edits[i], 484, y, 70, 30);
        }
        y += 44;
    }
    (void)row0;
    put(h_hk_apply, 12, y + 4, 160, 32);
    put(h_hk_jump, 188, y + 7, uw - 200, 26);
    put(h_lbl_hk_hint, 12, y + 46, uw - 24, 44);
}

static void layout_settings(int uw)
{
    int y = 14;
    int i;

    put(h_st_autostart, 12, y, uw - 24, 26);
    y += 40;
    put(h_st_trayclose, 12, y, uw - 24, 26);
    y += 40;
    put(h_st_notify, 12, y, uw - 24, 26);
    y += 52;
    put(h_lbl_theme, 12, y + 6, 70, 22);
    for (i = 0; i < THEME_COUNT; i++) put(h_themes[i], 90 + i * 100, y, 96, 32);
    y += 56;
    put(h_lbl_st_info, 12, y, uw - 24, 100);
}

static void show_page(int page)
{
    int p, i;

    end_capture();
    current_page = page;
    for (p = 0; p < PAGE_COUNT; p++) {
        for (i = 0; i < page_n[p]; i++) ShowWindow(page_ctrls[p][i], p == page ? SW_SHOW : SW_HIDE);
        InvalidateRect(h_tabs[p], NULL, FALSE);
    }
    sync_elevate_button();
    InvalidateRect(hwnd_main, NULL, TRUE);
}

static void layout(int cw, int ch)
{
    int m = S(12);
    int strip_h = S(38);
    int tab_w = (cw - 2 * m) / PAGE_COUNT;
    int page_h = S(430);
    int i;
    int uw;
    int log_top;
    RECT nom;

    if (tab_w > S(160)) tab_w = S(160);
    for (i = 0; i < PAGE_COUNT; i++) MoveWindow(h_tabs[i], m + i * tab_w, m, tab_w, strip_h, TRUE);
    strip_bottom = m + strip_h;

    page_area.left = m;
    page_area.right = cw - m;
    page_area.top = strip_bottom + S(10);
    page_area.bottom = page_area.top + page_h;
    uw = U(page_area.right - page_area.left);

    layout_main(uw);
    layout_auto(uw);
    layout_hotkeys(uw);
    layout_settings(uw);

    log_top = page_area.bottom + S(10);
    nom.left = m;
    nom.top = log_top;
    nom.right = cw - m;
    nom.bottom = ch - S(52);
    put_framed_px(h_log, &nom, S(8), S(6));
    MoveWindow(h_clear, m, ch - S(40), S(110), S(30), TRUE);
    InvalidateRect(hwnd_main, NULL, TRUE);
}

static void create_controls(void)
{
    int i;

    for (i = 0; i < PAGE_COUNT; i++)
        h_tabs[i] = make_button(-1, tab_names[i], IDC_TAB0 + i, WS_VISIBLE);

    h_lbl_filter = make(PAGE_MAIN, L"STATIC", L"Filter:", SS_LEFT, 0);
    h_filter = make(PAGE_MAIN, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, IDC_FILTER);
    h_clr_filter = make_button(PAGE_MAIN, L"X", IDC_CLR_FILTER, 0);
    h_refresh = make_button(PAGE_MAIN, L"Refresh", IDC_REFRESH, 0);
    h_list = make(PAGE_MAIN, L"LISTBOX", L"", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_SORT | LBS_NOINTEGRALHEIGHT,
                  IDC_LIST);
    h_attach = make_button(PAGE_MAIN, L"Attach", IDC_ATTACH, 0);
    h_detach = make_button(PAGE_MAIN, L"Detach all (reset 1x)", IDC_DETACH, 0);
    h_on = make_button(PAGE_MAIN, L"Speedhack on", IDC_ON, 0);
    h_lbl_speed = make(PAGE_MAIN, L"STATIC", L"Speed:", SS_LEFT, 0);
    h_speed = make(PAGE_MAIN, L"EDIT", L"1", WS_TABSTOP | ES_AUTOHSCROLL, IDC_SPEED);
    h_clr_speed = make_button(PAGE_MAIN, L"X", IDC_CLR_SPEED, 0);
    h_jump = make_button(PAGE_MAIN, L"Jump", IDC_JUMP, 0);
    h_apply = make_button(PAGE_MAIN, L"Apply", IDC_APPLY, 0);
    for (i = 0; i < PRESET_COUNT; i++) h_presets[i] = make_button(PAGE_MAIN, preset_label[i], IDC_PRESET0 + i, 0);
    h_status = make(PAGE_MAIN, L"STATIC", L"", SS_LEFT, IDC_STATUS);

    h_ah_enable = make_button(PAGE_AUTO, L"Enable auto-hook", IDC_AH_ENABLE, 0);
    h_lbl_ah_help = make(PAGE_AUTO, L"STATIC",
                         L"One regular expression per line (ECMAScript syntax). Lines starting with # are ignored. "
                         L"Example: ^ROTTR\\.exe$",
                         SS_LEFT, 0);
    h_ah_patterns = make(PAGE_AUTO, L"EDIT", L"", WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL,
                         IDC_AH_PATTERNS);
    h_ah_fullpath = make_button(PAGE_AUTO, L"Match against the full path instead of the file name", IDC_AH_FULLPATH, 0);
    h_ah_icase = make_button(PAGE_AUTO, L"Ignore case", IDC_AH_ICASE, 0);
    h_lbl_ah_delay = make(PAGE_AUTO, L"STATIC", L"Wait after the process starts (seconds):", SS_LEFT, 0);
    h_ah_delay = make(PAGE_AUTO, L"EDIT", L"3", WS_TABSTOP | ES_AUTOHSCROLL | ES_NUMBER, IDC_AH_DELAY);
    h_ah_apply = make_button(PAGE_AUTO, L"Apply and test patterns", IDC_AH_APPLY, 0);

    h_hk_enable = make_button(PAGE_HOTKEYS, L"Enable hotkeys", IDC_HK_ENABLE, 0);
    h_hk_fg = make_button(PAGE_HOTKEYS, L"Only react while a hooked game is the foreground window", IDC_HK_FG, 0);
    for (i = 0; i < HK_COUNT; i++) {
        h_labels_hk[i] = make(PAGE_HOTKEYS, L"STATIC", hk_labels[i], SS_LEFT, 0);
        h_hk_ctrl[i] = make_button(PAGE_HOTKEYS, L"", IDC_HK_CTRL0 + i, BS_NOTIFY);
    }
    h_lbl_hk_step_down = make(PAGE_HOTKEYS, L"STATIC", L"Step:", SS_LEFT, 0);
    h_hk_step_down = make(PAGE_HOTKEYS, L"EDIT", L"0.5", WS_TABSTOP | ES_AUTOHSCROLL, IDC_HK_STEP_DOWN);
    h_lbl_hk_step_up = make(PAGE_HOTKEYS, L"STATIC", L"Step:", SS_LEFT, 0);
    h_hk_step_up = make(PAGE_HOTKEYS, L"EDIT", L"0.5", WS_TABSTOP | ES_AUTOHSCROLL, IDC_HK_STEP_UP);
    h_lbl_hk_default = make(PAGE_HOTKEYS, L"STATIC", L"Default:", SS_LEFT, 0);
    h_hk_default = make(PAGE_HOTKEYS, L"EDIT", L"1", WS_TABSTOP | ES_AUTOHSCROLL, IDC_HK_DEFAULT);
    h_lbl_hk_preset = make(PAGE_HOTKEYS, L"STATIC", L"Preset:", SS_LEFT, 0);
    h_hk_preset = make(PAGE_HOTKEYS, L"EDIT", L"5", WS_TABSTOP | ES_AUTOHSCROLL, IDC_HK_PRESET);
    h_hk_apply = make_button(PAGE_HOTKEYS, L"Apply hotkeys", IDC_HK_APPLY, 0);
    h_hk_jump = make_button(PAGE_HOTKEYS, L"Jump button uses Preset (unchecked: Default)", IDC_HK_JUMP, 0);
    h_lbl_hk_hint = make(PAGE_HOTKEYS, L"STATIC",
                         L"Click a key box, then press the key (with Ctrl, Alt or Shift if you like). Backspace or "
                         L"Delete clears it, Esc cancels. Press the reset key twice to jump back to your previous speed.",
                         SS_LEFT, 0);

    h_st_autostart = make_button(PAGE_SETTINGS, L"Start with Windows (minimized to the tray)", IDC_ST_AUTOSTART, 0);
    h_st_trayclose = make_button(PAGE_SETTINGS, L"Closing the window keeps the program running in the tray",
                                 IDC_ST_TRAYCLOSE, 0);
    h_st_notify = make_button(PAGE_SETTINGS, L"Show a tray notification when a game is auto-hooked", IDC_ST_NOTIFY, 0);
    h_lbl_theme = make(PAGE_SETTINGS, L"STATIC", L"Theme:", SS_LEFT, 0);
    for (i = 0; i < THEME_COUNT; i++) h_themes[i] = make_button(PAGE_SETTINGS, theme_names[i], IDC_THEME0 + i, 0);
    h_lbl_st_info = make(PAGE_SETTINGS, L"STATIC", L"", SS_LEFT, 0);

    h_log = make(-1, L"EDIT", L"", WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, IDC_LOG);
    h_clear = make_button(-1, L"Clear log", IDC_CLEAR, WS_VISIBLE);
    h_elevate = make_button(-1, L"Run as administrator", IDC_ELEVATE, 0);
    {
        SHSTOCKICONINFO sii;
        memset(&sii, 0, sizeof sii);
        sii.cbSize = sizeof sii;
        if (SUCCEEDED(SHGetStockIconInfo(77, SHGSI_ICON | SHGSI_SMALLICON, &sii))) g_shield = sii.hIcon;
    }
    h_tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, CW_USEDEFAULT,
                            CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hwnd_main, NULL, g_inst, NULL);
    if (h_tip) {
        TOOLINFOW ti;
        memset(&ti, 0, sizeof ti);
        ti.cbSize = sizeof ti;
        ti.uFlags = TTF_SUBCLASS | TTF_IDISHWND;
        ti.hwnd = hwnd_main;
        ti.uId = (UINT_PTR)h_elevate;
        ti.lpszText = g_elevated ? L"Already running as administrator" : L"Restart this app as administrator (UAC prompt)";
        SendMessageW(h_tip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    }
    SendMessageW(h_log, EM_SETLIMITTEXT, 4000000, 0);
    SendMessageW(h_ah_patterns, EM_SETLIMITTEXT, PATTERN_TEXT - 16, 0);
}

static void load_controls_from_config(void)
{
    wchar_t info[1200];
    wchar_t b[16];

    set_double_text(h_speed, speed_value);
    set_checked(h_on, speed_on);
    set_checked(h_ah_enable, cfg_ah_enabled);
    set_checked(h_ah_fullpath, cfg_ah_fullpath);
    set_checked(h_ah_icase, cfg_ah_icase);
    SetWindowTextW(h_ah_patterns, cfg_patterns);
    _snwprintf(b, 15, L"%d", cfg_ah_delay);
    b[15] = 0;
    SetWindowTextW(h_ah_delay, b);
    set_checked(h_hk_enable, cfg_hk_enabled);
    set_checked(h_hk_fg, cfg_hk_fg_only);
    memcpy(hk_edit, hk, sizeof hk_edit);
    set_double_text(h_hk_step_down, speed_step_down);
    set_double_text(h_hk_step_up, speed_step_up);
    set_double_text(h_hk_default, speed_default);
    set_double_text(h_hk_preset, speed_preset);
    set_checked(h_hk_jump, cfg_jump_preset);
    update_jump_label();
    set_checked(h_st_autostart, autostart_enabled());
    set_checked(h_st_trayclose, cfg_close_tray);
    set_checked(h_st_notify, cfg_notify);
    _snwprintf(info, 1199,
               L"Settings file: %ls\r\nInjected library: %ls\r\n\r\nThis build controls %ls processes only. "
               L"Start the other build as well if you play both kinds of games.",
               g_ini_path, g_dll_path, ARCH_LABEL);
    info[1199] = 0;
    SetWindowTextW(h_lbl_st_info, info);
}

static void handle_poll(void)
{
    int i;
    poll_log();
    for (i = target_count - 1; i >= 0; i--) {
        if (WaitForSingleObject(targets[i].proc, 0) == WAIT_OBJECT_0) {
            ui_log(L"%ls exited", targets[i].name);
            remove_target(i);
            update_status();
        }
    }
}

static void quit_app(void)
{
    quitting = TRUE;
    DestroyWindow(hwnd_main);
}

static void do_elevate(void)
{
    wchar_t exe[1024];
    SHELLEXECUTEINFOW sei;
    DWORD n = GetModuleFileNameW(NULL, exe, 1024);
    DWORD err;

    if (g_elevated) return;
    if (!n || n >= 1024) {
        ui_log(L"cannot determine the program path");
        return;
    }
    save_config();
    if (g_mutex) {
        CloseHandle(g_mutex);
        g_mutex = NULL;
    }
    memset(&sei, 0, sizeof sei);
    sei.cbSize = sizeof sei;
    sei.fMask = SEE_MASK_NOASYNC;
    sei.hwnd = hwnd_main;
    sei.lpVerb = L"runas";
    sei.lpFile = exe;
    sei.nShow = SW_SHOWNORMAL;
    if (ShellExecuteExW(&sei)) {
        ui_log(L"restarting as administrator");
        quit_app();
        return;
    }
    err = GetLastError();
    g_mutex = CreateMutexW(NULL, FALSE, MUTEX_NAME);
    if (err == ERROR_CANCELLED) ui_log(L"administrator prompt was cancelled");
    else ui_log(L"could not restart as administrator (error %lu)", err);
}

static BOOL is_muted_label(HWND h)
{
    return h == h_lbl_ah_help || h == h_lbl_hk_hint || h == h_lbl_st_info;
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (taskbar_msg && msg == taskbar_msg) {
        tray_added = FALSE;
        tray_add();
        return 0;
    }
    switch (msg) {
    case WM_CREATE:
        hwnd_main = hwnd;
        g_dpi = query_window_dpi(hwnd);
        pal = pal_light;
        create_controls();
        rebuild_fonts();
        load_controls_from_config();
        apply_theme();
        refresh_procs();
        show_page(PAGE_MAIN);
        tray_add();
        update_status();
        publish_hotkeys();
        ui_log(L"speedhack %ls ready. Pick a process, press Attach, then set a speed.", ARCH_LABEL);
        ui_log(L"DLL: %ls", g_dll_path);
        compile_patterns();
        if (cfg_ah_enabled) SetTimer(hwnd, IDT_AUTOHOOK, AUTOHOOK_MS, NULL);
        SetTimer(hwnd, IDT_POLL, POLL_MS, NULL);
        hotkeys_sync();
        return 0;
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) layout(LOWORD(lp), HIWORD(lp));
        return 0;
    case WM_ERASEBKGND:
        draw_background((HDC)wp, hwnd);
        return 1;
    case WM_DRAWITEM:
        draw_item((const DRAWITEMSTRUCT *)lp);
        return TRUE;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
        SetTextColor((HDC)wp, pal.text);
        SetBkColor((HDC)wp, pal.panel);
        return (LRESULT)br_panel;
    case WM_CTLCOLORSTATIC:
        if ((HWND)lp == h_log) {
            SetTextColor((HDC)wp, pal.text);
            SetBkColor((HDC)wp, pal.panel);
            return (LRESULT)br_panel;
        }
        SetBkMode((HDC)wp, TRANSPARENT);
        SetBkColor((HDC)wp, pal.bg);
        SetTextColor((HDC)wp, is_muted_label((HWND)lp) ? pal.muted : pal.text);
        return (LRESULT)br_bg;
    case WM_SETTINGCHANGE:
        if (theme_choice == THEME_SYSTEM && lp && !wcscmp((const wchar_t *)lp, L"ImmersiveColorSet")) apply_theme();
        return 0;
    case WM_DPICHANGED: {
        const RECT *r = (const RECT *)lp;
        g_dpi = HIWORD(wp);
        rebuild_fonts();
        SetWindowPos(hwnd, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        RECT wr, cr;
        int extra_w = 0;
        int extra_h = 0;
        if (GetWindowRect(hwnd, &wr) && GetClientRect(hwnd, &cr)) {
            extra_w = (wr.right - wr.left) - (cr.right - cr.left);
            extra_h = (wr.bottom - wr.top) - (cr.bottom - cr.top);
        }
        mm->ptMinTrackSize.x = extra_w + S(640);
        mm->ptMinTrackSize.y = extra_h + S(720);
        return 0;
    }
    case WM_TIMER:
        if (wp == IDT_POLL) handle_poll();
        else if (wp == IDT_AUTOHOOK && cfg_ah_enabled) autohook_scan();
        return 0;
    case WM_APP_HOTKEY:
        do_hotkey_action((int)wp);
        return 0;
    case WM_APP_HOOKFAIL:
        ui_log(L"could not install the keyboard hook (error %lu), hotkeys are unavailable", (DWORD)wp);
        return 0;
    case WM_APP_TRAY:
        if (LOWORD(lp) == WM_LBUTTONUP || LOWORD(lp) == WM_LBUTTONDBLCLK) {
            if (IsWindowVisible(hwnd) && !IsIconic(hwnd)) ShowWindow(hwnd, SW_HIDE);
            else show_main_window();
        } else if (LOWORD(lp) == WM_RBUTTONUP) {
            tray_menu();
        }
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp);
        int code = HIWORD(wp);

        if (id >= IDC_HK_CTRL0 && id < IDC_HK_CTRL0 + HK_COUNT) {
            if (code == BN_CLICKED) {
                int old = g_capture;
                g_capture = id - IDC_HK_CTRL0;
                if (old >= 0 && old != g_capture) InvalidateRect(h_hk_ctrl[old], NULL, FALSE);
                SetFocus(h_hk_ctrl[g_capture]);
                InvalidateRect(h_hk_ctrl[g_capture], NULL, FALSE);
            } else if (code == BN_KILLFOCUS && g_capture == id - IDC_HK_CTRL0) {
                end_capture();
            }
            return 0;
        }
        if (is_check_id(id) && code == BN_CLICKED) set_checked((HWND)lp, !is_checked((HWND)lp));

        if (id == IDC_FILTER && code == EN_CHANGE) fill_list();
        else if (id == IDC_LIST && code == LBN_DBLCLK) do_attach();
        else if (id >= IDC_TAB0 && id < IDC_TAB0 + PAGE_COUNT) show_page(id - IDC_TAB0);
        else if (id >= IDC_THEME0 && id < IDC_THEME0 + THEME_COUNT) {
            theme_choice = id - IDC_THEME0;
            save_config();
            apply_theme();
            ui_log(L"theme: %ls", theme_names[theme_choice]);
        } else if (id == IDC_REFRESH) refresh_procs();
        else if (id == IDC_ELEVATE) do_elevate();
        else if (id == IDC_ATTACH) do_attach();
        else if (id == IDC_DETACH) detach_all();
        else if (id == IDC_ON) {
            speed_on = is_checked(h_on);
            apply_effective();
            ui_log(L"speedhack %ls", speed_on ? L"ON" : L"OFF");
        } else if (id == IDC_APPLY) do_apply_main();
        else if (id == IDC_CLR_FILTER) {
            SetWindowTextW(h_filter, L"");
            SetFocus(h_filter);
        } else if (id == IDC_CLR_SPEED) {
            SetWindowTextW(h_speed, L"1");
            do_apply_main();
        } else if (id == IDC_JUMP) do_hotkey_action(cfg_jump_preset ? HK_PRESET : HK_RESET);
        else if (id >= IDC_PRESET0 && id < IDC_PRESET0 + PRESET_COUNT) {
            SetWindowTextW(h_speed, preset_text[id - IDC_PRESET0]);
            do_apply_main();
        } else if (id == IDC_AH_APPLY || id == IDC_AH_ENABLE) apply_autohook_settings();
        else if (id == IDC_HK_APPLY || id == IDC_HK_ENABLE || id == IDC_HK_FG || id == IDC_HK_JUMP) apply_hotkey_settings();
        else if (id == IDC_ST_AUTOSTART) {
            BOOL on = is_checked(h_st_autostart);
            if (autostart_set(on)) ui_log(L"start with Windows %ls", on ? L"enabled" : L"disabled");
            else {
                ui_log(L"could not change the start-with-Windows setting");
                set_checked(h_st_autostart, autostart_enabled());
            }
        } else if (id == IDC_ST_TRAYCLOSE) {
            cfg_close_tray = is_checked(h_st_trayclose);
            save_config();
        } else if (id == IDC_ST_NOTIFY) {
            cfg_notify = is_checked(h_st_notify);
            save_config();
        } else if (id == IDC_CLEAR) SetWindowTextW(h_log, L"");
        else if (id == M_SHOW) show_main_window();
        else if (id == M_TOGGLE) do_hotkey_action(HK_TOGGLE);
        else if (id == M_RESET) do_hotkey_action(HK_RESET);
        else if (id == M_AUTOHOOK) {
            set_checked(h_ah_enable, !cfg_ah_enabled);
            apply_autohook_settings();
        } else if (id == M_EXIT) quit_app();
        return 0;
    }
    case WM_CLOSE:
        if (cfg_close_tray && tray_added && !quitting) {
            ShowWindow(hwnd, SW_HIDE);
            return 0;
        }
        quit_app();
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, IDT_POLL);
        KillTimer(hwnd, IDT_AUTOHOOK);
        detach_all();
        hotkeys_stop();
        free_patterns();
        save_config();
        tray_remove();
        if (g_shield) DestroyIcon(g_shield);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show)
{
    WNDCLASSEXW wc;
    HWND hwnd;
    MSG msg;
    wchar_t title[80];
    HANDLE mutex;
    BOOL start_hidden;
    RECT outer;
    int init_dpi;
    HDC dc;

    (void)prev;
    g_inst = inst;
    start_hidden = cmd && wcsstr(cmd, L"--tray") != NULL;

    mutex = CreateMutexW(NULL, FALSE, MUTEX_NAME);
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(CLASS_NAME, NULL);
        if (other) {
            ShowWindow(other, SW_SHOW);
            ShowWindow(other, SW_RESTORE);
            SetForegroundWindow(other);
        }
        return 0;
    }
    g_mutex = mutex;

    set_dpi_awareness();
    {
        INITCOMMONCONTROLSEX icc;
        icc.dwSize = sizeof icc;
        icc.dwICC = ICC_WIN95_CLASSES;
        InitCommonControlsEx(&icc);
    }

    if (!il_dll_path(g_dll_path, 1024)) {
        MessageBoxW(NULL, L"Cannot determine the program path.", L"Speedhack", MB_ICONERROR);
        return 1;
    }
    _snwprintf(g_log_path, 1039, L"%ls.log", g_dll_path);
    g_log_path[1039] = 0;
    g_log_off = file_size(g_log_path);
    ini_init();
    load_config();

    icon_big = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON),
                                 GetSystemMetrics(SM_CYICON), 0);
    icon_small = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                   GetSystemMetrics(SM_CYSMICON), 0);
    if (!icon_big) icon_big = LoadIconW(NULL, MAKEINTRESOURCEW(32512));
    if (!icon_small) icon_small = icon_big;
    taskbar_msg = RegisterWindowMessageW(L"TaskbarCreated");

    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.hIcon = icon_big;
    wc.hIconSm = icon_small;
    wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
    wc.hbrBackground = NULL;
    wc.lpszClassName = CLASS_NAME;
    if (!RegisterClassExW(&wc)) return 1;

    dc = GetDC(NULL);
    init_dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(NULL, dc);
    if (init_dpi <= 0) init_dpi = 96;
    outer.left = 0;
    outer.top = 0;
    outer.right = MulDiv(760, init_dpi, 96);
    outer.bottom = MulDiv(800, init_dpi, 96);
    AdjustWindowRectEx(&outer, WS_OVERLAPPEDWINDOW, FALSE, 0);

    g_elevated = is_elevated();
    _snwprintf(title, 79, L"Speedhack (%ls)", ARCH_LABEL);
    title[79] = 0;
    hwnd = CreateWindowExW(0, wc.lpszClassName, title, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT,
                           CW_USEDEFAULT, outer.right - outer.left, outer.bottom - outer.top, NULL, NULL, inst, NULL);
    if (!hwnd) return 1;
    ShowWindow(hwnd, start_hidden ? SW_HIDE : show);
    if (!start_hidden) UpdateWindow(hwnd);
    g_debug_priv = il_enable_debug_privilege();
    ui_log(L"debug privilege: %ls", g_debug_priv ? L"enabled" : L"not available (not running as administrator)");

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if ((msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) && g_capture >= 0) {
            if (capture_key((UINT)msg.wParam)) continue;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN && msg.hwnd == h_speed) {
            do_apply_main();
            continue;
        }
        if (msg.message == WM_CHAR && msg.wParam == 127 && delete_previous_word(msg.hwnd)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
