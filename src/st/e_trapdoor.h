// SPDX-License-Identifier: AGPL-3.0-or-later
#ifdef PLATFORM_PSYZ
// the lid is open once it was hit (NP3_TRAPDOOR_OPEN, kept in the castle flags
// so a reload and a save keep it) or after Death took the equipment
#if defined(STAGE_IS_NO3)
// The new game of Richter and both Marias (NO3, the run in through the gate
// ends on the lid): the Saturn's NO3 lid (0x060E24A4) opens only for Alucard
// after Death, so it stays shut for them (C152, C158) until
// NP3_TRAPDOOR_OPEN (the Laboratory button, nz0 e_nz0_room2.c, C156)
#define TRAPDOOR_SATURN() 0
#define TRAPDOOR_CLOSED()                                                      \
    (!g_CastleFlags[NP3_TRAPDOOR_OPEN] &&                                      \
     (g_PlayableCharacter != PLAYER_ALUCARD ||                                 \
      !g_CastleFlags[IVE_BEEN_ROBBED]))
#else
#ifdef USE_SATURN_MARIA
// Saturn Maria: the Saturn's lid (entity 0x23) never reads a hit. In
// STAGE_0X (NO3, her new game) it opens from above only for a robbed
// Alucard (0x060E24A4; 0x060E25F0 reads 0x0605CA85 IVE_BEEN_ROBBED and
// 0x0605C6D0 g_PlayableCharacter): shut for her. In STAGE_01 (NP3, every
// door into the Entrance) it is always open (0x060DF308; 0x060DF454
// returns 1). So it opens once she comes back through a door: 5087C.c
// func_800F14CC sets NP3_TRAPDOOR_OPEN then
#define TRAPDOOR_SATURN() (g_PlayableCharacter == PLAYER_MARIA_SATURN)
#else
#define TRAPDOOR_SATURN() 0
#endif
#define TRAPDOOR_CLOSED()                                                      \
    (!g_CastleFlags[NP3_TRAPDOOR_OPEN] &&                                      \
     (TRAPDOOR_SATURN() || !g_CastleFlags[IVE_BEEN_ROBBED]))
#endif
#define TRAPDOOR_SET_OPEN() (g_CastleFlags[NP3_TRAPDOOR_OPEN] = 1)
#else
static s32 g_TrapDoorFlag = 0; // 0 = Closed, 1 = Open
#define TRAPDOOR_SATURN() 0
#define TRAPDOOR_CLOSED() (g_TrapDoorFlag == 0)
#define TRAPDOOR_SET_OPEN() (g_TrapDoorFlag = 1)
#endif

static u8 trapdoor_anim[] = {1, 27, 6, 28, 6, 29, 129, 30, 255};

// trap door that leads to underground garden in saturn version.
// also opens the one leading to the save room
void EntityTrapDoor(Entity* self) {
    Entity* player;

    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitStInteractable);
        self->animCurFrame = 27;
        self->zPriority = 0x6A;
        self->hitboxState = 1;
        self->hitboxWidth = 16;
        self->hitboxHeight = 4;

        if (TRAPDOOR_CLOSED()) {
            player = &PLAYER;
            if (player->posY.val < self->posY.val) {
                g_Tilemap.fg[0xA8E / 2] = 0x129;
                g_Tilemap.fg[0xA90 / 2] = 0x132;
                DestroyEntity(self);
                break;
            }
            g_Tilemap.fg[0xA8E / 2] = 0x6C8;
            g_Tilemap.fg[0xA90 / 2] = 0x6C9;
            if (TRAPDOOR_SATURN()) {
                // STAGE_0X animates from below without saving an open flag.
                self->step = 2;
                break;
            }
        } else {
            self->animCurFrame = 30;
            g_Tilemap.fg[0xA8E / 2] = 0x6C8;
            g_Tilemap.fg[0xA90 / 2] = 0x6C9;
            self->step = 128;
        }

    case 1:
        if (self->hitFlags) {
            TRAPDOOR_SET_OPEN();
            self->step++;
        }
        break;

    case 2:
        AnimateEntity(trapdoor_anim, self);
        break;
    }
}
