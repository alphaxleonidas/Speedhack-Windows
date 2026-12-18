#include <stdio.h>
#include <stdlib.h>
#include "speedclock.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

int main(void)
{
    SpeedClock c;
    sc_init(&c, 1000);
    CHECK(sc_fake(&c, 1000) == 1000);
    CHECK(sc_fake(&c, 1500) == 1500);
    sc_set_speed(&c, 1500, 2.0);
    CHECK(sc_fake(&c, 1500) == 1500);
    CHECK(sc_fake(&c, 1600) == 1700);
    sc_set_speed(&c, 1600, 0.5);
    CHECK(sc_fake(&c, 1600) == 1700);
    CHECK(sc_fake(&c, 1800) == 1800);
    sc_set_speed(&c, 1800, 1.0);
    CHECK(sc_fake(&c, 2000) == 2000);

    sc_init(&c, 5);
    sc_set_speed(&c, 10, 3.0);
    CHECK(sc_fake(&c, 9) == 7 + 0 || sc_fake(&c, 9) == 10 - 3);
    CHECK(sc_fake(&c, 9) == 7);

    sc_init(&c, 0xFFFFFFFFFFFFFF00ULL);
    sc_set_speed(&c, 0xFFFFFFFFFFFFFF80ULL, 2.0);
    CHECK(sc_fake(&c, 0xFFFFFFFFFFFFFFC0ULL) == 0xFFFFFFFFFFFFFF80ULL + 0x80);

    sc_init(&c, 10000000000000ULL);
    sc_set_speed(&c, 10000000000000ULL + 10000000ULL, 1.5);
    CHECK(sc_fake(&c, 10000000000000ULL + 20000000ULL) == 10000000000000ULL + 10000000ULL + 15000000ULL);

    uint64_t prev = 0;
    sc_init(&c, 100);
    for (uint64_t t = 100; t < 100000; t += 7) {
        if (t % 1001 < 7) sc_set_speed(&c, t, 0.25 + (double)(t % 13) / 4.0);
        uint64_t v = sc_fake(&c, t);
        CHECK(v >= prev);
        prev = v;
    }

    printf(fails ? "FAILED %d\n" : "all passed\n", fails);
    return fails != 0;
}
