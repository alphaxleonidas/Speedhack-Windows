#include <stdio.h>
#include "rx.h"

static int fails;

static void expect(const wchar_t *pat, int icase, const wchar_t *text, int want)
{
    wchar_t err[128];
    void *r = rx_compile(pat, icase, err, 128);
    int got;
    if (!r) {
        printf("FAIL compile %ls: %ls\n", pat, err);
        fails++;
        return;
    }
    got = rx_search(r, text);
    if (got != want) {
        printf("FAIL %ls on %ls icase=%d: got %d want %d\n", pat, text, icase, got, want);
        fails++;
    }
    rx_free(r);
}

int main(void)
{
    wchar_t err[128];
    void *bad;

    expect(L"^ROTTR\\.exe$", 0, L"ROTTR.exe", 1);
    expect(L"^ROTTR\\.exe$", 0, L"rottr.exe", 0);
    expect(L"^ROTTR\\.exe$", 1, L"rottr.exe", 1);
    expect(L"^ROTTR\\.exe$", 1, L"xROTTR.exe", 0);
    expect(L"^(game|play)[0-9]*\\.exe$", 1, L"Game12.exe", 1);
    expect(L"^(game|play)[0-9]*\\.exe$", 1, L"gamer.exe", 0);
    expect(L"steamapps\\\\common", 1, L"D:\\SteamLibrary\\steamapps\\common\\Game\\g.exe", 1);
    expect(L".*", 0, L"", 1);
    expect(L"tomb", 1, L"ROTTR.exe", 0);

    bad = rx_compile(L"([", 0, err, 128);
    if (bad) {
        printf("FAIL invalid pattern compiled\n");
        fails++;
        rx_free(bad);
    } else if (!err[0]) {
        printf("FAIL no error text\n");
        fails++;
    }
    if (rx_search(NULL, L"x") != 0) fails++;

    printf(fails ? "FAILED %d\n" : "all passed\n", fails);
    return fails != 0;
}
