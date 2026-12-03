// SPDX-License-Identifier: AGPL-3.0-or-later
#ifdef PLATFORM_PSYZ
// the lid is open once it was hit (NP3_TRAPDOOR_OPEN, kept in the castle flags
// so a reload and a save keep it) or after Death took the equipment
#if defined(USE_SATURN_MARIA) && defined(STAGE_IS_NO3)
// Saturn Maria's new game (NO3, after the horse ride): the Saturn's NO3 lid
// (0x060E24A4) opens only for Alucard after Death, so it stays shut for her
#define TRAPDOOR_SATURN() 0
#define TRAPDOOR_CLOSED()                                                      \
    (g_PlayableCharacter == PLAYER_MARIA_SATURN ||                             \
     (!g_CastleFlags[NP3_TRAPDOOR_OPEN] && !g_CastleFlags[IVE_BEEN_ROBBED]))
#else
#ifdef USE_SATURN_MARIA
// Saturn Maria: the Saturn's lid (STAGE_0X entity 0x23, 0x060E612C) is
// closed at her start (no Death took anything); it opens only for the
// castle flag 0x33 bit 0, which two hits on the lid set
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
#ifdef PLATFORM_PSYZ
            if (TRAPDOOR_SATURN()) {
                // solid from both sides; weapons hit it (step 3)
                g_Tilemap.fg[0xA8E / 2] = 0x129;
                g_Tilemap.fg[0xA90 / 2] = 0x132;
                self->hitboxState = 2;
                self->step = 3;
                break;
            }
#endif
            if (player->posY.val < self->posY.val) {
                g_Tilemap.fg[0xA8E / 2] = 0x129;
                g_Tilemap.fg[0xA90 / 2] = 0x132;
                DestroyEntity(self);
                break;
            }
            g_Tilemap.fg[0xA8E / 2] = 0x6C8;
            g_Tilemap.fg[0xA90 / 2] = 0x6C9;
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
#ifdef PLATFORM_PSYZ
    case 3: // Saturn Maria: closed, no hit yet
    case 4: // one hit
        if (self->poseTimer) {
            self->poseTimer--; // one hit per swing
        } else if (self->hitParams) {
            g_api.PlaySfx(SFX_WALL_DEBRIS_B);
            self->poseTimer = 16;
            if (++self->step == 5) {
                TRAPDOOR_SET_OPEN();
                g_Tilemap.fg[0xA8E / 2] = 0x6C8;
                g_Tilemap.fg[0xA90 / 2] = 0x6C9;
                self->hitboxState = 0;
                self->step = 2;
            }
        }
        self->hitParams = 0;
        break;
#endif
    }
}
