// SPDX-License-Identifier: AGPL-3.0-or-later
#ifdef PLATFORM_PSYZ
// the lid is open once it was hit (NP3_TRAPDOOR_OPEN, kept in the castle flags
// so a reload and a save keep it) or after Death took the equipment
#if defined(USE_SATURN_MARIA)
// Saturn Maria's arrival after the horse ride runs over the lid (x 112..143)
// and stops on it, as on the Saturn: shut for that visit
int SatHorseArriving(void); // src/pc/saturn_horse.c
#define TRAPDOOR_CLOSED()                                                      \
    ((!g_CastleFlags[NP3_TRAPDOOR_OPEN] && !g_CastleFlags[IVE_BEEN_ROBBED]) || \
     SatHorseArriving())
#else
#define TRAPDOOR_CLOSED()                                                      \
    (!g_CastleFlags[NP3_TRAPDOOR_OPEN] && !g_CastleFlags[IVE_BEEN_ROBBED])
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
    }
}
