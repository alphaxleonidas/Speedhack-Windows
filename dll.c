#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dxgi1_2.h>
#include <d3d11.h>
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
typedef HRESULT (STDMETHODCALLTYPE *PresentFn)(IDXGISwapChain *, UINT, UINT);
typedef HRESULT (STDMETHODCALLTYPE *Present1Fn)(IDXGISwapChain1 *, UINT, UINT, const DXGI_PRESENT_PARAMETERS *);
typedef HRESULT (STDMETHODCALLTYPE *FrameStatsFn)(IDXGISwapChain *, DXGI_FRAME_STATISTICS *);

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

static volatile LONG ctr_gettickcount;
static volatile LONG ctr_gettickcount64;
static volatile LONG ctr_timegettime;
static volatile LONG ctr_qpc;

static PresentFn real_present;
static Present1Fn real_present1;
static FrameStatsFn real_frame_stats;
static volatile LONG hit_present;
static volatile LONG hit_framestats;
static volatile LONG speed_milli = 1000;
static volatile LONG present_owner;
static LONGLONG last_present;
static LONGLONG base_interval;
static volatile LONG frame_count;
static BOOL warmup_done;
static float pending_speed;
static volatile LONG clock_changed;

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
    InterlockedIncrement(&ctr_gettickcount);
    return (DWORD)scaled_ticks();
}

static ULONGLONG WINAPI hook_GetTickCount64(void)
{
    mark_hit(&hit_gettickcount64);
    InterlockedIncrement(&ctr_gettickcount64);
    return scaled_ticks();
}

static DWORD WINAPI hook_timeGetTime(void)
{
    mark_hit(&hit_timegettime);
    InterlockedIncrement(&ctr_timegettime);
    return (DWORD)scaled_ticks();
}

static BOOL WINAPI hook_QueryPerformanceCounter(LARGE_INTEGER *out)
{
    LARGE_INTEGER now;
    mark_hit(&hit_qpc);
    InterlockedIncrement(&ctr_qpc);
    if (!out) return FALSE;
    AcquireSRWLockShared(&clock_lock);
    real_qpc(&now, NULL);
    out->QuadPart = (LONGLONG)sc_fake(&qpc_clock, (uint64_t)now.QuadPart);
    ReleaseSRWLockShared(&clock_lock);
    return TRUE;
}

static void pace_frame(void)
{
    LARGE_INTEGER now;
    LONGLONG delta;

    real_qpc(&now, NULL);
    if (last_present) {
        delta = now.QuadPart - last_present;
        if (speed_milli == 1000) {
            if (delta < qpc_freq / 10) base_interval = base_interval ? (base_interval * 15 + delta) / 16 : delta;
        } else if (speed_milli > 1000 && base_interval) {
            while (now.QuadPart - last_present < base_interval) {
                if (base_interval - (now.QuadPart - last_present) > qpc_freq / 500) Sleep(1);
                else YieldProcessor();
                real_qpc(&now, NULL);
            }
        }
    }
    last_present = now.QuadPart;
}

static BOOL enter_present(UINT flags)
{
    BOOL outer = InterlockedCompareExchange(&present_owner, (LONG)GetCurrentThreadId(), 0) == 0;
    mark_hit(&hit_present);
    if (outer && !(flags & DXGI_PRESENT_TEST)) {
        pace_frame();
        InterlockedIncrement(&frame_count);
    }
    return outer;
}

static HRESULT STDMETHODCALLTYPE hook_Present(IDXGISwapChain *sc, UINT sync, UINT flags)
{
    BOOL outer = enter_present(flags);
    HRESULT hr = real_present(sc, sync, flags);
    if (outer) InterlockedExchange(&present_owner, 0);
    return hr;
}

static HRESULT STDMETHODCALLTYPE hook_Present1(IDXGISwapChain1 *sc, UINT sync, UINT flags,
                                               const DXGI_PRESENT_PARAMETERS *params)
{
    BOOL outer = enter_present(flags);
    HRESULT hr = real_present1(sc, sync, flags, params);
    if (outer) InterlockedExchange(&present_owner, 0);
    return hr;
}

static HRESULT STDMETHODCALLTYPE hook_GetFrameStatistics(IDXGISwapChain *sc, DXGI_FRAME_STATISTICS *stats)
{
    mark_hit(&hit_framestats);
    if (clock_changed) return DXGI_ERROR_FRAME_STATISTICS_DISJOINT;
    return real_frame_stats(sc, stats);
}

static BOOL patch_slot(void **slot, void *hook, void **original)
{
    DWORD old;
    if (!VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &old)) return FALSE;
    *original = *slot;
    InterlockedExchangePointer(slot, hook);
    VirtualProtect(slot, sizeof *slot, old, &old);
    return TRUE;
}

static void hook_dxgi(void)
{
    static BOOL done;
    static int failures;
    static const GUID iid_swapchain1 = {0x790a45f7, 0x0d42, 0x4876, {0x98, 0x3a, 0x0a, 0x55, 0xcf, 0xe6, 0xf4, 0xaa}};
    PFN_D3D11_CREATE_DEVICE_AND_SWAP_CHAIN create;
    DXGI_SWAP_CHAIN_DESC desc;
    IDXGISwapChain *sc = NULL;
    IDXGISwapChain1 *sc1 = NULL;
    ID3D11Device *dev = NULL;
    ID3D11DeviceContext *ctx = NULL;
    HMODULE d3d11 = GetModuleHandleW(L"d3d11.dll");
    HWND window;
    HRESULT hr;

    if (done || failures >= 5 || !d3d11) return;
    create = (PFN_D3D11_CREATE_DEVICE_AND_SWAP_CHAIN)(void *)GetProcAddress(d3d11, "D3D11CreateDeviceAndSwapChain");
    if (!create) return;
    window = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPED, 0, 0, 8, 8, NULL, NULL, NULL, NULL);
    if (!window) return;

    memset(&desc, 0, sizeof desc);
    desc.BufferCount = 1;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = window;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;

    hr = create(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &desc, &sc, &dev, NULL, &ctx);
    if (SUCCEEDED(hr)) {
        void **table = *(void ***)sc;
        done = TRUE;
        if (patch_slot(&table[8], (void *)hook_Present, (void **)&real_present)) log_line("hooked DXGI Present");
        if (patch_slot(&table[16], (void *)hook_GetFrameStatistics, (void **)&real_frame_stats))
            log_line("hooked DXGI GetFrameStatistics");
        if (SUCCEEDED(sc->lpVtbl->QueryInterface(sc, &iid_swapchain1, (void **)&sc1))) {
            table = *(void ***)sc1;
            if (patch_slot(&table[22], (void *)hook_Present1, (void **)&real_present1))
                log_line("hooked DXGI Present1");
            sc1->lpVtbl->Release(sc1);
        }
        ctx->lpVtbl->Release(ctx);
        dev->lpVtbl->Release(dev);
        sc->lpVtbl->Release(sc);
    } else {
        failures++;
        log_line("DXGI probe failed, hr=0x%08lx", (unsigned long)hr);
    }
    DestroyWindow(window);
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

static void apply_speed_locked(float f)
{
    LARGE_INTEGER now;

    real_qpc(&now, NULL);
    sc_set_speed(&qpc_clock, (uint64_t)now.QuadPart, (double)f);
    sc_set_speed(&tick_clock, qpc_to_ms(now.QuadPart), (double)f);
    InterlockedExchange(&speed_milli, (LONG)(f * 1000.0f + 0.5f));
    if (speed_milli != 1000) InterlockedExchange(&clock_changed, 1);
    log_line("SetSpeed %f", (double)f);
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
    {
        int n = 0;
        int warmup_ticks = 0;
        LARGE_INTEGER now0;
        LONGLONG last_real;
        LONGLONG last_fake;

        real_qpc(&now0, NULL);
        last_real = now0.QuadPart;
        AcquireSRWLockShared(&clock_lock);
        last_fake = (LONGLONG)sc_fake(&qpc_clock, (uint64_t)now0.QuadPart);
        ReleaseSRWLockShared(&clock_lock);

        for (;;) {
            hook_export(L"winmm.dll", "timeGetTime", (void *)hook_timeGetTime);
            report_hit(&hit_gettickcount, "GetTickCount");
            report_hit(&hit_gettickcount64, "GetTickCount64");
            report_hit(&hit_timegettime, "timeGetTime");
            report_hit(&hit_qpc, "QueryPerformanceCounter");
            hook_dxgi();
            report_hit(&hit_present, "DXGI Present");
            report_hit(&hit_framestats, "DXGI GetFrameStatistics");
            if (!warmup_done && ++warmup_ticks >= 7) {
                AcquireSRWLockExclusive(&clock_lock);
                warmup_done = TRUE;
                if (pending_speed > 0.0f) apply_speed_locked(pending_speed);
                ReleaseSRWLockExclusive(&clock_lock);
            }
            if (++n >= 4) {
                /* cumulative totals, logged every ~2s: if these stop climbing while
                   the game keeps running, the game has stopped consulting the
                   hooked clock and is using a time source we don't patch */
                LARGE_INTEGER now;
                LONGLONG fake;
                uint64_t real_ms;
                uint64_t fake_ms;
                double ratio;

                real_qpc(&now, NULL);
                AcquireSRWLockShared(&clock_lock);
                fake = (LONGLONG)sc_fake(&qpc_clock, (uint64_t)now.QuadPart);
                ReleaseSRWLockShared(&clock_lock);

                real_ms = qpc_to_ms(now.QuadPart - last_real);
                fake_ms = qpc_to_ms(fake - last_fake);
                ratio = real_ms ? (double)fake_ms / (double)real_ms : 0.0;

                log_line("calls so far: GetTickCount=%ld GetTickCount64=%ld timeGetTime=%ld QPC=%ld",
                          ctr_gettickcount, ctr_gettickcount64, ctr_timegettime, ctr_qpc);
                log_line("qpc_clock check: real_ms=%llu fake_ms=%llu ratio=%.2f (should match the speed you set)",
                          (unsigned long long)real_ms, (unsigned long long)fake_ms, ratio);

                log_line("frames: fps=%.1f cap=%.1f",
                         real_ms ? (double)InterlockedExchange(&frame_count, 0) * 1000.0 / (double)real_ms : 0.0,
                         base_interval ? (double)qpc_freq / (double)base_interval : 0.0);

                last_real = now.QuadPart;
                last_fake = fake;
                n = 0;
            }
            Sleep(RETRY_INTERVAL_MS);
        }
    }
    return 0;
}

__declspec(dllexport) DWORD WINAPI SetSpeed(LPVOID arg)
{
    uint32_t bits = (uint32_t)(uintptr_t)arg;
    float f;

    memcpy(&f, &bits, sizeof f);
    if (!(f > 0.0f)) return 1;
    if (f > MAX_SPEED) f = MAX_SPEED;

    AcquireSRWLockExclusive(&clock_lock);
    if (warmup_done) apply_speed_locked(f);
    else pending_speed = f;
    ReleaseSRWLockExclusive(&clock_lock);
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
