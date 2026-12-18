#ifndef SPEEDCLOCK_H
#define SPEEDCLOCK_H

#include <stdint.h>

typedef struct {
    uint64_t base_real;
    uint64_t base_fake;
    double speed;
} SpeedClock;

static inline void sc_init(SpeedClock *c, uint64_t real_now)
{
    c->base_real = real_now;
    c->base_fake = real_now;
    c->speed = 1.0;
}

static inline uint64_t sc_fake(const SpeedClock *c, uint64_t real_now)
{
    double elapsed = (double)(int64_t)(real_now - c->base_real);
    int64_t scaled = (int64_t)(elapsed * c->speed);
    return c->base_fake + (uint64_t)scaled;
}

static inline void sc_set_speed(SpeedClock *c, uint64_t real_now, double speed)
{
    c->base_fake = sc_fake(c, real_now);
    c->base_real = real_now;
    c->speed = speed;
}

#endif
