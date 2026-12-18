#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <wchar.h>
#include "speedclock.h"
#include "hookutil.h"

#define MAX_HOOKS 16
#define RETRY_INTERVAL_MS 500
#define MAX_SPEED 1000.0f

typedef LONG (NTAPI *NtQpcFn)(PLARGE_INTEGER, PLARGE_INTEGER);

static HMODULE self_module;
static SRWLOCK clock_lock = SRWLOCK_INIT;
static SpeedClock tick_clock;
static SpeedClock qpc_clock;
static LONGLONG qpc_freq;
static NtQpcFn real_qpc;
static wchar_t log_path[MAX_PATH + 8];
static void *hooked[MAX_HOOKS];
static int hooked_count;

static volatile LONG hit_gettickcount;
static volatile LONG hit_gettickcount64;
static volatile LONG hit_timegettime;
static volatile LONG hit_qpc;

static void log_line(const char *fmt, ...)
{
    char buf[320];
    va_list ap;
    HANDLE f;
    DWORD written;
    int n;

    if (!log_path[0]) return;
    n = snprintf(buf, sizeof buf - 2, "[%lu] ", GetCurrentProcessId());
    if (n < 0) return;
    va_start(ap, fmt);
    n += vsnprintf(buf + n, sizeof buf - 2 - (size_t)n, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof buf - 3) n = (int)sizeof buf - 3;
    buf[n++] = '\r';
    buf[n++] = '\n';

    f = CreateFileW(log_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                    OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    WriteFile(f, buf, (DWORD)n, &written, NULL);
    CloseHandle(f);
}

static void mark_hit(volatile LONG *flag)
{
    if (*flag == 0) *flag = 1;
}

static void report_hit(volatile LONG *flag, const char *name)
{
    if (*flag == 1) {
        *flag = 2;
        log_line("first call: %s", name);
    }
}

static uint64_t qpc_to_ms(LONGLONG q)
{
    return (uint64_t)((double)q * 1000.0 / (double)qpc_freq);
}

static ULONGLONG scaled_ticks(void)
{
    LARGE_INTEGER now;
    ULONGLONG v;
    AcquireSRWLockShared(&clock_lock);
    real_qpc(&now, NULL);
    v = sc_fake(&tick_clock, qpc_to_ms(now.QuadPart));
    ReleaseSRWLockShared(&clock_lock);
    return v;
}

static DWORD WINAPI hook_GetTickCount(void)
{
    mark_hit(&hit_gettickcount);
    return (DWORD)scaled_ticks();
}

static ULONGLONG WINAPI hook_GetTickCount64(void)
{
    mark_hit(&hit_gettickcount64);
    return scaled_ticks();
}

static DWORD WINAPI hook_timeGetTime(void)
{
    mark_hit(&hit_timegettime);
    return (DWORD)scaled_ticks();
}

static BOOL WINAPI hook_QueryPerformanceCounter(LARGE_INTEGER *out)
{
    LARGE_INTEGER now;
    mark_hit(&hit_qpc);
    if (!out) return FALSE;
    AcquireSRWLockShared(&clock_lock);
    real_qpc(&now, NULL);
    out->QuadPart = (LONGLONG)sc_fake(&qpc_clock, (uint64_t)now.QuadPart);
    ReleaseSRWLockShared(&clock_lock);
    return TRUE;
}

#ifdef _WIN64
static BYTE *alloc_near(BYTE *target)
{
    SYSTEM_INFO si;
    uintptr_t gran;
    uintptr_t base;
    uintptr_t step;

    GetSystemInfo(&si);
    gran = si.dwAllocationGranularity;
    base = (uintptr_t)target & ~(gran - 1);
    for (step = gran; step < 0x70000000u; step += gran) {
        BYTE *p = (BYTE *)VirtualAlloc((LPVOID)(base + step), 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (p) return p;
        if (base > step) {
            p = (BYTE *)VirtualAlloc((LPVOID)(base - step), 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            if (p) return p;
        }
    }
    return NULL;
}
#endif

static BOOL install_hook(BYTE *entry, void *hook)
{
    BYTE patch[5];
    BYTE *dest = (BYTE *)hook;
    BYTE *block;
    DWORD old;

#ifdef _WIN64
    {
        BYTE *stub = alloc_near(entry);
        DWORD stub_old;
        if (!stub) return FALSE;
        hu_abs_stub(stub, hook);
        VirtualProtect(stub, 4096, PAGE_EXECUTE_READ, &stub_old);
        FlushInstructionCache(GetCurrentProcess(), stub, 14);
        dest = stub;
    }
#endif

    if (!hu_rel_jmp(patch, entry, dest)) return FALSE;
    block = (BYTE *)((uintptr_t)entry & ~(uintptr_t)7);
    if (!VirtualProtect(block, 16, PAGE_EXECUTE_READWRITE, &old)) return FALSE;
    hu_write_patch(entry, patch);
    FlushInstructionCache(GetCurrentProcess(), entry, 5);
    VirtualProtect(block, 16, old, &old);
    return TRUE;
}

static void hook_export(const wchar_t *module, const char *name, void *hook)
{
    HMODULE m = GetModuleHandleW(module);
    BYTE *addr;
    int i;

    if (!m) return;
    addr = (BYTE *)GetProcAddress(m, name);
    if (!addr) {
        log_line("%ls!%s not found", module, name);
        return;
    }
    for (i = 0; i < hooked_count; i++) {
        if (hooked[i] == addr) return;
    }
    if (hooked_count >= MAX_HOOKS) return;
    if (install_hook(addr, hook)) {
        hooked[hooked_count++] = addr;
        log_line("hooked %ls!%s at %p", module, name, (void *)addr);
    } else {
        log_line("FAILED to hook %ls!%s at %p", module, name, (void *)addr);
    }
}

static DWORD WINAPI install_thread(LPVOID unused)
{
    (void)unused;
    hook_export(L"kernelbase.dll", "GetTickCount", (void *)hook_GetTickCount);
    hook_export(L"kernel32.dll", "GetTickCount", (void *)hook_GetTickCount);
    hook_export(L"kernelbase.dll", "GetTickCount64", (void *)hook_GetTickCount64);
    hook_export(L"kernel32.dll", "GetTickCount64", (void *)hook_GetTickCount64);
    hook_export(L"kernelbase.dll", "QueryPerformanceCounter", (void *)hook_QueryPerformanceCounter);
    hook_export(L"kernel32.dll", "QueryPerformanceCounter", (void *)hook_QueryPerformanceCounter);
    log_line("initial hooks done, %d installed", hooked_count);
    for (;;) {
        hook_export(L"winmm.dll", "timeGetTime", (void *)hook_timeGetTime);
        report_hit(&hit_gettickcount, "GetTickCount");
        report_hit(&hit_gettickcount64, "GetTickCount64");
        report_hit(&hit_timegettime, "timeGetTime");
        report_hit(&hit_qpc, "QueryPerformanceCounter");
        Sleep(RETRY_INTERVAL_MS);
    }
    return 0;
}

__declspec(dllexport) DWORD WINAPI SetSpeed(LPVOID arg)
{
    uint32_t bits = (uint32_t)(uintptr_t)arg;
    float f;
    LARGE_INTEGER now;

    memcpy(&f, &bits, sizeof f);
    if (!(f > 0.0f)) return 1;
    if (f > MAX_SPEED) f = MAX_SPEED;

    AcquireSRWLockExclusive(&clock_lock);
    real_qpc(&now, NULL);
    sc_set_speed(&qpc_clock, (uint64_t)now.QuadPart, (double)f);
    sc_set_speed(&tick_clock, qpc_to_ms(now.QuadPart), (double)f);
    ReleaseSRWLockExclusive(&clock_lock);
    log_line("SetSpeed %f", (double)f);
    return 0;
}

static void init_log_path(void)
{
    DWORD n = GetModuleFileNameW(self_module, log_path, MAX_PATH);
    if (!n || n >= MAX_PATH) {
        log_path[0] = 0;
        return;
    }
    wcscat(log_path, L".log");
}

static BOOL init_hooks(void)
{
    LARGE_INTEGER freq;
    LARGE_INTEGER now;
    HMODULE ntdll;
    HANDLE t;

    init_log_path();
    log_line("loaded, %d-bit", (int)(sizeof(void *) * 8));

    ntdll = GetModuleHandleW(L"ntdll.dll");
    real_qpc = ntdll ? (NtQpcFn)(void *)GetProcAddress(ntdll, "NtQueryPerformanceCounter") : NULL;
    if (!real_qpc) {
        log_line("NtQueryPerformanceCounter not found");
        return FALSE;
    }
    if (!QueryPerformanceFrequency(&freq) || freq.QuadPart <= 0) {
        log_line("QueryPerformanceFrequency failed");
        return FALSE;
    }
    qpc_freq = freq.QuadPart;
    real_qpc(&now, NULL);

    sc_init(&qpc_clock, (uint64_t)now.QuadPart);
    sc_init(&tick_clock, qpc_to_ms(now.QuadPart));
    tick_clock.base_fake = GetTickCount64();

    t = CreateThread(NULL, 0, install_thread, NULL, 0, NULL);
    if (!t) {
        log_line("CreateThread failed");
        return FALSE;
    }
    CloseHandle(t);
    return TRUE;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        HMODULE pin;
        self_module = (HMODULE)inst;
        DisableThreadLibraryCalls(inst);
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                           (LPCWSTR)&DllMain, &pin);
        if (!init_hooks()) return FALSE;
    }
    return TRUE;
}
