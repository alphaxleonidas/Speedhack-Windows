#ifndef HOOKUTIL_H
#define HOOKUTIL_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>

static inline int hu_rel_jmp(uint8_t out[5], const uint8_t *entry, const uint8_t *dest)
{
    int32_t r32;
#if UINTPTR_MAX == 0xFFFFFFFFu
    r32 = (int32_t)((uintptr_t)dest - (uintptr_t)entry - 5u);
#else
    int64_t rel = (int64_t)(uintptr_t)dest - ((int64_t)(uintptr_t)entry + 5);
    if (rel > INT32_MAX || rel < INT32_MIN) return 0;
    r32 = (int32_t)rel;
#endif
    out[0] = 0xE9;
    memcpy(out + 1, &r32, 4);
    return 1;
}

static inline void hu_abs_stub(uint8_t out[14], const void *dest)
{
    uint64_t d = (uint64_t)(uintptr_t)dest;
    out[0] = 0xFF;
    out[1] = 0x25;
    out[2] = 0;
    out[3] = 0;
    out[4] = 0;
    out[5] = 0;
    memcpy(out + 6, &d, 8);
}

static inline void hu_write_patch(uint8_t *entry, const uint8_t patch[5])
{
    uint8_t *block = (uint8_t *)((uintptr_t)entry & ~(uintptr_t)7);
    size_t off = (uintptr_t)entry & 7;
    if (off <= 3) {
        int64_t oldv, newv;
        do {
            oldv = *(volatile int64_t *)block;
            memcpy(&newv, &oldv, 8);
            memcpy((uint8_t *)&newv + off, patch, 5);
        } while (__sync_val_compare_and_swap((volatile int64_t *)block, oldv, newv) != oldv);
    } else {
        memcpy(entry, patch, 5);
    }
}

#endif
