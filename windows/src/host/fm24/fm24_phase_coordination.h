#ifndef FMPRO_FM24_PHASE_COORDINATION_H
#define FMPRO_FM24_PHASE_COORDINATION_H

#include <stdbool.h>
#include <stdint.h>
#include <math.h>
#include <string.h>

/* The FM27 team flag at +728 is inverted here (1 = in possession).
 * 485971c, 485c56c, 485c640..684 and 485c718..734. Time is measured
 * from the last team action, not the last sample that saw possession. */
typedef struct {
    uint32_t tick;
    uint8_t direction;
    bool valid, ip;
} PeShapeClock;

static inline unsigned pe_shape_delay(unsigned mentality, float depth, unsigned state) {
    unsigned base = mentality < 3 || depth < 0 ? 8 : mentality < 5 ? 12 : 20;
    return state ? base : base / 2;
}

static inline void pe_shape_step(PeShapeClock *c, uint32_t tick, int owner, uint32_t last,
                                 unsigned mentality, float depth, unsigned state,
                                 unsigned direction, bool open) {
    if (!open || direction > 1 || mentality < 1 || mentality > 7 ||
        !isfinite(depth) || last > tick) {
        c->valid = false;
        return;
    }
    /* An unobserved four-tick evaluation or an end change breaks continuity.
     * Never project an earlier match's state across a rewind or kick-off. */
    if (c->valid && (direction != c->direction || tick < c->tick ||
        (tick > c->tick && (tick-1)/4 > c->tick/4))) c->valid = false;
    if (c->valid && c->tick == tick) return;
    c->tick = tick;
    c->direction = (uint8_t)direction;
    if (tick & 3) return;
    if (owner == 1) {
        c->ip = true;
        c->valid = true;
    } else if (owner == 0 && tick-last > pe_shape_delay(mentality, depth, state)) {
        c->ip = false;
        c->valid = true;
    }
}

/* One branch inside the peer scan. The holder must be further from
 * our goal than the defender, including the ten-metre margin. */
static inline bool pe_cover_stop(uint32_t pos, unsigned engaged, float goal,
                                 float own, float oriented, unsigned pressure) {
    return (pos & 0xfc) && !(pos & 1) && engaged == 1 && pressure <= 20 &&
           isfinite(goal) && isfinite(own) && isfinite(oriented) && own >= 0 &&
           goal > 30.f && goal > own + 10.f && oriented > (float)pressure + 5.f;
}

/* FM27 47c697c..69a8 and 47cc284 use the same binary32 subtraction. */
static inline bool pe_keeper_ip_bpg(const char *key, unsigned role, unsigned duty) {
    return role == 14 && duty == 50 && key && !strcmp(key, "BallPlayingGoalkeeper");
}

static inline float pe_keeper_ip_offset(float native) {
    return native == 10.973f ? 5.4864f : native;
}

/* 47c8a64's fixed 0x3ee66667 and the dynamic product meet at 47cc2b4.
 * Keep FM24's separate factor-2 fallback and any unexpected inputs intact. */
static inline float pe_keeper_ip_scale(float native, float base, float factor) {
    if (base != .15f || !(factor >= 3.f && factor <= 8.f) ||
        !isfinite(native) || native != base * factor) return native;
    return fminf(native * 1.25f, .75f);
}

/* 47c7cdc and 46c2c5c both compute (40-line)/2/100. The far-half
 * factors are selected by the defensive keeper role at 47c7dbc. */
static inline float pe_keeper_scale(unsigned role, unsigned line, float depth, float native) {
    if (line > 20 || !(depth >= 0) || !isfinite(depth)) return native;
    float base = (40.f - (line ? line : 11)) * 0.5f / 100.f;
    if (role == 53 && (native == base || native == 1.5f * base)) return 2.f * base;
    if (role == 54 && native == base) return 0.75f * base;
    return native;
}
#endif
