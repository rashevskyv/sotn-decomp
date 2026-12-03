// SPDX-License-Identifier: AGPL-3.0-or-later
#ifdef PLATFORM_PSYZ
// Port rule (C158): the Entrance lid over the Underground Garden (NO3 and
// NP3) is shut from above for every character until the Laboratory button
// sets NP3_TRAPDOOR_OPEN (nz0 e_nz0_room2.c, C156, with its popup). Death
// (IVE_BEEN_ROBBED) and a door return no longer open it, unlike the Saturn
// (0x060E24A4, 0x060DF454). From below the lid tiles (0x6C8, 0x6C9, the
// same as the open lid) let the player through, and a hit only plays the
// opening: no flag is kept, so the button stays the only opener
#ifdef USE_SATURN_MARIA
// Saturn Maria below the lid: it opens by itself, as STAGE_0X does
#define TRAPDOOR_SATURN() (g_PlayableCharacter == PLAYER_MARIA_SATURN)
#else
#define TRAPDOOR_SATURN() 0
#endif
#define TRAPDOOR_CLOSED() (!g_CastleFlags[NP3_TRAPDOOR_OPEN])
#define TRAPDOOR_SET_OPEN()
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
