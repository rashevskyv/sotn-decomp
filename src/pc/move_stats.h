// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef SOTN_MOVE_STATS_H
#define SOTN_MOVE_STATS_H

#ifdef PLATFORM_PSYZ
typedef enum {
    MOVE_NO_STATS,
    MOVE_CRASH,
    MOVE_BLADE_DASH,
    MOVE_WHIP,
    MOVE_SLIDE,
    MOVE_SLIDE_KICK,
    MOVE_HIGH_JUMP,
    MOVE_SUBWEAPON,
    MOVE_OWL_ATTACK,
    MOVE_KNUCKLE,
    MOVE_HEALING,
    MOVE_FLAMEBURST,
    MOVE_DRAGON,
    MOVE_OWL_SUMMON,
    MOVE_INVINCIBILITY,
    MOVE_FIREBALL,
    MOVE_CHARGED_SHOT,
    MOVE_KICK,
    MOVE_CROUCH_KICK,
    MOVE_WOODLAND,
} MoveStat;

typedef struct {
    int mp[3];
    int damage[3];
    int frames;
} MoveStats;

MoveStats RicMoveStats(MoveStat move);
MoveStats MarMoveStats(MoveStat move);
MoveStats SatMariaMoveStats(MoveStat move);
MoveStats WoodlandMoveStats(MoveStat move);
bool SatMariaMoveVisible(MoveStat move);
#endif
#endif
