#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "injectlib.h"

static BOOL is_number(const wchar_t *s)
{
    if (!*s) return FALSE;
    for (; *s; s++) {
        if (*s < L'0' || *s > L'9') return FALSE;
    }
    return TRUE;
}

static BOOL name_matches(const wchar_t *exe, const wchar_t *arg)
{
    wchar_t withext[MAX_PATH + 8];
    if (!_wcsicmp(exe, arg)) return TRUE;
    if (wcslen(arg) >= MAX_PATH) return FALSE;
    swprintf(withext, MAX_PATH + 8, L"%ls.exe", arg);
    return !_wcsicmp(exe, withext);
}

static DWORD find_pid(const wchar_t *arg)
{
    HANDLE snap;
    PROCESSENTRY32W pe;
    DWORD found = 0;
    int count = 0;

    if (is_number(arg)) return (DWORD)wcstoul(arg, NULL, 10);

    snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (name_matches(pe.szExeFile, arg)) {
                if (!found) found = pe.th32ProcessID;
                count++;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    if (count > 1) wprintf(L"%d processes match, using pid %lu. Pass a pid to pick another.\n", count, found);
    return found;
}

static void usage(void)
{
    wprintf(L"usage: speedhack%d <pid|name> [speed]\n", IL_SELF_32BIT ? 32 : 64);
    wprintf(L"speed range: >0 to %.0f. Then type a new speed per line, q to quit.\n", IL_MAX_SPEED);
}

int wmain(int argc, wchar_t **argv)
{
    wchar_t path[1024];
    DWORD pid;
    HANDLE proc;
    BYTE *base;
    SIZE_T off;
    double speed = 1.0;
    wchar_t line[128];

    if (argc < 2 || argc > 3) {
        usage();
        return 2;
    }
    if (argc == 3 && !il_parse_speed(argv[2], &speed)) {
        usage();
        return 2;
    }

    if (!il_dll_path(path, 1024)) {
        wprintf(L"cannot determine own path\n");
        return 1;
    }
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) {
        wprintf(L"missing %ls next to this exe\n", IL_DLL_NAME);
        return 1;
    }

    pid = find_pid(argv[1]);
    if (!pid) {
        wprintf(L"process not found: %ls\n", argv[1]);
        return 1;
    }

    il_enable_debug_privilege();
    proc = il_open_process(pid, NULL, NULL, NULL);
    if (!proc) {
        wprintf(L"OpenProcess failed for pid %lu, error %lu (try an elevated prompt)\n", pid, GetLastError());
        return 1;
    }

    if (il_target_is_32bit(proc) != IL_SELF_32BIT) {
        wprintf(L"target is %d-bit, use speedhack%d instead\n", IL_SELF_32BIT ? 64 : 32, IL_SELF_32BIT ? 64 : 32);
        CloseHandle(proc);
        return 1;
    }

    base = il_module_base(pid, IL_DLL_NAME);
    if (!base) {
        BOOL remote_fail = FALSE;
        if (!il_inject(proc, path, &remote_fail)) {
            if (remote_fail) {
                wchar_t used_path[MAX_PATH];
                BOOL adj_fail = FALSE;
                wprintf(L"%ls could not load directly, trying a copy next to the target exe\n", IL_DLL_NAME);
                if (il_inject_adjacent(proc, path, &adj_fail, used_path, MAX_PATH)) {
                    wprintf(L"injected via a copy at %ls\n", used_path);
                } else {
                    wprintf(L"fallback also failed (%ls)\n",
                            adj_fail ? L"target LoadLibraryW still returned NULL" : L"could not copy the DLL next to the target exe");
                    CloseHandle(proc);
                    return 1;
                }
            } else {
                wprintf(L"injection failed (error %lu)\n", GetLastError());
                CloseHandle(proc);
                return 1;
            }
        }
        base = il_module_base(pid, IL_DLL_NAME);
    }
    if (!base) {
        wprintf(L"%ls is not loaded in the target\n", IL_DLL_NAME);
        CloseHandle(proc);
        return 1;
    }

    off = il_export_offset(path);
    if (!off) {
        wprintf(L"SetSpeed export not found in %ls\n", IL_DLL_NAME);
        CloseHandle(proc);
        return 1;
    }

    if (!il_send_speed(proc, base + off, (float)speed)) {
        wprintf(L"setting speed failed\n");
        CloseHandle(proc);
        return 1;
    }
    wprintf(L"pid %lu speed %g\n", pid, speed);

    for (;;) {
        size_t n;
        wprintf(L"speed> ");
        fflush(stdout);
        if (!fgetws(line, 128, stdin)) break;
        n = wcslen(line);
        while (n && (line[n - 1] == L'\n' || line[n - 1] == L'\r' || line[n - 1] == L' ')) line[--n] = 0;
        if (!n) continue;
        if (!_wcsicmp(line, L"q") || !_wcsicmp(line, L"quit")) break;
        if (WaitForSingleObject(proc, 0) == WAIT_OBJECT_0) {
            wprintf(L"target exited\n");
            break;
        }
        if (!il_parse_speed(line, &speed)) {
            wprintf(L"enter a number >0 and <=%.0f, or q\n", IL_MAX_SPEED);
            continue;
        }
        if (il_send_speed(proc, base + off, (float)speed)) wprintf(L"speed %g\n", speed);
        else wprintf(L"setting speed failed\n");
    }

    CloseHandle(proc);
    return 0;
}
