// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef MARIA_BALANCE_H
#define MARIA_BALANCE_H

#ifdef PLATFORM_PSYZ
typedef struct {
    int slideKickAttack;
    int highJumpInvincibility;
    int bladeDashInvincibility;
    int bladeDashAttack;
    int bladeDashWithSubweapon;
    int bladeDashDoubleTap; // forward, forward replaces up, down, down-forward
    int owlAttack;
    int owlHitCooldown;
    int dollHitCooldown;
    int cardinalCrashHitCooldown;
    int catAttack;
    int catHitCooldown;
    int catCrashLimit;
    int catCrashHitCooldown;
    int dragonCrashAttack;
    int dragonCrashHitCooldown;
    int turtleFollowsFacing;
    int turtleShieldLimit;
    int turtleCrashHitCooldown;
    int jumpKickScalesDamage;
    int jumpKickOffY;
    int jumpKickHeight;
    int dragonCrashLimit;
    int saturnSlideKickNumerator;
    int saturnBladeDashEnabled; // Blade Dash is cut content on the Saturn disc.
    int saturnBladeDashNumerator;
    int saturnHighJumpInvincibility;
} MariaBalance;

const MariaBalance* Balance_Maria(void);
#endif

#endif
