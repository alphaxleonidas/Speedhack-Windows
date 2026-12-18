#define _GNU_SOURCE
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>
#include "hookutil.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

typedef int (*fn_t)(void);

static int target_impl(void) { return 42; }

static void *map_near(void *hint)
{
    void *p = mmap(hint, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? NULL : p;
}

int main(void)
{
    uint8_t *page = map_near((void *)0x40000000);
    uint8_t *stubpage = map_near(page + 0x100000);
    size_t off;
    uint8_t original[] = { 0xB8, 0x01, 0x00, 0x00, 0x00, 0xC3, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90 };
    CHECK(page && stubpage);

    for (off = 0; off < 16; off++) {
        uint8_t *entry = page + 64 + off;
        uint8_t patch[5];
        uint8_t *stub = stubpage + off * 32;
        memset(page, 0x90, 4096);
        memcpy(entry, original, sizeof original);
        CHECK(((fn_t)entry)() == 1);

        hu_abs_stub(stub, (void *)target_impl);
        CHECK(hu_rel_jmp(patch, entry, stub));
        hu_write_patch(entry, patch);
        CHECK(((fn_t)entry)() == 42);
        CHECK(entry[0] == 0xE9);
        CHECK(memcmp(entry + 5, original + 5, sizeof original - 5) == 0);
        if (fails) { printf("offset %zu\n", off); break; }
    }

    {
        uint8_t patch[5];
        CHECK(!hu_rel_jmp(patch, (uint8_t *)0x10000000, (uint8_t *)0x7FF000000000ULL));
        CHECK(hu_rel_jmp(patch, (uint8_t *)0x10000000, (uint8_t *)0x10001000));
    }

    printf(fails ? "FAILED %d\n" : "all passed\n", fails);
    return fails != 0;
}
