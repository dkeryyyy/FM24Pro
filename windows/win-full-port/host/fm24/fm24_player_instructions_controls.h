#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "fm24_tactics_roles.h"
#define FOURCC(a,b,c,d) (((uint32_t)(a)<<24)|((uint32_t)(b)<<16)|((uint32_t)(c)<<8)|(uint32_t)(d))
#include "fm24_player_instructions_visibility.h"

enum {
    PI_DRIBBLING = FOURCC('f','m','D','R'),
    PI_PASSING_RISK = FOURCC('f','m','R','R'),
    PI_SHOOTING = FOURCC('f','m','S','H'),
    PI_MOVEMENT = FOURCC('f','m','F','R'),
    PI_FORWARD_RUNS = FOURCC('f','m','F','W'),
    PI_BOX_ATTACK = FOURCC('f','m','B','X'),
    PI_BOX_LATERAL = FOURCC('f','m','B','L'),
    PI_BOX_DEPTH = FOURCC('f','m','B','D'),
    PI_PITCH_BACKGROUND = FOURCC('f','m','P','X'),
    PI_FOLLOW_POSITION = FOURCC('f','m','F','H'),
    PI_HOLD = FOURCC('h','o','l','d'),
    PI_ROAM = FOURCC('r','o','a','m'),
    PI_TACKLE = FOURCC('t','k','h','d'),
    PI_EASE_OFF = FOURCC('e','s','t','k'),
    PI_MARK_PLAYER = FOURCC('m','k','s','p'),
    PI_MARK_POSITION = FOURCC('m','k','p','p'),
    PI_DISABLED = FOURCC('d','i','s','a'),
    PI_HIDE_SECTOR = FOURCC('h','i','d','e'),
    PI_BACKGROUND = FOURCC('b','a','r','c'),
    PI_HINT = FOURCC('h','i','n','t'),
    PI_ITEMS = FOURCC('i','t','m','s'),
    PI_ITEM_INSTRUCTION = FOURCC('i','t','I','D'),
    PI_MOUSE_EVENTS = FOURCC('W','M','e','v'),
    PI_NAVIGATION_FOCUS = FOURCC('N','F','t','g'),
    PI_CLICK = FOURCC('c','l','k','e'),
    PI_CLDN = FOURCC('c','l','d','n'),
    PI_PASS_OUTFIELD = FOURCC('O','s','d','r'),
    PI_PASS_KEEPER = FOURCC('G','s','d','r'),
};

typedef struct {
    unsigned option;
    uint32_t scope, group, widget;
} TacticsPiButton;

static const TacticsPiButton tactics_pi_buttons[] = {
    {3, PI_PLAYER_BALL, PI_PASSING_RISK, PI_HOLD},
    {4, PI_PLAYER_BALL, PI_PASSING_RISK, PI_ROAM},
    {5, PI_PLAYER_BALL, 0, FOURCC('c','r','m','o')},
    {6, PI_PLAYER_BALL, 0, FOURCC('c','r','l','o')},
    {7, PI_PLAYER_BALL, 0, FOURCC('c','r','d','e')},
    {8, PI_PLAYER_BALL, 0, FOURCC('c','r','b','y')},
    {11, PI_PLAYER_BALL, 0, FOURCC('c','r','c','e')},
    {12, PI_PLAYER_BALL, 0, FOURCC('c','r','t','m')},
    {13, PI_PLAYER_BALL, PI_DRIBBLING, PI_HOLD},
    {14, PI_PLAYER_BALL, PI_DRIBBLING, PI_ROAM},
    {18, PI_PLAYER_BALL, PI_SHOOTING, PI_HOLD},
    {19, PI_PLAYER_BALL, PI_SHOOTING, PI_ROAM},
    {23, PI_TEAM_BALL, PI_FORWARD_RUNS, FOURCC('i','0','2','3')},
    {24, PI_TEAM_BALL, PI_MOVEMENT, PI_ROAM},
    {PI_CHANNELS_OPTION, PI_TEAM_BALL, 0, PI_MOVE_CHANNELS},
    {31, PI_OPPOSITION, 0, PI_TACKLE},
    {32, PI_OPPOSITION, 0, PI_EASE_OFF},
    {33, PI_OPPOSITION, 0, FOURCC('m','k','t','g')},
    {34, PI_OPPOSITION, 0, PI_MARK_PLAYER},
    {35, PI_OPPOSITION, 0, PI_MARK_POSITION},
    {3, PI_KEEPER_BALL, PI_PASSING_RISK, PI_HOLD},
    {4, PI_KEEPER_BALL, PI_PASSING_RISK, PI_ROAM},
    {13, PI_KEEPER_BALL, PI_DRIBBLING, PI_HOLD},
    {14, PI_KEEPER_BALL, PI_DRIBBLING, PI_ROAM},
    {31, PI_KEEPER_OPPOSITION, 0, PI_TACKLE},
    {32, PI_KEEPER_OPPOSITION, 0, PI_EASE_OFF},
};
static uint32_t tactics_pi_option_id(unsigned option) {
    return FOURCC('i','0','0' + option / 10,'0' + option % 10);
}
#define PI_OPTION(option) (UINT64_C(1) << (option))
#define PI_OPTIONS(first, last) (PI_OPTION((last) + 1) - PI_OPTION(first))

static bool tactics_pi_active_column(uint32_t column, bool in_possession, bool keeper) {
    if (keeper) {
        return column == (in_possession ? PI_KEEPER_BALL : PI_KEEPER_OPPOSITION);
    }
    return in_possession ? column == PI_TEAM_BALL || column == PI_PLAYER_BALL
                         : column == PI_OPPOSITION;
}
static unsigned business_option(const char *key) {
    if (!key) {
        return 0;
    }
    while (*key == ' ') {
        ++key;
    }
    for (unsigned option = 1; option < FM24_ROLE_OPTION_COUNT; ++option) {
        if (strcmp(key, fm27_instruction_options[option].key) == 0) {
            return option;
        }
    }
    return 0;
}
/* Section masks are evaluated only in the active column. */
static uint32_t pi_visible_sections(bool in_possession,bool keeper,uint64_t relevant){
    uint32_t shown=0;
    static const struct { uint32_t column, section; uint64_t options; } sections[] = {
        {PI_OPPOSITION, FOURCC('f','m','P','R'), PI_OPTIONS(29, 30) | PI_OPTION(33)},
        {PI_OPPOSITION, FOURCC('f','m','T','K'), PI_OPTIONS(31, 32)},
        {PI_KEEPER_OPPOSITION, FOURCC('f','m','T','K'), PI_OPTIONS(31, 32)},
        {PI_OPPOSITION, FOURCC('M','K','S','P'), PI_OPTION(34)},
        {PI_OPPOSITION, FOURCC('f','m','M','P'), PI_OPTION(35)},
        {PI_TEAM_BALL, PI_FORWARD_RUNS, PI_OPTION(23)},
        {PI_TEAM_BALL, PI_MOVEMENT, PI_OPTION(24)},
        {PI_TEAM_BALL, FOURCC('f','m','E','X'), PI_OPTIONS(20, 21) | PI_OPTION(28)},
        {PI_TEAM_BALL, PI_BOX_ATTACK, PI_OPTIONS(36, 42)},
        {PI_TEAM_BALL, PI_BOX_LATERAL, PI_OPTIONS(36, 40)},
        {PI_TEAM_BALL, PI_BOX_DEPTH, PI_OPTIONS(41, 42)},
        {PI_PLAYER_BALL, FOURCC('f','m','C','R'), PI_OPTIONS(5, 12)},
        {PI_PLAYER_BALL, FOURCC('f','m','C','F'), PI_OPTIONS(5, 8)},
        {PI_PLAYER_BALL, FOURCC('c','r','f','q'), PI_OPTIONS(5, 6)},
        {PI_PLAYER_BALL, FOURCC('c','r','f','o'), PI_OPTIONS(7, 8)},
        {PI_PLAYER_BALL, FOURCC('c','r','a','i'), PI_OPTIONS(9, 12)},
        {PI_PLAYER_BALL, FOURCC('f','m','D','I'), PI_OPTIONS(1, 2)},
        {PI_KEEPER_BALL, FOURCC('f','m','D','I'), PI_OPTIONS(1, 2)},
        {PI_PLAYER_BALL, PI_PASSING_RISK, PI_OPTIONS(3, 4)},
        {PI_KEEPER_BALL, PI_PASSING_RISK, PI_OPTIONS(3, 4)},
        {PI_PLAYER_BALL, PI_DRIBBLING, PI_OPTIONS(13, 14)},
        {PI_KEEPER_BALL, PI_DRIBBLING, PI_OPTIONS(13, 14)},
        {PI_PLAYER_BALL, PI_SHOOTING, PI_OPTIONS(18, 19)},
    };
    for (size_t i = 0; i < sizeof sections / sizeof *sections; ++i) {
        if (!tactics_pi_active_column(sections[i].column, in_possession, keeper)) {
            continue;
        }
        const bool hidden = !(relevant & sections[i].options);
        if(!hidden)shown|=UINT32_C(1)<<i;
    }
    return shown;
}
static void pi_directions(bool left,unsigned movement[3],unsigned passing[3]){
    memcpy(movement,
        (unsigned[]){left ? PI_WIDE_OPTION : PI_NARROW_OPTION, PI_FORWARD_OPTION,
                     left ? PI_NARROW_OPTION : PI_WIDE_OPTION},
        3*sizeof(unsigned));
    memcpy(passing,
        (unsigned[]){17, left ? 15 : 16, left ? 16 : 15},
        3*sizeof(unsigned));
}
#undef FOURCC
