#pragma once
#include <stdint.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#pragma once
#include <stdint.h>
#include <string.h>

typedef struct {
    uint64_t match, context, result;
    uint32_t fixture, teams[2], side, generation;
    char roster[65];
} LiveIdentity;

typedef struct {
    uint32_t tick, clock, actions;
    int32_t periods[3];
    uint8_t phase, ui;
} LivePoint;

enum LiveStage { LIVE_OPEN, LIVE_HALF, LIVE_WHISTLE, LIVE_ANCHOR, LIVE_LEAVE, LIVE_COUNT };
static const char *const live_names[] = {"kickoff", "halftime", "phase5", "anchor", "leave"};

static int live_same(const LiveIdentity *a, const LiveIdentity *b) {
    return a->match == b->match && a->context == b->context && a->result == b->result &&
           a->fixture == b->fixture && a->generation == b->generation && a->side == b->side &&
           !memcmp(a->teams, b->teams, sizeof a->teams) && !strcmp(a->roster, b->roster);
}

// ui counts *matching* native controller transitions, not engine phases.
// An early whistle is evidence only. A lost anchor or Leave callback cannot
// be reconstructed by advancing a timestamp or switching objects.
static int live_stage(int next, LivePoint p) {
    if (next == LIVE_OPEN) return p.ui == 1 && !p.tick && !p.phase && !p.clock;
    if (next == LIVE_HALF) return p.phase == 1 && p.ui <= 2 && p.periods[0] >= 10800;
    if (p.phase != 5 || p.periods[0] < 10800 || p.periods[1] < 21600 ||
        p.periods[1] <= p.periods[0] || p.periods[2] != -1) return 0;
    uint32_t end = (uint32_t)p.periods[1];
    if (next == LIVE_WHISTLE) return p.ui >= 3 && p.ui <= 4 && p.tick <= end;
    if (next == LIVE_ANCHOR) return p.ui >= 3 && p.ui <= 4 && p.tick == end;
    return next == LIVE_LEAVE && p.ui == 5 && p.tick == end + 1;
}

// 0x11 is overloaded. The match-plan dialog also sends it with the very
// same controller key, but a populated property bag instead of 01 00.
enum { LIVE_IGNORE, LIVE_ADVANCE, LIVE_PLAN };
static int live_transition(unsigned ui, unsigned event, const uint8_t *payload, unsigned size) {
    static const unsigned chain[] = {0x314d526e, 0x3731bcdc, 0x314d526e, 0x3731bcdc, 0x11};
    if (ui >= 5 || !payload) return LIVE_IGNORE;
    if (event == 0x11 && ui && ui < 4 && size >= 10 &&
        !memcmp(payload, "\1\12\1\0\0\0lvtp", 10)) return LIVE_PLAN;
    if (event != chain[ui]) return LIVE_IGNORE;
    if (ui == 4) return size == 2 && !memcmp(payload, "\1\0", 2);
    return size == 3 && payload[0] == 1 && payload[1] == 3 && payload[2] == !(ui & 1);
}

static uint32_t live_pass_count(const uint8_t *kinds,unsigned count){
    uint32_t selected = 0;
    for(unsigned i=0;i<count;++i){
        uint8_t k=kinds[i];
        if ((k < 6 || k > 11) && k != 50 && k != 247) continue;
        ++selected;
    }
    return selected;
}
static int live_frame_due(uint32_t frames,uint32_t tick){
    if(frames>(UINT32_MAX-1)/4)return -1;
    uint32_t next = 4*frames + 1;
    if (tick > next) return -1;
    return tick==next;
}
