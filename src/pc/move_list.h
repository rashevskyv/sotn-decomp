// SPDX-License-Identifier: AGPL-3.0-or-later
// Commands read left to right, facing right. A plus means simultaneous input.
// Uu>dDz<q are clockwise arrows from up. ! and ~ mark hold and release.
// Special moves come first: the player opens the list for them (owner).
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

typedef struct {
    int word;
    const char* en;
    const char* input;
} Move;

static const Move alucard_moves[] = {
    {WOODLAND_NAME, WOODLAND_NAME_EN, ATTACK "+" KICK},
};

static const Move richter_moves[] = {
    {532, "Item crash", CRASH},
    {530, "Blade dash", BLADE},
    {523, "Whip", ATTACK},
    {524, "Brandish whip", "!" ATTACK},
    {525, "Run", "> > / < <"},
    {526, "Slide", SLIDE},
    {527, "Slide kick", SLIDE " " JUMP},
    {528, "Backflip", JUMP " " JUMP " #"},
    {529, "High jump", HIGH},
    {531, "Subweapon", SUB},
    {567, "Rebound off enemy", SLIDE " " JUMP " !" ATTACK},
};

static const Move psp_maria_moves[] = {
    {532, "Item crash", CRASH},
    {530, "Blade dash", BLADE},
    {542, "Owl attack", ATTACK},
    {543, "Double jump", JUMP " " JUMP},
    {526, "Slide", SLIDE},
    {544, "Forward dash", R1},
    {545, "Backdash", L1},
    {529, "High jump", HIGH},
    {531, "Subweapon", SUB},
    {546, "Swap subweapons", KICK},
};

static const Move saturn_maria_moves[] = {
    {558, "Guardian Knuckle", "D d >" CAST},
    {559, "Turtle Healing", "< q U u >" CAST},
    {560, "Flameburst", "U D d >" CAST},
    {561, "Dragon Summon", "< > d D z < >" CAST},
    {562, "Owl Summon", "!U a u > d D" CAST},
    {563, "Invincibility", "U u > d D z < q\n!U b D" CAST},
    {530, "Blade dash", BLADE},
    {552, "Fireball", ATTACK},
    {553, "Charged shot", "!" ATTACK " ~" ATTACK},
    {554, "Kick", KICK},
    {555, "Crouching kick", "D+" KICK},
    {556, "Triple jump", JUMP " " JUMP " " JUMP},
    {545, "Backdash", R1},
    {526, "Slide", SLIDE},
    {557, "Slide kick", SLIDE " " KICK},
    {529, "High jump", "!" HIGH},
    {531, "Subweapon", SUB},
    {525, "Run", "> > / < <"},
};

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
} move_lists[] = {
    [PLAYER_ALUCARD] = {
        alucard_moves, LEN(alucard_moves), P_ALUCARD, "Alucard"},
    [PLAYER_RICHTER] = {
        richter_moves, LEN(richter_moves), P_RICHTER, "Richter"},
    [PLAYER_MARIA] = {
        psp_maria_moves, LEN(psp_maria_moves), P_MARIA_PSP, "Maria (PSP)"},
    [PLAYER_MARIA_SATURN] = {
        saturn_maria_moves, LEN(saturn_maria_moves), P_MARIA_SATURN, "Maria (Saturn)"},
};
