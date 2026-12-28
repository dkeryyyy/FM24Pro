#pragma once
enum {
    PI_OUTFIELD = FOURCC('o','u','t','f'),
    PI_KEEPER = FOURCC('g','o','a','l'),
    PI_OPPOSITION = FOURCC('f','m','I','O'),
    PI_OPPOSITION_DIVIDER = FOURCC('f','m','O','D'),
    PI_IN_POSSESSION = FOURCC('f','m','I','P'),
    PI_TEAM_BALL = FOURCC('f','m','I','T'),
    PI_PLAYER_BALL = FOURCC('f','m','I','B'),
    PI_KEEPER_OPPOSITION = FOURCC('f','m','G','O'),
    PI_KEEPER_BALL = FOURCC('f','m','G','I'),
    PI_POSITIONING_GROUP = FOURCC('f','m','P','G'),
    PI_POSITIONING_ROW = FOURCC('f','m','P','W'),
    PI_POSITIONING_CHART = FOURCC('p','s','p','i'),
    PI_POSITIONING_BACKGROUND = FOURCC('p','s','b','k'),
    PI_MOVE_CHANNELS = FOURCC('m','v','c','h'),
    PI_MOVEMENT_CHART = FOURCC('m','v','p','i'),
    PI_CHART_FRAME = FOURCC('i','m','c','n'),
    PI_FORWARD_OPTION = 22,
    PI_WIDE_OPTION = 25,
    PI_NARROW_OPTION = 26,
    PI_CHANNELS_OPTION = 27,
};
typedef struct {uint32_t active,inactive;} PiColumns;
static PiColumns pi_columns(bool keeper,bool in_possession) {
    if(keeper){
        const uint32_t active = in_possession ? PI_KEEPER_BALL : PI_KEEPER_OPPOSITION;
        const uint32_t inactive = in_possession ? PI_KEEPER_OPPOSITION : PI_KEEPER_BALL;
        return (PiColumns){active,inactive};
    }
    const uint32_t active = in_possession ? PI_IN_POSSESSION : PI_OPPOSITION;
    const uint32_t inactive = in_possession ? PI_OPPOSITION : PI_IN_POSSESSION;
    return (PiColumns){active,inactive};
}
