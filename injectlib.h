#ifndef INJECTLIB_H
#define INJECTLIB_H

#include <windows.h>
#include <tlhelp32.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#ifdef _WIN64
#define IL_DLL_NAME L"speedhack64.dll"
#define IL_SELF_32BIT 0
#else
#define IL_DLL_NAME L"speedhack32.dll"
#define IL_SELF_32BIT 1
#endif

#define IL_MAX_SPEED 1000.0
#define IL_PROC_RIGHTS (PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION | \
                        PROCESS_VM_WRITE | PROCESS_VM_READ | SYNCHRONIZE)

static BOOL il_target_is_32bit(HANDLE proc)
{
    BOOL self_wow = FALSE;
    BOOL target_wow = FALSE;
    BOOL os64;
    IsWow64Process(GetCurrentProcess(), &self_wow);
    IsWow64Process(proc, &target_wow);
    os64 = !IL_SELF_32BIT || self_wow;
    return !os64 || target_wow;
}

static BYTE *il_module_base(DWORD pid, const wchar_t *name)
{
    HANDLE snap = INVALID_HANDLE_VALUE;
    MODULEENTRY32W me;
    BYTE *base = NULL;
    int tries;

    for (tries = 0; tries < 5; tries++) {
        snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
        if (snap != INVALID_HANDLE_VALUE) break;
        if (GetLastError() != ERROR_BAD_LENGTH) return NULL;
    }
    if (snap == INVALID_HANDLE_VALUE) return NULL;

    me.dwSize = sizeof(me);
    if (Module32FirstW(snap, &me)) {
        do {
            if (!_wcsicmp(me.szModule, name)) {
                base = me.modBaseAddr;
                break;
            }
        } while (Module32NextW(snap, &me));
    }
    CloseHandle(snap);
    return base;
}

static BOOL il_inject(HANDLE proc, const wchar_t *path, BOOL *remote_fail)
{
    SIZE_T bytes = (wcslen(path) + 1) * sizeof(wchar_t);
    LPVOID remote;
    HANDLE thread;
    FARPROC load_library;
    DWORD wait;
    DWORD code = 0;

    if (remote_fail) *remote_fail = FALSE;
    remote = VirtualAllocEx(proc, NULL, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote) return FALSE;
    if (!WriteProcessMemory(proc, remote, path, bytes, NULL)) {
        VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
        return FALSE;
    }
    load_library = GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW");
    thread = CreateRemoteThread(proc, NULL, 0, (LPTHREAD_START_ROUTINE)(void *)load_library, remote, 0, NULL);
    if (!thread) {
        VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
        return FALSE;
    }
    wait = WaitForSingleObject(thread, 15000);
    if (wait == WAIT_OBJECT_0) GetExitCodeThread(thread, &code);
    CloseHandle(thread);
    if (wait == WAIT_OBJECT_0) VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
    if (wait == WAIT_OBJECT_0 && code == 0) {
        /* CreateRemoteThread succeeded; the remote LoadLibraryW itself returned NULL.
           That failure has no Win32 error code in this process, so do not leave a
           stale GetLastError() value for the caller to misreport. */
        if (remote_fail) *remote_fail = TRUE;
        SetLastError(0);
    }
    return wait == WAIT_OBJECT_0 && code != 0;
}

static BOOL il_inject_adjacent(HANDLE proc, const wchar_t *dll_path, BOOL *remote_fail, wchar_t *used_path, DWORD used_path_cap)
{
    wchar_t target_path[MAX_PATH];
    wchar_t dest_path[MAX_PATH];
    wchar_t *slash;
    const wchar_t *dll_name;
    DWORD len = MAX_PATH;
    BOOL ok;

    if (used_path && used_path_cap) used_path[0] = 0;
    if (remote_fail) *remote_fail = FALSE;

    if (!QueryFullProcessImageNameW(proc, 0, target_path, &len)) return FALSE;

    slash = wcsrchr(target_path, L'\\');
    if (!slash) return FALSE;

    dll_name = wcsrchr(dll_path, L'\\');
    dll_name = dll_name ? dll_name + 1 : dll_path;

    *(slash + 1) = 0;
    if (wcslen(target_path) + wcslen(dll_name) >= MAX_PATH) return FALSE;
    wcscpy(dest_path, target_path);
    wcscat(dest_path, dll_name);

    if (!CopyFileW(dll_path, dest_path, FALSE)) return FALSE;

    ok = il_inject(proc, dest_path, remote_fail);
    DeleteFileW(dest_path);
    if (ok && used_path && used_path_cap > wcslen(dest_path)) wcscpy(used_path, dest_path);
    return ok;
}

static SIZE_T il_export_offset(const wchar_t *path)
{
    static const char *names[] = { "SetSpeed", "_SetSpeed@4", "SetSpeed@4" };
    HMODULE m = LoadLibraryExW(path, NULL, DONT_RESOLVE_DLL_REFERENCES);
    FARPROC p = NULL;
    SIZE_T off = 0;
    size_t i;

    if (!m) return 0;
    for (i = 0; i < sizeof(names) / sizeof(names[0]) && !p; i++) p = GetProcAddress(m, names[i]);
    if (p) off = (SIZE_T)((BYTE *)(void *)p - (BYTE *)m);
    FreeLibrary(m);
    return off;
}

static BOOL il_send_speed(HANDLE proc, BYTE *fn, float speed)
{
    uint32_t bits;
    HANDLE thread;
    DWORD wait;
    DWORD code = 1;

    memcpy(&bits, &speed, sizeof bits);
    thread = CreateRemoteThread(proc, NULL, 0, (LPTHREAD_START_ROUTINE)(void *)fn, (LPVOID)(uintptr_t)bits, 0, NULL);
    if (!thread) return FALSE;
    wait = WaitForSingleObject(thread, 5000);
    if (wait == WAIT_OBJECT_0) GetExitCodeThread(thread, &code);
    CloseHandle(thread);
    return wait == WAIT_OBJECT_0 && code == 0;
}

static BOOL il_parse_speed(const wchar_t *s, double *out)
{
    wchar_t *end;
    double v = wcstod(s, &end);
    if (end == s || *end || !(v > 0.0) || v > IL_MAX_SPEED) return FALSE;
    *out = v;
    return TRUE;
}

static BOOL il_dll_path(wchar_t *out, DWORD cap)
{
    DWORD n = GetModuleFileNameW(NULL, out, cap);
    wchar_t *slash;
    if (!n || n >= cap) return FALSE;
    slash = wcsrchr(out, L'\\');
    if (!slash) return FALSE;
    if ((size_t)(slash - out) + 1 + wcslen(IL_DLL_NAME) + 1 > cap) return FALSE;
    wcscpy(slash + 1, IL_DLL_NAME);
    return TRUE;
}

static BOOL il_enable_debug_privilege(void)
{
    HANDLE tok;
    TOKEN_PRIVILEGES tp;
    BOOL ok = FALSE;

    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &tok)) return FALSE;
    memset(&tp, 0, sizeof tp);
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    if (LookupPrivilegeValueW(NULL, L"SeDebugPrivilege", &tp.Privileges[0].Luid)) {
        SetLastError(0);
        AdjustTokenPrivileges(tok, FALSE, &tp, 0, NULL, NULL);
        ok = GetLastError() == ERROR_SUCCESS;
    }
    CloseHandle(tok);
    return ok;
}

static HANDLE il_open_process(DWORD pid, const wchar_t *user, const wchar_t *pass, BOOL *via_login)
{
    static const DWORD types[] = { LOGON32_LOGON_INTERACTIVE, LOGON32_LOGON_NETWORK, LOGON32_LOGON_BATCH };
    wchar_t name[256];
    wchar_t domain[256];
    wchar_t *slash;
    const wchar_t *dom;
    HANDLE proc;
    HANDLE tok = NULL;
    DWORD err;
    size_t i;

    if (via_login) *via_login = FALSE;
    proc = OpenProcess(IL_PROC_RIGHTS, FALSE, pid);
    if (proc) return proc;
    err = GetLastError();
    if (err != ERROR_ACCESS_DENIED || !user || !user[0] || !pass) return NULL;

    if (wcslen(user) >= 255) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }
    wcscpy(name, user);
    slash = wcschr(name, L'\\');
    if (slash) {
        *slash = 0;
        wcscpy(domain, name);
        memmove(name, slash + 1, (wcslen(slash + 1) + 1) * sizeof(wchar_t));
        dom = domain;
    } else {
        dom = wcschr(name, L'@') ? NULL : L".";
    }

    for (i = 0; i < sizeof(types) / sizeof(types[0]); i++) {
        if (LogonUserW(name, dom, pass, types[i], LOGON32_PROVIDER_DEFAULT, &tok)) break;
        tok = NULL;
        err = GetLastError();
        if (err == ERROR_LOGON_FAILURE) break;
    }
    if (!tok) {
        SetLastError(err);
        return NULL;
    }
    if (ImpersonateLoggedOnUser(tok)) {
        proc = OpenProcess(IL_PROC_RIGHTS, FALSE, pid);
        err = GetLastError();
        RevertToSelf();
        if (proc && via_login) *via_login = TRUE;
    } else {
        err = GetLastError();
    }
    CloseHandle(tok);
    if (!proc) SetLastError(err);
    return proc;
}

#endif
