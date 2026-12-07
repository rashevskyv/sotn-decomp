// SPDX-License-Identifier: AGPL-3.0-or-later
// Commands read left to right, facing right. A plus means simultaneous input.
// Uu>dDz<q are clockwise arrows from up. ! and ~ mark hold and release.
// Order (owner): special attacks, high jump and subweapon; the rest on a new page.
#define ATTACK "\x01"
#define KICK "\x02"
#define JUMP "\x03"
#define CRASH "\x04"
#define L1 "\x06"
#define R1 "\x07"
#define CAST " " ATTACK "/" KICK
#define BLADE "U D d " ATTACK
#define HIGH "D U " JUMP
#define SLIDE "D+" JUMP
#define SUB "U+" ATTACK

#include "move_stats.h"

typedef struct {
    int word;
    const char* en;
    const char* input;
    MoveStat stats;
    bool new_page; // starts a new page
} Move;

static const Move alucard_moves[] = {
    {WOODLAND_NAME, WOODLAND_NAME_EN, ATTACK "+" KICK, MOVE_WOODLAND},
};

static const Move richter_moves[] = {
    {532, "Item crash", CRASH, MOVE_CRASH},
    {530, "Blade dash", BLADE, MOVE_BLADE_DASH},
    {527, "Slide kick", SLIDE " " JUMP, MOVE_SLIDE_KICK},
    {567, "Rebound off enemy", SLIDE " " JUMP " !" ATTACK, MOVE_SLIDE_KICK},
    {529, "High jump", HIGH, MOVE_HIGH_JUMP},
    {531, "Subweapon", SUB, MOVE_SUBWEAPON},
    {523, "Whip", ATTACK, MOVE_WHIP, true},
    {524, "Brandish whip", "!" ATTACK, MOVE_WHIP},
    {526, "Slide", SLIDE, MOVE_SLIDE},
    {528, "Backflip", JUMP " " JUMP " #", MOVE_NO_STATS},
    {525, "Run", "> > / < <", MOVE_NO_STATS},
};

#ifdef USE_PLAYER_MARIA
static const Move psp_maria_moves[] = {
    {532, "Item crash", CRASH, MOVE_CRASH},
    {530, "Blade dash", BLADE, MOVE_BLADE_DASH},
    {529, "High jump", HIGH, MOVE_HIGH_JUMP},
    {531, "Subweapon", SUB, MOVE_SUBWEAPON},
    {542, "Owl attack", ATTACK, MOVE_OWL_ATTACK, true},
    {526, "Slide", SLIDE, MOVE_SLIDE},
    {543, "Double jump", JUMP " " JUMP, MOVE_NO_STATS},
    {544, "Forward dash", R1, MOVE_NO_STATS},
    {545, "Backdash", L1, MOVE_NO_STATS},
    {546, "Swap subweapons", KICK, MOVE_NO_STATS},
};

#endif

#ifdef USE_SATURN_MARIA
static const Move saturn_maria_moves[] = {
    {558, "Guardian Knuckle", "D d >" CAST, MOVE_KNUCKLE},
    {559, "Turtle Healing", "< q U u >" CAST, MOVE_HEALING},
    {560, "Flameburst", "U D d >" CAST, MOVE_FLAMEBURST},
    {561, "Dragon Summon", "< > d D z < >" CAST, MOVE_DRAGON},
    {562, "Owl Summon", "!U a u > d D" CAST, MOVE_OWL_SUMMON},
    {563, "Invincibility", "U u > d D z < q\n!U b D" CAST, MOVE_INVINCIBILITY},
    {530, "Blade dash", BLADE, MOVE_BLADE_DASH, true},
    {557, "Slide kick", SLIDE " " KICK, MOVE_SLIDE_KICK},
    {529, "High jump", "!" HIGH, MOVE_NO_STATS},
    {531, "Subweapon", SUB, MOVE_SUBWEAPON},
    {552, "Fireball", ATTACK, MOVE_FIREBALL, true},
    {553, "Charged shot", "!" ATTACK " ~" ATTACK, MOVE_CHARGED_SHOT},
    {554, "Kick", KICK, MOVE_KICK},
    {555, "Crouching kick", "D+" KICK, MOVE_CROUCH_KICK},
    {526, "Slide", SLIDE, MOVE_SLIDE},
    {556, "Triple jump", JUMP " " JUMP " " JUMP, MOVE_NO_STATS},
    {545, "Backdash", R1, MOVE_NO_STATS},
    {525, "Run", "> > / < <", MOVE_NO_STATS},
};

#endif

#undef SUB
#undef SLIDE
#undef HIGH
#undef BLADE
#undef CAST
#undef R1
#undef L1
#undef CRASH
#undef JUMP
#undef KICK
#undef ATTACK

static const struct {
    const Move* moves;
    int count;
    int word;
    const char* en;
    MoveStats (*stats)(MoveStat);
} move_lists[] = {
    [PLAYER_ALUCARD] = {alucard_moves, LEN(alucard_moves), P_ALUCARD, "Alucard",
                        WoodlandMoveStats},
    [PLAYER_RICHTER] = {richter_moves, LEN(richter_moves), P_RICHTER, "Richter",
                        RicMoveStats},
#ifdef USE_PLAYER_MARIA
    [PLAYER_MARIA] = {psp_maria_moves, LEN(psp_maria_moves), P_MARIA_PSP,
                      "Maria (PSP)", MarMoveStats},
#endif
#ifdef USE_SATURN_MARIA
    [PLAYER_MARIA_SATURN] = {saturn_maria_moves, LEN(saturn_maria_moves),
                             P_MARIA_SATURN, "Maria (Saturn)",
                             SatMariaMoveStats},
#endif
};
