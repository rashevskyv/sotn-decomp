// SPDX-License-Identifier: AGPL-3.0-or-later
#include "lib.h"
#ifdef PLATFORM_PSYZ
#include "../../pc/bestiary.h" // the Enemy list is bought once
#include "../../pc/elements.h"
#include "../../pc/wide.h" // Wide_MarqueeOff: the scroll of a long line
#endif

// An inventory item consists of a category, which affects
// how the other fields are interpretted, an "unlock level",
// which is related to the number of things which have been
// accomplished in the castle (beating the game unlocks all),
// an item ID which corresponds to known item IDs, except for
// Jewel of Open, and the final item, which doesn't follow
// the pattern and doesn't appear in the shop
typedef struct {
    /* 0x0 */ u8 category;
    /* 0x1 */ u8 unlockLevel;
    /* 0x2 */ u16 itemId;
    /* 0x4 */ u32 price;
} InventoryItem;

typedef struct {
    /* 0x0 */ u16 category;
    /* 0x2 */ u16 itemId;
    /* 0x4 */ u32 price;
} ShopItem;

typedef enum {
    DRACULA_TACTICS,
    OLROX_TACTICS,
    DOPPLEGANGER10_TACTICS,
    GRANFALOON_TACTICS,
    MINOTAUR_WEREWOLF_TACTICS,
    SCYLLA_TACTICS,
    SLO_GAI_TACTICS,
    HIPPOGRYPH_TACTICS,
    BEELZEBUB_TACTICS,
    SUCCUBUS_TACTICS,
    KARASUMAN_TACTICS,
    TREVOR_GRANT_SYPHA_TACTICS,
    DEATH_TACTICS,
    CERBERUS_TACTICS,
    RICHTER_TACTICS,
    MEDUSA_TACTICS,
    THE_CREATURE_TACTICS,
    LESSER_DEMON_TACTICS,
    DOPPLEGANGER40_TACTICS,
    AKMODAN_II_TACTICS,
    DARKWING_BAT_TACTICS,
    GALAMOTH_TACTICS,
    MARIA_TACTICS = 0x1A,
    SHAFT_TACTICS,
    LORD_DRACULA_TACTICS,
} SHOP_TACTICS;

/// "documents" in the shop have their own
/// item index, separate from other items.
typedef enum {
    DOC_CASTLE_MAP,
    DOC_MAGIC_SCROLL_1,
    DOC_MAGIC_SCROLL_2,
    DOC_MAGIC_SCROLL_3,
    DOC_MAGIC_SCROLL_4,
    DOC_MAGIC_SCROLL_5,
    DOC_MAGIC_SCROLL_6,
    DOC_MAGIC_SCROLL_7,
    DOC_MAGIC_SCROLL_8,
} SHOP_DOCUMENTS;

/// the first 5 inventory categories are the same as
/// `EquipKind`. `EQUIP_RELIC` and `EQUIP_DOCUMENT` are
/// special and only used for inventory so far.
typedef enum {
    INVENTORY_HAND,
    INVENTORY_HEAD,
    INVENTORY_BODY,
    INVENTORY_CAPE,
    INVENTORY_ACCESSORY,
    INVENTORY_RELIC,
    INVENTORY_DOCUMENT,
} InventoryCategory;

static u16 D_us_80180E90[] = {
    0x0A9, 0x046, 0x040, 0x180, 0x06E, 0x01B, 0x04B, 0x0AF, 0x069, 0x01D, 0x051,
    0x0F6, 0x00D, 0x0B2, 0x0C1, 0x00B, 0x09D, 0x0FE, 0x09C, 0x031, 0x0F3, 0x010,
    0x028, 0x12F, 0x07C, 0x066, 0x130, 0x061, 0x055, 0x006, 0x0E9, 0x06C, 0x0B7,
    0x0FD, 0x016, 0x043, 0x126, 0x053, 0x05D, 0x0F7, 0x080, 0x058, 0x009, 0x06A,
    0x022, 0x0B4, 0x092, 0x06B, 0x063, 0x0FB, 0x105, 0x073, 0x072, 0x09E, 0x044,
    0x030, 0x081, 0x076, 0x11F, 0x0E3, 0x0D6, 0x014, 0x088, 0x0E4, 0x029, 0x12C,
    0x0D3, 0x042, 0x07A, 0x03D, 0x06F, 0x0E1, 0x0EF, 0x0CB, 0x0CE, 0x02D, 0x085,
    0x10F, 0x115, 0x017, 0x083, 0x0DD, 0x0BE, 0x0BC, 0x0BA, 0x04D, 0x118, 0x041,
    0x047, 0x16B, 0x15E, 0x032, 0x156, 0x071, 0x0A1, 0x106, 0x142, 0x127, 0x143,
    0x108, 0x11D, 0x078, 0x0A5, 0x00E, 0x0B6, 0x074, 0x131, 0x185, 0x025, 0x111,
    0x090, 0x182, 0x07E, 0x08D, 0x02B, 0x094, 0x0A7, 0x0C3, 0x08A, 0x0D8, 0x097,
    0x099, 0x026, 0x04F, 0x01F, 0x0EC, 0x10B, 0x188, 0x174, 0x16E, 0x172, 0x14E,
    0x148, 0x11C, 0x151, 0x144, 0x0E0, 0x0D9, 0x0E5, 0x133, 0x068, 0x0C6, 0x18C,
    0x164, 0x15F, 0x17B};

static const char* D_us_80180FB4[] = {
    "Destroyed by Richter in １７９２．（５ years ago）",
    "Revives due to blood soaked@bones．",
    "Vampire bats．@Feared as servants of evil．",
    "Indestructible spinning skull．",
    "Fresh corpses．@Magically animated．",
    "Legendary ””creature””．@Attacks all invaders．",
    "Magically animated skeleton．",
    "Wolves which guard castle @entrance．",
    "Ferocious skeleton @swordsman．",
    "Fireball−spitting Merman．@Largest of merman kind．",
    "４−legged skeleton．@Drips poison．",
    "Low level axe knight．",
    "Eastern Church soldiers @dispatched ３００ years ago．",
    "Bone−hurling skeleton．",
    "Possessed Ouija table．",
    "Boomerang wielding skeleton．",
    "Plant with razor−sharp @leaves．",
    "Fire−breathing flying demon．",
    "Low level flaming ghosts．",
    "Demonic puppet from Hell．",
    "Demon with enchanted spear．",
    "Nauseating two−headed @beast． Which is the head？",
    "Strange human−like creature．@Jumps like a flea．",
    "From Medusa’s hair．",
    "Novice of twin−bladed @combat．",
    "Skeletons equipped with @rifles．",
    "From Medusa’s hair．@Can petrify．",
    "Heavily armored knight with @iron ball．",
    "Mutated plant．@Seeds petrify．",
    "Well armored axe knight．",
    "Fire and ice demon．@Seems reluctant to fight．",
    "Skeleton archer equipped @with bow．",
    "Cannon built of white @dragon skulls．",
    "Shape−shifting demon．",
    "Local barnyard owl Mutated @by castle’s influence．",
    "Executed soldier’s head．@Hunting for vengeance．",
    "Snake living off Scylla．",
    "Animated ape skeleton．@Hurls wooden barrels．",
    "Armored warrior with @naginata．",
    "Book of beginner’s spells．",
    "Slow−flying skeleton warrior．",
    "Physical manifestations of @bodiless tormented souls．",
    "Knight armed with @Greatsword．",
    "Toad magically enlarged by @demonic baptism．",
    "Heavily armored undead @warrior．",
    "Armored guard．@Strong in perilous areas． ",
    "Headless skeleton．@Wields a rapier．",
    "Cave−dwelling frog．",
    "Ice−wielding female spirit．",
    "Book of ancient weapons．",
    "Giant skull spirit．",
    "Flesh−eating raven．",
    "Spirit of long−dead blue @raven．",
    "Plant with razor−sharp @leaves．",
    "Skeleton equipped with @spiked iron flail．",
    "Flea Man riding on specially @trained war−goose．",
    "Evil demon−sword． Causes @poltergeist phenomena．",
    "Naginata−wielding skeleton．",
    "Mythological sea monster．",
    "Invisible huntress spirit．",
    "Animated mud golem．",
    "Heavily armored knight @Attacks with trained owl．",
    "Evil demon−sword． Causes @poltergeist phenomena．",
    "Sword Lord wields sword @even when banished．",
    "Flea Man armed with axe and@shield．",
    "Part horse， lion and eagle．",
    "Giant skeleton．",
    "Monster made from gel．",
    "Master of twin−bladed @combat．",
    "Were panther skeleton．",
    "Grave Keeper．@Master of unarmed combat．",
    "Pyromaniacal gremlin．",
    "Creature with head of @woman and body of bird．",
    "Bull−headed monster．",
    "Shape−shifting lycanthrope．",
    "Portable skull shrine carried @by skeleton priests．",
    "Bloodthirsty undead knight @who eternally seeks combat．",
    "Mysterious cloaked @swordsman．",
    "Fish head guardian．",
    "Short magic−wielding demon．@Summons demonic allies．",
    "Searches among graves and @knows much wise lore．",
    "Ghost witches from Salem．",
    "Eldest Giant brother．@Wields two huge daggers．",
    "Giant brother．@Wields a gurkha knife．",
    "Giant brother．@Uses huge steel hammer．",
    "Discus−wielding armored @knight．",
    "Demon Lord of Ravens．",
    "Monster created from slimy @gel substance．",
    "Thunder−wielding demon．@Called ””Musician from Hell””．",
    "Watchdog of Hell．",
    "Master Fish−head．",
    "Magic−wielding vampire．@Rules upper part of castle．",
    "Female demon．@Invades men’s dreams．",
    "Gravestones possessed by @evil spirits of dead．",
    "Watered with human blood．",
    "The cowardly lion．",
    "Impaled man looking for brain．",
    "Nightmarish creature．@Composed of many．",
    "Monster nicknamed ””schmoo””．",
    "Heartless tin man．",
    "Holds countless poison seeds．",
    "Skeleton eternally chasing @his own skull．",
    "Bomb−tossing armored @knight．",
    "Zombies which attack even @when cut in half．",
    "Mutated insect．@Visible only to magicians．",
    "Expert at throwing weapons．",
    "Fiendishly accurate archer．",
    "Half−man， half−wolf．",
    "Liquid creature．@Takes black panther shape．",
    "Giant vampire bat．",
    "White dragon ridden by Flea @Man．",
    "Half−man， half−bull．",
    "Wields fearsome beam @weapon．",
    "Wyrm controlled by Flea Man．",
    "Animated skeleton of huge @dragon．",
    "Fireball−spitting wolf．",
    "Rock−tossing armored @knight．",
    "Angel archer．@Slew Amalaric of the Goths．",
    "Evil demon−sword． Causes @poltergeist phenomena．",
    "Skeleton with leaping attack．",
    "Skeleton mounted on Warg．",
    "Pre−intelligent bloodsucker @with long tongue for sucking．",
    "Evil mutated octopus．",
    "Flame demon．",
    "Armor plated war−beast．",
    "Gruesome Demon from Hell．",
    "Ancient egyptian mummy．",
    "Advanced Venus Weed．@Fed with demon blood．",
    "Shape−shifting demon．",
    "Snake−headed demoness @with gaze of stone．",
    "Made from the body parts @of powerful warriors．",
    "Zombie impersonating Grant．",
    "Zombie impersonating Trevor．",
    "Mischievous little demon．",
    "Zombie impersonating Sypha．",
    "Beelzebub Lord of Flies．",
    "Executioner of Hell．",
    "New−half ice spirit．@Servant of Galamoth．",
    "Young female witch．",
    "Master Vampire hunter．",
    "Rare bird．@Runs when sees people．",
    "Magical being with plan to @rule the netherworld．",
    "High level Armor Lord．",
    "Dracula’s close friend．",
    "Dark Priest of Dracula．",
    "Lord of Wallachia．@Father of Alucard．",
};
static u8 D_us_801811FC[] = {6, 3, 16, 4, -1, 0};
static u8 D_us_80181204[] = {10, 5, 10, 4, 10, 5, 1, 4, -1, 0};
static u8 D_us_80181210[] = {12, 14, 10, 15, 8, 16, 4, 17, -1, 0};
static u8 D_us_8018121C[] = {4,  16, 53, 19, 7,  18, 7,  19, 7,  18, 7,
                             19, 7,  18, 3,  19, 6,  16, 4,  17, -1, 0};
static u8 D_us_80181234[] = {7, 16, 6, 19, 6, 20, 7, 21, 8, 22, 4, 23, -1, 0};
static u8 D_us_80181244[] = {
    4,  22, 29, 21, 4,  20, 4, 19, 3,  16, 52, 17, 6,  16,
    10, 15, 7,  14, 10, 4,  9, 3,  52, 2,  11, 10, 7,  11,
    8,  12, 36, 13, 6,  12, 7, 11, 7,  10, 4,  2,  -1, 0};
static u8 D_us_80181270[] = {4, 22, 29, 21, 4, 20, 4, 19, 3, 16, 4, 17, -1, 0};
static u8 D_us_80181280[] = {6, 16, 10, 15, 7, 14, 10, 4, 9, 3, 4, 2, -1, 0};
static u8 D_us_80181290[] = {11, 10, 7, 11, 8, 12, 4, 13, -1, 0};
static u8 D_us_8018129C[] = {6, 12, 7, 11, 7, 10, 4, 2, -1, 0};
static u8 D_us_801812A8[] = {11, 2, 10, 6, 7, 7, 7, 8, 49, 9, 0, 0};
static u8 D_us_801812B4[] = {3, 8, 7, 7, 7, 6, 4, 2, 0, 0};
static u8 D_us_801812C0[] = {32, 4, 8, 3, 4, 2, -1, 0};
static u8 D_us_801812C8[] = {8, 2, 8, 24, 0, 0};
static u8 D_us_801812D0[] = {4, 41, 4, 42, -1, 0};
static u8* D_us_801812D8[] = {
    D_us_801811FC, D_us_80181204, D_us_80181210, D_us_8018121C, D_us_80181234,
    D_us_80181270, D_us_80181280, D_us_80181290, D_us_8018129C, D_us_801812A8,
    D_us_801812B4, D_us_801812C0, D_us_801812C8, D_us_801812D0};

#if TARGET == TARGET_PSP
extern s32 E_ID(ID_25);
extern s32 E_ID(ID_27);
extern s32 E_ID(ID_28);
extern s32 E_ID(ID_29);
extern s32 E_ID(ID_2A);
extern s32 E_ID(ID_2D);
extern s32 E_ID(ID_2E);
extern s32 E_ID(ID_2F);
extern s32 E_ID(ID_48);
extern s32 E_ID(ID_4F);
extern s16 D_psp_092A4A10[];
extern u16 D_psp_092A4A78[];
extern s16 D_psp_092A4A88[];
extern u16 D_psp_092A4AA0[];
extern s16 D_psp_092A49B8[];
extern u8** D_psp_092A5F48;
extern u8** D_psp_092A5F98;
#define BUTTON_CONFIRM g_ConfirmButton
#define BUTTON_CANCEL g_CancelButton
#elif defined(PLATFORM_PSYZ)
// the gamepad gives the menu buttons while the shop reads them
// (menu_confirm, src/pc/port_menu.c)
#define BUTTON_CONFIRM PortMenu_MenuPad(PAD_CROSS)
#define BUTTON_CANCEL PortMenu_MenuPad(PAD_TRIANGLE)
#else
#define BUTTON_CONFIRM PAD_CROSS
#define BUTTON_CANCEL PAD_TRIANGLE
#endif

// bss
static u32 D_us_801D415C[64];
static u32 D_us_801D425C[64];
STATIC_PAD_BSS(8);
static ShopItem D_us_801D4364[75];
STATIC_PAD_BSS(8);

extern s32 g_SkipCutscene;
extern u32 g_CutsceneFlags;
extern s32 g_IsCutsceneDone;

// This is probably EntityLibrarian, but I don't know for sure
void func_us_801AFE0C(Entity* self) {
    Tilemap* tilemap = &g_Tilemap;
    Entity* player = &PLAYER;

    switch (self->step) {
    case 0:
#if TARGET == TARGET_PSP
        func_psp_0925D4D0();
#endif
        InitializeEntity(D_us_80180824);
        if (player->posX.i.hi < 0x100) {
            // sfxID for SEQ_LIB was originally 0x202 but is 0x302 on PSP
#if TARGET == TARGET_PSP
            g_api.PlaySfx(MU_SEQ_LIBRARIAN_PSP);
#else
            g_api.PlaySfx(MU_SEQ_LIBRARIAN);
#endif
        }
        if (g_CastleFlags[MET_LIBRARIAN]) {
            self->step = 8;
            break;
        }
#if TARGET == TARGET_PSP
        g_Player.padSim = PAD_LEFT | PAD_SIM_UNK20000;
        g_Player.demo_timer = 1;
#endif
        break;

    case 1:
        g_Entities[E_AFTERIMAGE_1].ext.afterImage.disableFlag = 1;
        g_PauseAllowed = false;
        g_unkGraphicsStruct.pauseEnemies = true;
        g_Player.padSim = PAD_LEFT;
        g_Player.demo_timer = 1;
        if (g_Player.status & PLAYER_STATUS_BAT_FORM) {
            g_Player.padSim = PAD_BAT;
        } else if (g_Player.status & PLAYER_STATUS_MIST_FORM) {
#if TARGET == TARGET_PSP
            g_Player.padSim = PAD_NONE;
#else
            g_Player.padSim = PAD_MIST;
#endif
        } else if (g_Player.status & PLAYER_STATUS_WOLF_FORM) {
            g_Player.padSim = PAD_WOLF;
        }
        g_Player.demo_timer = 1;
        SetStep(2);
        break;

    case 2:
        if (player->posX.i.hi > 0xE8) {
            if (g_Player.status & PLAYER_STATUS_TRANSFORM) {
                g_Player.padSim = PAD_NONE;
                if (g_Timer & 1) {
                    if (g_Player.status & PLAYER_STATUS_BAT_FORM) {
#if TARGET == TARGET_PSP
                        g_Player.padSim = PAD_BAT | PAD_SIM_UNK20000;
#else
                        g_Player.padSim = PAD_BAT;
#endif
                    } else if (g_Player.status & PLAYER_STATUS_MIST_FORM) {
#if TARGET == TARGET_PSP
                        g_Player.padSim = PAD_NONE | PAD_SIM_UNK20000;
#else
                        g_Player.padSim = PAD_MIST;
#endif
                    } else if (g_Player.status & PLAYER_STATUS_WOLF_FORM) {
#if TARGET == TARGET_PSP
                        g_Player.padSim = PAD_WOLF | PAD_SIM_UNK20000;
#else
                        g_Player.padSim = PAD_WOLF;
#endif
                    }
                }
            } else {
                g_Player.padSim = PAD_LEFT;
            }
        } else {
            g_CutsceneFlags |= 1;
            g_Player.padSim = PAD_NONE;
            player->posX.i.hi = 0xE8;
            self->step++;
        }
        g_Player.demo_timer = 1;
        break;

    case 3:
        if (g_CutsceneFlags & 0x40) {
            if (player->posX.i.hi > 0x74) {
                g_Entities[E_AFTERIMAGE_1].ext.afterImage.disableFlag = 1;
                g_Player.padSim = PAD_LEFT;
            } else {
                player->posX.i.hi = 0x74;
                g_Player.padSim = PAD_NONE;
                self->step++;
            }
        } else {
            player->posX.i.hi = 0xE8;
        }
        g_Player.demo_timer = 1;
        break;

    case 4:
        g_Player.padSim = PAD_NONE | PAD_SIM_UNK20000;
        g_Player.demo_timer = 1;
        self->step++;
        break;

    case 5:
        g_CastleFlags[MET_LIBRARIAN] = 1;
        g_api.TimeAttackController(
            TIMEATTACK_EVENT_MEET_MASTER_LIBRARIAN, TIMEATTACK_SET_RECORD);
        g_Player.demo_timer = 1;
        self->step++;
        /* fallthrough */
    case 6:
        if (g_CutsceneFlags & 0x100) {
            g_CutsceneFlags |= 0x2000;
            self->step = 0x10;
        } else {
            player->posX.i.hi = 0x74;
        }
        break;

    case 8:
        self->step++;
        /* fallthrough */
    case 9:
        if (player->posX.i.hi > 0xFF) {
            g_api.PlaySfx(CD_SOUND_COMMAND_7);
            DestroyEntity(self);
            return;
        }
        if (player->posX.i.hi < 0x75) {
            switch (self->step_s) {
            case 0:
                g_Entities[E_AFTERIMAGE_1].ext.afterImage.disableFlag = 1;
                g_PauseAllowed = false;
                g_unkGraphicsStruct.pauseEnemies = true;
                g_Player.padSim = PAD_NONE;
                g_Player.demo_timer = 16;
                self->step_s++;
                g_CutsceneFlags |= 1;
                break;

            case 1:
                if (g_Player.status & PLAYER_STATUS_TRANSFORM) {
                    g_Player.padSim = PAD_NONE;
                    if (g_Timer & 1) {
                        if (g_Player.status & PLAYER_STATUS_BAT_FORM) {
                            g_Player.padSim = PAD_BAT;
                        } else if (g_Player.status & PLAYER_STATUS_MIST_FORM) {
#if TARGET == TARGET_PSP
                            g_Player.padSim = PAD_NONE;
#else
                            g_Player.padSim = PAD_MIST;
#endif
                        } else if (g_Player.status & PLAYER_STATUS_WOLF_FORM) {
                            g_Player.padSim = PAD_WOLF;
                        }
                    }
                } else {
                    g_Player.padSim = PAD_LEFT;
                    self->step_s++;
                }
                g_Player.demo_timer = 1;
                break;

            case 2:
                g_Player.padSim = PAD_NONE;
                g_Player.demo_timer = 128;
                SetStep(10);
                break;
            }
            player->posX.i.hi = 0x74;
        }
        break;

    case 10:
        if (!g_Player.demo_timer && (g_Player.vram_flag & TOUCHING_GROUND)) {
            g_Player.padSim = PAD_NONE | PAD_SIM_UNK20000;
            g_Player.demo_timer = 1;
            self->step++;
        }
        player->posX.i.hi = 0x74;
        break;

    case 11:
        g_Player.padSim = PAD_NONE | PAD_SIM_UNK20000;
        g_Player.demo_timer = 1;
        if (g_CutsceneFlags & 0x100) {
            g_CutsceneFlags |= 0x2000;
            self->step = 0x10;
        }
        break;

    case 16:
#if TARGET == TARGET_PSP
        g_PauseAllowed = false;
#endif
        g_Player.demo_timer = 32;
        g_Player.padSim = PAD_RIGHT;
        stopMusicFlag = true;
        self->step++;
        break;

    case 17:
#if TARGET == TARGET_PSP
        g_PauseAllowed = false;
#endif
        if (!g_Player.demo_timer) {
#if TARGET == TARGET_PSP
            g_PauseAllowed = true;
#endif
            SetStep(9);
        }
        break;
    }
}

void EntityLibrarianChair(Entity* self) {
    Entity* newEnt;
    Entity* player = &PLAYER;
    Tilemap* tilemap = &g_Tilemap;

    if (self->step && (self->step < 11) && (g_SkipCutscene != 0) &&
        (g_IsCutsceneDone != 0)) {
        self->step = 11;
        self->animCurFrame = 2;
    }
    if (player->posX.i.hi < 0x38) {
        self->zPriority = 0xC0;
        if (g_Player.status & PLAYER_STATUS_TRANSFORM) {
            GetPlayerCollisionWith(self, 16, 12, 2);
            // If the chair is not in step 16, and the player is high enough,
            // and moving upward, trigger a hit.
        } else if (self->step < 16 &&
                   ((player->posY.i.hi + tilemap->scrollY.i.hi) < 201) &&
                   F(player->velocityY).i.hi < 0) {
            SetStep(16);
            if (PLAYER.step == Player_HighJump) {
                g_Player.gravBootTimer = 0x1C;
                if (PLAYER.step_s == 0) {
                    PLAYER.step_s = 1;
                    PLAYER.velocityY = FIX(-8);
                }
            }
            // Play chair jumping sound
            g_api.PlaySfx(SFX_QUICK_STUTTER_EXPLODE_B);
            self->ext.libraryChair.totalHits++;
            self->ext.libraryChair.consecutiveHits++;

            // At first hit, give Life Max Up.
            if (!(g_CastleFlags[LIBRARIAN_DROPS] & 1)) {
                newEnt = AllocEntity(&g_Entities[160], &g_Entities[192]);
                if (newEnt != NULL) {
                    CreateEntityFromCurrentEntity(E_PRIZE_DROP, newEnt);
                    newEnt->params = ITEMDROP_LIFE_VESSEL;
                    g_CastleFlags[LIBRARIAN_DROPS] |= 1;
                }
            }
            // Getting Axe Lord Armor requires hitting librarian 64 times.
            if (!(g_CastleFlags[LIBRARIAN_DROPS] & 2) &&
                (self->ext.libraryChair.totalHits >= 64)) {
                newEnt = AllocEntity(&g_Entities[160], &g_Entities[192]);
                if (newEnt != NULL) {
                    CreateEntityFromCurrentEntity(E_EQUIP_ITEM_DROP, newEnt);
                    newEnt->params = NUM_HAND_ITEMS + ITEM_AXE_LORD_ARMOR;
                    g_CastleFlags[LIBRARIAN_DROPS] |= 2;
                }
            }
            // Ring of Arcana requires 16 hits, without touching ground
            if (!(g_CastleFlags[LIBRARIAN_DROPS] & 4) &&
                (self->ext.libraryChair.consecutiveHits >= 16)) {
                newEnt = AllocEntity(&g_Entities[160], &g_Entities[192]);
                if (newEnt != NULL) {
                    CreateEntityFromCurrentEntity(E_EQUIP_ITEM_DROP, newEnt);
                    newEnt->params = NUM_HAND_ITEMS + ITEM_RING_OF_ARCANA;
                    g_CastleFlags[LIBRARIAN_DROPS] |= 4;
                }
            }
            // Dracula Tunic requires 24 hits, and inverted castle must be
            // unlocked.
            if (!(g_CastleFlags[LIBRARIAN_DROPS] & 8) &&
                (self->ext.libraryChair.consecutiveHits >= 24) &&
                (g_CastleFlags[INVERTED_CASTLE_UNLOCKED])) {
                newEnt = AllocEntity(&g_Entities[160], &g_Entities[192]);
                if (newEnt != NULL) {
                    CreateEntityFromCurrentEntity(E_EQUIP_ITEM_DROP, newEnt);
                    newEnt->params = NUM_HAND_ITEMS + ITEM_DRACULA_TUNIC;
                    g_CastleFlags[LIBRARIAN_DROPS] |= 8;
                }
            }
        }
    } else {
        self->zPriority = 0x80;
    }
    // If the player touches the ground, reset the frames airborne.
    if (g_Player.vram_flag & TOUCHING_GROUND) {
        self->ext.libraryChair.consecutiveHits = 0;
    }
    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitCommon);
        self->zPriority = 0x80;
        self->animSet = ANIMSET_OVL(11);
        self->animCurFrame = 2;
        self->palette = 0x210;
        self->unk5A = 0x48;
        self->ext.libraryChair.debugAnimID = 0;
        self->ext.libraryChair.timer = 0x20;
        self->flags &= ~FLAG_DESTROY_IF_OUT_OF_CAMERA;
        if (g_PlayableCharacter != PLAYER_ALUCARD) {
            self->facingLeft = 1;
            self->posX.i.hi -= 8;
        }
        g_CutsceneFlags = 0;
        g_IsCutsceneDone = 0;
        g_SkipCutscene = 0;
        break;
    case 1:
        if (g_CutsceneFlags & 2) {
            if (--self->ext.libraryChair.timer) {
                SetStep(2);
            }
        } else {
            if (g_CutsceneFlags & 0x80) {
                SetStep(9);
            }
        }
        break;
    case 2:
        if (AnimateEntity(D_us_801811FC, self) == 0) {
            SetStep(3);
        }
        break;
    case 3:
        AnimateEntity(D_us_80181204, self);
        if (g_CutsceneFlags & 4) {
            SetStep(4);
        }
        break;
    case 4:
        AnimateEntity(D_us_80181210, self);
        if (g_CutsceneFlags & 8) {
            SetStep(5);
        }
        break;
    case 5:
        AnimateEntity(D_us_8018121C, self);
        if (g_CutsceneFlags & 0x10) {
            SetStep(6);
        }
        break;
    case 6:
        AnimateEntity(D_us_80181234, self);
        if (g_CutsceneFlags & 0x20) {
            SetStep(7);
        }
        break;
    case 7:
        if (AnimateEntity(D_us_80181244, self) == 0) {
            SetStep(11);
        }
        break;
    case 9:
        if (AnimateEntity(D_us_801811FC, self) == 0) {
            SetStep(10);
        }
        break;
    case 10:
        if (AnimateEntity(D_us_801812C0, self) == 0) {
            SetStep(11);
        }
        break;
    case 11:
        if (g_CutsceneFlags & 0x800) {
            SetStep(12);
            self->ext.libraryChair.timer = 0x30;
        }
        if (g_CutsceneFlags & 0x1000) {
            SetStep(13);
        }
        break;
    case 12:
        AnimateEntity(D_us_801812C8, self);
        if (!--self->ext.libraryChair.timer) {
            g_CutsceneFlags &= ~0x800;
            self->animCurFrame = 2;
            SetStep(11);
        }
        if (g_CutsceneFlags & 0x1000) {
            self->animCurFrame = 2;
            SetStep(13);
        }
        break;
    case 13:
        break;
    case 16:
        AnimateEntity(D_us_801812D0, self);
        if (g_Player.status & PLAYER_STATUS_TRANSFORM) {
            self->velocityY += FIX(3.0 / 8);
            if (self->velocityY > FIX(7)) {
                self->velocityY = FIX(7);
            }
            MoveEntity();
            GetPlayerCollisionWith(self, 16, 12, 0x12);
        } else {
            if (PLAYER.step == Player_HighJump && PLAYER.step_s == 0) {
                PLAYER.step_s = 1;
                PLAYER.velocityY = FIX(-8);
            }
            self->posY.i.hi = player->posY.i.hi - 0x1C;
            self->velocityY = player->velocityY;
        }
        if ((self->posY.i.hi + tilemap->scrollY.i.hi) >= 172) {
            self->posY.i.hi = 172 - tilemap->scrollY.i.hi;
            self->animCurFrame = 2;
            SetStep(1);
        }
        break;
    case 255:
        if (g_pads[0].tapped & PAD_UP) {
            if (self->ext.libraryChair.debugAnimID) {
                self->ext.libraryChair.debugAnimID--;
                self->pose = 0;
                self->poseTimer = 0;
            }
        } else if (g_pads[0].tapped & PAD_DOWN) {
            if (self->ext.libraryChair.debugAnimID != 0x10) {
                self->ext.libraryChair.debugAnimID++;
                self->pose = 0;
                self->poseTimer = 0;
            }
        }
        AnimateEntity(D_us_801812D8[self->ext.libraryChair.debugAnimID], self);
        break;
    }
}

#if TARGET == TARGET_PSP
extern const char** D_us_80181310;
#else
static const char* D_us_80181310[] = {
    "\003"
    "Buy item",
    "\003"
    "Tactics",
    "\001"
    "Enemy list",
    "\001"
    "Sound test",
    "\006"
    "Exit",
    "\003"
    "Sell gem"};
#endif

#ifdef PLATFORM_PSYZ
// 16:9 (the port view is always wide): the shop windows reach out to the
// pause menu's frame (x -64..320, Wide_OnFrame).
// SHOP_G: how far the item list (stock x 12..244) grows on each side.
// 4:3 (WIDE_X 0): no growth, the stock layout.
#define SHOP_G MAX(WIDE_X - 9, 0)
// the collapsed menu label (stock x 6..74) goes to x -64
#define SHOP_LABEL_X MAX(SHOP_G - 6, 0)
// The menu label, the compare window and the description bar (stock OT
// 0xBD..0xC1) go to SHOP_OT(0xBD..0xC1) = 0x1F1..0x1F5: above the room
// edge vignette (0x1ED, src/dra/4CE2C.c) that covers the wide margins, out
// of the HUD's 0x1EE..0x1F0 (Wide_HudShift), below the list window
// (0x1FA..0x1FD). Their order stays.
#define SHOP_OT(p) ((p) + 0x134)
// the description bar (stock x 8..248) grows to x -64..320; its text keeps
// its 240 texels and moves with the bar's left edge
#define SHOP_DESC_W MAX(SHOP_G - 4, 0)
// The compare window is taller (9 rows): the item list goes 3 up (the stage
// clip starts at row 20, so the list window top stays at row 21), the
// description bar down.
#define SHOP_LIST_DY 3
// The room's PS1 clip (rows 20..227) holds no 22 rows under the taller
// compare window (4:3 and wide alike). The bar shows only its texture rows
// SHOP_DESC_V..+12, the text rows (6..16) and one above: rows 215..227, its
// top edge on the compare window's bottom edge, 2 rows up (SHOP_CMP_B).
#define SHOP_DESC_DY 9
#define SHOP_DESC_H 6
#define SHOP_DESC_V 5
#define SHOP_CMP_B 1
// The compare window. Its prims draw into the list's offscreen page (u =
// prim x, v = prim y = screen y), and the page shows at x u + SHOP_CMP_D on
// screen: the window's right edge on x 320. The content is u 36..252 (216
// texels, in the 256 of the page), v 0x70..0xD6 (below the list's page
// rows); SHOP_L is the x of its label column.
// en: 3 letter stat names, so a narrower window (the columns from x 0x68 move
// SHOP_COL_S left, the hand marks SHOP_MARK_S); uk: the full names. The
// window's right edge stays at x 235 + WIDE_X, the list window's right edge.
// 4:3 (WIDE_X 0): x 252, the stock right edge.
#define SHOP_CMP_C 144                  // the content centre
#define SHOP_CMP_HW (g_Lang ? 108 : 80) // the content half width
#define SHOP_CMP_D (MAX(WIDE_X, 17) + 91 - (SHOP_CMP_HW + 8))
#define SHOP_L (SHOP_CMP_C - SHOP_CMP_HW + 8)
#define SHOP_COL_S (g_Lang ? 0 : 0x38)
#define SHOP_MARK_S (g_Lang ? 0 : 0x20)
#define SHOP_CMP_Y0 0x78 // the content top, under the list window
#define SHOP_CMP_Y1 0xD6 // the content bottom
// the 72 stock prims (D_us_80181530), then the tail (ShopResults): a
// spare cell (once "=") and 3 result digits for each of the 7 value rows,
// 3 value digits for each stat row, 12 name cells for each stat row
#define SHOP_CMP_N 72
#define SHOP_CMP_RES (7 * 4 + 4 * 3 + 4 * 12)

// uk shop words (tools/lang/uk/ua_port.json)
enum {
    SHOP_W_MENU = 58, // + the D_us_80181310 row index (0..5)
    SHOP_W_NUMBER = 64,
    SHOP_W_GOLD,
    SHOP_W_SOLD,
    SHOP_W_HAVE = 71, // the relic is had: stock D_us_80181674[1]
    SHOP_W_NOT_HAVE,
    SHOP_W_JEWEL,
    SHOP_W_MAP,
    SHOP_W_SCROLL, // + " 1".." 5"
    SHOP_W_BEST = 76, // the bestiary: + the D_us_801818C0 index, 87 "None"
    SHOP_W_ELEM = 88, // the bestiary: + the D_us_8018187C index (11 words)
    SHOP_W_NO_DROPS = 99, // the bestiary: «Здобичі немає»
    SHOP_W_TAB = 100,     // the buy list's tab names (4 words)
    SHOP_W_EMPTY = 104,   // the buy list of an empty tab
};

// uk: a PORT word as shop cells (the 8x8 sheet), with a space and a digit
// after it if digit, padded with spaces to n cells, or (n = 0) with the
// FF 00 end of func_us_801B1064. NULL under en, but the status page's
// words 0..5 (Attack .. Luck, PortWord) are there under en too. Four
// buffers: a few words may be live at once.
static const char* ShopWord(int index, int n, int digit) {
    static char bufs[4][40];
    static int k;
    const u8* w = (const u8*)(index < 6 ? PortWord(index) : Lang_Port(index));
    char* out;
    s32 i;

    if (!w) {
        return NULL;
    }
    out = bufs[k++ & 3];
    for (i = 0; i < 34 && w[i] != 0xFF; i++) { // 34: the empty tab's line
        out[i] = w[i];
    }
    if (digit) {
        out[i++] = CH(' ');
        out[i++] = CH('0') + digit;
    }
    for (; i < n && i < 38; i++) {
        out[i] = CH(' ');
    }
    if (!n) {
        out[i++] = 0xFF;
        out[i] = 0;
    }
    return out;
}

// The shop's text in the menu font: Lang_MenuFont's atlas (VRAM 832, 256,
// texture page 0x1D), open while the shop is. The 8x8 sheet cell c becomes
// the atlas's 8x11 cell, SHOP_FONT_DY rows up (the baselines meet), at an
// 8 texel pitch: the serif letters of the pause menu and the dialogue.
#define SHOP_FONT_DY 3
#define SHOP_ATLAS_X 832
#define SHOP_ATLAS_Y 256

// A text prim's y: the atlas cell starts SHOP_FONT_DY higher. y3 keeps the
// y0 set here, so ShopCell knows y0 is done.
static void ShopCellY(Primitive* prim, s32 y) {
    prim->y0 = y;
    if (LANG_MENU_FONT_ON()) {
        prim->y0 -= SHOP_FONT_DY;
        prim->y3 = prim->y0;
    }
}

// A text prim (texture page 0x1E, or 0x1D once converted) shows cell c:
// the atlas cell while the atlas is open, else the stock sheet cell. A y0
// the drawer wrote since the last call (not y3) goes SHOP_FONT_DY up.
static void ShopCell(Primitive* prim, s32 c) {
    c &= 0xFF;
    if (LANG_MENU_FONT_ON() && (prim->tpage == 0x1E || prim->tpage == 0x1D)) {
        if (prim->y0 != prim->y3) {
            prim->y0 -= SHOP_FONT_DY;
            prim->y3 = prim->y0;
        }
        prim->tpage = 0x1D;
        prim->u0 = (c & 15) * 8;
        prim->v0 = (c >> 4) * 11;
        prim->v1 = 11;
        return;
    }
    if (prim->tpage == 0x1D) { // the atlas is closed
        prim->tpage = 0x1E;
        prim->v1 = 8;
        if (prim->y0 == prim->y3) {
            prim->y0 += SHOP_FONT_DY;
            prim->y3 = prim->y0 + 1;
        }
    }
    prim->u0 = (c & 0x0F) << 3;
    prim->v0 = (c & 0xF0) >> 1;
}
#define SHOP_CELL(prim, c) ShopCell(prim, c)
// a cell y set after the cell code (the bestiary numbers)
#define SHOP_Y(prim, y) ShopCellY(prim, y)

// The uk word for a func_us_801B0FBC texture (the 8x8 sheet by ASCII: cell
// + 0x20, 00 end), the stock str under en. centre: the texture's width in
// VRAM words (4 texels); the word then starts with its x offset in words,
// like the D_us_80181310 rows.
static const char* ShopTexWord(int index, const char* str, int centre) {
    static char buf[24];
    const char* w = ShopWord(index, 0, 0);
    s32 i, words = 0;
    char* out = buf + (centre ? 1 : 0);

    if (!w) {
        return str;
    }
    for (i = 0; (u8)w[i] != 0xFF; i++) {
        out[i] = w[i] + 0x20;
        words += w[i] == CH(' ') ? 1 : 2;
    }
    out[i] = 0;
    if (centre) {
        buf[0] = words < centre ? (centre - words) / 2 : 0;
    }
    return buf;
}

// The item list's content halves (prims 8, 9) after func_us_801B245C opened
// the frame SHOP_G wider each side (angle: its arg1). Each half keeps its
// texel width (no stretch) on its frame edge: the left one the icons and
// names (u 8..SHOP_SPLIT_U), the right one count and price (u
// SHOP_SPLIT_U..0xE0). Prim 13 fills the gap between them with blank page
// texels.
// The buy rows: the item's icon (12x12) at u SHOP_ICON_X, its name
// SHOP_ICON_W after it; a 14-cell name ends at u 0x86, so the split (stock
// 0x7C) and the count (stock 'x' at 0x7E) go SHOP_QTY_DX right. The price
// stays at 0xA0 (its first cell is blank below 8 digits).
#define SHOP_ICON_X 8
#define SHOP_ICON_W 14 // 12 and a 2 texel gap
#define SHOP_QTY_DX 10
#define SHOP_SPLIT_U (0x7C + SHOP_QTY_DX)
#define SHOP_NAME_X (SHOP_ICON_X + SHOP_ICON_W) // a buy row's name
static void ShopSplit(Primitive* prim, u16 angle) {
    Primitive* left;
    Primitive* right;
    s32 i, off, full = 0x74 + SHOP_G - 8;

    for (i = 0; i < 8; i++) {
        prim = prim->next;
    }
    off = (rsin(angle) * full) / 0x1000;
    left = prim;
    left->u1 = left->u3 = SHOP_SPLIT_U;
    left->x0 = left->x2 = 0x80 - off;
    left->x1 = left->x3 = left->x0 + (SHOP_SPLIT_U - 8) * off / full;
    right = left->next;
    right->u0 = right->u2 = SHOP_SPLIT_U;
    right->x1 = right->x3 = 0x80 + off;
    right->x0 = right->x2 = right->x1 - (0xE0 - SHOP_SPLIT_U) * off / full;
    for (prim = right, i = 9; i < 13 && prim; i++) {
        prim = prim->next;
    }
    if (prim) {
        prim->x0 = prim->x2 = left->x1;
        prim->x1 = prim->x3 = right->x0;
        prim->y0 = prim->y1 = left->y0;
        prim->y2 = prim->y3 = left->y2;
        PRED(prim) = left->r0;
        PGRN(prim) = left->g0;
        PBLU(prim) = left->b0;
        prim->drawMode = left->drawMode;
    }
}
#define SHOP_LIST_HW (0x74 + SHOP_G)
// the selected row: added over the list (DRAW_UNK_40 | DRAW_TPAGE2 pick add)
#define SHOP_SEL_MODE \
    (DRAW_TPAGE | DRAW_TPAGE2 | DRAW_COLORS | DRAW_TRANSP)
#define SHOP_SPLIT(prim, angle) ShopSplit(prim, angle)
#define SHOP_CMP_W (SHOP_CMP_HW + 8)

// the description bar (bar 1) grows SHOP_DESC_W each side; its text (bar
// 0, 240 texels) moves to the bar's left edge
static void ShopDescX(Primitive* prim, s32 bar) {
    prim->x0 -= SHOP_DESC_W;
    prim->x2 -= SHOP_DESC_W;
    prim->x1 += bar ? SHOP_DESC_W : -SHOP_DESC_W;
    prim->x3 += bar ? SHOP_DESC_W : -SHOP_DESC_W;
}
#define SHOP_DESC_X(prim, bar) ShopDescX(prim, bar)

// The compare window's rows: hand 1, hand 2, DEF, a gap, STR, CON, INT,
// LCK, Number, GOLD (screen y = page v; the hand rows 12 apart for
// their 11-row button marks; the 8x11 cells start SHOP_FONT_DY higher)
enum { R_H1, R_H2, R_DEF, R_STR, R_NUM = 7, R_GOLD };
static const u8 ShopRowY[] = {0x7B, 0x87, 0x92, 0x9C, 0xA6,
                              0xB0, 0xBA, 0xC4, 0xCE};

// The compare window's prims 11..82 (D_us_80181530 order): content x from
// SHOP_L in 8-texel columns, and the row. The names in columns 0..11 (the
// stat names: ShopResults), the hand marks in 8 and 9, a value in 13..15
// (stats: ShopResults), the arrow in 17 (1 row up in the stock cells) and
// the change in 18..20, the result in 22..24 (ShopResults): «16 ↑1 17».
#define SHOP_ARROW_X 0x88
// The cells leave a gap after the value and none before the change: the
// value goes 2 px left, the arrow 3 px left (the change stays in place).
#define SHOP_VALUE_DX 2
#define SHOP_ARROW_DX 3
static const u8 ShopCmpXR[SHOP_CMP_N][2] = {
    // clang-format off
    {0x40, R_H1}, {0x48, R_H1}, {0x40, R_H2}, {0x48, R_H2}, // hand marks
    {0x00, R_GOLD}, {0x08, R_GOLD}, {0x10, R_GOLD}, {0x18, R_GOLD},
    {0x88, R_GOLD}, {0x90, R_GOLD}, {0x98, R_GOLD}, {0xA0, R_GOLD},
    {0xA8, R_GOLD}, {0xB0, R_GOLD}, {0xB8, R_GOLD}, {0xC0, R_GOLD},
    {0x00, R_NUM}, {0x08, R_NUM}, {0x10, R_NUM}, {0x18, R_NUM}, // Number
    {0x20, R_NUM}, {0x28, R_NUM}, {0x30, R_NUM}, {0x38, R_NUM},
    {0x40, R_NUM}, {0xB8, R_NUM}, {0xC0, R_NUM},
#define SHOP_VALUE_ROW(r) /* 3 digits, arrow, 3 digits */                   \
    {0x68, r}, {0x70, r}, {0x78, r}, {SHOP_ARROW_X, r},                     \
    {0x90, r}, {0x98, r}, {0xA0, r}
    SHOP_VALUE_ROW(R_H1), SHOP_VALUE_ROW(R_H2), SHOP_VALUE_ROW(R_DEF),
#define SHOP_STAT_ROW(r) /* label 3 (unused), arrow, change 2 */            \
    {0x00, r}, {0x08, r}, {0x10, r}, {SHOP_ARROW_X, r}, {0x90, r}, {0x98, r}
    SHOP_STAT_ROW(R_STR), SHOP_STAT_ROW(R_STR + 1),
    SHOP_STAT_ROW(R_STR + 2), SHOP_STAT_ROW(R_STR + 3),
    // clang-format on
};

// a compare prim's place: stock prim j (0..71), or tail prim j - 72
static void ShopCmpPlace(Primitive* prim, s32 j) {
    s32 row, x;

    if (j < SHOP_CMP_N) {
        x = ShopCmpXR[j][0];
        row = ShopCmpXR[j][1];
    } else if ((j -= SHOP_CMP_N) < 7 * 4) {
        row = j / 4; // a spare cell, then 3 result digits
        x = 0xA8 + (j & 3) * 8;
    } else if ((j -= 7 * 4) < 4 * 3) {
        row = R_STR + j / 3; // the value of a stat row
        x = 0x68 + (j % 3) * 8;
    } else {
        j -= 4 * 3; // the name of a stat row
        row = R_STR + j / 12;
        x = (j % 12) * 8;
    }
    prim->x0 = SHOP_L + x;
    if (row < R_NUM && x >= 0x68) {
        prim->x0 += 8; // 2 cells after a 12-letter stat name
    }
    if (prim->x0 >= SHOP_L + 0x68) {
        prim->x0 -= SHOP_COL_S;
    } else if (row <= R_H2 && (x == 0x40 || x == 0x48)) {
        prim->x0 -= SHOP_MARK_S; // the hand marks
    }
    if (row < R_NUM && x >= 0x68 && x <= 0x78) {
        prim->x0 -= SHOP_VALUE_DX;
    } else if (row < R_NUM && x == SHOP_ARROW_X) {
        prim->x0 -= SHOP_ARROW_DX;
    }
    ShopCellY(prim, ShopRowY[row] -
                        (x == SHOP_ARROW_X && !LANG_MENU_FONT_ON()));
}

// uk: the last 2 cells of «Золото» in the first 2 gold digit prims (gold
// ends at 999999, so they never show a digit), after the 4 of prims 15..18
Primitive* func_us_801B3FB4(
    Primitive* prim, const char* str, u16 length, s32 arg3);
static void ShopTint(Primitive* prim, u32 rgb);
static void ShopGold(Primitive* prim) {
    const char* w = ShopWord(SHOP_W_GOLD, 6, 0);

    if (w) {
        func_us_801B3FB4(prim, w + 4, 2, 1);
        prim->x0 = SHOP_L + 0x20;
        prim->next->x0 = SHOP_L + 0x28;
        ShopTint(prim, TINT_GOLD);
        ShopTint(prim->next, TINT_GOLD);
    }
}

// The buy list's tabs: 0 medicine and food, 1 weapons (the other hand
// items), 2 shields and armour (head, body, cape), 3 the rest (accessories,
// the Jewel of Open, documents). func_us_801B29C4 sorts the stock list by
// tab, then type, then price, so each tab is one slice of it (shopAll*). The
// list arrays (D_us_801D4364, D_us_801D425C, D_us_801D415C) hold the slice
// of the tab shown from index 0: every reader keeps its index. A tab with no
// item stays selectable (its slot 0 has no count: nothing to buy). The tab
// shown stays while the Librarian's menu is open.
#define SHOP_TABS 4
// The tab strip takes the list window's first row (the window cannot grow:
// the room's clip starts at row 20, the compare window is under it): the
// buy list shows its rows SHOP_TAB_DY lower, 6 of them (stock 7). The sell
// list keeps its 7.
#define SHOP_ROWS 6
#define SHOP_TAB_DY 12
// the text 1 px lower than stock in its highlight band (owner): the buy and
// sell rows (their icons keep their place) and the menu words in their
// texture (the open menu and its shrunk label alike)
#define SHOP_TEXT_DY 1
// the strip's cell y on screen: the stock first row (page y 16)
#define SHOP_TAB_Y (16 + 0x1E - SHOP_LIST_DY - 0xD)
#define SHOP_TOP_N 80 // the drawer's prims for the strip and the empty line
#define SHOP_TOP_OT 0x1FD // over the list window and its content
static ShopItem shopAll[64];
static u32 shopAllStock[64];
static u32 shopAllQty[64];
static u8 shopTabStart[SHOP_TABS];
static u8 shopTabN[SHOP_TABS];
static s32 shopTab = -1; // -1: the menu opened, no tab yet
static s32 shopTabDirty; // the description bar reloads (the index may stay)
#define SHOP_TAB_N (shopTab >= 0 ? shopTabN[shopTab] : 0)
// the buy list (params 0) of an empty tab
#define SHOP_EMPTY(params) (!(params) && shopTab >= 0 && !SHOP_TAB_N)
// the last row the cursor reaches (a short tab has fewer rows)
#define SHOP_ROW_LAST (MIN(SHOP_ROWS, SHOP_TAB_N) - 1)
// L1/R1 change the tab, L2/R2 still jump a page
#define SHOP_PAGE_UP PAD_L2
#define SHOP_PAGE_DN PAD_R2

static s32 ShopTabOf(const ShopItem* it) {
    switch (it->category) {
    case INVENTORY_HAND:
        switch (g_api.equipDefs[it->itemId].itemCategory) {
        case ITEM_MEDICINE:
        case ITEM_FOOD:
            return 0;
        case ITEM_SHIELD:
            return 2;
        default:
            return 1;
        }
    case INVENTORY_HEAD:
    case INVENTORY_BODY:
    case INVENTORY_CAPE:
        return 2;
    default:
        return 3;
    }
}

// the type inside a tab: hand items by their class (medicine before food,
// the throwing items before the swords), the others by their inventory
// category (shield, head, body, cape; accessory, relic, document)
static s32 ShopTypeOf(const ShopItem* it) {
    s32 c;

    if (it->category != INVENTORY_HAND) {
        return it->category << 4;
    }
    c = g_api.equipDefs[it->itemId].itemCategory;
    return c == ITEM_MEDICINE || c == ITEM_THROW_2 ? 0 : c + 1;
}

static s32 ShopBefore(const ShopItem* a, const ShopItem* b) {
    s32 d = ShopTabOf(a) - ShopTabOf(b);

    if (!d) {
        d = ShopTypeOf(a) - ShopTypeOf(b);
    }
    return d ? d < 0 : a->price < b->price;
}

// the n items of the list: sorted (stable) and cut into tabs
static void ShopTabSort(s32 n) {
    ShopItem it;
    s32 i, j, t;

    for (i = 1; i < n; i++) {
        it = D_us_801D4364[i];
        for (j = i; j > 0 && ShopBefore(&it, &D_us_801D4364[j - 1]); j--) {
            D_us_801D4364[j] = D_us_801D4364[j - 1];
        }
        D_us_801D4364[j] = it;
    }
    for (t = 0; t < SHOP_TABS; t++) {
        shopTabN[t] = shopTabStart[t] = 0;
    }
    for (i = n - 1; i >= 0; i--) {
        t = ShopTabOf(&D_us_801D4364[i]);
        shopTabN[t]++;
        shopTabStart[t] = i;
    }
}

// The sort of the tab shown (ShopSortGo): by type (the tab's own order:
// type, then price), name (the alphabet of the language), price, power or
// the count owned; up (small first, A first) or down. One sort for every
// tab, kept while the Librarian's menu is open. Ties keep the type order.
enum { SORT_TYPE, SORT_NAME, SORT_PRICE, SORT_POWER, SORT_OWNED, SORT_N };
static s32 shopSort;
static s32 shopSortDown;
// + the key: the indicator's port words (105..111 are the status page's
// PORT 100 + row, sotn_lang.py STATUS_ROWS)
#define SHOP_W_SORT 116
static const char* ShopItemName(const ShopItem* it);

// A code point's place in the names' order: case folded, Latin accents on
// their letter (ñ after n), the Ukrainian alphabet (ґ after г, є after е,
// і ї after и); 0: skipped (the apostrophe)
static u16 ShopCpRank(u32 cp) {
    static const char latin[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUY"; // U+00C0..
    static const u16 uk[] = {
        0x410, 0x411, 0x412, 0x413, 0x490, 0x414, 0x415, 0x404, 0x416,
        0x417, 0x418, 0x406, 0x407, 0x419, 0x41A, 0x41B, 0x41C, 0x41D,
        0x41E, 0x41F, 0x420, 0x421, 0x422, 0x423, 0x424, 0x425, 0x426,
        0x427, 0x428, 0x429, 0x42C, 0x42E, 0x42F};
    s32 i;

    if ((cp >= 'a' && cp <= 'z') || (cp >= 0xE0 && cp <= 0xFE)) {
        cp -= 0x20;
    } else if (cp >= 0x430 && cp <= 0x44F) {
        cp -= 0x20;
    } else if (cp >= 0x450 && cp <= 0x45F) {
        cp -= 0x50;
    } else if (cp == 0x491) {
        cp = 0x490;
    }
    if (cp == '\'' || cp == 0x2019 || cp == 0x2BC) {
        return 0;
    }
    if (cp == ' ') {
        return 1;
    }
    if (cp >= '0' && cp <= '9') {
        return 0x10 + cp - '0';
    }
    if (cp >= 'A' && cp <= 'Z') {
        return 0x100 + (cp - 'A') * 4;
    }
    if (cp >= 0xC0 && cp <= 0xDD && latin[cp - 0xC0] != 'x') {
        return 0x100 + (latin[cp - 0xC0] - 'A') * 4 + (cp == 0xD1 ? 2 : 0);
    }
    for (i = 0; i < LEN(uk); i++) {
        if (uk[i] == cp) {
            return 0x200 + i;
        }
    }
    return 0x1000 + (cp & 0xFFF);
}

// a name cell's rank: the stock sheet is ASCII - 0x20; a language pack's
// letters from its cmap.bin (a cell shared by a Latin letter and its
// Cyrillic twin is the Cyrillic one in uk; the kana a pack cell replaces
// gives no rank)
static u16 ShopCellRank(u8 c) {
    static u16 rank[256];
    static s32 lang = -1;
    const u8* p;
    u32 i, n, cp;
    u16 r;

    if (lang != g_Lang) {
        lang = g_Lang;
        for (i = 0; i < 256; i++) {
            rank[i] = i < 0x5F ? ShopCpRank(i + 0x20) : 0x1000 + i;
        }
        p = Lang_CellMap(&n);
        for (i = 0; p && i < n; i++, p += 8) { // sorted by code point
            cp = p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24;
            r = ShopCpRank(cp);
            if (r < 0x1000 && (cp < 0x400 || g_Lang == PCLANG_UK)) {
                rank[p[4]] = r;
            }
        }
    }
    return rank[c];
}

// the ranks of a name's cells (FF end; FF and a byte: that cell), the
// apostrophe left out
static s32 ShopNameRanks(const char* s, u16* out) {
    const u8* p = (const u8*)s;
    s32 n = 0;
    u16 r;

    while (n < 40 && (p[0] != 0xFF || p[1])) {
        if (*p == 0xFF) {
            p++;
        }
        if ((r = ShopCellRank(*p++))) {
            out[n++] = r;
        }
    }
    return n;
}

static s32 ShopNameCmp(const ShopItem* a, const ShopItem* b) {
    u16 ra[40], rb[40];
    s32 na = ShopNameRanks(ShopItemName(a), ra);
    s32 nb = ShopNameRanks(ShopItemName(b), rb);
    s32 i;

    for (i = 0; i < na && i < nb; i++) {
        if (ra[i] != rb[i]) {
            return ra[i] - rb[i];
        }
    }
    return na - nb;
}

// attack (weapons), defence (shields, armour), the bonuses (accessories)
static s32 ShopPower(const ShopItem* it) {
    const Accessory* acc = g_api.accessoryDefs;
    s32 i, sum;

    acc += it->category == INVENTORY_HAND ? 0 : it->itemId;
    switch (it->category) {
    case INVENTORY_HAND:
        switch (g_api.equipDefs[it->itemId].itemCategory) {
        case ITEM_MEDICINE:
        case ITEM_FOOD:
            return 0;
        case ITEM_SHIELD:
            return g_api.equipDefs[it->itemId].defense;
        default:
            return g_api.equipDefs[it->itemId].attack;
        }
    case INVENTORY_HEAD:
    case INVENTORY_BODY:
    case INVENTORY_CAPE:
        return acc->defBonus;
    case INVENTORY_ACCESSORY:
        sum = acc->attBonus + acc->defBonus;
        for (i = 0; i < 4; i++) {
            sum += (s8)acc->statsBonus[i];
        }
        return sum;
    default:
        return 0;
    }
}

// the count owned, from the shop's count left (99 - owned, a relic or a
// document 1 - owned)
static s32 ShopOwned(const ShopItem* it, u32 left) {
    return (it->category < INVENTORY_RELIC ? 99 : 1) - (s32)left;
}

static s32 ShopSortCmp(const ShopItem* a, u32 la, const ShopItem* b, u32 lb) {
    s32 d = 0;

    switch (shopSort) {
    case SORT_NAME:
        d = ShopNameCmp(a, b);
        break;
    case SORT_PRICE:
        d = (a->price > b->price) - (a->price < b->price);
        break;
    case SORT_POWER:
        d = ShopPower(a) - ShopPower(b);
        break;
    case SORT_OWNED:
        d = ShopOwned(a, la) - ShopOwned(b, lb);
        break;
    }
    if (!d && shopSort == SORT_TYPE) {
        d = ShopBefore(a, b) ? -1 : ShopBefore(b, a);
    }
    d = shopSortDown ? -d : d;
    if (!d) { // the type order, then the id: one order from any start
        d = ShopBefore(a, b) ? -1 : ShopBefore(b, a);
    }
    return d ? d : (s32)a->itemId - (s32)b->itemId;
}

// the tab shown, sorted (stable): items, counts left and counts to buy
static void ShopSortSlice(void) {
    ShopItem it;
    u32 left, qty;
    s32 i, j;

    for (i = 1; i < SHOP_TAB_N; i++) {
        it = D_us_801D4364[i];
        left = D_us_801D425C[i];
        qty = D_us_801D415C[i];
        for (j = i; j > 0 && ShopSortCmp(&it, left, &D_us_801D4364[j - 1],
                                         D_us_801D425C[j - 1]) < 0;
             j--) {
            D_us_801D4364[j] = D_us_801D4364[j - 1];
            D_us_801D425C[j] = D_us_801D425C[j - 1];
            D_us_801D415C[j] = D_us_801D415C[j - 1];
        }
        D_us_801D4364[j] = it;
        D_us_801D425C[j] = left;
        D_us_801D415C[j] = qty;
    }
}

// the slice of shopTab into the list arrays (sorted), the cursor on its
// first row
static void ShopTabShow(Entity* self) {
    s32 i, s = shopTabStart[shopTab], n = SHOP_TAB_N;

    for (i = 0; i < n; i++) {
        D_us_801D4364[i] = shopAll[s + i];
        D_us_801D425C[i] = shopAllStock[s + i];
        D_us_801D415C[i] = shopAllQty[s + i];
    }
    ShopSortSlice();
    if (!n) { // no item: no count, the readers see nothing to buy
        D_us_801D4364[0].category = INVENTORY_DOCUMENT;
        D_us_801D4364[0].itemId = 0;
        D_us_801D4364[0].price = 0;
        D_us_801D425C[0] = D_us_801D415C[0] = 0;
    }
    self->ext.et_801B6F30.unk80 = 0;
    self->ext.et_801B6F30.unk82 = 0;
    self->ext.et_801B6F30.unk88 = MAX(n - SHOP_ROWS, 0);
    shopTabDirty = 1;
}

// list control step 1, the buy list built and counted: keep it all, show
// the tab of before (the first one with items if it has none)
static void ShopTabOpen(Entity* self) {
    s32 i;

    for (i = 0; i < LEN(shopAll); i++) {
        shopAll[i] = D_us_801D4364[i];
        shopAllStock[i] = D_us_801D425C[i];
        shopAllQty[i] = D_us_801D415C[i];
    }
    if (shopTab < 0 || !SHOP_TAB_N) {
        for (shopTab = 0; shopTab < SHOP_TABS - 1 && !SHOP_TAB_N; shopTab++) {
        }
    }
    ShopTabShow(self);
}

// the next (d 1) or previous (d -1) tab; the counts of the tab shown go back
// to its slice first (bought items stay bought)
static void ShopTabGo(Entity* self, s32 d) {
    s32 i, s = shopTabStart[shopTab];

    for (i = 0; i < SHOP_TAB_N; i++) { // the slice in the order shown
        shopAll[s + i] = D_us_801D4364[i];
        shopAllStock[s + i] = D_us_801D425C[i];
        shopAllQty[s + i] = D_us_801D415C[i];
    }
    shopTab = (shopTab + d + SHOP_TABS) % SHOP_TABS;
    ShopTabShow(self);
    g_api.PlaySfx(SFX_UI_MOVE);
}

// Select: the next sort key, up; R3: the other direction (not with L1 or L3
// held: L1+R3 rewinds, L3+R3 opens the port menu). An empty tab takes
// neither. The cursor stays on its item.
static void ShopSortGo(Entity* self) {
    u16 tap = g_pads[0].tapped;
    ShopItem cur;
    s32 j;

    if (g_pads[0].pressed & (PAD_L1 | PAD_L3)) {
        tap &= ~PAD_R3;
    }
    if (!(tap & (PAD_SELECT | PAD_R3)) || !SHOP_TAB_N) {
        return;
    }
    if (tap & PAD_SELECT) {
        shopSort = (shopSort + 1) % SORT_N;
        shopSortDown = 0;
    } else {
        shopSortDown ^= 1;
    }
    cur = D_us_801D4364[self->ext.et_801B6F30.unk82 +
                        self->ext.et_801B6F30.unk80];
    ShopSortSlice();
    for (j = 0; j < SHOP_TAB_N - 1 &&
                (D_us_801D4364[j].category != cur.category ||
                 D_us_801D4364[j].itemId != cur.itemId);
         j++) {
    }
    self->ext.et_801B6F30.unk82 =
        MAX(MIN(j - self->ext.et_801B6F30.unk80, self->ext.et_801B6F30.unk88),
            0);
    self->ext.et_801B6F30.unk80 = j - self->ext.et_801B6F30.unk82;
    g_api.PlaySfx(SFX_UI_MOVE);
}
#else
#define SHOP_LABEL_X 0
#define SHOP_OT(p) (p)
#define SHOP_LIST_DY 0
#define SHOP_DESC_DY 0
#define SHOP_DESC_H 11
#define SHOP_DESC_X(prim, bar)
#define SHOP_LIST_HW 0x74
#define SHOP_SEL_MODE DRAW_COLORS
#define SHOP_SPLIT(prim, angle)
#define SHOP_CMP_W 0x42
#define SHOP_CELL(prim, c)
#define SHOP_Y(prim, y) ((prim)->y0 = (y))
#define SHOP_ROWS 7
#define SHOP_TAB_DY 0
#define SHOP_TEXT_DY 0
#define SHOP_QTY_DX 0
#define SHOP_NAME_X 8
#define SHOP_ROW_LAST 6
#define SHOP_PAGE_UP (PAD_L1 | PAD_L2)
#define SHOP_PAGE_DN (PAD_R1 | PAD_R2)
#endif

// the offscreen pages' clear (isbg): transparent black, as on the PS1
#ifdef PLATFORM_PSYZ
#define SHOP_CAPTURE_ENV Pc_SetCaptureDrawEnv
#else
#define SHOP_CAPTURE_ENV SetDrawEnv
#endif

static u8 D_us_80181328[] = {4, 0, 5, 1, 4};
static u8 D_us_80181330[] = {5, 0, 5, 1, 2, 4};
static u8 D_us_80181338[] = {6, 0, 5, 1, 2, 3, 4};
static u8* D_us_80181340[] = {D_us_80181328, D_us_80181330, D_us_80181338};

static InventoryItem D_us_8018134C[] = {
    // clang-format off
    { INVENTORY_RELIC,     0xFF, 0x0000,              500 }, // special case: Jewel of Open
    { INVENTORY_HAND,      0,    ITEM_POTION,         800 },
    { INVENTORY_HAND,      3,    ITEM_HIGH_POTION,    2000 },
    { INVENTORY_HAND,      5,    ITEM_ELIXIR,         8000 },
    { INVENTORY_HAND,      3,    ITEM_MANNA_PRISM,    4000 },
    { INVENTORY_HAND,      0,    ITEM_ANTIVENOM,      200 },
    { INVENTORY_HAND,      0,    ITEM_UNCURSE,        200 },
    { INVENTORY_HAND,      0,    ITEM_HAMMER,         200 },
    { INVENTORY_HAND,      0,    ITEM_MAGIC_MISSILE,  300 },
    { INVENTORY_HAND,      0,    ITEM_BWAKA_KNIFE,    400 },
    { INVENTORY_HAND,      1,    ITEM_BOOMERANG,      500 },
    { INVENTORY_HAND,      3,    ITEM_JAVELIN,        800 },
    { INVENTORY_HAND,      4,    ITEM_FIRE_BOOMERANG, 1000 },
    { INVENTORY_HAND,      4,    ITEM_SHURIKEN,       2400 },
    { INVENTORY_HAND,      6,    ITEM_CROSS_SHURIKEN, 5000 },
    { INVENTORY_HAND,      7,    ITEM_BUFFALO_STAR,   8000 },
    { INVENTORY_HAND,      7,    ITEM_FLAME_STAR,     15000 },
    { INVENTORY_HAND,      0,    ITEM_LIBRARY_CARD,   500 },
    { INVENTORY_HAND,      8,    ITEM_MEAL_TICKET,    2000 },
    { INVENTORY_HAND,      0,    ITEM_SABER,          1500 },
    { INVENTORY_HAND,      0,    ITEM_MACE,           2000 },
    { INVENTORY_HAND,      0,    ITEM_DAMASCUS_SWORD, 4000 },
    { INVENTORY_HAND,      5,    ITEM_FIREBRAND,      10000 },
    { INVENTORY_HAND,      5,    ITEM_ICEBRAND,       10000 },
    { INVENTORY_HAND,      5,    ITEM_THUNDERBRAND,   10000 },
    { INVENTORY_HAND,      5,    ITEM_HARPER,         12000 },
    { INVENTORY_HAND,      0,    ITEM_LEATHER_SHIELD, 400 },
    { INVENTORY_HAND,      0,    ITEM_IRON_SHIELD,    3980 },
    { INVENTORY_HEAD,      0,    ITEM_VELVET_HAT,     400 },
    { INVENTORY_HEAD,      0,    ITEM_LEATHER_HAT,    1000 },
    { INVENTORY_HEAD,      0,    ITEM_CIRCLET,        4000 },
    { INVENTORY_HEAD,      5,    ITEM_SILVER_CROWN,   12000 },
    { INVENTORY_BODY,      0,    ITEM_IRON_CUIRASS,   1500 },
    { INVENTORY_BODY,      0,    ITEM_STEEL_CUIRASS,  4000 },
    { INVENTORY_BODY,      0,    ITEM_DIAMOND_PLATE,  12000 },
    { INVENTORY_CAPE,      0,    ITEM_REVERSE_CLOAK,  2000 },
    { INVENTORY_CAPE,      0,    ITEM_ELVEN_CLOAK,    3000 },
    { INVENTORY_CAPE,      0,    ITEM_JOSEPHS_CLOAK,  30000 },
    { INVENTORY_ACCESSORY, 0,    ITEM_MEDAL,          3000 },
    { INVENTORY_ACCESSORY, 1,    ITEM_RING_OF_PALES,  4000 },
    { INVENTORY_ACCESSORY, 4,    ITEM_GAUNTLET,       8000 },
    { INVENTORY_ACCESSORY, 8,    ITEM_DUPLICATOR,     500000 },
    { INVENTORY_DOCUMENT,  0x80, DOC_CASTLE_MAP,      103 },
    { INVENTORY_DOCUMENT,  0x81, DOC_MAGIC_SCROLL_1,  500 },
    { INVENTORY_DOCUMENT,  0x82, DOC_MAGIC_SCROLL_2,  1500 },
    { INVENTORY_DOCUMENT,  0x83, DOC_MAGIC_SCROLL_3,  5000 },
    { INVENTORY_DOCUMENT,  0x84, DOC_MAGIC_SCROLL_4,  8000 },
    { INVENTORY_DOCUMENT,  0x85, DOC_MAGIC_SCROLL_5,  15000 },
    { INVENTORY_DOCUMENT,  0,    0x000A,              1000000 },
    // clang-format on
};

/// relic index
u16 D_us_801814D4[] = {16, 0};

// sellable items
ShopItem D_us_801814D8[] = {
    // clang-format off
    { INVENTORY_ACCESSORY, ITEM_ZIRCON,     150 },
    { INVENTORY_ACCESSORY, ITEM_AQUAMARINE, 800 },
    { INVENTORY_ACCESSORY, ITEM_TURQUOISE,  1500 },
    { INVENTORY_ACCESSORY, ITEM_ONYX,       3000 },
    { INVENTORY_ACCESSORY, ITEM_GARNET,     5000 },
    { INVENTORY_ACCESSORY, ITEM_OPAL,       8000 },
    { INVENTORY_ACCESSORY, ITEM_DIAMOND,    20000 },
    // clang-format on
};

// magic scroll index to spell ID
static u16 D_us_80181510[] = {
    // clang-format off
    SPELL_DARK_METAMORPHOSIS,
    SPELL_SUMMON_SPIRIT,
    SPELL_HELLFIRE,
    SPELL_TETRA_SPIRIT,
    SPELL_SOUL_STEAL,
    // clang-format on
};

static u16 D_us_8018151C[] = {0, 1, 2, 5, 6};

#if TARGET == TARGET_PSP
extern u8* cutscene_data_offset_four;
#else
extern u8 D_us_80183F64;
#endif

void* func_us_801B0C40(u8* pix, const char* str, s32 x, s32 y, s32 size) {
    const u16 DOUBLE_SPACE = 0x8140;
    const u16 RIGHT_DOUBLE_QUOTATION_MARK = 0x8168;

    const int FontWidth = 12;
    const int FontHeight = 16;
    const int FontStride = FontWidth / 2;

    s32 letterWidth;
    s32 i, j;
    s32 pos;
    s32 s_8;
    s32 s_6;
    u16 ch;
    u8* ptr;
    u8* chPix;
    u8 sp3f;

    s_6 = 0;
    ptr = pix;
    for (i = 0; i < (size * FontHeight) * 2; i++) {
        *ptr++ = 0;
    }
    while (true) {
        pos = 0;
        while (*str >= 8) {
            s_8 = 0;
#if TARGET == TARGET_PSP
            ch = g_api.func_psp_0913F960(str, &sp3f);
#else
            ch = *str;
#endif
            str++;
            if (ch == '@') {
                break;
            }
            if (ch >= 'a' && ch <= 'z') {
                ch = ch + 0x8220;
            } else if (ch >= 'A' && ch <= 'Z') {
                ch = ch + 0x821F;
            } else if (ch == ' ') {
                ch = DOUBLE_SPACE;
                s_8 = 2;
            } else {
#if TARGET == TARGET_PSP
                if (sp3f > 1) {
                    str += sp3f - 1;
                }
            }
            chPix = (u8*)g_api.func_psp_0913FA28(ch, 1);
#else
                ch = *str++ | (ch << 8);
                if (ch == DOUBLE_SPACE) {
                    s_8 = 2;
                }
            }
            if (ch == RIGHT_DOUBLE_QUOTATION_MARK) {
                str += 2;
            }
            chPix = (u8*)g_api.func_80106A28(ch, 1);
#endif
            while (true) {
                if (ch == DOUBLE_SPACE) {
                    break;
                }
                for (i = 0; i < FontHeight; i++) {
                    if (chPix[i * FontStride]) {
                        break;
                    }
                }
                if (i != 16) {
                    break;
                }
                for (i = 0; i < FontHeight; i++) {
                    ptr = &chPix[i * FontStride];
                    for (j = 0; j < 5; j++) {
                        *(ptr + 0) = *(ptr + 1);
                        ptr += 1;
                    }
                    *ptr = 0;
                }
            }

            for (i = 0, letterWidth = 0; i < FontHeight; i++) {
                for (j = 0; j < FontStride; j++) {
                    if (chPix[i * FontStride + j] && (letterWidth < j)) {
                        letterWidth = j;
                    }
                }
            }
            for (i = 0; i < FontHeight; i++) {
                if (chPix[letterWidth + i * FontStride] & 0xF0) {
                    break;
                }
            }

            if (i != 16) {
                letterWidth++;
            }
            if (letterWidth < 6) {
                letterWidth++;
            }
            for (i = 0; i < FontHeight; i++) {
                ptr = &pix[pos + (i + (s_6 * FontHeight)) * size];
                *ptr++ = *chPix++;
                *ptr++ = *chPix++;
                *ptr++ = *chPix++;
                *ptr++ = *chPix++;
                *ptr++ = *chPix++;
                *ptr++ = *chPix++;
            }
            pos += letterWidth + s_8;
            if (pos >= size - 5) {
                break;
            }
        }
        LoadTPage(
            (u_long*)&pix[s_6 * FontHeight * size], 0, 0, x, y, size * 2, 0x10);
        if (!*str) {
            break;
        }
        s_6++;
        y += FontHeight;
        if (*str < 8) {
            str++;
        }
    }
    return &pix[(size << 4) << 1];
}

void func_us_801B0FBC(const char* str, u16 x, u16 y) {
    RECT rect;
    char ch;

loop:
    ch = *str++;
    if (ch) {
        if (ch == ' ') {
            x++;
            goto loop;
#if TARGET == TARGET_PSP
        } else if (ch == 0xCC) {
            ch = 0xBB;
#endif
        }
#ifdef PLATFORM_PSYZ
        if (LANG_MENU_FONT_ON()) { // the atlas's 8x11 cell (ShopCell)
            u8 c = (u8)ch - 0x20;
            rect.x = SHOP_ATLAS_X + (c & 15) * 2;
            rect.y = SHOP_ATLAS_Y + (c >> 4) * 11;
            rect.w = 2;
            rect.h = 11;
            MoveImage(&rect, x, y - SHOP_FONT_DY);
            x += 2;
            goto loop;
        }
#endif
        rect.x = ((ch & 0x0F) << 1) + 0x380;
        rect.y = ((ch & 0xF0) >> 1) + 0xF0;
        rect.w = 2;
        rect.h = 8;
        MoveImage(&rect, x, y);
        x += 2;
        goto loop;
    }
}

Primitive* func_us_801B1064(
    Primitive* prim, s16 x, s16 y, const char* str, u16 clut) {
    char buffer[64];
    u16 length;
    s32 i;
    char ch;
    char* chPtr;

    chPtr = buffer;
    length = 0;
    for (i = 0; i < 64; i++) {
        *chPtr++ = 0;
    }
    chPtr = buffer;
    while (true) {
        ch = *str++;
        if (ch == 0xFF) {
            ch = *str++;
            if (ch == 0) {
                break;
            }
        }
        *chPtr++ = ch;
        length++;
#if TARGET == TARGET_PSP
        ch = *str;
        if (ch == 0xFF) {
            str++;
            ch = *str++;
            if (ch == 0) {
                break;
            }
            if (ch != 0xFF) {
                *chPtr = ch;
            } else {
                str -= 2;
            }
        }
        chPtr++;
#endif
    }
    chPtr = buffer;
    if (!length) {
        return prim;
    }
    do {
        ch = *chPtr++;
#if TARGET == TARGET_PSP
        if (ch) {
            prim->clut = clut;
            prim->u0 = (s8)((ch & 0x0F) << 3);
            prim->v0 = (s8)((ch & 0xF0) >> 1);
            prim->drawMode = DRAW_DEFAULT;
            prim->x0 = x;
            prim->y0 = y;
            prim = prim->next;
        }
        ch = *chPtr++;
        if (ch) {
            prim->clut = clut;
            prim->u0 = (s8)((ch & 0x0F) << 3);
            prim->v0 = (s8)((ch & 0xF0) >> 1);
            prim->drawMode = DRAW_DEFAULT;
            prim->x0 = x;
            prim->y0 = y - 8;
            prim = prim->next;
        }
        if (ch >= 0xF0 && ch <= 0xFC) {
            x += 12;
        } else {
            x += 8;
        }
#else
        if (ch) {
            prim->clut = clut;
            prim->u0 = (s8)((ch & 0x0F) << 3);
            prim->v0 = (s8)((ch & 0xF0) >> 1);
            prim->drawMode = DRAW_DEFAULT;
#ifdef PLATFORM_PSYZ
            if (LANG_MENU_FONT_ON()) { // the atlas cell, no kerning
                prim->x0 = x;
                ShopCellY(prim, y);
                ShopCell(prim, ch);
                prim = prim->next;
                x += 8;
                continue;
            }
#endif
            if (ch == CH('i') || ch == CH('l') || ch == CH('f') ||
                ch == CH('I')) {
                x--;
            } else if (ch == CH('\'')) {
                x -= 2;
            }
            prim->x0 = x;
            prim->y0 = y;
            prim = prim->next;
            if (ch == CH('i') || ch == CH('l')) {
                x += 7;
            } else if (ch == CH('\'')) {
                x += 6;
            } else {
                x += 8;
            }
        } else {
            x += 4;
#ifdef PLATFORM_PSYZ
            x += LANG_MENU_FONT_ON() ? 4 : 0; // a whole cell, as in dialogue
#endif
        }
#endif

    } while (--length);

    return prim;
}

void func_us_801B11A0(s16 x, s16 y, u16 w, u16 h) {
    RECT rect;

    rect.x = x / 4;
    rect.y = y;
    rect.w = w / 4 + 1;
    rect.h = h + 1;
    ClearImage(&rect, 0, 0, 0);
}

static void func_us_801B1200(Primitive* prim, Primitive* otherPrim) {
    prim->x0 = otherPrim->x0;
    prim->y0 = otherPrim->y0;
    prim->x1 = otherPrim->x1;
    prim->y1 = otherPrim->y1;
    prim->drawMode = DRAW_DEFAULT;

    prim = prim->next;
    prim->x0 = otherPrim->x1;
    prim->y0 = otherPrim->y1;
    prim->x1 = otherPrim->x3;
    prim->y1 = otherPrim->y3;
    prim->drawMode = DRAW_DEFAULT;

    prim = prim->next;
    prim->x0 = otherPrim->x0;
    prim->y0 = otherPrim->y0;
    prim->x1 = otherPrim->x2;
    prim->y1 = otherPrim->y2;
    prim->drawMode = DRAW_DEFAULT;

    prim = prim->next;
    prim->x0 = otherPrim->x2;
    prim->y0 = otherPrim->y2;
    prim->x1 = otherPrim->x3;
    prim->y1 = otherPrim->y3;
    prim->drawMode = DRAW_DEFAULT;
}

void func_us_801B12D0(Entity* self, u16 arg1) {
    Primitive* prim2;
    Primitive* prim;
    s16 s_4;
    s16 posY;
    s16 posX;
    s32 i;
    s16 s_3;
    s16 temp_v1;
    s16 var_s4;

    prim = &g_PrimBuf[g_CurrentEntity->primIndex];
    prim = prim->next;
    prim2 = prim;
    for (i = 0; i < 4; i++) {
        prim = prim->next;
    }
    i = 0;
    s_3 = g_CurrentEntity->ext.et_801B15C0.unk86;
    s_4 = g_CurrentEntity->ext.et_801B15C0.unk80 * 0x10;
#if TARGET == TARGET_PSP
    if (arg1) {
        posY = (g_CurrentEntity->ext.et_801B15C0.unk7C * ((s_3 + 0x18) - s_4)) /
               24;
        posX = (g_CurrentEntity->ext.et_801B15C0.unk7C * -0x88) / 24;
#else
    if (arg1 & 1) {
        posY = (g_CurrentEntity->ext.et_801B15C0.unk7C * ((s_3 + 0x18) - s_4)) /
               24;
        posX = (g_CurrentEntity->ext.et_801B15C0.unk7C *
                (-0x98 - SHOP_LABEL_X)) /
               24;
#endif
    } else {
        posY = (g_CurrentEntity->ext.et_801B15C0.unk7C * ((s_3 + 0x40) - s_4)) /
               24;
        posX = 0;
    }
#if TARGET == TARGET_PSP
    for (; prim != NULL; i++) {
        prim->x0 = prim->x2 = posX + 0x94;
        prim->x1 = prim->x3 = posX + 0xEC;
#else
    if (arg1 & 0x10) {
        s32 temp = g_CurrentEntity->ext.et_801B15C0.unk7C;
        var_s4 = temp / 3;
    } else {
        var_s4 = 0;
    }
    for (; prim != NULL; i++) {
        prim->x0 = prim->x2 = posX + 0x96 + var_s4;
        prim->x1 = prim->x3 = posX + 0xEA - var_s4;
        if (i != 0) {
            prim->u0 = prim->u2 = var_s4;
            prim->u1 = prim->u3 = 0x54 - var_s4;
        }
#endif
        temp_v1 = (g_CurrentEntity->ext.et_801B15C0.unk7C * (s_4 + 2)) / 24;
        if (i != 0) {
            prim->v0 = prim->v1 = temp_v1;
        }
        prim->y0 = prim->y1 = (0x60 - s_3) + temp_v1 + posY;
        temp_v1 = (g_CurrentEntity->ext.et_801B15C0.unk7C *
                   (s_3 * 2 - (s_4 + 0x15))) /
                  24;
        if (i != 0) {
            prim->v2 = prim->v3 = s_3 * 2 - temp_v1;
        }
        prim->y2 = prim->y3 = (s_3 + 0x60) - temp_v1 + posY;
        if (i == 0) {
            func_us_801B1200(prim2, prim);
        }
        prim = prim->next;
    }
}

#ifdef PLATFORM_PSYZ
static bool s_ListPriced; // the Enemy list's row shows the price

// Row i of the menu, into its place in the texture. The Enemy list's row asks
// the bestiary's price until it is bought (bestiary.h).
static void ShopMenuRow(Entity* self, s32 i) {
    s32 row = self->ext.et_801B15C0.unk88[i];
    u16 y = 0x108 + i * 16 + SHOP_TEXT_DY;
    const char* ptr;
    RECT rect;

    rect.x = 0;
    rect.y = LANG_MENU_FONT_ON() ? y - SHOP_FONT_DY : y;
    rect.w = 21;
    rect.h = LANG_MENU_FONT_ON() ? 11 : 8;
    ClearImage(&rect, 0, 0, 0);
    if (row == 2) { // "Enemy list"
        s_ListPriced = Bestiary_ForSale();
    }
    if (row == 2 && s_ListPriced) {
        ptr = ShopTexWord(P_BESTIARY_SHOP, "\001List $1000", 21);
    } else {
        ptr = ShopTexWord(SHOP_W_MENU + row, D_us_80181310[row], 21);
    }
    func_us_801B0FBC(ptr + 1, (u8)*ptr, y);
}
#endif

void func_us_801B15C0(Entity* self) {
    Entity* tempEntity;
    Primitive* otherPrim;
    Primitive* prim;
    s32 primIndex;
    s16 tempVar;
    s32 i;
    u16 tempVar2;
    const char* ptr;
    s16 pad;

    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitCommon);
#ifdef PLATFORM_PSYZ
        shopTab = -1; // the menu opens: the buy list starts on its first tab
        shopSort = shopSortDown = 0; // and by type
#endif
        primIndex = g_api.AllocPrimitives(PRIM_G4, 7);
        if (primIndex != -1) {
            self->flags |= FLAG_HAS_PRIMS;
            self->primIndex = primIndex;
            if (g_GameClearFlag) {
#if TARGET == TARGET_PSP
                self->params = 3;
#else
                self->params = 2;
#endif
            } else {
                self->params = 1;
            }
            ptr = D_us_80181340[self->params];
            self->ext.et_801B15C0.unk84 = *ptr++;
            for (i = 0; i < self->ext.et_801B15C0.unk84; i++) {
                self->ext.et_801B15C0.unk88[i] = *ptr++;
            }
            self->ext.et_801B15C0.unk86 = (self->ext.et_801B15C0.unk84 * 8) + 4;
            i = 0;
            prim = &g_PrimBuf[primIndex];
            for (; prim != NULL; i++) {
                prim->x0 = prim->x1 = prim->x2 = prim->x3 = 0xC0;
                prim->y0 = prim->y1 = prim->y2 = prim->y3 = 0x60;
                if (i == 0) {
                    PRED(prim) = 0x40;
                    PGRN(prim) = 0x10;
                    PBLU(prim) = 0x10;
#if TARGET == TARGET_PSP
                    prim->x0 = prim->x2 = 0x95;
                    prim->x1 = prim->x3 = 0xEC;
#else
                    prim->x0 = prim->x2 = 0x98;
                    prim->x1 = prim->x3 = 0xE8;
#endif
                    prim->priority = SHOP_OT(0xC0);
                    prim->drawMode = DRAW_HIDE;
                } else if (i < 5) {
                    prim->type = PRIM_LINE_G2;
                    prim->r0 = prim->r1 = 0x80;
                    prim->g0 = prim->g1 = 0x80;
                    prim->b0 = prim->b1 = 0x80;
                    prim->priority = SHOP_OT(0xC1);
                    prim->drawMode = DRAW_HIDE;
                } else if (i == 5) {
                    PRED(prim) = 0;
                    PGRN(prim) = 0;
                    PBLU(prim) = 0x40;
                    prim->priority = SHOP_OT(0xBF);
                    prim->drawMode = DRAW_TPAGE | DRAW_COLORS | DRAW_TRANSP;
                } else if (i == 6) {
                    prim->type = PRIM_GT4;
                    prim->tpage = 0x10;
                    prim->clut = PAL_UNK_1A1;
                    prim->u0 = prim->u2 = 0;
#if TARGET == TARGET_PSP
                    prim->u1 = prim->u3 = 0x58;
#else
                    prim->u1 = prim->u3 = 0x54;
#endif
                    prim->v0 = prim->v1 = 0;
                    prim->v2 = prim->v3 = self->ext.et_801B15C0.unk86 * 2;
                    prim->priority = SHOP_OT(0xC1);
                    prim->drawMode = DRAW_HIDE;
                }
                prim = prim->next;
            }
#if TARGET == TARGET_PSP
            func_us_801B11A0(0, 0x100, 0x58, self->ext.et_801B15C0.unk86 * 2);
#else
            func_us_801B11A0(0, 0x100, 0x54, self->ext.et_801B15C0.unk86 * 2);
#endif
            return;
        }
        self->step = 0;
        break;

    case 1:
        for (i = 0; i < self->ext.et_801B15C0.unk84; i++) {
#ifdef PLATFORM_PSYZ
            ShopMenuRow(self, i); // the texture is 0x54 texels (21 words) wide
#else
            ptr = D_us_80181310[self->ext.et_801B15C0.unk88[i]];
            tempVar = *ptr++;
            func_us_801B0FBC(ptr, tempVar, 0x108 + i * 16 + SHOP_TEXT_DY);
#endif
        }
        self->step++;
        break;

    case 2:
        if (g_CutsceneFlags & 0x200) {
            SetStep(3);
#ifdef PLATFORM_PSYZ
            // the shop's text in the menu font (ShopCell) until it closes;
            // the labels of case 1 again in it
            LANG_MENU_FONT(1);
            for (i = 0; i < self->ext.et_801B15C0.unk84; i++) {
                ShopMenuRow(self, i);
            }
#endif
            self->ext.et_801B15C0.unk7C = 0;
            self->ext.et_801B15C0.unk7E = 0;
            self->ext.et_801B15C0.unk80 = 0;
            g_Settings.D_8003CB04 |= 8;
        }
        break;

    case 3:
        self->ext.et_801B15C0.unk7C++;
        self->ext.et_801B15C0.unk7E += 0x40;
        prim = &g_PrimBuf[self->primIndex];
        prim = prim->next;
        otherPrim = prim;
        for (i = 0; i < 4; i++) {
            prim = prim->next;
        }
        i = 0;
        tempVar2 = self->ext.et_801B15C0.unk86;
        for (; prim != NULL; i++) {
#if TARGET == TARGET_PSP
            tempVar = (self->ext.et_801B15C0.unk7C * 0x2C) / 0x20;
            if (tempVar > 0x2C) {
                tempVar = 0x2C;
            }
#else
            tempVar = (self->ext.et_801B15C0.unk7C * 0x2A) / 0x20;
            if (tempVar > 0x2A) {
                tempVar = 0x2A;
            }
#endif
            prim->x1 = tempVar + 0xC0;
            prim->x2 = 0xC0 - tempVar;
            tempVar = self->ext.et_801B15C0.unk7C * tempVar2 / 0x20;
            if (tempVar > tempVar2) {
                tempVar = tempVar2;
            }
            prim->y1 = 0x60 - tempVar;
            prim->y2 = tempVar + 0x60;
#if TARGET == TARGET_PSP
            tempVar = ((s16)self->ext.et_801B15C0.unk7C * 0x2C) / 0x40;
#else
            tempVar = ((s16)self->ext.et_801B15C0.unk7C * 0x2A) / 0x40;
#endif
            tempVar = (rcos(self->ext.et_801B15C0.unk7E) * tempVar) / 0x1000;
            prim->x0 = 0xC0 - tempVar;
            prim->x3 = tempVar + 0xC0;
            tempVar = ((s16)self->ext.et_801B15C0.unk7C * tempVar2) / 0x40;
            tempVar = (rcos(self->ext.et_801B15C0.unk7E) * tempVar) / 0x1000;
            prim->y0 = 0x60 - tempVar;
            prim->y3 = tempVar + 0x60;
            if (self->ext.et_801B15C0.unk7E >= 0x400 &&
                self->ext.et_801B15C0.unk7E < 0xC00) {
                if (i) {
                    prim->priority = SHOP_OT(0xBF);
                    prim->drawMode = DRAW_DEFAULT;
                } else {
                    prim->priority = SHOP_OT(0xC1);
                }
            } else {
                if (i) {
                    prim->priority = SHOP_OT(0xC1);
                } else {
                    prim->priority = SHOP_OT(0xBF);
                }
            }
            if (i == 0) {
                func_us_801B1200(otherPrim, prim);
            }
            prim = prim->next;
        }
        if (self->ext.et_801B15C0.unk7C == 0x40) {
            SetStep(4);
        }
        break;

    case 4:
#ifdef PLATFORM_PSYZ
        // bought just now, or the setting changed under the open menu (L3+R3)
        if (s_ListPriced != Bestiary_ForSale()) {
            s_ListPriced = Bestiary_ForSale();
            for (i = 0; i < self->ext.et_801B15C0.unk84; i++) {
                ShopMenuRow(self, i);
            }
        }
#endif
        pad = g_pads[0].repeat;
        if (pad & PAD_DOWN) {
            if (self->ext.et_801B15C0.unk80 < self->ext.et_801B15C0.unk84 - 1) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B15C0.unk80++;
            }
        } else if (pad & PAD_UP) {
            if (self->ext.et_801B15C0.unk80 > 0) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B15C0.unk80--;
            }
        }
        pad = g_pads[0].tapped;
        if (pad & BUTTON_CONFIRM) {
            switch (self->ext.et_801B15C0.unk88[self->ext.et_801B15C0.unk80]) {
            case 0:
                g_CutsceneFlags |= 0x400;
                tempEntity = self + 1;
                CreateEntityFromCurrentEntity(E_ID(ID_27), tempEntity);
                tempEntity++;
                CreateEntityFromCurrentEntity(E_ID(ID_28), tempEntity);
                tempEntity++;
                CreateEntityFromCurrentEntity(E_ID(ID_29), tempEntity);
                tempEntity++;
                CreateEntityFromCurrentEntity(E_ID(ID_2A), tempEntity);
                SetStep(5);
                g_api.PlaySfx(SFX_UI_CONFIRM);
                break;

            case 1:
                g_CutsceneFlags |= 0x400;
                tempEntity = self + 1;
                CreateEntityFromCurrentEntity(E_ID(ID_2D), tempEntity);
                SetStep(5);
                g_api.PlaySfx(SFX_UI_CONFIRM);
                break;

            case 2:
#ifdef PLATFORM_PSYZ
                if (Bestiary_ForSale()) { // the first press buys it
                    if (Bestiary_Buy()) {
                        g_api.PlaySfx(SFX_UI_CONFIRM);
                    } else {
                        g_api.PlaySfx(SFX_UI_ERROR);
                    }
                    break;
                }
#endif
                g_CutsceneFlags |= 0x400;
                tempEntity = self + 1;
                CreateEntityFromCurrentEntity(E_ID(ID_2E), tempEntity);
                SetStep(5);
                g_api.PlaySfx(SFX_UI_CONFIRM);
                break;

            case 3:
                g_CutsceneFlags |= 0x400;
                tempEntity = self + 1;
                CreateEntityFromCurrentEntity(E_ID(ID_48), tempEntity);
                SetStep(5);
                g_api.PlaySfx(SFX_UI_CONFIRM);
                break;

            case 4:
                SetStep(6);
                g_api.PlaySfx(SFX_UI_CONFIRM);
                break;

            case 5:
                g_CutsceneFlags |= 0x400;
                tempEntity = self + 1;
                CreateEntityFromCurrentEntity(E_ID(ID_27), tempEntity);
                tempEntity->params = 1;
                tempEntity++;
                CreateEntityFromCurrentEntity(E_ID(ID_28), tempEntity);
                tempEntity++;
                CreateEntityFromCurrentEntity(E_ID(ID_29), tempEntity);
                tempEntity++;
                CreateEntityFromCurrentEntity(E_ID(ID_2A), tempEntity);
                SetStep(5);
                g_api.PlaySfx(SFX_UI_CONFIRM);
                break;

#if TARGET == TARGET_PSP
            case 6:
                g_CutsceneFlags |= 0x400;
                tempEntity = self + 1;
                CreateEntityFromCurrentEntity(E_ID(ID_4F), tempEntity);
                SetStep(5);
                g_api.PlaySfx(SFX_UI_CONFIRM);
                break;
#endif
            }
        } else if (g_pads[0].tapped & BUTTON_CANCEL) {
            SetStep(6);
            g_api.PlaySfx(SFX_UI_CONFIRM);
        }
        prim = &g_PrimBuf[self->primIndex];
        prim->y0 = prim->y1 = (0x64 - self->ext.et_801B15C0.unk86) +
                              self->ext.et_801B15C0.unk80 * 0x10;
        prim->y2 = prim->y3 = prim->y0 + 0x10;
        prim->drawMode = DRAW_COLORS;
        break;

    case 5:
        switch (self->step_s) {
        case 0:
            if (g_api.func_80131F68()) {
                g_api.PlaySfx(SET_STOP_MUSIC);
                self->step_s++;
            } else {
                self->step_s++;
            }
            break;

        case 1:
            if (!g_api.func_80131F68()) {
                if (self->ext.et_801B15C0.unk80 != 4) {
                    g_api.PlaySfx(NA_VO_AL_INTERESTED);
                }
                if (!self->ext.et_801B15C0.unk80 ||
                    self->ext.et_801B15C0.unk80 == 1) {
                    self->ext.et_801B15C0.unk82 = 1;
                } else {
                    self->ext.et_801B15C0.unk82 = 0;
                }
#if TARGET != TARGET_PSP
                if (self->ext.et_801B15C0.unk80 < 3) {
                    self->ext.et_801B15C0.unk82 |= 0x10;
                }
#endif
                SetStep(9);
            }
            break;
        }
        break;

    case 6:
        switch (self->step_s) {
        case 0:
#if TARGET == TARGET_PSP
            *cutscene_data_offset_four = 0;
#else
            D_us_80183F64 = 0;
#endif
            if (g_api.func_80131F68()) {
                g_api.PlaySfx(SET_STOP_MUSIC);
                self->step_s++;
            } else {
                self->step_s++;
            }
            break;

        case 1:
            if (!g_api.func_80131F68()) {
                g_api.PlaySfx(NA_VO_ML_FAREWELL);
                self->ext.et_801B15C0.unk7C = 0x20;
                self->step_s++;
            }
            break;

        case 2:
            if (!--self->ext.et_801B15C0.unk7C) {
                SetStep(7);
#ifdef PLATFORM_PSYZ
                LANG_MENU_FONT(0); // the VRAM back (the menu labels stay)
#endif
                g_CutsceneFlags |= 0x100;
                g_PauseAllowed = true;
                g_unkGraphicsStruct.pauseEnemies = 0;
            }
            break;
        }
        break;

    case 7:
        prim = &g_PrimBuf[self->primIndex];
        prim->drawMode = DRAW_HIDE;
        self->ext.et_801B15C0.unk7E = 0;
        self->ext.et_801B15C0.unk7C = 0x40;
        self->step++;
        break;

    case 8:
        self->ext.et_801B15C0.unk7C--;
        self->ext.et_801B15C0.unk7E += 0x40;
        prim = &g_PrimBuf[self->primIndex];
        prim = prim->next;
        otherPrim = prim;
        for (i = 0; i < 4; i++) {
            prim = prim->next;
        }
        i = 0;
        tempVar2 = self->ext.et_801B15C0.unk86;
        for (; prim != NULL; i++) {
#if TARGET == TARGET_PSP
            tempVar = (self->ext.et_801B15C0.unk7C * 0x2C) / 0x20;
            if (tempVar > 0x2C) {
                tempVar = 0x2C;
            }
#else
            tempVar = (self->ext.et_801B15C0.unk7C * 0x2A) / 0x20;
            if (tempVar > 0x2A) {
                tempVar = 0x2A;
            }
#endif
            prim->x3 = tempVar + 0xC0;
            prim->x0 = 0xC0 - tempVar;
            tempVar = (self->ext.et_801B15C0.unk7C * tempVar2) / 0x20;
            if (tempVar > tempVar2) {
                tempVar = tempVar2;
            }
            prim->y0 = 0x60 - tempVar;
            prim->y3 = tempVar + 0x60;
#if TARGET == TARGET_PSP
            tempVar = ((s16)self->ext.et_801B15C0.unk7C * 0x2C) / 0x40;
#else
            tempVar = ((s16)self->ext.et_801B15C0.unk7C * 0x2A) / 0x40;
#endif
            tempVar = rcos(self->ext.et_801B15C0.unk7E) * tempVar / 0x1000;
            prim->x2 = 0xC0 - tempVar;
            prim->x1 = tempVar + 0xC0;
            tempVar = ((s16)self->ext.et_801B15C0.unk7C * tempVar2) / 0x40;
            tempVar = rcos(self->ext.et_801B15C0.unk7E) * tempVar / 0x1000;
            prim->y1 = 0x60 - tempVar;
            prim->y2 = tempVar + 0x60;
            if (self->ext.et_801B15C0.unk7E >= 0x400 &&
                self->ext.et_801B15C0.unk7E < 0xC00) {
                if (i) {
                    prim->priority = SHOP_OT(0xBF);
                } else {
                    prim->priority = SHOP_OT(0xC1);
                }
            } else if (i) {
                prim->priority = SHOP_OT(0xC1);
                if (self->ext.et_801B15C0.unk7E >= 0xC00) {
                    prim->drawMode = DRAW_HIDE;
                }
            } else {
                prim->priority = SHOP_OT(0xBF);
            }
            if (i == 0) {
                if (self->ext.et_801B15C0.unk7C) {
                    func_us_801B1200(otherPrim, prim);
                } else {
                    otherPrim->drawMode = DRAW_HIDE;
                    otherPrim = otherPrim->next;
                    otherPrim->drawMode = DRAW_HIDE;
                    otherPrim = otherPrim->next;
                    otherPrim->drawMode = DRAW_HIDE;
                    otherPrim = otherPrim->next;
                    otherPrim->drawMode = DRAW_HIDE;
                }
            }
            prim = prim->next;
        }
        if (!self->ext.et_801B15C0.unk7C) {
            g_CutsceneFlags &= ~0x200;
            SetStep(2);
        }
        break;

    case 9:
        prim = &g_PrimBuf[self->primIndex];
        prim->drawMode = DRAW_HIDE;
        self->ext.et_801B15C0.unk7C = 0;
        self->step++;
        break;

    case 10:
        self->ext.et_801B15C0.unk7C++;
        func_us_801B12D0(self, self->ext.et_801B15C0.unk82);
        if (self->ext.et_801B15C0.unk7C >= 0x18) {
            g_CutsceneFlags &= ~0x200;
            SetStep(11);
        }
        break;

    case 11:
        if (g_CutsceneFlags & 0x200) {
            SetStep(12);
            self->ext.et_801B15C0.unk7C = 0x18;
        }
        break;

    case 12:
        self->ext.et_801B15C0.unk7C--;
        func_us_801B12D0(self, self->ext.et_801B15C0.unk82);
        if (!self->ext.et_801B15C0.unk7C) {
            SetStep(4);
        }
        break;
    }
}

void func_us_801B245C(Primitive* arg0, u16 arg1, u16 arg2, u16 arg3, u16 arg4,
                      s32 arg5, s32 arg6) {
    Primitive* prim;
    s16 i;
    s16 offset;

    prim = arg0;
    for (i = 0; i < 6; i++) {
        arg0 = arg0->next;
    }
    for (i = 0; i < 2; i++) {
        offset = (rsin(arg1) * arg3) / 0x1000;
        if (i) {
            arg0->x1 = arg0->x3 = arg0->x0 + offset;
            if (arg5 & 1) {
                arg0->r0 = arg0->r1 = (arg2 / 2) + 0x30;
            } else {
                arg0->r0 = arg0->r1 = 0;
            }
            if (arg5 & 2) {
                arg0->r2 = arg0->r3 = (arg2 / 2) + 0x30;
            } else {
                arg0->r2 = arg0->r3 = 0;
            }
            if (arg5 & 4) {
                arg0->g0 = arg0->g1 = (arg2 / 2) + 0x30;
            } else {
                arg0->g0 = arg0->g1 = 0;
            }
            if (arg5 & 8) {
                arg0->g2 = arg0->g3 = (arg2 / 2) + 0x30;
            } else {
                arg0->g2 = arg0->g3 = 0;
            }
            if (arg5 & 0x10) {
                arg0->b0 = arg0->b1 = (arg2 / 2) + 0x30;
            } else {
                arg0->b0 = arg0->b1 = 0;
            }
            if (arg5 & 0x20) {
                arg0->b2 = arg0->b3 = (arg2 / 2) + 0x30;
            } else {
                arg0->b2 = arg0->b3 = 0;
            }
        } else {
            arg0->x0 = arg0->x2 = arg0->x1 - offset;
            if (arg5 & 1) {
                arg0->r0 = arg0->r1 = arg2 + 0x20;
            } else {
                arg0->r0 = arg0->r1 = 0;
            }
            if (arg5 & 2) {
                arg0->r2 = arg0->r3 = arg2 + 0x20;
            } else {
                arg0->r2 = arg0->r3 = 0;
            }
            if (arg5 & 4) {
                arg0->g0 = arg0->g1 = arg2 + 0x20;
            } else {
                arg0->g0 = arg0->g1 = 0;
            }
            if (arg5 & 8) {
                arg0->g2 = arg0->g3 = arg2 + 0x20;
            } else {
                arg0->g2 = arg0->g3 = 0;
            }
            if (arg5 & 0x10) {
                arg0->b0 = arg0->b1 = arg2 + 0x20;
            } else {
                arg0->b0 = arg0->b1 = 0;
            }
            if (arg5 & 0x20) {
                arg0->b2 = arg0->b3 = arg2 + 0x20;
            } else {
                arg0->b2 = arg0->b3 = 0;
            }
        }
        offset = (arg4 * rcos(g_CurrentEntity->ext.et_801B6F30.unk7E)) / 0x1000;
        if (i) {
            arg0->y1 = arg0->y0 - offset;
            arg0->y3 = arg0->y2 + offset;
            prim->x0 = arg0->x1;
            prim->y0 = arg0->y1;
            prim->x1 = arg0->x3;
            prim->y1 = arg0->y3;
            prim->drawMode = DRAW_DEFAULT;
            prim = prim->next;
        } else {
            arg0->y0 = arg0->y1 - offset;
            arg0->y2 = arg0->y3 + offset;
            prim->x0 = arg0->x0;
            prim->y0 = arg0->y0;
            prim->x1 = arg0->x2;
            prim->y1 = arg0->y2;
            prim->drawMode = DRAW_DEFAULT;
            prim = prim->next;
        }
        prim->x0 = arg0->x0;
        prim->y0 = arg0->y0;
        prim->x1 = arg0->x1;
        prim->y1 = arg0->y1;
        prim->drawMode = DRAW_DEFAULT;
        prim = prim->next;

        prim->x0 = arg0->x2;
        prim->y0 = arg0->y2;
        prim->x1 = arg0->x3;
        prim->y1 = arg0->y3;
        prim->drawMode = DRAW_DEFAULT;
        prim = prim->next;

        if (arg6) {
            arg0->drawMode =
                DRAW_DITHERING | DRAW_TPAGE | DRAW_COLORS | DRAW_TRANSP;
        } else {
            arg0->drawMode = DRAW_DITHERING | DRAW_COLORS;
        }
        arg0 = arg0->next;
    }
    for (i = 0; i < 2; i++) {
        offset = (rsin(arg1) * (arg3 - 8)) / 0x1000;
        if (i) {
            arg0->x1 = arg0->x3 = arg0->x0 + offset;
        } else {
            arg0->x0 = arg0->x2 = arg0->x1 - offset;
        }
        offset = (arg4 * rcos(arg1) * 3) / 0x4000;
        if (i) {
            arg0->y1 = arg0->y0 - offset;
            arg0->y3 = arg0->y2 + offset;
            PRED(arg0) = arg2 + 0x60;
            PGRN(arg0) = arg2 + 0x60;
            PBLU(arg0) = arg2 + 0x60;
        } else {
            arg0->y0 = arg0->y1 - offset;
            arg0->y2 = arg0->y3 + offset;
            PRED(arg0) = (arg2 * 2) + 0x40;
            PGRN(arg0) = (arg2 * 2) + 0x40;
            PBLU(arg0) = (arg2 * 2) + 0x40;
        }
#if TARGET == TARGET_PSP
        if (arg1 == 0x400) {
            if (i) {
                arg0->x1 = arg0->x3 = arg0->x0 + (arg0->u1 - arg0->u0);
            } else {
                arg0->x0 = arg0->x2 = arg0->x1 - (arg0->u1 - arg0->u0);
            }
            arg0->y2 = arg0->y3 = arg0->y0 + (arg0->v2 - arg0->v0);
        }
        arg0->drawMode = DRAW_DEFAULT;
#else
        arg0->drawMode = DRAW_COLORS;
#endif
        arg0 = arg0->next;
    }
}

u16 func_us_801B29C4(void) {
    InventoryItem* currentItem;
    ShopItem* shopItem;
    u8 itemLevel;
    u16 unlockLevel;
    u8 itemCount;
    s32 i;
    u8 spellIndex;

    shopItem = D_us_801D4364;
    currentItem = D_us_8018134C;
    unlockLevel = 0;
    if (g_CastleFlags[MET_MARIA_AFTER_HIPPOGRYPH]) {
        unlockLevel++;
    }
    if (g_CastleFlags[RICHTER_CS_AFTER_M_AND_W]) {
        unlockLevel++;
    }
    if (g_Status.relics[RELIC_SOUL_OF_BAT] & 1) {
        unlockLevel++;
    }
    if (g_CastleFlags[MET_MARIA_IN_CEN]) {
        unlockLevel++;
    }
    if (g_CastleFlags[INVERTED_CASTLE_UNLOCKED]) {
        unlockLevel++;
    }
    if (g_CastleFlags[DEATH_FIGHT_CS]) {
        unlockLevel++;
    }
    if (g_api.TimeAttackController(
            TIMEATTACK_EVENT_GALAMOTH_DEFEAT, TIMEATTACK_GET_RECORD)) {
        unlockLevel++;
    }
    if (g_GameClearFlag) {
        unlockLevel = 8;
    }
    itemCount = 0;
    for (i = 0; i < LEN(D_us_8018134C) - 1; i++) {
        itemLevel = currentItem->unlockLevel;
        switch (itemLevel) {
        case 0xFF:
            if ((g_Status.relics[RELIC_JEWEL_OF_OPEN] & 1) == 0) {
                itemLevel = 0;
            }
            break;

        case 0x80:
            if (!g_CastleFlags[BOUGHT_CASTLE_MAP]) {
                itemLevel = 0;
            }
            break;

#if TARGET == TARGET_PSP
        case 0x86:
        case 0x87:
        case 0x88:
            if (itemLevel == 0x86) {
                if ((g_Status.relics[RELIC_SOUL_OF_WOLF] & 1) == 0) {
                    itemLevel = 0xFF;
                    break;
                }
                if ((g_Status.relics[RELIC_SKILL_OF_WOLF] & 1) == 0) {
                    itemLevel = 0xFF;
                    break;
                }
            } else if (itemLevel == 0x87) {
                if ((g_Status.relics[RELIC_SOUL_OF_BAT] & 1) == 0) {
                    itemLevel = 0xFF;
                    break;
                }
            } else if (itemLevel == 0x88) {
                if ((g_Status.relics[RELIC_SWORD_CARD] & 1) == 0) {
                    itemLevel = 0xFF;
                    break;
                }
                if (g_Status.statsFamiliars[FAM_STATS_SWORD].level < 50) {
                    itemLevel = 0xFF;
                    break;
                }
            }
#endif
        case 0x81:
        case 0x82:
        case 0x83:
        case 0x84:
        case 0x85:
            itemLevel -= 0x81;
            spellIndex = D_us_80181510[itemLevel];
            if (g_Status.spellsLearnt & (1 << spellIndex)) {
                itemLevel = 0xFF;
            } else {
                itemLevel = D_us_8018151C[itemLevel];
            }
            break;
        }
        if (itemLevel <= unlockLevel) {
            shopItem->category = currentItem->category;
            shopItem->itemId = currentItem->itemId;
            shopItem->price = currentItem->price;
            shopItem++;
            itemCount++;
        }
        currentItem++;
    }
#ifdef PLATFORM_PSYZ
    ShopTabSort(itemCount);
#endif
    return itemCount - 7;
}

void func_us_801B2BE4(Entity* self) {
    Primitive* prim;
    s32 i;
    s16 itemId;
    s16 tempVar;
    ShopItem* ptr;
    s32 primIndex;

#if TARGET != TARGET_PSP
    if (g_CastleFlags[MET_MARIA_AFTER_HIPPOGRYPH]) {
        FntPrint("HIP ");
    }
    if (g_CastleFlags[RICHTER_CS_AFTER_M_AND_W]) {
        FntPrint("ARE ");
    }
    if (g_Status.relics[RELIC_SOUL_OF_BAT] & RELIC_FLAG_FOUND) {
        FntPrint("BAT ");
    }
    if (g_CastleFlags[MET_MARIA_IN_CEN]) {
        FntPrint("CEN ");
    }
    if (g_CastleFlags[INVERTED_CASTLE_UNLOCKED]) {
        FntPrint("REV ");
    }
    if (g_CastleFlags[DEATH_FIGHT_CS]) {
        FntPrint("DET ");
    }
    if (g_api.TimeAttackController(
            TIMEATTACK_EVENT_GALAMOTH_DEFEAT, TIMEATTACK_GET_RECORD)) {
        FntPrint("GAR ");
    }
    FntPrint("\n");
#endif

    switch (self->step) {
    case 0:
#ifdef PLATFORM_PSYZ
        primIndex = g_api.AllocPrimitives(PRIM_G4, 0xE); // 13: ShopSplit
#else
        primIndex = g_api.AllocPrimitives(PRIM_G4, 0xD);
#endif
        if (primIndex != -1) {
            InitializeEntity(g_EInitCommon);
            i = 0;
            self->flags |= FLAG_HAS_PRIMS;
            self->primIndex = primIndex;
            prim = &g_PrimBuf[primIndex];
            while (prim != NULL) {
                if (i < 6) {
                    prim->type = PRIM_LINE_G2;
                    prim->r0 = prim->r1 = 0x80;
                    prim->g0 = prim->g1 = 0x80;
                    prim->b0 = prim->b1 = 0x80;
                    prim->priority = 0x1FC;
                    prim->drawMode = DRAW_HIDE;
                } else if (i < 8) {
                    prim->x0 = prim->x1 = prim->x2 = prim->x3 = 0x80;
                    prim->y0 = prim->y1 = 0x18 - SHOP_LIST_DY;
                    prim->y2 = prim->y3 = 0x78 - SHOP_LIST_DY;
                    prim->priority = 0x1FA;
                    prim->drawMode = DRAW_HIDE;
                } else if (i < 10) {
                    prim->type = PRIM_GT4;
#if TARGET == TARGET_PSP
                    prim->tpage = 0x110;
#else
                    prim->tpage = 0x114;
#endif
                    prim->u0 = prim->u2 = (i - 8) * 0x6C + 8;
                    prim->u1 = prim->u3 = prim->u0 + 0x6C;
                    prim->v0 = prim->v1 = 0xD;
                    prim->v2 = prim->v3 = 0x61;
                    prim->x0 = prim->x1 = prim->x2 = prim->x3 = 0x80;
                    prim->y0 = prim->y1 = 0x1E - SHOP_LIST_DY;
                    prim->y2 = prim->y3 = 0x72 - SHOP_LIST_DY;
#ifdef PLATFORM_PSYZ
                    if (!self->params) { // the rows under the tab strip
                        prim->y0 = prim->y1 = prim->y0 + SHOP_TAB_DY;
                        prim->v2 = prim->v3 = prim->v2 - SHOP_TAB_DY;
                    }
#endif
                    prim->priority = 0x1FC;
                    prim->drawMode = DRAW_HIDE;
                } else if (i == 10) {
                    prim->x0 = prim->x2 = 0x11;
                    prim->x1 = prim->x3 = 0xEF;
#ifdef PLATFORM_PSYZ
                    prim->x0 = prim->x2 = 0x11 - SHOP_G;
                    prim->x1 = prim->x3 = 0xEF + SHOP_G;
#endif
                    prim->y0 = prim->y1 = 0x2B - SHOP_LIST_DY;
                    prim->y2 = prim->y3 = 0x37 - SHOP_LIST_DY;
                    PRED(prim) = 0x40;
                    PGRN(prim) = 0x10;
                    PBLU(prim) = 0x10;
                    prim->priority = 0x1FB;
#ifdef PLATFORM_PSYZ
                    // the highlight goes over the content page, added
                    // (the text stays readable)
                    PRED(prim) = 0x58;
                    PGRN(prim) = 0x14;
                    PBLU(prim) = 0x14;
                    prim->priority = 0x1FD;
#endif
                    prim->drawMode = DRAW_HIDE;
#ifdef PLATFORM_PSYZ
                } else if (i == 13) {
                    // the gap between the content halves (ShopSplit): the
                    // blank page texels right of the price column
                    prim->type = PRIM_GT4;
                    prim->tpage = 0x114;
                    prim->u0 = prim->u2 = 0xE4;
                    prim->u1 = prim->u3 = 0xFC;
                    prim->v0 = prim->v1 = 0xD;
                    prim->v2 = prim->v3 = 0x61;
                    prim->priority = 0x1FC;
                    prim->drawMode = DRAW_HIDE;
#endif
                } else {
                    prim->type = PRIM_GT4;
                    prim->tpage = 0x1E;
                    prim->clut = 0x17F;
                    prim->u0 = prim->u2 = 0x58;
                    prim->u1 = prim->u3 = 0x60;
                    prim->v0 = prim->v1 = (i - 11) * 8 + 0x70;
                    prim->v2 = prim->v3 = 0x78 - (i - 11) * 8;
                    prim->x0 = prim->x2 = 0x7C;
                    prim->x1 = prim->x3 = prim->x0 + 8;
                    prim->y0 = prim->y1 =
                        (i - 11) * 0x60 + 0x14 - (i == 11 ? 0 : SHOP_LIST_DY);
                    prim->y2 = prim->y3 = prim->y0 + 8;
                    prim->priority = 0x1FC;
                    prim->drawMode = DRAW_HIDE;
                }
                prim = prim->next;
                i++;
            }
        }
        break;

    case 1:
        if (g_CutsceneFlags & 0x400) {
            SetStep(2);
            if (self->params) {
                // if showing the selling menu
                ptr = D_us_801814D8;
            } else {
                // if showing the buying menu
                self->ext.et_801B6F30.unk88 = func_us_801B29C4();
                ptr = D_us_801D4364;
            }
            for (i = 0; i < LEN(D_us_801D425C); i++) {
#ifdef FIX_UB
                // BUG: on self->params, the sell list D_us_801814D8 is used,
                // but the code still scrolls LEN(D_us_801D425C) times!
                // The fix simply stop scrolling past the sell list
                if (self->params && i >= LEN(D_us_801814D8)) {
                    break;
                }
#endif
                itemId = ptr->itemId;
                switch (ptr->category) {
                case INVENTORY_HAND:
                    tempVar = g_Status.equipHandCount[itemId];
                    if (g_Status.equipment[LEFT_HAND_SLOT] == itemId) {
                        tempVar++;
                    }
                    if (g_Status.equipment[RIGHT_HAND_SLOT] == itemId) {
                        tempVar++;
                    }
                    D_us_801D425C[i] = 99 - tempVar;
                    break;

                case INVENTORY_HEAD:
                    tempVar = g_Status.equipBodyCount[itemId];
                    if (g_Status.equipment[HEAD_SLOT] == itemId) {
                        tempVar++;
                    }
                    D_us_801D425C[i] = 99 - tempVar;
                    break;

                case INVENTORY_BODY:
                    tempVar = g_Status.equipBodyCount[itemId];
                    if (g_Status.equipment[ARMOR_SLOT] == itemId) {
                        tempVar++;
                    }
                    D_us_801D425C[i] = 99 - tempVar;
                    break;

                case INVENTORY_CAPE:
                    tempVar = g_Status.equipBodyCount[itemId];
                    if (g_Status.equipment[CAPE_SLOT] == itemId) {
                        tempVar++;
                    }
                    D_us_801D425C[i] = 99 - tempVar;
                    break;

                case INVENTORY_ACCESSORY:
                    tempVar = g_Status.equipBodyCount[itemId];
                    if (self->params) {
                        D_us_801D425C[i] = tempVar;
                    } else {
                        if (g_Status.equipment[ACCESSORY_1_SLOT] == itemId) {
                            tempVar++;
                        }
                        if (g_Status.equipment[ACCESSORY_2_SLOT] == itemId) {
                            tempVar++;
                        }
                        D_us_801D425C[i] = 99 - tempVar;
                        break;
                    }
                    break;

                case INVENTORY_RELIC:
                    itemId = D_us_801814D4[itemId];
                    if (g_Status.relics[itemId] & RELIC_FLAG_FOUND) {
                        D_us_801D425C[i] = 0;
                    } else {
                        D_us_801D425C[i] = 1;
                    }
                    break;

                default:
                    D_us_801D425C[i] = 1;
                    break;
                }
                if (D_us_801D425C[i]) {
                    D_us_801D415C[i] = 1;
                } else {
                    D_us_801D415C[i] = 0;
                }
                ptr++;
            }
            self->ext.et_801B6F30.unk7C = 0;
            self->ext.et_801B6F30.unk7E = 0;
            self->ext.et_801B6F30.unk80 = 0;
            self->ext.et_801B6F30.unk82 = 0;
#ifdef PLATFORM_PSYZ
            if (!self->params) {
                ShopTabOpen(self);
            }
#endif
        }
        break;

    case 2:
        self->ext.et_801B6F30.unk7C++;
        self->ext.et_801B6F30.unk7E += 0x40;
        prim = &g_PrimBuf[self->primIndex];
        func_us_801B245C(prim, self->ext.et_801B6F30.unk7E,
                         self->ext.et_801B6F30.unk7C * 2, SHOP_LIST_HW, 0x20,
                         8, 1);
        SHOP_SPLIT(prim, self->ext.et_801B6F30.unk7E);
        if (self->ext.et_801B6F30.unk7C == 0x10) {
            if (self->params) {
                SetStep(5);
            } else {
                SetStep(3);
            }
        }
        break;

    case 3:
#ifdef PLATFORM_PSYZ
        if (g_pads[0].tapped & (PAD_L1 | PAD_R1)) { // the tabs
            ShopTabGo(self, (g_pads[0].tapped & PAD_R1) ? 1 : -1);
        }
        ShopSortGo(self);
#endif
        tempVar = g_pads[0].repeat;
        FntPrint("kosuu %x\n", self->ext.et_801B6F30.unk82);
        if (tempVar & PAD_DOWN) {
            if (self->ext.et_801B6F30.unk80 < SHOP_ROW_LAST) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk80++;
            } else if (
                self->ext.et_801B6F30.unk82 < self->ext.et_801B6F30.unk88) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk82++;
            }
        } else if (tempVar & PAD_UP) {
            if (self->ext.et_801B6F30.unk80 > 0) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk80--;
            } else if (self->ext.et_801B6F30.unk82) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk82--;
            }
        } else if (tempVar & SHOP_PAGE_DN) {
            if (self->ext.et_801B6F30.unk80 < SHOP_ROW_LAST) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk80 = SHOP_ROW_LAST;
            } else if (
                self->ext.et_801B6F30.unk82 < self->ext.et_801B6F30.unk88) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk82 += SHOP_ROWS;
                if (self->ext.et_801B6F30.unk82 > self->ext.et_801B6F30.unk88) {
                    self->ext.et_801B6F30.unk82 = self->ext.et_801B6F30.unk88;
                }
            }
        } else if (tempVar & SHOP_PAGE_UP) {
            if (self->ext.et_801B6F30.unk80 > 0) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk80 = 0;
            } else if (self->ext.et_801B6F30.unk82) {
                g_api.PlaySfx(SFX_UI_MOVE);
                if (self->ext.et_801B6F30.unk82 > SHOP_ROWS) {
                    self->ext.et_801B6F30.unk82 -= SHOP_ROWS;
                } else {
                    self->ext.et_801B6F30.unk82 = 0;
                }
            }
        }
        itemId = self->ext.et_801B6F30.unk82 + self->ext.et_801B6F30.unk80;
        if (tempVar & PAD_RIGHT) {
            if (D_us_801D415C[itemId] < D_us_801D425C[itemId]) {
                g_api.PlaySfx(SFX_UI_MOVE);
                D_us_801D415C[itemId]++;
            }
        } else if (tempVar & PAD_LEFT) {
            if (D_us_801D415C[itemId] > 1) {
                g_api.PlaySfx(SFX_UI_MOVE);
                D_us_801D415C[itemId]--;
            }
        }
        tempVar = g_pads[0].tapped;
        if (tempVar & BUTTON_CONFIRM) {
            if (g_Status.gold <
                    D_us_801D415C[itemId] * D_us_801D4364[itemId].price ||
                !D_us_801D415C[itemId]) {
                g_api.PlaySfx(SFX_UI_ERROR);
            } else {
                g_Status.gold -=
                    D_us_801D415C[itemId] * D_us_801D4364[itemId].price;
                switch (D_us_801D4364[itemId].category) {
                case INVENTORY_HAND:
                    tempVar = EQUIP_HAND;
                    break;
                case INVENTORY_HEAD:
                    tempVar = EQUIP_HEAD;
                    break;
                case INVENTORY_BODY:
                    tempVar = EQUIP_ARMOR;
                    break;
                case INVENTORY_CAPE:
                    tempVar = EQUIP_CAPE;
                    break;
                case INVENTORY_ACCESSORY:
                    tempVar = EQUIP_ACCESSORY;
                    break;
                }
                if (D_us_801D4364[itemId].category < NUM_EQUIP_KINDS) {
                    for (i = 0; i < D_us_801D415C[itemId]; i++) {
                        g_api.AddToInventory(D_us_801D4364[itemId].itemId,
                                             (enum EquipKind)tempVar);
                    }
                } else {
                    if (D_us_801D4364[itemId].category == INVENTORY_RELIC) {
                        g_api.func_800FE044(
                            D_us_801814D4[D_us_801D4364[itemId].itemId],
                            0x2000);
                    } else {
                        if (D_us_801D4364[itemId].itemId) {
                            g_api.LearnSpell(
                                D_us_80181510[D_us_801D4364[itemId].itemId -
                                              1]);
                        } else {
                            // castle map
                            g_api.func_800F2288(0);
                            g_CastleFlags[BOUGHT_CASTLE_MAP] = 1;
                        }
                    }
                }
                D_us_801D425C[itemId] -= D_us_801D415C[itemId];
                if (D_us_801D425C[itemId]) {
                    D_us_801D415C[itemId] = 1;
                } else {
                    D_us_801D415C[itemId] = 0;
                }
                SetStep(4);
                g_api.PlaySfx(SFX_UI_CONFIRM);
#ifdef PLATFORM_PSYZ
                // the tab's last item bought: the tab stays, empty
                for (i = 0; i < SHOP_TAB_N && !D_us_801D425C[i]; i++) {
                }
                if (i == SHOP_TAB_N) {
                    shopTabN[shopTab] = 0;
                    ShopTabShow(self);
                }
#endif
            }
        } else if (tempVar & BUTTON_CANCEL) {
            SetStep(7);
        }
        prim = &g_PrimBuf[self->primIndex];
        for (i = 0; i < 10; i++) {
            prim = prim->next;
        }
        prim->y0 = prim->y1 = (self->ext.et_801B6F30.unk80 * 0xC) + 0x1F - SHOP_LIST_DY + SHOP_TAB_DY;
        prim->y2 = prim->y3 = prim->y0 + 0xC;
        prim->drawMode = SHOP_SEL_MODE;
#ifdef PLATFORM_PSYZ
        if (!SHOP_TAB_N) { // an empty tab: no row to mark
            prim->drawMode = DRAW_HIDE;
        }
#endif

        prim = prim->next;
        if (self->ext.et_801B6F30.unk82) {
            prim->drawMode = DRAW_DEFAULT;
        } else {
            prim->drawMode = DRAW_HIDE;
        }

        prim = prim->next;
        if (self->ext.et_801B6F30.unk82 < self->ext.et_801B6F30.unk88) {
            prim->drawMode = DRAW_DEFAULT;
        } else {
            prim->drawMode = DRAW_HIDE;
        }
        break;

    case 4:
        switch (self->step_s) {
        case 0:
            if (g_api.func_80131F68()) {
                g_api.PlaySfx(SET_STOP_MUSIC);
                self->step_s++;
            } else {
                self->step_s++;
            }
            break;

        case 1:
            if (!g_api.func_80131F68()) {
                g_CutsceneFlags |= 0x800;
                g_api.PlaySfx(NA_VO_ML_THANKS);
                SetStep(3);
            }
            break;
        }
        break;

    case 5:
        tempVar = g_pads[0].repeat;
        if (tempVar & PAD_DOWN) {
            if (self->ext.et_801B6F30.unk80 < 6) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk80++;
            } else if (self->ext.et_801B6F30.unk82 < 0) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk82++;
            }
        } else if (tempVar & PAD_UP) {
            if (self->ext.et_801B6F30.unk80 > 0) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk80--;
            } else if (self->ext.et_801B6F30.unk82) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk82--;
            }
        }
        itemId = self->ext.et_801B6F30.unk82 + self->ext.et_801B6F30.unk80;
        if (tempVar & PAD_RIGHT) {
            if (D_us_801D415C[itemId] < D_us_801D425C[itemId]) {
                g_api.PlaySfx(SFX_UI_MOVE);
                D_us_801D415C[itemId]++;
            }
        } else if (tempVar & PAD_LEFT) {
            if (D_us_801D415C[itemId] > 1) {
                g_api.PlaySfx(SFX_UI_MOVE);
                D_us_801D415C[itemId]--;
            }
        }
        tempVar = g_pads[0].tapped;
        if (tempVar & BUTTON_CONFIRM) {
            if (D_us_801D415C[itemId] == 0) {
                g_api.PlaySfx(SFX_UI_ERROR);
            } else {
                g_Status.gold +=
                    D_us_801D415C[itemId] * D_us_801814D8[itemId].price;
                if (g_Status.gold > 999999) {
                    g_Status.gold = 999999;
                }
                ptr = &D_us_801814D8[itemId];
                g_Status.equipBodyCount[ptr->itemId] -= D_us_801D415C[itemId];
                D_us_801D425C[itemId] -= D_us_801D415C[itemId];
                D_us_801D415C[itemId] = 0;
                SetStep(6);
                g_api.PlaySfx(SFX_UI_CONFIRM);
            }
        } else if (tempVar & BUTTON_CANCEL) {
            SetStep(7);
        }
        prim = &g_PrimBuf[self->primIndex];
        for (i = 0; i < 10; i++) {
            prim = prim->next;
        }
        prim->y0 = prim->y1 = (self->ext.et_801B6F30.unk80 * 0xC) + 0x1F - SHOP_LIST_DY;
        prim->y2 = prim->y3 = prim->y0 + 0xC;
        prim->drawMode = SHOP_SEL_MODE;

        prim = prim->next;
        if (self->ext.et_801B6F30.unk82) {
            prim->drawMode = DRAW_DEFAULT;
        } else {
            prim->drawMode = DRAW_HIDE;
        }

        prim = prim->next;
        if (self->ext.et_801B6F30.unk82 < 0) {
            prim->drawMode = DRAW_DEFAULT;
        } else {
            prim->drawMode = DRAW_HIDE;
        }
        break;

    case 6:
        switch (self->step_s) {
        case 0:
            if (g_api.func_80131F68()) {
                g_api.PlaySfx(SET_STOP_MUSIC);
                self->step_s++;
            } else {
                self->step_s++;
            }
            break;

        case 1:
            if (!g_api.func_80131F68()) {
                g_CutsceneFlags |= 0x800;
                g_api.PlaySfx(NA_VO_ML_THANKS);
                SetStep(5);
            }
            break;
        }
        break;

    case 7:
        if ((g_CutsceneFlags & 0x200) == 0) {
            prim = &g_PrimBuf[self->primIndex];
            for (i = 0; i < 10; i++) {
                prim = prim->next;
            }
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;

            prim->drawMode = DRAW_HIDE;
            prim = prim->next;

            prim->drawMode = DRAW_HIDE;
            self->ext.et_801B6F30.unk7E = 0x400;
            self->ext.et_801B6F30.unk7C = 0x10;
            self->step++;
            g_CutsceneFlags |= 0x200;
        }
        break;

    case 8:
        self->ext.et_801B6F30.unk7C--;
        self->ext.et_801B6F30.unk7E -= 0x40;
        prim = &g_PrimBuf[self->primIndex];
        func_us_801B245C(prim, self->ext.et_801B6F30.unk7E,
                         self->ext.et_801B6F30.unk7C * 2, SHOP_LIST_HW, 0x20,
                         8, 1);
        SHOP_SPLIT(prim, self->ext.et_801B6F30.unk7E);
        if (self->ext.et_801B6F30.unk7C == 1) {
            g_CutsceneFlags &= ~0x400;
        }
        if (!self->ext.et_801B6F30.unk7C) {
            DestroyEntity(self);
        }
        break;
    }
}

Primitive* func_us_801B3EC8(Primitive* prim, u32 number, u16 maxDigits) {
    s32 i;
    s32 currentDigit;

    bool hasADigit = false;
    for (currentDigit = maxDigits - 1; currentDigit >= 0; currentDigit--) {
        u32 digitValue = number;
        for (i = 0; i < currentDigit; i++) {
            digitValue /= 10;
        }
        if (digitValue != 0) {
            if (digitValue < 10) {
                prim->u0 = digitValue * 8;
                prim->v0 = 8;
                SHOP_CELL(prim, 0x10 + digitValue);
            } else {
                prim->u0 = 0x28;
                prim->v0 = 0x10;
                SHOP_CELL(prim, 0x25);
            }
            for (i = 0; i < currentDigit; i++) {
                digitValue *= 10;
            }
            number -= digitValue;
            hasADigit = true;
            prim->drawMode = DRAW_DEFAULT;
        } else if (hasADigit || currentDigit == 0) {
            prim->u0 = 0;
            prim->v0 = 8;
            SHOP_CELL(prim, 0x10);
            prim->drawMode = DRAW_DEFAULT;
        } else {
            prim->drawMode = DRAW_HIDE;
        }
        prim = prim->next;
    }
    return prim;
}

Primitive* func_us_801B3FB4(
    Primitive* prim, const char* str, u16 length, s32 arg3) {
    char ch;
    s32 i;
    u32 max;
    const char* chPtr;

    chPtr = str;
    max = 0;
    for (i = 0; i < length; i++) {
#if TARGET == TARGET_PSP
        if (*chPtr == 0xFF) {
            break;
        }
        chPtr++;
        max++;
    }
    for (i = 0; i < max; i++) {
#endif
        ch = *str++;
        prim->u0 = (ch & 0x0F) << 3;
        prim->v0 = (ch & 0xF0) >> 1;
        SHOP_CELL(prim, ch);
        if (arg3 != 0) {
            prim->drawMode = DRAW_DEFAULT;
        }
        prim = prim->next;
    }
#if TARGET == TARGET_PSP
    for (; i < length; i++) {
        prim->drawMode = DRAW_HIDE;
        prim = prim->next;
    }
#endif
    return prim;
}

#if TARGET == TARGET_PSP
extern const char** D_us_80181528;
#else
static const char* D_us_80181528[] = {"ATT", "DEF"};
#endif

static u16 D_us_80181530[] = {
    -0x012, -0x022, -0x00A, -0x022, -0x012, -0x01A, -0x00A, -0x01A, -0x02E,
    0x01A,  -0x026, 0x01A,  -0x01E, 0x01A,  -0x016, 0x01A,  -0x006, 0x01A,
    0x002,  0x01A,  0x00A,  0x01A,  0x012,  0x01A,  0x01A,  0x01A,  0x022,
    0x01A,  0x02A,  0x01A,  0x032,  0x01A,  -0x016, 0x010,  -0x00E, 0x010,
    -0x006, 0x010,  0x002,  0x010,  0x00A,  0x010,  0x012,  0x010,  0x01A,
    0x010,  0x01A,  0x010,  0x022,  0x010,  0x02A,  0x010,  0x032,  0x010,
    0x002,  -0x022, 0x00A,  -0x022, 0x012,  -0x022, 0x01A,  -0x023, 0x022,
    -0x022, 0x02A,  -0x022, 0x032,  -0x022, 0x002,  -0x01A, 0x00A,  -0x01A,
    0x012,  -0x01A, 0x01A,  -0x01B, 0x022,  -0x01A, 0x02A,  -0x01A, 0x032,
    -0x01A, 0x002,  -0x00E, 0x00A,  -0x00E, 0x012,  -0x00E, 0x01A,  -0x00F,
    0x022,  -0x00E, 0x02A,  -0x00E, 0x032,  -0x00E, -0x036, -0x002, -0x02E,
    -0x002, -0x026, -0x002, -0x01A, -0x002, -0x012, -0x002, -0x00A, -0x002,
    0x006,  -0x002, 0x00E,  -0x002, 0x016,  -0x002, 0x022,  -0x002, 0x02A,
    -0x002, 0x032,  -0x002, -0x036, 0x006,  -0x02E, 0x006,  -0x026, 0x006,
    -0x01A, 0x006,  -0x012, 0x006,  -0x00A, 0x006,  0x006,  0x006,  0x00E,
    0x006,  0x016,  0x006,  0x022,  0x006,  0x02A,  0x006,  0x032,  0x006};
static char D_us_80181650[] = {
    CH(' '), CH(' '), CH(' '), CH(' '), CH('R'), CH('L'), CH('R'), CH('L')};
static char D_us_80181658[] = {
    SQUARE, CIRCLE, CROSS, TRIANGLE, CH('2'), CH('1'), CH('1'), CH('2')};

#if TARGET == TARGET_PSP
extern char* D_us_80181660;
extern char* D_us_80181668;
extern char** D_us_80181674;
#else
static char D_us_80181660[] = {
    CIRCLE, SQUARE, CIRCLE, SQUARE, CH('G'), CH('O'), CH('L'), CH('D')};
static char D_us_80181668[] = {
    // clang-format off
    CH('S'), CH('T'), CH('R'),
    CH('C'), CH('O'), CH('N'),
    CH('I'), CH('N'), CH('T'),
    CH('L'), CH('C'), CH('K')
    // clang-format on
};
static char* D_us_80181674[] = {
    _S("Number"), _S("Equipped"), _S("Not equipped"), _S("うれるこすう")};
#endif

static u16 D_us_80181684[] = {0xE4, 0xB0, 0xEC, 0xB0};

void func_us_801B4010(u16* arg0) {
    *arg0++ = g_Status.equipment[0];
    *arg0++ = g_Status.equipment[1];
    *arg0++ = g_Status.equipment[2];
    *arg0++ = g_Status.equipment[3];
    *arg0++ = g_Status.equipment[4];
    *arg0++ = g_Status.equipment[5];
    *arg0 = g_Status.equipment[6];
}

void func_us_801B4080(u16* arg0) {
    g_Status.equipment[0] = *arg0++;
    g_Status.equipment[1] = *arg0++;
    g_Status.equipment[2] = *arg0++;
    g_Status.equipment[3] = *arg0++;
    g_Status.equipment[4] = *arg0++;
    g_Status.equipment[5] = *arg0++;
    g_Status.equipment[6] = *arg0;
}

void func_us_801B40F0(u16* arg0) {
    *arg0 = g_Status.attackHands[0];
    arg0 += 2;
    *arg0 = g_Status.attackHands[1];
    arg0 += 2;
    *arg0 = g_Status.defenseEquip;
    arg0 += 2;
    *arg0 = g_Status.statsBase[0] + g_Status.statsEquip[0];
    arg0 += 2;
    *arg0 = g_Status.statsBase[1] + g_Status.statsEquip[1];
    arg0 += 2;
    *arg0 = g_Status.statsBase[2] + g_Status.statsEquip[2];
    arg0 += 2;
    *arg0 = g_Status.statsBase[3] + g_Status.statsEquip[3];
}

Primitive* func_us_801B4194(Primitive* prim) {
    Primitive* prim2;
    s32 i;
    u16* ptr;

#ifdef PLATFORM_PSYZ
    // on the label column; «Кількість» takes 9 of the 11 prims
    const char* w = ShopWord(SHOP_W_NUMBER, 0, 0);
    prim2 = prim;
    prim = func_us_801B1064(prim, SHOP_L, ShopRowY[R_NUM],
                            w ? w : D_us_80181674[0], 0x196);
    for (; prim2 != prim; prim2 = prim2->next) {
        ShopTint(prim2, TINT_NUMBER);
    }
#else
    prim = func_us_801B1064(prim, 0xAA, 0xB0, D_us_80181674[0], 0x196);
#endif
    prim2 = prim;
    ptr = D_us_80181684;
    for (i = 0; i < 2; i++) {
        prim2->x0 = *ptr++;
        prim2->y0 = *ptr++;
#ifdef PLATFORM_PSYZ
        // the count ends with the gold digits
        ShopCmpPlace(prim2, 25 + i);
#endif
        prim2 = prim2->next;
    }
    return prim;
}

#ifdef PLATFORM_PSYZ
static void ShopTint(Primitive* prim, u32 rgb) {
    prim->drawMode |= DRAW_COLORS;
    prim->r0 = rgb >> 16;
    prim->g0 = rgb >> 8;
    prim->b0 = rgb;
}

// The change d of a stat after its value: the arrow prim then digit prims.
// The equip menu's right-up (red) or right-down (blue) arrow, cells 0xE3 and
// 0xE5 of the sheet (and of the atlas), the right arrow 0xE4 for none; then
// |d| left aligned in the arrow's colour, no number for none.
static Primitive* ShopDelta(Primitive* prim, s32 d, s32 digits) {
    u32 rgb = d > 0 ? TINT_BONUS_UP : TINT_BONUS_DOWN;
    s16 x = prim->x0 + 8 + SHOP_ARROW_DX; // the arrow is shifted, not this
    Primitive* p = prim->next;

    prim->u0 = !d ? 0x20 : d > 0 ? 0x18 : 0x28;
    prim->v0 = 0x70;
    prim->drawMode = DRAW_DEFAULT;
    if (LANG_MENU_FONT_ON()) { // the atlas: the arrow cell itself, tinted
        ShopCell(prim, !d ? 0xE4 : d > 0 ? 0xE3 : 0xE5);
        if (d) {
            ShopTint(prim, rgb);
        }
    }
    prim = func_us_801B3EC8(p, d < 0 ? -d : d, digits);
    for (; p != prim; p = p->next) {
        if (!d) {
            p->drawMode = DRAW_HIDE;
        } else if (!(p->drawMode & DRAW_HIDE)) {
            p->x0 = x;
            x += 8;
            ShopTint(p, rgb);
        }
    }
    return prim;
}

// ATT (prim 10) red, DEF (prim 12, a blank mark cell under the port) blue,
// the gold label (prims 15..18; uk: ShopGold has its last 2 cells) yellow
static void ShopLabels(Primitive* prim) {
    s32 i;
    for (i = 0; i < 10; i++) {
        prim = prim->next;
    }
    ShopTint(prim, TINT_BONUS_UP);
    ShopTint(prim->next->next, TINT_BONUS_DOWN);
    for (i = 0; i < 5; i++) {
        prim = prim->next;
    }
    for (i = 0; i < 4; i++, prim = prim->next) {
        ShopTint(prim, TINT_GOLD);
    }
}

// The name of stat row i (STR, CON, INT, LCK) as 12 cells: uk the full word,
// en the 3 letters.
static const char* ShopStatName(s32 i) {
    static char buf[12];
    const char* w = g_Lang ? ShopWord(2 + i, 12, 0) : NULL;
    s32 j;

    if (w) {
        return w;
    }
    for (j = 0; j < 12; j++) {
        buf[j] = j < 3 ? D_us_80181668[i * 3 + j] : CH(' ');
    }
    return buf;
}

// The tail prims (stats: before and after the buy, 7 rows: hands, DEF,
// STR..LCK). Rows 0..6: the value after, left aligned in the result column
// (a spare cell before it). Then the value before of the 4 stat rows,
// right aligned like the hand values, and their names in full. Nothing in
// sell mode.
static void ShopResults(Primitive* prim, const u16* stats, s32 hide) {
    Primitive* p;
    const u16* s;
    s32 i, x;

    for (i = 0; i < 11 + SHOP_CMP_N && prim; i++) {
        prim = prim->next;
    }
    for (i = 0; i < 7 + 4 && prim; i++) {
        s = stats + (i < 7 ? i : i - 4) * 2;
        if (i < 7) {
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
        }
        p = prim;
        prim = func_us_801B3EC8(p, i < 7 ? s[1] : s[0], 3);
        for (x = SHOP_L + 0xB8 - SHOP_COL_S; p != prim; p = p->next) {
            if (hide) {
                p->drawMode = DRAW_HIDE;
            } else if (i < 7 && !(p->drawMode & DRAW_HIDE)) {
                p->x0 = x;
                x += 8;
                // the result is blue above the value before, red below it
                if (s[1] != s[0]) {
                    ShopTint(p, s[1] > s[0] ? TINT_BONUS_UP : TINT_BONUS_DOWN);
                }
            }
        }
    }
    for (i = 0; i < 4 && prim; i++) { // PortWord 2..5: Strength .. Luck
        p = prim;
        prim = func_us_801B3FB4(p, ShopStatName(i), 12, 1);
        for (; hide && p != prim; p = p->next) {
            p->drawMode = DRAW_HIDE;
        }
    }
}
#endif

void func_us_801B420C(Primitive* prim, Entity* arg1) {
#ifdef PLATFORM_PSYZ
    Primitive* prim0 = prim;
#endif
    u16 index;
    s16 x0;
    s16 x1, y1;
    ShopItem* shopItem;
    s16* condition;
    u16 stats[14];
    u16 equipment[7];
    s16 maxDigits;
    s32 i, j;
    s16 itemId;
    s16 number;
    u16* ptr;
    Primitive* primA;
    Primitive* primB;
    s16 y0;

    for (i = 0; i < 11; i++) {
        prim = prim->next;
    }
#ifdef PLATFORM_PSYZ
    // the hand mark blanks (prim 12: the DEF label), then the gold label in
    // the font of the moment
    for (i = 0; i < 4; i++) {
        prim->drawMode = DRAW_DEFAULT;
        prim = prim->next;
    }
    prim = func_us_801B3FB4(prim, D_us_80181660 + 4, 4, 1);
#else
    for (i = 0; i < 8; i++) {
        prim->drawMode = DRAW_DEFAULT;
        prim = prim->next;
    }
#endif
#ifdef PLATFORM_PSYZ
    primA = prim;
    prim = func_us_801B3EC8(prim, g_Status.gold, 8);
    ShopGold(primA);
#else
    prim = func_us_801B3EC8(prim, g_Status.gold, 8);
#endif
    index = arg1->ext.et_801B6F30.unk80 + arg1->ext.et_801B6F30.unk82;
#if TARGET == TARGET_PSP
    condition = 0;
    if (arg1->params) {
        shopItem = &D_us_801814D8[index];
        condition = D_psp_092A4A88;
        primA = prim;
        ptr = D_psp_092A4A78;
        prim = func_us_801B3FB4(prim, D_us_80181674[0], 8, 1);
        primB = prim;
        x0 = 0x28;
        y0 = 0x10;
        prim = func_us_801B3EC8(prim, D_us_801D425C[index], 2);
    } else {
        shopItem = &D_us_801D4364[index];
        primA = prim;
        if (shopItem->category < INVENTORY_RELIC) {
            ptr = D_psp_092A4A78;
            prim = func_us_801B3FB4(prim, D_us_80181674[0], 12, 1);
            condition = D_psp_092A4A88;
            primB = prim;
            x0 = 0x28;
            y0 = 0x10;
            prim = func_us_801B3EC8(prim, 99 - D_us_801D425C[index], 2);
        } else {
            ptr = D_psp_092A4AA0;
            if (D_us_801D425C[index] != 0) {
                prim = func_us_801B3FB4(prim, D_us_80181674[2], 12, 1);
            } else {
                prim = func_us_801B3FB4(prim, D_us_80181674[1], 12, 1);
            }
        }
    }
    x1 = *ptr++;
    y1 = *ptr++;
    for (i = 0; i < 12; i++) {
        primA->x0 = x1 + 0xBA + i * 8;
        primA->y0 = y1 + 0xA0;
        primA = primA->next;
    }
    if (condition) {
        for (i = 0; i < 2; i++) {
            primB->x0 = x0 + 0xBA + i * 8;
            primB->y0 = y0 + 0xA0;
            primB = primB->next;
        }
    }
#else
    primA = prim;
    for (i = 0; i < 11; i++) {
        primA->drawMode = DRAW_HIDE;
        primA = primA->next;
    }
    if (arg1->params) {
        shopItem = &D_us_801814D8[index];
        prim =
            func_us_801B3EC8(func_us_801B4194(prim), D_us_801D425C[index], 2);
    } else {
        shopItem = &D_us_801D4364[index];
        if (shopItem->category < INVENTORY_RELIC) {
            prim = func_us_801B3EC8(
                func_us_801B4194(prim), 99 - D_us_801D425C[index], 2);
        } else {
#ifdef PLATFORM_PSYZ
            // on the label column: «Не отримано» / «Отримано» under uk
            // (an empty tab: nothing)
            j = D_us_801D425C[index] != 0;
            const char* w =
                ShopWord(j ? SHOP_W_NOT_HAVE : SHOP_W_HAVE, 0, 0);
            if (!SHOP_EMPTY(arg1->params)) {
                prim = func_us_801B1064(prim, SHOP_L, ShopRowY[R_NUM],
                                        w ? w : D_us_80181674[j ? 2 : 1],
                                        0x196);
            }
#else
            if (D_us_801D425C[index] != 0) {
                prim =
                    func_us_801B1064(prim, 0x9A, 0xB0, D_us_80181674[2], 0x196);
            } else {
                prim =
                    func_us_801B1064(prim, 0xB6, 0xB0, D_us_80181674[1], 0x196);
            }
#endif
        }
    }
    prim = primA;
#endif
    func_us_801B4010(equipment);
    func_us_801B40F0(stats);
    itemId = shopItem->itemId;
    switch (shopItem->category) {
    case INVENTORY_HAND:
        g_Status.equipment[LEFT_HAND_SLOT] = itemId;
        g_Status.equipment[RIGHT_HAND_SLOT] = itemId;
        break;
    case INVENTORY_HEAD:
        g_Status.equipment[HEAD_SLOT] = itemId;
        break;
    case INVENTORY_BODY:
        g_Status.equipment[ARMOR_SLOT] = itemId;
        break;
    case INVENTORY_CAPE:
        g_Status.equipment[CAPE_SLOT] = itemId;
        break;
    case INVENTORY_ACCESSORY:
        g_Status.equipment[ACCESSORY_1_SLOT] = itemId;
        g_api.MakeAll();
        func_us_801B40F0(stats + 1);
        func_us_801B4080(equipment);
        g_Status.equipment[ACCESSORY_2_SLOT] = itemId;
        g_api.MakeAll();
        i = 3;
        ptr = stats + 1;
        maxDigits = *ptr - g_Status.attackHands[0];
        ptr += 4;
        maxDigits += *ptr - g_Status.defenseEquip;
        if (maxDigits < 0) {
            i++;
        } else if (maxDigits == 0) {
            ptr += 2;
            maxDigits = *ptr - (g_Status.statsBase[0] + g_Status.statsEquip[0]);
            ptr += 2;
            maxDigits +=
                *ptr - (g_Status.statsBase[1] + g_Status.statsEquip[1]);
            ptr += 2;
            maxDigits +=
                *ptr - (g_Status.statsBase[2] + g_Status.statsEquip[2]);
            ptr += 2;
            maxDigits +=
                *ptr - (g_Status.statsBase[3] + g_Status.statsEquip[3]);
            if (maxDigits < 0) {
                i++;
            }
        }
        func_us_801B4080(equipment);
        (g_Status.equipment + 2)[i] = itemId;
        break;
    case INVENTORY_RELIC:
        break;
    }
    g_api.MakeAll();
    func_us_801B40F0(stats + 1);
    func_us_801B4080(equipment);
    g_api.MakeAll();
    ptr = stats;
    for (i = 0; i < 3; i++) {
#if TARGET == TARGET_PSP
        primA = prim;
        for (j = 0; j < 7; j++) {
            prim->x0 = D_psp_092A49B8[j * 2 + (i * 7) * 2] + 0xBA;
            prim->y0 = D_psp_092A49B8[j * 2 + (i * 7) * 2 + 1] + 0xA0;
            prim = prim->next;
        }
        prim = primA;
#endif
        maxDigits = *ptr++;
        prim = func_us_801B3EC8(prim, maxDigits, 3);
#ifdef PLATFORM_PSYZ
        if (!arg1->params) {
            prim = ShopDelta(prim, *ptr - maxDigits, 3);
            ptr++;
        } else
#else
        if (!arg1->params) {
            maxDigits -= *ptr;
            if (maxDigits) {
                if (maxDigits > 0) {
                    prim->u0 = 0x28;
                } else {
                    prim->u0 = 0x18;
                }
            } else {
                prim->u0 = 0x20;
            }
            prim->v0 = 0x70;
            prim->drawMode = DRAW_DEFAULT;
            prim = prim->next;
            prim = func_us_801B3EC8(prim, *ptr++, 3);
        } else
#endif
        {
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
// sell mode: skip the "after" value too, as PSP does (PSX shows ATT twice)
#if TARGET == TARGET_PSP || defined(PLATFORM_PSYZ)
            ptr++;
#endif
        }
    }
    if (!arg1->params) {
        for (i = 0; i < 4; i++) {
            maxDigits = *ptr++;
            number = *ptr++;
#if TARGET == TARGET_PSP
            primA = prim;
            for (j = 0; j < 6; j++) {
                prim->x2 = prim->x0 =
                    D_psp_092A4A10[j * 2 + (i * 6) * 2] + 0xBA;
                prim->y1 = prim->y0 =
                    D_psp_092A4A10[j * 2 + (i * 6) * 2 + 1] + 0xA0;
                prim->x3 = prim->x1 = prim->x0 + 8;
                prim->y3 = prim->y2 = prim->y0 + 8;
                prim->v1 = prim->u1 = 8;
                prim->type = PRIM_SPRT;
                prim->clut = PAL_UNK_196;
                prim->tpage = 0x1E;
                prim->priority = 0x11;
                prim = prim->next;
            }
            prim = primA;
#endif
#ifdef PLATFORM_PSYZ
            if (true) { // every stat row, like the ATT/DEF rows
                // the names in full: ShopResults
                for (j = 0; j < 3; j++) {
                    prim->drawMode = DRAW_HIDE;
                    prim = prim->next;
                }
                prim = ShopDelta(prim, number - maxDigits, 2);
#else
            if (maxDigits != number) {
                prim = func_us_801B3FB4(prim, &D_us_80181668[i * 3], 3, 1);
                if (maxDigits > number) {
                    number = maxDigits - number;
                    maxDigits = 2;
                    if (number / 10 == 0) {
                        prim->drawMode = DRAW_HIDE;
                        prim = prim->next;
                        maxDigits = 1;
                    }
                    prim->u0 = 0x68;
                } else {
                    number -= maxDigits;
                    maxDigits = 2;
                    if (number / 10 == 0) {
                        prim->drawMode = DRAW_HIDE;
                        prim = prim->next;
                        maxDigits = 1;
                    }
                    prim->u0 = 0x58;
                }
                prim->v0 = 0;
                prim->drawMode = DRAW_DEFAULT;
                prim = prim->next;
                prim = func_us_801B3EC8(prim, number, maxDigits);
#endif
            } else {
                for (j = 0; j < 6; j++) {
                    prim->drawMode = DRAW_HIDE;
                    prim = prim->next;
                }
            }
            if (prim == NULL) {
                break;
            }
        }
    }
    while (prim != NULL) {
        prim->drawMode = DRAW_HIDE;
        prim = prim->next;
    }
#ifdef PLATFORM_PSYZ
    ShopLabels(prim0);
    ShopResults(prim0, stats, arg1->params);
#endif
}

void func_us_801B4830(Entity* self) {
    Primitive* prim;
    s32 primIndex;
    s32 i;
    s32 j;
    s32 count;
    u16* var_s4;
    const char* name;
    Entity* tempEntity;
    u8* unused;
#ifdef PLATFORM_PSYZ
    Primitive* prim2;
#endif

    tempEntity = self - 1;
#ifdef PLATFORM_PSYZ
    // The hand marks of the compare window in the port's button set, the
    // live mapping: centred on the two 8x8 cells of each hand label (prims
    // 11, 12 and 13, 14), 2 rows up (a mark is 11 high). The hand rows are
    // 12 apart (ShopRowY), so the marks do not touch.
    if (self->flags & FLAG_HAS_PRIMS) {
        prim = &g_PrimBuf[self->primIndex];
        for (i = 0; i < 11 && prim; i++) {
            prim = prim->next;
        }
        for (i = 0; i < 2 && prim && prim->next; i++) {
            if (!(prim->drawMode & DRAW_HIDE)) {
                j = g_Settings.buttonConfig[i];
                PortMenu_Mark(prim->x0 + SHOP_CMP_D +
                                  (16 - Buttons_Width(j)) / 2,
                              prim->y0 - 2, j);
            }
            prim = prim->next->next;
        }
    }
    // 4:3, uk: the menu's collapsed label (x 6..74: prims 1..6 of
    // func_us_801B15C0, 2 entities before, it creates this one) lies on the
    // «Атака» row (x 44..84) of this 232 px window. It hides while the
    // window shows (steps 3..8), every frame (func_us_801B1200 shows its
    // lines again).
    {
        static s32 label_hid;
        Entity* menu = self - 2;
        s32 hide = !WIDE_X && g_Lang && self->step >= 3 && self->step <= 8;

        if ((hide || label_hid) && (menu->flags & FLAG_HAS_PRIMS)) {
            prim = g_PrimBuf[menu->primIndex].next;
            for (i = 0; i < 6 && prim; i++) {
                if (hide) {
                    prim->drawMode |= DRAW_HIDE;
                } else {
                    prim->drawMode &= ~DRAW_HIDE;
                }
                prim = prim->next;
            }
        }
        label_hid = hide;
    }
#endif
    switch (self->step) {
    case 0:
#if TARGET == TARGET_PSP
        primIndex = g_api.AllocPrimitives(PRIM_SPRT, 0x84);
#elif defined(PLATFORM_PSYZ)
        primIndex = g_api.AllocPrimitives(PRIM_SPRT, 0x53 + SHOP_CMP_RES);
#else
        primIndex = g_api.AllocPrimitives(PRIM_SPRT, 0x53);
#endif
        if (primIndex != -1) {
            InitializeEntity(g_EInitCommon);
            i = 0;
            self->flags |= FLAG_HAS_PRIMS;
            self->primIndex = primIndex;
            prim = &g_PrimBuf[primIndex];
            count = 0x49;
            j = 0;
            while (prim != NULL) {
                if (i < 6) {
                    prim->type = PRIM_LINE_G2;
                    prim->r0 = prim->r1 = 0x80;
                    prim->g0 = prim->g1 = 0x80;
                    prim->b0 = prim->b1 = 0x80;
                    prim->priority = SHOP_OT(0xC0);
                    prim->drawMode = DRAW_HIDE;
                } else if (i < 8) {
                    prim->type = PRIM_G4;
                    prim->x0 = prim->x1 = prim->x2 = prim->x3 = 0xBA;
#ifdef PLATFORM_PSYZ
                    prim->x0 = prim->x1 = prim->x2 = prim->x3 =
                        SHOP_CMP_C + SHOP_CMP_D;
#endif
                    prim->y0 = prim->y1 = 0x76;
                    prim->y2 = prim->y3 = 0xCA;
#ifdef PLATFORM_PSYZ
                    prim->y0 = prim->y1 = SHOP_CMP_Y0 - 3;
                    prim->y2 = prim->y3 = SHOP_CMP_Y1 + SHOP_CMP_B;
#endif
                    prim->priority = SHOP_OT(0xBF);
                    prim->drawMode = DRAW_HIDE;
                } else if (i < 10) {
                    prim->type = PRIM_GT4;
#if TARGET == TARGET_PSP
                    prim->tpage = 0x110;
#else
                    prim->tpage = 0x114;
#endif
                    prim->u0 = prim->u2 = (i - 9) * 0x3A + 0xBA;
                    prim->u1 = prim->u3 = prim->u0 + 0x3A;
                    prim->v0 = prim->v1 = 0x7E;
                    prim->v2 = prim->v3 = prim->v0 + 0x44;
                    prim->x0 = prim->x1 = prim->x2 = prim->x3 = 0xBA;
#ifdef PLATFORM_PSYZ
                    prim->u0 = prim->u2 = (i - 9) * SHOP_CMP_HW + SHOP_CMP_C;
                    prim->u1 = prim->u3 = prim->u0 + SHOP_CMP_HW;
                    prim->x0 = prim->x1 = prim->x2 = prim->x3 =
                        SHOP_CMP_C + SHOP_CMP_D;
#endif
                    prim->y0 = prim->y1 = 0x7E;
                    prim->y2 = prim->y3 = 0xC2;
#ifdef PLATFORM_PSYZ
                    prim->v0 = prim->v1 = SHOP_CMP_Y0;
                    prim->v2 = prim->v3 = SHOP_CMP_Y1;
                    prim->y0 = prim->y1 = SHOP_CMP_Y0;
                    prim->y2 = prim->y3 = SHOP_CMP_Y1;
#endif
                    prim->priority = SHOP_OT(0xC0);
                    prim->drawMode = DRAW_HIDE;
                } else if (i == 10) {
#if TARGET == TARGET_PSP
                    func_us_801B11A0(0x50, 0x100, 0x24, 0x20);
                    prim->clut = PAL_UNK_1A1;
                    prim->tpage = 0x10;
                    prim->u0 = 0x50;
#else
                    func_us_801B11A0(0x60, 0x100, 0x24, 0x20);
                    prim->clut = PAL_UNK_1A1;
                    prim->tpage = 0x10;
                    prim->u0 = 0x60;
#endif
                    prim->v0 = 0;
                    prim->u1 = 0x24;
                    prim->v1 = 0x20;
                    prim->x0 = 0x80;
#ifdef PLATFORM_PSYZ
                    // 64 texels: «Захист» is 48 (8 in from the edge)
                    func_us_801B11A0(0x60, 0x100, 0x40, 0x20);
                    prim->u1 = 0x40;
                    prim->x0 = SHOP_L - 8;
#endif
                    prim->y0 = 0x7E;
                    prim->priority = 0x11;
                    prim->drawMode = DRAW_HIDE;
                    var_s4 = D_us_80181530;
                } else if (i < 15) {
                    if (i == 11) {
                        D_us_80181660[0] =
                            D_us_80181650[g_Settings.buttonConfig[0]];
                        D_us_80181660[1] =
                            D_us_80181658[g_Settings.buttonConfig[0]];
                        D_us_80181660[2] =
                            D_us_80181650[g_Settings.buttonConfig[1]];
                        D_us_80181660[3] =
                            D_us_80181658[g_Settings.buttonConfig[1]];
#ifdef PLATFORM_PSYZ
                        // the port draws the marks (below)
                        D_us_80181660[0] = D_us_80181660[1] = CH(' ');
                        D_us_80181660[2] = D_us_80181660[3] = CH(' ');
#endif
#ifdef PLATFORM_PSYZ
                        // uk: «Золото», its last 2 cells in prims 19, 20
                        // (ShopGold)
                        name = ShopWord(SHOP_W_GOLD, 6, 0);
                        if (name) {
                            D_us_80181660[4] = name[0];
                            D_us_80181660[5] = name[1];
                            D_us_80181660[6] = name[2];
                            D_us_80181660[7] = name[3];
                        } else if (D_us_80181660[5] <= CH('Z')) {
                            // en: sentence case like the Number label
                            D_us_80181660[5] += CH('a') - CH('A');
                            D_us_80181660[6] += CH('a') - CH('A');
                            D_us_80181660[7] += CH('a') - CH('A');
                        }
#endif
                        func_us_801B3FB4(prim, D_us_80181660, 8, 0);
                    }
#ifdef PLATFORM_PSYZ
                    ShopCmpPlace(prim, j);
                    var_s4 += 2;
#else
                    prim->x0 = *var_s4++ + 0xBA;
                    prim->y0 = *var_s4++ + 0xA0;
#endif
                    j++;
                    if (g_Settings.buttonConfig[(i - 11) / 2] < 4) {
                        if ((i - 11) & 1) {
                            prim->x0 -= 4;
                        }
                    }
                    prim->clut = PAL_UNK_196;
                    prim->tpage = 0x1E;
                    prim->u1 = 8;
                    prim->v1 = 8;
                    prim->priority = 0x11;
                    prim->drawMode = DRAW_HIDE;
                } else {
#ifdef PLATFORM_PSYZ
                    ShopCmpPlace(prim, j);
                    if (j < SHOP_CMP_N) {
                        var_s4 += 2;
                    }
#else
                    prim->x0 = *var_s4++ + 0xBA;
                    prim->y0 = *var_s4++ + 0xA0;
#endif
                    j++;
                    prim->clut = PAL_UNK_196;
                    prim->tpage = 0x1E;
                    prim->u1 = 8;
                    prim->v1 = 8;
                    prim->priority = 0x11;
                    prim->drawMode = DRAW_HIDE;
                }
                prim = prim->next;
                i++;
#if TARGET == TARGET_PSP
                if (j >= count) {
                    break;
                }
#endif
            }
#if TARGET == TARGET_PSP
            while (prim != NULL) {
                prim->drawMode = DRAW_HIDE;
                prim = prim->next;
            }
#endif
#ifdef PLATFORM_PSYZ
            // the label texture in two: ATT (rows 0..15) on the first hand
            // row, DEF (rows 16..31) in prim 12, a blank mark cell, on its
            // row; the words are 4 rows down in their halves
            prim = &g_PrimBuf[primIndex];
            for (i = 0; i < 10; i++) {
                prim = prim->next;
            }
            prim->v1 = 0x10;
            prim->y0 = ShopRowY[R_H1] - 4;
            prim2 = prim->next->next;
            prim2->clut = prim->clut;
            prim2->tpage = prim->tpage;
            prim2->u0 = prim->u0;
            prim2->v0 = 0x10;
            prim2->u1 = prim->u1;
            prim2->v1 = 0x10;
            prim2->x0 = prim->x0;
            prim2->y0 = ShopRowY[R_DEF] - 4;
#endif
        }
        break;

    case 1:
        if (!self->step_s) {
            unused = g_Pix[0];
            for (i = 0; i < 2; i++) {
                name = D_us_80181528[i];
#ifdef PLATFORM_PSYZ
                // PORT 0, 1: Атака, Захист; en ATK, DEF
                name = g_Lang ? ShopTexWord(i, name, 0) : i ? "DEF" : "ATK";
#endif
#if TARGET == TARGET_PSP
                func_us_801B0FBC(name, 0x17, 0x104 + i * 16);
#else
                func_us_801B0FBC(name, 0x1A, 0x104 + i * 16);
#endif
            }
            self->step_s++;
        } else if (g_CutsceneFlags & 0x400) {
            SetStep(2);
            self->ext.et_801B6F30.unk7C = 0x10;
        }
        break;

    case 2:
        if (!--self->ext.et_801B6F30.unk7C) {
            prim = &g_PrimBuf[self->primIndex];
            func_us_801B420C(prim, tempEntity);
            for (i = 0; i < 10; i++) {
                prim = prim->next;
            }
            for (i = 0; i < 7; i++) {
                prim->drawMode = DRAW_DEFAULT;
                prim = prim->next;
            }
#ifdef PLATFORM_PSYZ
            ShopLabels(&g_PrimBuf[self->primIndex]);
#endif
            SetStep(3);
            self->ext.et_801B6F30.unk7C = 0;
            self->ext.et_801B6F30.unk7E = 0;
        }
        break;

    case 3:
        self->ext.et_801B6F30.unk7C++;
        self->ext.et_801B6F30.unk7E += 0x40;
        prim = &g_PrimBuf[self->primIndex];
        func_us_801B245C(prim, self->ext.et_801B6F30.unk7E,
                         self->ext.et_801B6F30.unk7C * 2, SHOP_CMP_W, 0x18,
                         0x32, 1);
        if (self->ext.et_801B6F30.unk7C == 0x10) {
            SetStep(4);
        }
        break;

    case 4:
        prim = &g_PrimBuf[self->primIndex];
        func_us_801B420C(prim, tempEntity);
        if ((g_CutsceneFlags & 0x400) == 0) {
            self->ext.et_801B6F30.unk7E = 0x400;
            self->ext.et_801B6F30.unk7C = 0x10;
            SetStep(8);
        }
        break;

    case 8:
        self->ext.et_801B6F30.unk7C--;
        self->ext.et_801B6F30.unk7E -= 0x40;
        prim = &g_PrimBuf[self->primIndex];
        func_us_801B245C(prim, self->ext.et_801B6F30.unk7E,
                         self->ext.et_801B6F30.unk7C * 2, SHOP_CMP_W, 0x18,
                         0x32, 1);
        if (!self->ext.et_801B6F30.unk7C) {
            for (i = 0; i < 10; i++) {
                prim = prim->next;
            }
            while (prim != NULL) {
                prim->drawMode = DRAW_HIDE;
                prim = prim->next;
            }
            SetStep(9);
        }
        break;

    case 9:
        DestroyEntity(self);
        return;
    }
}

#if TARGET == TARGET_PSP
extern const char** D_us_8018168C;
#else
static const char* D_us_8018168C[] = {
    "Basic map of Dracula’s castle", "Contains ””Dark Metamorphosis””",
    "Contains ””Summon Spirit””",    "Contains ””Hellfire””",
    "Contains ””Tetra Spirits””",    "Contains ””Soul Steal””"};
#endif

#ifdef PLATFORM_PSYZ
// The description line, in the 12x16 text of the BIOS font (en) or the menu
// font's cells (uk, es; ASCII letters, else Shift-JIS through Lang_SjisCell),
// drawn into a texel line of two strips: from texel 8 of the bar's texture
// (VRAM 0, 0x180: 240 texels, 22 rows, prim 4), going on in a second strip
// of SHOP_DESC_W2 texels at SHOP_DESC_V2 (prim 7, right of prim 4 on the
// wider bar). A line wider than the bar (SHOP_DESC_CLIP) scrolls like a
// Pocket name (Wide_MarqueeOff): the line is drawn again at each offset.
#define SHOP_DESC_V2 0x198
#define SHOP_DESC_W2 0x80
#define SHOP_DESC_ROW 6 // the cell's first row in the 22 of the bar
#define SHOP_DESC_X0 8  // the left margin (texels)
#define SHOP_DESC_BUF (0xF0 + SHOP_DESC_W2)
#define SHOP_DESC_CLIP MIN(0xF0 + 2 * SHOP_DESC_W - SHOP_DESC_X0, SHOP_DESC_BUF)

static u8 shopLine[22][SHOP_DESC_BUF / 2];
static const char* shopDesc; // the line on the bar
static s32 shopDescOff;      // the offset drawn now, -1: none yet
static s32 shopDescOver;     // texels the line reaches past the bar
static u32 shopDescT;        // frames since the line was set

static void ShopDescPix(s32 x, s32 y, s32 nib, s32 clipR) {
    if (nib && x >= SHOP_DESC_X0 && x < clipR) {
        u8* p = &shopLine[y][x / 2];
        *p = (*p & ~(15 << (x & 1) * 4)) | nib << (x & 1) * 4;
    }
}

// The BIOS glyph of ch as the stock func_us_801B0C40 sets it: copied (the
// stock shifts the font's own copy), left blank columns cut. Returns the
// advance in bytes (2 texels).
static s32 ShopDescBios(s32 ch, u8 g[16 * 6], s32 space) {
    const u8* src = (const u8*)g_api.func_80106A28(ch, 1);
    s32 i, j, w = 0, cut;

    for (i = 0; i < 16 * 6; i++) {
        g[i] = src[i];
    }
    for (cut = 0; ch != 0x8140 && cut < 6; cut++) {
        for (i = 0; i < 16 && !g[i * 6]; i++) {
        }
        if (i != 16) {
            break;
        }
        for (i = 0; i < 16; i++) {
            for (j = 0; j < 5; j++) {
                g[i * 6 + j] = g[i * 6 + j + 1];
            }
            g[i * 6 + 5] = 0;
        }
    }
    for (i = 0; i < 16; i++) {
        for (j = 0; j < 6; j++) {
            if (g[i * 6 + j] && w < j) {
                w = j;
            }
        }
    }
    for (i = 0; i < 16 && !(g[w + i * 6] & 0xF0); i++) {
    }
    w += i != 16;
    w += w < 6;
    return w + space;
}

// Draws str from texel SHOP_DESC_X0 - off, only texels SHOP_DESC_X0 ..
// clipR - 1 (write 0: only measures). Returns the texel after the last cell.
static s32 ShopDescDraw(const char* str, s32 off, s32 clipR, s32 write) {
    static s32 ink;
    u8 rows[44], g[16 * 6];
    s32 menu = LANG_MENU_FONT_ON();
    s32 x = SHOP_DESC_X0 - off, y, i, c, ch, space;

    if (menu && !ink) {
        const u8* b = (const u8*)g_api.func_80106A28(0x815C, 1);
        for (i = 0; i < 16 * 6; i++) {
            ink = MAX(ink, MAX(b[i] & 15, b[i] >> 4));
        }
        ink = ink ? ink : 15;
    }
    while ((u8)*str >= 8) {
        ch = (u8)*str++;
        if (ch == '@') {
            break;
        }
        space = 0;
        if (ch == ' ') {
            space = 2;
        }
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              ch == ' ')) {
            if (!str[0]) {
                break;
            }
            ch = ch << 8 | (u8)*str++;
            if (ch == 0x8168 && str[0] && str[1]) {
                str += 2; // the stock ”” pair is one mark
            }
            space = ch == 0x8140 ? 2 : 0;
        }
        if (menu) {
            c = Lang_SjisCell(ch);
            if (write && c > 0) {
                Lang_MenuCellRows(c, rows);
                for (y = 0; y < 11; y++) {
                    for (i = 0; i < 8; i++) {
                        ShopDescPix(x + i, SHOP_DESC_ROW + y,
                                    (rows[y * 4 + i / 2] >> (i & 1) * 4 & 15)
                                        ? ink
                                        : 0,
                                    clipR);
                    }
                }
            }
            x += 8;
            continue;
        }
        if (ch >= 'a' && ch <= 'z') {
            ch += 0x8220;
        } else if (ch >= 'A' && ch <= 'Z') {
            ch += 0x821F;
        } else if (ch == ' ') {
            ch = 0x8140;
        }
        c = ShopDescBios(ch, g, space);
        if (write) {
            for (y = 0; y < 16; y++) {
                for (i = 0; i < 12; i++) {
                    ShopDescPix(x + i, 4 + y, g[y * 6 + i / 2] >> (i & 1) * 4 & 15,
                                clipR);
                }
            }
        }
        x += c * 2;
    }
    return x;
}

static void ShopDescUpload(s32 off) {
    static u8 a[22][0xF0 / 2], b[22][SHOP_DESC_W2 / 2];
    RECT r;
    s32 y, i;

    for (y = 0; y < 22; y++) {
        for (i = 0; i < LEN(shopLine[0]); i++) {
            shopLine[y][i] = 0;
        }
    }
    ShopDescDraw(shopDesc, off, SHOP_DESC_CLIP, 1);
    for (y = 0; y < 22; y++) {
        for (i = 0; i < LEN(a[0]); i++) {
            a[y][i] = shopLine[y][i];
        }
        for (i = 0; i < LEN(b[0]); i++) {
            b[y][i] = shopLine[y][LEN(a[0]) + i];
        }
    }
    setRECT(&r, 0, 0x180, 0xF0 / 4, 22);
    LoadImage(&r, (u_long*)a);
    setRECT(&r, 0, SHOP_DESC_V2, SHOP_DESC_W2 / 4, 22);
    LoadImage(&r, (u_long*)b);
    shopDescOff = off;
}

static void ShopDescLine(const char* str) {
    s32 over = ShopDescDraw(str, 0, SHOP_DESC_CLIP, 0) - SHOP_DESC_CLIP;

    shopDesc = str;
    shopDescT = 0;
    shopDescOver = over <= 0 ? 0 : over < 8 ? 8 : over;
    ShopDescUpload(0);
}

// each frame of the open bar: a line wider than the bar scrolls
static void ShopDescTick(void) {
    s32 off;

    if (shopDesc && shopDescOver) {
        off = Wide_MarqueeOff(shopDescOver, shopDescT++);
        if (off != shopDescOff) {
            ShopDescUpload(off);
        }
    }
}

// prim 7 (the second strip) right of prim 4 (the first), at its scale
static void ShopDescB(Primitive* prim) {
    Primitive* b;
    s32 i;

    for (i = 0; i < 4; i++) {
        prim = prim->next;
    }
    b = prim->next->next->next;
    b->x0 = prim->x1;
    b->x2 = prim->x3;
    b->x1 = prim->x1 + (prim->x1 - prim->x0) * SHOP_DESC_W2 / 0xF0;
    b->x3 = prim->x3 + (prim->x3 - prim->x2) * SHOP_DESC_W2 / 0xF0;
    b->y0 = prim->y0;
    b->y1 = prim->y1;
    b->y2 = prim->y2;
    b->y3 = prim->y3;
    b->drawMode = prim->drawMode;
}
#endif

void func_us_801B4ED4(s16 index, u16 arg1) {
    const char* desc;
    u16 itemId;
    ShopItem* shopItem;
    unsigned char* unused;

#ifdef PLATFORM_PSYZ
    if (SHOP_EMPTY(arg1)) { // an empty tab: a blank bar, no icon
        ShopDescLine("");
        return;
    }
#endif
    if (arg1) {
        shopItem = &D_us_801814D8[index];
    } else {
        shopItem = &D_us_801D4364[index];
    }
    itemId = shopItem->itemId;
    switch (shopItem->category) {
    case INVENTORY_HAND:
        desc = g_api.equipDefs[itemId].description;
        g_api.LoadEquipIcon(g_api.equipDefs[itemId].icon,
                            g_api.equipDefs[itemId].iconPalette, 0x1F);
        break;
    case INVENTORY_HEAD:
    case INVENTORY_BODY:
    case INVENTORY_CAPE:
    case INVENTORY_ACCESSORY:
        desc = g_api.accessoryDefs[itemId].description;
        g_api.LoadEquipIcon(g_api.accessoryDefs[itemId].icon,
                            g_api.accessoryDefs[itemId].iconPalette, 0x1F);
        break;
    case INVENTORY_RELIC:
        itemId = D_us_801814D4[itemId];
        desc = g_api.relicDefs[itemId].desc;
        g_api.LoadEquipIcon(g_api.relicDefs[itemId].icon,
                            g_api.relicDefs[itemId].iconPalette, 0x1F);
        break;
    case INVENTORY_DOCUMENT:
        desc = LANG_SJIS(D_us_8018168C[itemId]);
        if (itemId) {
            itemId = 0x112;
        } else {
            itemId = 0x111;
        }
        g_api.LoadEquipIcon(itemId, 0x118, 0x1F);
        break;
    default:
        desc = *D_us_80181528;
        break;
    }
    unused = &g_Pix[0][0x1000];
    itemId = 2;
#ifdef PLATFORM_PSYZ
    ShopDescLine(desc);
    return;
#endif
    func_us_801B0C40(&g_Pix[0][0x800], desc, 2, 0x184, 0x7E);
}

void func_us_801B5068(Entity* self) {
    Primitive* prim;
    Primitive* otherPrim;
    s32 primIndex;
    s32 i;
    s16 offset;
    Entity* tempEntity;

    tempEntity = self - 2;
#if TARGET == TARGET_PSP
    func_psp_09264E08();
#endif
    switch (self->step) {
    case 0:
#ifdef PLATFORM_PSYZ
        primIndex = g_api.AllocPrimitives(PRIM_GT4, 8); // 7: ShopDescB
#else
        primIndex = g_api.AllocPrimitives(PRIM_GT4, 7);
#endif
        if (primIndex != -1) {
            InitializeEntity(g_EInitCommon);
            i = 0;
            self->flags |= FLAG_HAS_PRIMS;
            self->primIndex = primIndex;
            prim = &g_PrimBuf[primIndex];
            for (; prim != NULL; i++) {
                if (i < 4) {
                    prim->type = PRIM_LINE_G2;
                    prim->r0 = prim->r1 = 0x80;
                    prim->g0 = prim->g1 = 0x80;
                    prim->b0 = prim->b1 = 0x80;
                    prim->priority = SHOP_OT(0xBE);
                    prim->drawMode = DRAW_HIDE;
                } else if (i == 4) {
                    func_us_801B11A0(0, 0x180, 0xF0, 0x16);
                    prim->clut = PAL_UNK_1A1;
                    prim->tpage = 0x10;
                    prim->u0 = prim->u2 = 0;
                    prim->u1 = prim->u3 = 0xF0;
                    prim->v0 = prim->v1 = 0x80;
                    prim->v2 = prim->v3 = 0x96;
#ifdef PLATFORM_PSYZ
                    prim->v0 = prim->v1 = 0x80 + SHOP_DESC_V;
                    prim->v2 = prim->v3 = prim->v0 + SHOP_DESC_H * 2;
#endif
                    prim->priority = SHOP_OT(0xBE);
                    prim->drawMode = DRAW_HIDE;
                } else if (i == 5) {
                    prim->type = PRIM_G4;
                    prim->r0 = prim->r1 = prim->r2 = prim->r3 = 0;
                    prim->g0 = prim->g1 = 0x20;
                    prim->g2 = prim->g3 = 0x40;
                    prim->b0 = prim->b1 = 0;
                    prim->b2 = prim->b3 = 0;
                    prim->priority = SHOP_OT(0xBD);
                    prim->drawMode = DRAW_HIDE;
                } else if (i == 6) {
                    prim->tpage = 0x1A;
                    prim->clut = 0x1EF;
                    prim->x0 = prim->x2 = 0x49;
                    prim->x1 = prim->x3 = 0x57;
                    prim->y0 = prim->y1 = 0x96;
                    prim->y2 = prim->y3 = 0xA4;
                    prim->u0 = prim->u2 = 0x71;
                    prim->u1 = prim->u3 = prim->u0 + 0xE;
                    prim->v0 = prim->v1 = 0xB1;
                    prim->v2 = prim->v3 = prim->v0 + 0xE;
                    prim->priority = SHOP_OT(0xC0);
                    prim->drawMode = DRAW_HIDE;
#ifdef PLATFORM_PSYZ
                } else if (i == 7) { // ShopDescB
                    func_us_801B11A0(0, SHOP_DESC_V2, SHOP_DESC_W2, 0x16);
                    prim->clut = PAL_UNK_1A1;
                    prim->tpage = 0x10;
                    prim->u0 = prim->u2 = 0;
                    prim->u1 = prim->u3 = SHOP_DESC_W2;
                    prim->v0 = prim->v1 = (SHOP_DESC_V2 & 0xFF) + SHOP_DESC_V;
                    prim->v2 = prim->v3 = prim->v0 + SHOP_DESC_H * 2;
                    prim->priority = SHOP_OT(0xBE);
                    prim->drawMode = DRAW_HIDE;
#endif
                }
                prim = prim->next;
            }
        }
        break;

    case 1:
        if (!self->step_s) {
            self->ext.et_801B6F30.unk80 = 0;
            func_us_801B4ED4(0, tempEntity->params);
            self->step_s++;
        } else if (g_CutsceneFlags & 0x400) {
            SetStep(2);
            self->ext.et_801B6F30.unk7C = 0x18;
        }
        break;

    case 2:
        if (!--self->ext.et_801B6F30.unk7C) {
            SetStep(3);
            self->ext.et_801B6F30.unk7C = 0x10;
            self->ext.et_801B6F30.unk7E = 0;
        }
        break;

    case 3:
        self->ext.et_801B6F30.unk7C--;
        self->ext.et_801B6F30.unk7E += 0x40;
        prim = &g_PrimBuf[self->primIndex];
        otherPrim = prim;
        for (i = 0; i < 4; i++) {
            prim = prim->next;
        }
#if TARGET == TARGET_PSP
        i = 0;
        if (self->ext.et_801B6F30.unk7C == 0) {
            for (; i < 2; i++) {
                prim->x0 = prim->x2 = 8;
                prim->x1 = prim->x3 = prim->x0 + 0xF0;
                prim->y0 = prim->y1 = 0xC9;
                prim->y2 = prim->y3 = prim->y0 + 0x16;
                if (i) {
                    prim->drawMode =
                        DRAW_DITHERING | DRAW_TPAGE | DRAW_COLORS | DRAW_TRANSP;
                    func_us_801B1200(otherPrim, prim);
                } else {
                    prim->drawMode = DRAW_DEFAULT;
                }
                prim = prim->next;
            }
        } else {
            for (; i < 2; i++) {
                offset = (rcos(self->ext.et_801B6F30.unk7E) * 16) / 0x1000;
                prim->x0 = offset + 8;
                prim->x2 = 8 - offset;
                prim->x1 = 0xF8 - offset;
                prim->x3 = offset + 0xF8;
                offset = (rsin(self->ext.et_801B6F30.unk7E) * 11) / 0x1000;
                prim->y0 = prim->y1 = 0xD4 - offset;
                prim->y2 = prim->y3 = offset + 0xD4;
                if (i) {
                    prim->drawMode =
                        DRAW_DITHERING | DRAW_TPAGE | DRAW_COLORS | DRAW_TRANSP;
                    func_us_801B1200(otherPrim, prim);
                } else {
                    prim->drawMode = DRAW_DEFAULT;
                }
                prim = prim->next;
            }
        }
#else
        for (i = 0; i < 2; i++) {
            offset = (rcos(self->ext.et_801B6F30.unk7E) * 16) / 0x1000;
            prim->x0 = offset + 8;
            prim->x2 = 8 - offset;
            prim->x1 = 0xF8 - offset;
            prim->x3 = offset + 0xF8;
            SHOP_DESC_X(prim, i);
            offset = (rsin(self->ext.et_801B6F30.unk7E) * SHOP_DESC_H) / 0x1000;
            prim->y0 = prim->y1 = 0xD4 + SHOP_DESC_DY - offset;
            prim->y2 = prim->y3 = offset + 0xD4 + SHOP_DESC_DY;
            if (i) {
                prim->drawMode =
                    DRAW_DITHERING | DRAW_TPAGE | DRAW_COLORS | DRAW_TRANSP;
                func_us_801B1200(otherPrim, prim);
            } else {
                prim->drawMode = DRAW_DEFAULT;
            }
            prim = prim->next;
        }
#endif
#ifdef PLATFORM_PSYZ
        ShopDescB(otherPrim);
#endif
        if (!self->ext.et_801B6F30.unk7C) {
            SetStep(4);
        }
        break;

    case 4:
        prim = &g_PrimBuf[self->primIndex];
        for (i = 0; i < 6; i++) {
            prim = prim->next;
        }
        if (D_us_801D425C[self->ext.et_801B6F30.unk80]) {
            prim->drawMode = DRAW_DEFAULT;
        } else {
            prim->drawMode = DRAW_HIDE;
        }
#ifdef PLATFORM_PSYZ
        if (shopTabDirty && !tempEntity->params) { // another tab: reload
            shopTabDirty = 0;
            self->step_s = 1;
            prim->drawMode = DRAW_HIDE; // the icon of before
        }
#endif
        if (!self->step_s) {
            if (self->ext.et_801B6F30.unk80 !=
                (tempEntity->ext.et_801B6F30.unk80 +
                 tempEntity->ext.et_801B6F30.unk82)) {
                func_us_801B11A0(0, 0x180, 0xF0, 0x16);
                prim->drawMode = DRAW_HIDE;
                self->step_s = 1;
            }
        } else {
            self->ext.et_801B6F30.unk80 = tempEntity->ext.et_801B6F30.unk80 +
                                          tempEntity->ext.et_801B6F30.unk82;
            func_us_801B4ED4(self->ext.et_801B6F30.unk80, tempEntity->params);
            self->step_s = 0;
        }
#ifdef PLATFORM_PSYZ
        if (!self->step_s) {
            ShopDescTick();
        }
#endif
        if ((g_CutsceneFlags & 0x400) == 0) {
            prim->drawMode = DRAW_HIDE;
            SetStep(7);
            self->ext.et_801B6F30.unk7C = 0x10;
        }
        break;

    case 7:
        self->ext.et_801B6F30.unk7C--;
        self->ext.et_801B6F30.unk7E += 0x40;
        prim = &g_PrimBuf[self->primIndex];
        otherPrim = prim;
        for (i = 0; i < 4; i++) {
            prim = prim->next;
        }
        for (i = 0; i < 2; i++) {
            offset = (rcos(self->ext.et_801B6F30.unk7E) * 16) / 0x1000;
            prim->x0 = offset + 8;
            prim->x2 = 8 - offset;
            prim->x1 = 0xF8 - offset;
            prim->x3 = offset + 0xF8;
            SHOP_DESC_X(prim, i);
            offset = (rsin(self->ext.et_801B6F30.unk7E) * SHOP_DESC_H) / 0x1000;
            prim->y0 = prim->y1 = 0xD4 + SHOP_DESC_DY - offset;
            prim->y2 = prim->y3 = offset + 0xD4 + SHOP_DESC_DY;
            if (i) {
                prim->drawMode =
                    DRAW_DITHERING | DRAW_TPAGE | DRAW_COLORS | DRAW_TRANSP;
                func_us_801B1200(otherPrim, prim);
            } else {
                prim->drawMode = DRAW_DEFAULT;
            }
            prim = prim->next;
        }
#ifdef PLATFORM_PSYZ
        ShopDescB(otherPrim);
#endif
        if (!self->ext.et_801B6F30.unk7C) {
            func_us_801B11A0(0, 0x180, 0xF0, 0x16);
#ifdef PLATFORM_PSYZ
            func_us_801B11A0(0, SHOP_DESC_V2, SHOP_DESC_W2, 0x16);
#endif
            DestroyEntity(self);
        }
        break;
    }
}

#if TARGET == TARGET_PSP
extern char* D_us_801816A4;
extern const char** D_us_801816AC;
extern const char** D_us_801816B0;
#else
static char D_us_801816A4[] = {
    CH('S'), CH('O'), CH('L'), CH('D'), CH(' '), CH('O'), CH('U'), CH('T')};
static const char* D_us_801816AC[] = {_S("Jewel of Open")};
static const char* D_us_801816B0[] = {
    _S("Castle map"),     _S("Magic scroll 1"), _S("Magic scroll 2"),
    _S("Magic scroll 3"), _S("Magic scroll 4"), _S("Magic scroll 5")};
#endif

#ifdef PLATFORM_PSYZ
// the name a buy list row shows (func_us_801B56E4)
static const char* ShopItemName(const ShopItem* it) {
    const char* w;

    switch (it->category) {
    case INVENTORY_HAND:
        return g_api.equipDefs[it->itemId].name;
    case INVENTORY_RELIC:
        w = ShopWord(SHOP_W_JEWEL, 0, 0);
        return w ? w : D_us_801816AC[it->itemId];
    case INVENTORY_DOCUMENT:
        w = it->itemId ? ShopWord(SHOP_W_SCROLL, 0, it->itemId)
                       : ShopWord(SHOP_W_MAP, 0, 0);
        return w ? w : D_us_801816B0[it->itemId];
    default:
        return g_api.accessoryDefs[it->itemId].name;
    }
}

// a cell string's cells (FF 00 end; FF c is the one cell c)
static s32 ShopCells(const char* s) {
    s32 n = 0;

    for (; (u8)s[0] != 0xFF || s[1]; s++, n++) {
        if ((u8)s[0] == 0xFF) {
            s++;
        }
    }
    return n;
}

static const char* ShopTabName(s32 t) {
    static const char* en[] = {
        _S("Items"), _S("Weapons"), _S("Armor"), _S("Other")};
    const char* w = ShopWord(SHOP_W_TAB + t, 0, 0);

    return w ? w : en[t];
}

static const char* ShopSortName(s32 k) {
    static const char* en[] = {_S("Type"), _S("Name"), _S("Price"),
                               _S("Power"), _S("Owned")};
    const char* s = ShopWord(SHOP_W_SORT + k, 0, 0);

    return s ? s : en[k];
}

// the sort indicator: the key's name (no name if !label) and its arrow, ↑
// up or ↓ down (the stock 8x8 cells 0xE2, 0xE6: the serif atlas has none)
static const char* ShopSortLabel(s32 label) {
    static char buf[24];
    const char* s = ShopSortName(shopSort);
    s32 n = 0;

    while (label && n < 20 && ((u8)s[0] != 0xFF || s[1])) {
        if ((u8)*s == 0xFF) {
            buf[n++] = *s++;
        }
        buf[n++] = *s++;
    }
    buf[n++] = (char)(shopSortDown ? 0xE6 : 0xE2);
    buf[n++] = (char)0xFF;
    buf[n] = 0;
    return buf;
}

// The tab strip on the list window's first row (screen prims: the first
// SHOP_TOP_N of the drawer's after its 2 draw areas): the 4 tab names
// centred on the window, the tab shown in gold, the others white, a tab
// with no item grey; the L1 and R1 marks at the ends (16:9 only: 4:3 has no
// room), the sort key after them. An empty tab: its line in the middle of
// the rows instead of the key. Shown while the
// buy list is open (list steps 3, 4). Returns the drawer's first row prim.
// the sort hint's room: the Select mark (a disc 11 px, the PlayStation set's
// pill 15) and 2 px; 4 px and "R3" (the stick press has no mark)
#define SHOP_HINT_SEL 17
#define SHOP_HINT_R3 20
static Primitive* ShopTop(Entity* list, Primitive* prim) {
    static const char* none = _S("Nothing for sale here");
    static const char* r3 = _S("R3");
    Primitive* end = prim;
    Primitive* p;
    const char* s;
    const char* key = NULL;
    s32 i, w, x, gap, tabs = 0, kn = 0, kw, label = 1, mk = SHOP_G ? 21 : 0;

    for (i = 0; i < SHOP_TOP_N; i++) {
        end = end->next;
    }
    if (!list->params && (list->step == 3 || list->step == 4)) {
        // [L1] the tabs [R1] [the sort key] as one block centred on the
        // window (x 16..240, SHOP_G more each side), the key's room as wide
        // as its widest name (an empty tab keeps it): the strip never
        // moves. The key: the Select mark (the next key), the name, the
        // arrow, "R3" (the other direction). The gaps shrink to fit, then
        // the marks and the name drop (4:3: the arrow only).
        for (i = 0; i < SHOP_TABS; i++) {
            tabs += ShopCells(ShopTabName(i)) * 8;
        }
        for (i = 0; i < SORT_N; i++) {
            kn = MAX(kn, ShopCells(ShopSortName(i)) * 8);
        }
        for (gap = SHOP_G ? 12 : 8;;) {
            kw = gap + (label ? SHOP_HINT_SEL + kn + SHOP_HINT_R3 : 0) + 8;
            if (tabs + 3 * gap + 2 * mk + kw <= 224 + 2 * SHOP_G) {
                break;
            } else if (gap > 4) {
                gap -= 2;
            } else if (label) {
                label = 0;
                gap = SHOP_G ? 12 : 8;
            } else {
                break;
            }
        }
        key = SHOP_TAB_N ? ShopSortLabel(label) : NULL;
        w = tabs + 3 * gap;
        x = 0x80 - (w + 2 * mk + kw) / 2 + mk;
        if (SHOP_G) { // the marks' tops on the cells' tops
            PortMenu_Mark(x - 6 - 15, SHOP_TAB_Y - SHOP_FONT_DY - 2, 5);
            PortMenu_Mark(x + w + 6, SHOP_TAB_Y - SHOP_FONT_DY - 2, 6);
        }
        for (i = 0; i < SHOP_TABS; i++) {
            s = ShopTabName(i);
            p = prim;
            prim = func_us_801B1064(prim, x, SHOP_TAB_Y, s, 0x196);
            for (; p != prim; p = p->next) {
                ShopTint(p, i == shopTab   ? TINT_GOLD
                            : shopTabN[i] ? 0x808080
                                          : 0x404040);
            }
            x += ShopCells(s) * 8 + gap;
        }
        p = prim; // the key after R1, or the empty tab's line
        if (key && label) {
            x += mk;
            PortMenu_Mark(x, SHOP_TAB_Y - SHOP_FONT_DY - 2, 8); // Select
            x += SHOP_HINT_SEL;
            prim = func_us_801B1064(prim, x, SHOP_TAB_Y, key, 0x196);
            prim = func_us_801B1064(prim, x + ShopCells(key) * 8 + 4,
                                    SHOP_TAB_Y, r3, 0x196);
        } else if (key) {
            prim = func_us_801B1064(prim, x + mk, SHOP_TAB_Y, key, 0x196);
        } else {
            s = ShopWord(SHOP_W_EMPTY, 0, 0);
            s = s ? s : none;
            prim = func_us_801B1064(prim, 0x80 - ShopCells(s) * 4,
                                    SHOP_TAB_Y + SHOP_TAB_DY * 3, s, 0x196);
        }
        for (; p != prim; p = p->next) {
            ShopTint(p, 0x808080);
        }
    }
    for (; prim != end && prim; prim = prim->next) {
        prim->drawMode = DRAW_HIDE;
    }
    return end;
}

// The buy rows' icons: the drawer's SHOP_ICON_N prims after ShopTop's
// (GT4 into the list page), icon slots SHOP_ICON_SLOT.. (one a row; the
// room's drops take the lowest free slots, the HUD's Pocket icon 0x1C, the
// pocket food 0x1D, 0x1E, the description bar 0x1F). LoadEquipIcon uploads
// only a changed slot.
#define SHOP_ICON_N 8
#define SHOP_ICON_SLOT 0x14

// hides the icon prims; returns the first row prim
static Primitive* ShopIcons(Primitive* prim) {
    s32 i;

    for (i = 0; i < SHOP_ICON_N; i++) {
        prim->drawMode = DRAW_HIDE;
        prim = prim->next;
    }
    return prim;
}

// Row row's icon: the item's own 16x16 icon (as the description bar loads
// it), its 14x14 picture (1 blank texel round it) scaled to 12x12 on the
// row's 12 lines (cell y). Not pixel exact: 2 of the 14 lines and columns
// drop.
static void ShopIcon(Primitive* prim, const ShopItem* it, s32 row, s32 y) {
    s32 icon, pal, slot = SHOP_ICON_SLOT + row, id = it->itemId;

    switch (it->category) {
    case INVENTORY_HAND:
        icon = g_api.equipDefs[id].icon;
        pal = g_api.equipDefs[id].iconPalette;
        break;
    case INVENTORY_HEAD:
    case INVENTORY_BODY:
    case INVENTORY_CAPE:
    case INVENTORY_ACCESSORY:
        icon = g_api.accessoryDefs[id].icon;
        pal = g_api.accessoryDefs[id].iconPalette;
        break;
    case INVENTORY_RELIC:
        id = D_us_801814D4[id];
        icon = g_api.relicDefs[id].icon;
        pal = g_api.relicDefs[id].iconPalette;
        break;
    case INVENTORY_DOCUMENT: // the map, a scroll: func_us_801B4ED4's
        icon = id ? 0x112 : 0x111;
        pal = 0x118;
        break;
    default:
        return;
    }
    g_api.LoadEquipIcon(icon, pal, slot);
    prim->clut = 0x1D0 + slot;
    prim->u0 = prim->u2 = (slot & 7) * 16 + 1;
    prim->u1 = prim->u3 = prim->u0 + 14;
    prim->v0 = prim->v1 = (((slot & 0xF8) * 2) | 0x80) + 1;
    prim->v2 = prim->v3 = prim->v0 + 14;
    prim->x0 = prim->x2 = SHOP_ICON_X;
    prim->x1 = prim->x3 = SHOP_ICON_X + 12;
    prim->y0 = prim->y1 = y - 2; // the row's band: cell y - 2 .. + 10
    prim->y2 = prim->y3 = y + 10;
    prim->drawMode = DRAW_DEFAULT;
}
#endif

void func_us_801B56E4(Entity* self) {
    Entity* tempEntity;
    s32 primIndex;
    s32 i, j;
    ShopItem* shopItem;
    DRAWENV drawEnv;
    DR_ENV* dr_env;
    RECT clipRect = {.x = 0x100, .y = 0x100, .w = 0x100, .h = 0x100};
    const char* name;
    Primitive* prim;
    Primitive* prim2;
    s16 posX, posY;
    s16 itemId;
    s16 index;
    s32 count;
    u32 price;
#ifdef PLATFORM_PSYZ
    const char* ukName;
    Primitive* icon;
#endif

    tempEntity = self - 3;
    switch (self->step) {
    case 0:
#ifdef PLATFORM_PSYZ
        primIndex = g_api.AllocPrimitives(
            PRIM_SPRT, 0x13A + SHOP_TOP_N + SHOP_ICON_N);
#else
        primIndex = g_api.AllocPrimitives(PRIM_SPRT, 0x13A);
#endif
        if (primIndex != -1) {
            InitializeEntity(g_EInitCommon);
            i = 0;
            self->flags |= FLAG_HAS_PRIMS;
            self->primIndex = primIndex;
            prim = &g_PrimBuf[primIndex];
            dr_env = g_api.func_800EDB08((POLY_GT4*)prim);
            if (dr_env != NULL) {
                prim->type = PRIM_ENV;
                prim->priority = 0x10;
                prim->drawMode = DRAW_DEFAULT;
                drawEnv = g_CurrentBuffer->draw;
                drawEnv.isbg = 1;
                drawEnv.clip = clipRect;
#if TARGET == TARGET_PSP
                drawEnv.ofs[0] = 0;
#else
                drawEnv.ofs[0] = 0x100;
#endif
                drawEnv.ofs[1] = 0x100;
                SHOP_CAPTURE_ENV(dr_env, &drawEnv);
            } else {
                self->step = 0;
                return;
            }
            prim = prim->next;
            dr_env = g_api.func_800EDB08((POLY_GT4*)prim);
            if (dr_env != NULL) {
                prim->type = PRIM_ENV;
                prim->priority = 0x12;
                prim->drawMode = DRAW_UNK_800;
            } else {
                self->step = 0;
                return;
            }
            prim = prim->next;
            while (prim != NULL) {
                prim->clut = PAL_UNK_196;
                prim->tpage = 0x1E;
                prim->u1 = prim->v1 = 8;
                prim->priority = 0x11;
                prim->drawMode = DRAW_HIDE;
                prim = prim->next;
            }
#ifdef PLATFORM_PSYZ
            prim = g_PrimBuf[primIndex].next->next;
            for (i = 0; i < SHOP_TOP_N; i++) { // ShopTop: on screen
                prim->priority = SHOP_TOP_OT;
                prim = prim->next;
            }
            for (i = 0; i < SHOP_ICON_N; i++) { // ShopIcon: in the page
                prim->type = PRIM_GT4;
                prim->tpage = 0x1A;
                prim = prim->next;
            }
#endif
        }
        break;

    case 1:
        if (g_CutsceneFlags & 0x400) {
            if (tempEntity->params) {
                SetStep(4);
            } else {
                SetStep(2);
            }
        }
        break;

    case 2:
        posY = tempEntity->ext.et_801B56E4.unk84 + 16;
        prim = &g_PrimBuf[self->primIndex];
        prim = prim->next;
        prim = prim->next;
#ifdef PLATFORM_PSYZ
        prim = ShopTop(tempEntity, prim);
        icon = prim;
        prim = ShopIcons(prim);
#endif
        index = tempEntity->ext.et_801B56E4.unk82;
        posY = 16 + SHOP_TEXT_DY;
        for (i = 0; i < 8; i++) {
            if (i == 7 && !tempEntity->ext.et_801B56E4.unk84) {
                break;
            }
#ifdef PLATFORM_PSYZ
            if (!tempEntity->params && index >= SHOP_TAB_N) {
                break; // the tab's last item
            }
            ShopIcon(icon, &D_us_801D4364[index], i, posY - SHOP_TEXT_DY);
            icon = icon->next;
#endif
            if (tempEntity->params) {
                shopItem = &D_us_801814D8[index];
            } else {
                shopItem = &D_us_801D4364[index];
            }
            itemId = shopItem->itemId;
            switch (shopItem->category) {
            case INVENTORY_HAND:
                name = g_api.equipDefs[itemId].name;
                break;
            case INVENTORY_HEAD:
            case INVENTORY_BODY:
            case INVENTORY_CAPE:
            case INVENTORY_ACCESSORY:
                name = g_api.accessoryDefs[itemId].name;
                break;
            case INVENTORY_RELIC:
                name = D_us_801816AC[itemId];
#ifdef PLATFORM_PSYZ
                ukName = ShopWord(SHOP_W_JEWEL, 0, 0);
                name = ukName ? ukName : name;
#endif
                break;
            case INVENTORY_DOCUMENT:
                name = D_us_801816B0[itemId];
#ifdef PLATFORM_PSYZ
                // D_us_801816B0: the map (0), the scrolls 1..5
                ukName = itemId ? ShopWord(SHOP_W_SCROLL, 0, itemId)
                                : ShopWord(SHOP_W_MAP, 0, 0);
                name = ukName ? ukName : name;
#endif
                break;
            default:
                name = *D_us_80181528;
                break;
            }
            prim = func_us_801B1064(prim, SHOP_NAME_X, posY, name, 0x196);
            if (D_us_801D415C[index] != 0) {
                posX = 0x7E + SHOP_QTY_DX;
                prim->clut = PAL_UNK_196;
                prim->u0 = 0x40;
                prim->v0 = 0x28;
                prim->drawMode = DRAW_DEFAULT;
                prim->x0 = posX;
                prim->y0 = posY;
                SHOP_CELL(prim, CH('x'));
                prim = prim->next;
                posX += 8;
                prim2 = prim;
                for (j = 0; j < 2; j++) {
                    prim->clut = PAL_UNK_196;
                    prim->x0 = posX;
                    prim->y0 = posY;
                    prim = prim->next;
                    posX += 8;
                }
                func_us_801B3EC8(prim2, D_us_801D415C[index], 2);
                posX += 10 - SHOP_QTY_DX;
                prim2 = prim;
                price = shopItem->price * D_us_801D415C[index];
                for (j = 0; j < 8; j++) {
                    if (g_Status.gold < price) {
                        prim->clut = PAL_UNK_191;
                    } else {
                        prim->clut = PAL_UNK_196;
                    }
                    prim->x0 = posX;
                    prim->y0 = posY;
                    prim = prim->next;
                    posX += 8;
                }
                func_us_801B3EC8(prim2, price, 8);
            } else {
#if TARGET == TARGET_PSP
                posX = 0x80;
                count = 16;
                prim2 = prim;
                for (j = 0; j < count; j++) {
#else
                posX = 0x96;
                prim2 = prim;
                for (j = 0; j < 8; j++) {
#endif
                    prim->clut = PAL_UNK_196;
                    prim->x0 = posX;
                    prim->y0 = posY;
                    prim = prim->next;
                    posX += 8;
                }
#if TARGET == TARGET_PSP
                func_us_801B3FB4(prim2, D_us_801816A4, count, 1);
#elif defined(PLATFORM_PSYZ)
                ukName = ShopWord(SHOP_W_SOLD, LEN(D_us_801816A4), 0);
                func_us_801B3FB4(prim2, ukName ? ukName : D_us_801816A4,
                                 LEN(D_us_801816A4), 1);
#else
                func_us_801B3FB4(prim2, D_us_801816A4, LEN(D_us_801816A4), 1);
#endif
            }
            posY += 12;
            index++;
        }
        while (prim != NULL) {
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
        }
        if ((g_CutsceneFlags & 0x400) == 0) {
            prim = &g_PrimBuf[self->primIndex];
            prim = prim->next;
            prim = prim->next;
            while (prim != NULL) {
                prim->drawMode = DRAW_HIDE;
                prim = prim->next;
            }
            SetStep(3);
        }
        break;

    case 3:
        DestroyEntity(self);
        return;

    case 4:
        prim = &g_PrimBuf[self->primIndex];
        prim = prim->next;
        prim = prim->next;
#ifdef PLATFORM_PSYZ
        prim = ShopIcons(ShopTop(tempEntity, prim)); // the sell list: hidden
#endif
        index = tempEntity->ext.et_801B56E4.unk82;
        posY = 0x10 + SHOP_TEXT_DY;
        for (i = 0; i < 7; i++) {
            shopItem = &D_us_801814D8[index];
            name = g_api.accessoryDefs[shopItem->itemId].name;
            if (D_us_801D425C[index] != 0) {
                itemId = 0x196;
            } else {
                itemId = 0x191;
            }
            prim = func_us_801B1064(prim, 8, posY, name, itemId);
            posX = 0x7E + SHOP_QTY_DX; // the count right of the split
            prim->clut = itemId;
            prim->u0 = 0x40;
            prim->v0 = 0x28;
            prim->drawMode = DRAW_DEFAULT;
            prim->x0 = posX;
            prim->y0 = posY;
            SHOP_CELL(prim, CH('x'));
            prim = prim->next;
            posX += 8;
            prim2 = prim;
            for (j = 0; j < 2; j++) {
                prim->clut = itemId;
                prim->x0 = posX;
                prim->y0 = posY;
                prim = prim->next;
                posX += 8;
            }
            func_us_801B3EC8(prim2, D_us_801D415C[index], 2);
            posX += 10 - SHOP_QTY_DX;
            prim2 = prim;
            price = shopItem->price * D_us_801D415C[index];
            for (j = 0; j < 8; j++) {
                prim->clut = itemId;
                prim->x0 = posX;
                prim->y0 = posY;
                prim = prim->next;
                posX += 8;
            }
            func_us_801B3EC8(prim2, price, 8);
            posY += 12;
            index++;
        }
        while (prim != NULL) {
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
        }
        if ((g_CutsceneFlags & 0x400) == 0) {
            prim = &g_PrimBuf[self->primIndex];
            prim = prim->next;
            prim = prim->next;
            while (prim != NULL) {
                prim->drawMode = DRAW_HIDE;
                prim = prim->next;
            }
            SetStep(3);
        }
        break;
    }
}

void func_us_801B5F18(Entity* self) {
    Entity* tempEntity = &g_Entities[192];
    CreateEntityFromCurrentEntity(E_ID(ID_25), tempEntity);
    self->step++;
#if TARGET == TARGET_PSP
    *cutscene_data_offset_four = 0;
#else
    D_us_80183F64 = 0;
#endif
    if (D_8003C730 == 2) {
        D_8003C730 = 0;
#if TARGET == TARGET_PSP
        *cutscene_data_offset_four = 1;
#else
        D_us_80183F64 = 1;
#endif
    }
}

void func_us_801B5F84(Entity* self) {
    Entity* player = &PLAYER;
    s16 posY;

    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitCommon);
        if (g_PlayableCharacter) {
            self->step++;
        } else if ((player->posY.i.hi + g_Tilemap.scrollY.i.hi) < 0x100 &&
                   player->posX.i.hi > 0xC0) {
            stopMusicFlag = true;
            currentMusicId = 0;
        }
        break;

    case 1:
        if (D_8003C730 != 2) {
            self->hitboxWidth = 0x10;
            self->hitboxHeight = 0x20;
            if (player->posX.i.hi > 0xE0) {
                posY = player->posY.i.hi + g_Tilemap.scrollY.i.hi;
                if (posY >= 0x60 && posY < 0xA0) {
                    func_us_801B5F18(self);
                }
            }
        } else {
            func_us_801B5F18(self);
        }
        break;

    case 2:
        break;
    }
}

void func_us_801B60C8(Entity* self) {
    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitCommon);
        break;

    case 1:
        GetPlayerCollisionWith(self, 8, 0x48, 1);
        break;
    }
}

static const char* D_us_801816C8[] = {
    _S("Dracula"),
    _S("Olrox"),
    _S("Doppleganger10"),
    _S("Granfaloon"),
    _S("Minotaur&Werewolf"),
    _S("Scylla"),
    _S("Slogra&Gaibon"),
    _S("Hippogryph"),
    _S("Beelzebub"),
    _S("Succubus"),
    _S("Karasuman"),
    _S("Trevor&Grant&Sypha"),
    _S("Death"),
    _S("Cerberus"),
    _S("Richter Belmont"),
    _S("Medusa"),
    _S("The Creature"),
    _S("Lesser Demon"),
    _S("Doppleganger40"),
    _S("Akmodan II"),
    _S("Darkwing Bat"),
    _S("Galamoth"),
    _S("カ"),
    _S("カ"),
    _S("カ"),
    _S("カ"),
    _S("カ"),
    _S("Shaft"),
    _S("Lord Dracula")};

static ShopItem D_us_8018173C[] = {
    // clang-format off
    {0, DRACULA_TACTICS,            200},
    {0, SLO_GAI_TACTICS,            500},
    {0, DOPPLEGANGER10_TACTICS,     700},
    {0, HIPPOGRYPH_TACTICS,         1000},
    {0, SCYLLA_TACTICS,             1200},
    {0, MINOTAUR_WEREWOLF_TACTICS,  1400},
    {0, KARASUMAN_TACTICS,          1800},
    {0, SUCCUBUS_TACTICS,           2000},
    {0, CERBERUS_TACTICS,           2200},
    {0, OLROX_TACTICS,              2500},
    {0, GRANFALOON_TACTICS,         2800},
    {0, RICHTER_TACTICS,            3000},
    {0, DARKWING_BAT_TACTICS,       3500},
    {0, AKMODAN_II_TACTICS,         3500},
    {0, MEDUSA_TACTICS,             3500},
    {0, THE_CREATURE_TACTICS,       3500},
    {0, DEATH_TACTICS,              4000},
    {0, DOPPLEGANGER40_TACTICS,     4500},
    {0, TREVOR_GRANT_SYPHA_TACTICS, 5000},
    {0, BEELZEBUB_TACTICS,          6000},
    {0, GALAMOTH_TACTICS,           7000},
    {0, SHAFT_TACTICS,              8500},
    {0, LORD_DRACULA_TACTICS,       10000},
    // clang-format on
};

static char D_us_801817F4[] = _S("--------------");
static char D_us_80181804[] = {
    CH('-'), CH('-'), CH('-'), CH('-'), CH('-'), CH('-'), CH('-'), CH('-')};

void func_us_801B6124(Primitive* prim, Entity* arg1) {
    s16 posX, posY;
    u16 clut;
    s32 i, j;
    u16 itemId;
    u16 itemMask;
    u16 itemIndex;
    u32 price;
    Primitive* prim2;
    ShopItem* enemyTactics;

#if TARGET == TARGET_PSP
    g_Settings.D_8003CB00 |= 1;
#endif
    itemIndex = arg1->ext.et_801B6F30.unk82;
    posY = 16;
    for (i = 0; i < g_CurrentEntity->ext.et_801B6F30.unk84; i++) {
        enemyTactics = &D_us_8018173C[itemIndex];
        itemId = enemyTactics->itemId;
        itemMask = g_CastleFlags[(itemId >> 3) + ENEMY_TACTICS_180];
#if TARGET == TARGET_PSP
        if (g_UnlockAllTactics) {
            itemMask |= (1 << (itemId & 7));
        }
#endif
        if (itemMask & (1 << (itemId & 7))) {
            enemyTactics->category = 2;
            enemyTactics->price = 0;
        } else {
            enemyTactics->category = 0;
        }
#if TARGET == TARGET_PSP
        price = 0;
#endif
        if (g_Settings.D_8003CB00 & (1 << itemId)) {
            price = enemyTactics->price;
            clut = 0x196;
            if (g_Status.gold < price) {
                clut = 0x183;
            }
#if TARGET == TARGET_PSP
            prim =
                func_us_801B1064(prim, 8, posY, D_us_801816C8[itemIndex], clut);
#else
            prim = func_us_801B1064(
                prim, 8, posY, LANG_CELL(D_us_801816C8[itemId]), clut);
#endif
            enemyTactics->category++;
        } else {
            clut = 0x191;
            prim = func_us_801B1064(prim, 8, posY, D_us_801817F4, 0x191);
        }
        posX = 0x80;
        prim2 = prim;
        for (j = 0; j < 8; j++) {
            prim->clut = clut;
            prim->x0 = posX;
            prim->y0 = posY;
            prim = prim->next;
            posX += 8;
        }
        if (enemyTactics->category) {
            func_us_801B3EC8(prim2, price, 8);
        } else {
            func_us_801B3FB4(prim2, D_us_80181804, 8, 1);
        }
        itemIndex++;
        posY += 12;
    }
    while (prim != NULL) {
        prim->drawMode = DRAW_HIDE;
        prim = prim->next;
    }
}

void func_us_801B6324(Entity* self) {
    DRAWENV drawEnv;
    DR_ENV* dr_env;
    Primitive* prim;
    s32 primIndex;
    s16 itemID;
    s32 i;
    s32 var_v1;
    u16 pads;

    RECT clipRect = {.x = 0x100, .y = 0x100, .w = 0x100, .h = 0x100};
    switch (self->step) {
    case 0:
        primIndex = g_api.AllocPrimitives(PRIM_SPRT, 0x140);
        if (primIndex != -1) {
            InitializeEntity(g_EInitCommon);
            i = 0;
            self->flags |= FLAG_HAS_PRIMS;
            self->primIndex = primIndex;
            prim = &g_PrimBuf[primIndex];
            for (; prim != NULL; i++) {
                if (i < 6) {
                    prim->type = PRIM_LINE_G2;
                    prim->r0 = prim->r1 = 0x80;
                    prim->g0 = prim->g1 = 0x80;
                    prim->b0 = prim->b1 = 0x80;
                    prim->priority = 0x1FA;
                    prim->drawMode = DRAW_HIDE;
                } else if (i < 8) {
                    prim->type = PRIM_G4;
                    prim->x0 = prim->x1 = prim->x2 = prim->x3 = 0x80;
                    prim->y0 = prim->y1 = 0x16;
                    prim->y2 = prim->y3 = 0x7A;
                    prim->priority = 0x1FA;
                    prim->drawMode = DRAW_HIDE;
                } else if (i < 10) {
                    prim->type = PRIM_GT4;
#if TARGET == TARGET_PSP
                    prim->tpage = 0x110;
#else
                    prim->tpage = 0x114;
#endif
                    prim->u0 = prim->u2 = (i - 8) * 0x5C + 8;
                    prim->u1 = prim->u3 = prim->u0 + 0x5C;
                    prim->v0 = prim->v1 = 0xD;
                    prim->v2 = prim->v3 = 0x61;
                    prim->x0 = prim->x1 = prim->x2 = prim->x3 = 0x80;
                    prim->y0 = prim->y1 = 0x1E;
                    prim->y2 = prim->y3 = 0x72;
                    prim->priority = 0x1FC;
                    prim->drawMode = DRAW_HIDE;
                } else if (i == 10) {
                    prim->type = PRIM_G4;
                    prim->x0 = prim->x2 = 0x21;
                    prim->x1 = prim->x3 = 0xDF;
                    prim->y0 = prim->y1 = 0x2B;
                    prim->y2 = prim->y3 = 0x37;
                    PRED(prim) = 0x40;
                    PGRN(prim) = 0x10;
                    PBLU(prim) = 0x10;
                    prim->priority = 0x1FB;
                    prim->drawMode = DRAW_HIDE;
                } else if (i < 13) {
                    prim->type = PRIM_GT4;
                    prim->tpage = 0x1E;
                    prim->clut = 0x17F;
                    prim->u0 = prim->u2 = 0x58;
                    prim->u1 = prim->u3 = 0x60;
                    prim->v0 = prim->v1 = (i - 11) * 8 + 0x70;
                    prim->v2 = prim->v3 = 0x78 - (i - 11) * 8;
                    prim->x0 = prim->x2 = 0x7C;
                    prim->x1 = prim->x3 = prim->x0 + 8;
                    prim->y0 = prim->y1 = (i - 11) * 0x60 + 0x14;
                    prim->y2 = prim->y3 = prim->y0 + 8;
                    prim->priority = 0x1FC;
                    prim->drawMode = DRAW_HIDE;
                } else if (i == 13) {
                    dr_env = g_api.func_800EDB08((POLY_GT4*)prim);
                    if (dr_env != NULL) {
                        prim->type = PRIM_ENV;
                        prim->priority = 0x10;
                        prim->drawMode = DRAW_DEFAULT;
                        drawEnv = g_CurrentBuffer->draw;
                        drawEnv.isbg = 1;
                        drawEnv.clip = clipRect;
#if TARGET == TARGET_PSP
                        drawEnv.ofs[0] = 0;
#else
                        drawEnv.ofs[0] = 0x100;
#endif
                        drawEnv.ofs[1] = 0x100;
                        SHOP_CAPTURE_ENV(dr_env, &drawEnv);
                    } else {
                        self->step = 0;
                        g_api.FreePrimitives(self->primIndex);
                        self->flags &= ~FLAG_HAS_PRIMS;
                        return;
                    }
                    prim = prim->next;
                    dr_env = g_api.func_800EDB08((POLY_GT4*)prim);
                    if (dr_env != NULL) {
                        prim->type = PRIM_ENV;
                        prim->priority = 0x12;
                        prim->drawMode = DRAW_UNK_800;
                    } else {
                        self->step = 0;
                        g_api.FreePrimitives(self->primIndex);
                        self->flags &= ~FLAG_HAS_PRIMS;
                        return;
                    }
                } else {
                    prim->clut = PAL_UNK_196;
                    prim->tpage = 0x1E;
                    prim->u1 = prim->v1 = 8;
                    prim->priority = 0x11;
                    prim->drawMode = DRAW_HIDE;
                }
                prim = prim->next;
            }
        }
        break;

    case 1:
        if (g_CutsceneFlags & 0x400) {
            SetStep(2);
            var_v1 = 0;
            for (i = 0; i < LEN(D_us_8018173C); i++) {
                itemID = D_us_8018173C[i].itemId;
#if TARGET == TARGET_PSP
                if (g_UnlockAllTactics) {
                    g_Settings.D_8003CB00 |= (1 << itemID);
                }
#endif
                if (g_Settings.D_8003CB00 & (1 << itemID)) {
                    var_v1 = i;
                }
            }
            var_v1 += 1;
            if (var_v1 > 7) {
                var_v1 -= 7;
                self->ext.et_801B6F30.unk84 = 7;
                self->ext.et_801B6F30.unk86 = var_v1;
            } else {
                self->ext.et_801B6F30.unk84 = var_v1;
                self->ext.et_801B6F30.unk86 = 0;
            }
            self->ext.et_801B6F30.unk7C = 0;
            self->ext.et_801B6F30.unk7E = 0;
            self->ext.et_801B6F30.unk80 = 0;
            self->ext.et_801B6F30.unk82 = 0;
        }
        break;

    case 2:
        self->ext.et_801B6F30.unk7C++;
        self->ext.et_801B6F30.unk7E += 0x40;
        prim = &g_PrimBuf[self->primIndex];
        func_us_801B245C(prim, self->ext.et_801B6F30.unk7E,
                         self->ext.et_801B6F30.unk7C * 2, 0x64, 0x20, 0x2C, 1);
        for (i = 0; i < 15; i++) {
            prim = prim->next;
        }
        func_us_801B6124(prim, self);
        if (self->ext.et_801B6F30.unk7C == 0x10) {
            SetStep(3);
        }
        break;

    case 3:
        pads = g_pads[0].repeat;
        if (pads & PAD_DOWN) {
            if (self->ext.et_801B6F30.unk80 <
                (self->ext.et_801B6F30.unk84 - 1)) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk80++;
            } else if (
                self->ext.et_801B6F30.unk82 < self->ext.et_801B6F30.unk86) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk82++;
            }
        } else if (pads & PAD_UP) {
            if (self->ext.et_801B6F30.unk80 > 0) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk80--;
            } else if (self->ext.et_801B6F30.unk82) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk82--;
            }
        }
        pads = g_pads[0].tapped;
        if (pads & BUTTON_CONFIRM) {
            itemID =
                (self->ext.et_801B6F30.unk82 + self->ext.et_801B6F30.unk80);
            switch (D_us_8018173C[itemID].category) {
            case 0:
                g_api.PlaySfx(SFX_UI_ERROR);
                break;

            case 1:
                if (g_Status.gold < D_us_8018173C[itemID].price) {
                    g_api.PlaySfx(SFX_UI_ERROR);
                } else {
                    g_Status.gold -= D_us_8018173C[itemID].price;
                    itemID = D_us_8018173C[itemID].itemId;
                    g_CastleFlags[(itemID >> 3) + ENEMY_TACTICS_180] |=
                        (1 << (itemID & 7));
                    SetStep(4);
                    g_api.PlaySfx(SFX_UI_CONFIRM);
                }
                break;

            case 2:
            case 3:
                SetStep(4);
                g_api.PlaySfx(SFX_UI_CONFIRM);
                break;
            }
        } else if (pads & BUTTON_CANCEL) {
            SetStep(7);
        }
        prim = &g_PrimBuf[self->primIndex];
        for (i = 0; i < 10; i++) {
            prim = prim->next;
        }
        prim->y0 = prim->y1 = self->ext.et_801B6F30.unk80 * 0xC + 0x1F;
        prim->y2 = prim->y3 = prim->y0 + 0xC;
        prim->drawMode = DRAW_COLORS;
        prim = prim->next;
        if (self->ext.et_801B6F30.unk82) {
            prim->drawMode = DRAW_DEFAULT;
        } else {
            prim->drawMode = DRAW_HIDE;
        }
        prim = prim->next;
        if (self->ext.et_801B6F30.unk82 < self->ext.et_801B6F30.unk86) {
            prim->drawMode = DRAW_DEFAULT;
        } else {
            prim->drawMode = DRAW_HIDE;
        }
        prim = prim->next;
        prim = prim->next;
        prim = prim->next;
        func_us_801B6124(prim, self);
        break;

    case 4:
#if TARGET == TARGET_PSP
        D_psp_08C630DC =
            self->ext.et_801B6F30.unk82 + self->ext.et_801B6F30.unk80;
#endif
        D_80097C98 = D_us_8018173C[self->ext.et_801B6F30.unk82 +
                                   self->ext.et_801B6F30.unk80]
                         .itemId -
                     0x80000000;
        break;

    case 7:
        if ((g_CutsceneFlags & 0x200) == 0) {
            prim = &g_PrimBuf[self->primIndex];
            for (i = 0; i < 10; i++) {
                prim = prim->next;
            }
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
            prim->drawMode = DRAW_HIDE;
            self->ext.et_801B6F30.unk7E = 0x400;
            self->ext.et_801B6F30.unk7C = 0x10;
            self->step++;
            g_CutsceneFlags |= 0x200;
        }
        break;

    case 8:
        self->ext.et_801B6F30.unk7C--;
        self->ext.et_801B6F30.unk7E -= 0x40;
        prim = &g_PrimBuf[self->primIndex];
        func_us_801B245C(prim, self->ext.et_801B6F30.unk7E,
                         self->ext.et_801B6F30.unk7C * 2, 0x64, 0x20, 0x2C, 1);
        if (!self->ext.et_801B6F30.unk7C) {
            prim = &g_PrimBuf[self->primIndex];
            for (i = 0; i < 15; i++) {
                prim = prim->next;
            }
            while (prim != NULL) {
                prim->drawMode = DRAW_HIDE;
                prim = prim->next;
            }
            SetStep(9);
        }
        break;

    case 9:
        g_CutsceneFlags &= ~0x400;
        DestroyEntity(self);
        break;
    }
}

#ifdef PLATFORM_PSYZ
#include "../../pc/bestiary.h"
// The list goes on past the PS1's entries with the Saturn-only enemies
// (bestiary.h); 0xFFFF: past the last entry. No description for them.
static u16 BestId(s32 i) {
    s32 id;

    if (i < KILL_PS1) {
        return D_us_80180E90[i];
    }
    id = Bestiary_EnemyId(i);
    return id < 0 ? 0xFFFF : id;
}
#define BEST_ID(i) BestId(i)
#define BEST_COUNT Bestiary_Count()
#define BEST_SCROLL_MAX ((Bestiary_Count() + 1) / 2 - 7)
#define BEST_ABOUT(i) ((i) < KILL_PS1 ? D_us_80180FB4[i] : "")
#else
#define BEST_ID(i) D_us_80180E90[i]
#define BEST_COUNT 0x92
#define BEST_SCROLL_MAX 0x42
#define BEST_ABOUT(i) D_us_80180FB4[i]
#endif

static char D_us_8018180C[] = _S("--------------");

void func_us_801B6E20(Primitive* prim, Entity* arg1) {
    s16 posX, posY;
    u16 enemyIndex;
    s32 i;
    u16 enemyId;
    u16 enemyMask;

    enemyIndex = arg1->ext.et_801B6F30.unk82 * 2;
    posY = 4;
    for (i = 0; i < 14; i++) {
        if ((i & 1) == 0) {
#if TARGET == TARGET_PSP
            posY += 12;
            posX = 4;
#else
            posX = 0;
            posY += 12;
#endif
        } else {
            posX = 0x78;
        }
        enemyId = BEST_ID(enemyIndex);
        if (enemyId != 0xFFFF) {
            enemyMask = g_CastleFlags[(enemyIndex >> 3) + ENEMY_LIST_190];
            if (enemyMask & (1 << (enemyIndex & 7))) {
                prim = func_us_801B1064(
                    prim, posX, posY, g_api.enemyDefs[enemyId].name, 0x196);
            } else {
                prim = func_us_801B1064(prim, posX, posY, D_us_8018180C, 0x191);
            }
        }
        enemyIndex++;
    }
    while (prim != NULL) {
        prim->drawMode = DRAW_HIDE;
        prim = prim->next;
    }
}

void func_us_801B6F30(Entity* self) {
    DRAWENV drawEnv;
    DR_ENV* dr_env;
    Primitive* prim;
    s32 primIndex;
    s16 enemyIndex;
    s32 i;
    u16 pads;
    Entity* tempEntity;

    RECT clipRect = {.x = 0x100, .y = 0x100, .w = 0x100, .h = 0x100};
    switch (self->step) {
    case 0:
        primIndex = g_api.AllocPrimitives(PRIM_SPRT, 0x140);
        if (primIndex != -1) {
            InitializeEntity(g_EInitCommon);
            i = 0;
            self->flags |= FLAG_HAS_PRIMS;
            self->primIndex = primIndex;
            prim = &g_PrimBuf[primIndex];
            for (; prim != NULL; i++) {
                if (i < 6) {
                    prim->type = PRIM_LINE_G2;
                    prim->r0 = prim->r1 = 0x80;
                    prim->g0 = prim->g1 = 0x80;
                    prim->b0 = prim->b1 = 0x80;
                    prim->priority = 0x1FA;
                    prim->drawMode = DRAW_HIDE;
                } else if (i < 8) {
                    prim->type = PRIM_G4;
                    prim->x0 = prim->x1 = prim->x2 = prim->x3 = 0x80;
                    prim->y0 = prim->y1 = 0x16;
                    prim->y2 = prim->y3 = 0x7A;
                    prim->priority = 0x1FA;
                    prim->drawMode = DRAW_HIDE;
                } else if (i < 10) {
                    prim->type = PRIM_GT4;
#if TARGET == TARGET_PSP
                    prim->tpage = 0x110;
                    prim->u0 = prim->u2 = (i - 8) * 0x74 + 4;
#else
                    prim->tpage = 0x114;
                    prim->u0 = prim->u2 = (i - 8) * 0x74;
#endif
                    prim->u1 = prim->u3 = prim->u0 + 0x74;
                    prim->v0 = prim->v1 = 0xD;
                    prim->v2 = prim->v3 = 0x61;
                    prim->x0 = prim->x1 = prim->x2 = prim->x3 = 0x80;
                    prim->y0 = prim->y1 = 0x1E;
                    prim->y2 = prim->y3 = 0x72;
                    prim->priority = 0x1FC;
                    prim->drawMode = DRAW_HIDE;
                } else if (i == 10) {
                    prim->type = PRIM_G4;
                    prim->y0 = prim->y1 = 0x2B;
                    prim->y2 = prim->y3 = 0x37;
#if TARGET == TARGET_PSP
                    PRED(prim) = 0x40;
                    PGRN(prim) = 0x10;
                    PBLU(prim) = 0x10;
#else
                    PRED(prim) = 0;
                    PGRN(prim) = 0x20;
                    PBLU(prim) = 0x40;
#endif
                    prim->priority = 0x1FB;
                    prim->drawMode = DRAW_HIDE;
                } else if (i < 13) {
                    prim->type = PRIM_GT4;
                    prim->tpage = 0x1E;
                    prim->clut = 0x17F;
                    prim->u0 = prim->u2 = 0x58;
                    prim->u1 = prim->u3 = 0x60;
                    prim->v0 = prim->v1 = (i - 11) * 8 + 0x70;
                    prim->v2 = prim->v3 = 0x78 - (i - 11) * 8;
                    prim->x0 = prim->x2 = 0x7C;
                    prim->x1 = prim->x3 = prim->x0 + 8;
                    prim->y0 = prim->y1 = (i - 11) * 0x60 + 0x14;
                    prim->y2 = prim->y3 = prim->y0 + 8;
                    prim->priority = 0x1FC;
                    prim->drawMode = DRAW_HIDE;
                } else if (i == 13) {
                    dr_env = g_api.func_800EDB08((POLY_GT4*)prim);
                    if (dr_env != NULL) {
                        prim->type = PRIM_ENV;
                        prim->priority = 0x10;
                        prim->drawMode = DRAW_DEFAULT;
                        drawEnv = g_CurrentBuffer->draw;
                        drawEnv.isbg = 1;
                        drawEnv.clip = clipRect;
#if TARGET == TARGET_PSP
                        drawEnv.ofs[0] = 0;
#else
                        drawEnv.ofs[0] = 0x100;
#endif
                        drawEnv.ofs[1] = 0x100;
                        SHOP_CAPTURE_ENV(dr_env, &drawEnv);
                    } else {
                        self->step = 0;
                        g_api.FreePrimitives(self->primIndex);
                        self->flags &= ~FLAG_HAS_PRIMS;
                        return;
                    }
                    prim = prim->next;
                    dr_env = g_api.func_800EDB08((POLY_GT4*)prim);
                    if (dr_env != NULL) {
                        prim->type = PRIM_ENV;
                        prim->priority = 0x13;
                        prim->drawMode = DRAW_UNK_800;
                    } else {
                        self->step = 0;
                        g_api.FreePrimitives(self->primIndex);
                        self->flags &= ~FLAG_HAS_PRIMS;
                        return;
                    }
                } else {
                    prim->clut = PAL_UNK_196;
                    prim->tpage = 0x1E;
                    prim->u1 = prim->v1 = 8;
                    prim->priority = 0x11;
                    prim->drawMode = DRAW_HIDE;
                }
                prim = prim->next;
            }
            self->ext.et_801B6F30.unk80 = 0;
            self->ext.et_801B6F30.unk82 = 0;
            self->ext.et_801B6F30.unk84 = 0;
        }
        break;

    case 1:
        if (g_CutsceneFlags & 0x400) {
            SetStep(2);
            self->ext.et_801B6F30.unk7C = 0;
            self->ext.et_801B6F30.unk7E = 0;
            g_CastleFlags[ENEMY_LIST_190] |= 1;
        }
        break;

    case 2:
        self->ext.et_801B6F30.unk7C++;
        self->ext.et_801B6F30.unk7E += 0x40;
        prim = &g_PrimBuf[self->primIndex];
        func_us_801B245C(prim, self->ext.et_801B6F30.unk7E,
                         self->ext.et_801B6F30.unk7C * 2, 0x7C, 0x20, 7, 1);
        for (i = 0; i < 15; i++) {
            prim = prim->next;
        }
        func_us_801B6E20(prim, self);
        if (self->ext.et_801B6F30.unk7C == 0x10) {
            SetStep(3);
        }
        break;

    case 3:
        pads = g_pads[0].repeat;
        if (pads & PAD_DOWN) {
            if (self->ext.et_801B6F30.unk80 < 6) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk80++;
            } else if (self->ext.et_801B6F30.unk82 < BEST_SCROLL_MAX) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk82++;
            }
        } else if (pads & PAD_UP) {
            if (self->ext.et_801B6F30.unk80 > 0) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk80--;
            } else if (self->ext.et_801B6F30.unk82) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk82--;
            }
        }
        if (pads & (PAD_R1 | PAD_R2)) {
            if (self->ext.et_801B6F30.unk80 < 6) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk80 = 6;
            } else if (self->ext.et_801B6F30.unk82 < BEST_SCROLL_MAX) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk82 += 7;
                if (self->ext.et_801B6F30.unk82 > BEST_SCROLL_MAX) {
                    self->ext.et_801B6F30.unk82 = BEST_SCROLL_MAX;
                }
            }
        } else {
            if (pads & (PAD_L1 | PAD_L2)) {
                if (self->ext.et_801B6F30.unk80 > 0) {
                    g_api.PlaySfx(SFX_UI_MOVE);
                    self->ext.et_801B6F30.unk80 = 0;
                } else if (self->ext.et_801B6F30.unk82) {
                    g_api.PlaySfx(SFX_UI_MOVE);
                    if (self->ext.et_801B6F30.unk82 > 7) {
                        self->ext.et_801B6F30.unk82 -= 7;
                    } else {
                        self->ext.et_801B6F30.unk82 = 0;
                    }
                }
            }
        }
        if (pads & (PAD_LEFT | PAD_RIGHT)) {
            if (self->ext.et_801B6F30.unk84) {
                self->ext.et_801B6F30.unk84 = 0;
            } else {
                self->ext.et_801B6F30.unk84 = 1;
            }
            g_api.PlaySfx(SFX_UI_MOVE);
        }
        pads = g_pads[0].tapped;
        if (pads & BUTTON_CONFIRM) {
            enemyIndex =
                (self->ext.et_801B6F30.unk82 + self->ext.et_801B6F30.unk80) *
                    2 +
                self->ext.et_801B6F30.unk84;
            if (g_CastleFlags[(enemyIndex >> 3) + ENEMY_LIST_190] &
                (1 << (enemyIndex & 7))) {
                g_api.PlaySfx(SFX_UI_CONFIRM);
                SetStep(4);
            } else {
                g_api.PlaySfx(SFX_UI_ERROR);
            }
        } else if (pads & BUTTON_CANCEL) {
            SetStep(7);
        }
        prim = &g_PrimBuf[self->primIndex];
        for (i = 0; i < 10; i++) {
            prim = prim->next;
        }
        if (!self->ext.et_801B6F30.unk84) {
            prim->x0 = prim->x2 = 9;
            prim->x1 = prim->x3 = 0x80;
        } else {
            prim->x0 = prim->x2 = 0x80;
            prim->x1 = prim->x3 = 0xF7;
        }
        prim->y0 = prim->y1 = self->ext.et_801B6F30.unk80 * 0xC + 0x1F;
        prim->y2 = prim->y3 = prim->y0 + 0xC;
        prim->drawMode = DRAW_COLORS;
        prim = prim->next;
        if (self->ext.et_801B6F30.unk82) {
            prim->drawMode = DRAW_DEFAULT;
        } else {
            prim->drawMode = DRAW_HIDE;
        }
        prim = prim->next;
        if (self->ext.et_801B6F30.unk82 < BEST_SCROLL_MAX) {
            prim->drawMode = DRAW_DEFAULT;
        } else {
            prim->drawMode = DRAW_HIDE;
        }
        prim = prim->next;
        prim = prim->next;
        prim = prim->next;
        func_us_801B6E20(prim, self);
        break;

    case 4:
        switch (self->step_s) {
        case 0:
            if (g_api.func_80131F68()) {
                g_api.PlaySfx(SET_STOP_MUSIC);
            }
            self->step_s++;
            break;

        case 1:
            if (!g_api.func_80131F68()) {
                if ((g_CutsceneFlags & 0x200) == 0) {
                    prim = &g_PrimBuf[self->primIndex];
                    for (i = 0; i < 10; i++) {
                        prim = prim->next;
                    }
                    prim->drawMode = DRAW_HIDE;
                    prim = prim->next;
                    prim->drawMode = DRAW_HIDE;
                    prim = prim->next;
                    prim->drawMode = DRAW_HIDE;
                    self->ext.et_801B6F30.unk7E = 0x400;
                    self->ext.et_801B6F30.unk7C = 0x10;
                    SetStep(5);
                }
            }
            break;
        }
        break;

    case 5:
        self->ext.et_801B6F30.unk7C--;
        self->ext.et_801B6F30.unk7E -= 0x40;
        prim = &g_PrimBuf[self->primIndex];
#if TARGET == TARGET_PSP
        func_us_801B245C(prim, self->ext.et_801B6F30.unk7E,
                         self->ext.et_801B6F30.unk7C, 0x7C, 0x20, 7, 1);
#else
        func_us_801B245C(prim, self->ext.et_801B6F30.unk7E,
                         self->ext.et_801B6F30.unk7C, 0x74, 0x20, 7, 1);
#endif
        if (!self->ext.et_801B6F30.unk7C) {
            for (i = 0; i < 6; i++) {
                prim->drawMode = DRAW_HIDE;
                prim = prim->next;
            }
            for (i = 0; i < 9; i++) {
                prim = prim->next;
            }
            while (prim != NULL) {
                prim->drawMode = DRAW_HIDE;
                prim = prim->next;
            }
            tempEntity = self + 1;
            CreateEntityFromCurrentEntity(E_ID(ID_2F), tempEntity);
            tempEntity->params =
                (self->ext.et_801B6F30.unk82 + self->ext.et_801B6F30.unk80) *
                    2 +
                self->ext.et_801B6F30.unk84;
            g_CutsceneFlags &= ~0x400;
            SetStep(1);
        }
        break;

    case 7:
        if ((g_CutsceneFlags & 0x200) == 0) {
            prim = &g_PrimBuf[self->primIndex];
            for (i = 0; i < 10; i++) {
                prim = prim->next;
            }
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
            prim->drawMode = DRAW_HIDE;
            self->ext.et_801B6F30.unk7E = 0x400;
            self->ext.et_801B6F30.unk7C = 0x10;
            self->step++;
            g_CutsceneFlags |= 0x200;
        }
        break;

    case 8:
        self->ext.et_801B6F30.unk7C--;
        self->ext.et_801B6F30.unk7E -= 0x40;
        prim = &g_PrimBuf[self->primIndex];
        func_us_801B245C(prim, self->ext.et_801B6F30.unk7E,
                         self->ext.et_801B6F30.unk7C * 2, 0x74, 0x20, 7, 1);
        if (!self->ext.et_801B6F30.unk7C) {
            prim = &g_PrimBuf[self->primIndex];
            for (i = 0; i < 15; i++) {
                prim = prim->next;
            }
            while (prim != NULL) {
                prim->drawMode = DRAW_HIDE;
                prim = prim->next;
            }
            SetStep(9);
        }
        break;

    case 9:
        g_CutsceneFlags &= ~0x400;
        DestroyEntity(self);
        break;
    }
}

#if TARGET == TARGET_PSP
extern const char** D_us_8018181C;
extern const char** D_us_8018187C;
#else
static const char* D_us_8018181C[] = {
    _S("None"),
    _S("だいハート"),
    _S("$1"),
    _S("$25"),
    _S("$50"),
    _S("$100"),
    _S("$250"),
    _S("$400"),
    _S("$700"),
    _S("$1000"),
    _S("$2000"),
    _S("$5000"),
    _S("ハートのうつわ"),
    _S("にく"),
    _S("ナイフ(サブ)"),
    _S("Axe"),
    _S("クロス(サブ)"),
    _S("せいすい(サブ)"),
    _S("とけい(サブ)"),
    _S("バイブル(サブ)"),
    _S("けんじのいし(サブ)"),
    _S("ビブーティ(サブ)"),
    _S("アグネアのぶき(サブ)"),
    _S("ライフアップポーション")};
static const char* D_us_8018187C[] = {
    _S("HOL"), _S("DRK"), _S("FIR"), _S("THU"), _S("ICE"), _S("H2O"),
    _S("STN"), _S("PSN"), _S("CUR"), _S("CUT"), _S("HIT")};
#endif

static u16 D_us_801818A8[] = {
    ELEMENT_HOLY,  ELEMENT_DARK,  ELEMENT_FIRE,  ELEMENT_THUNDER,
    ELEMENT_ICE,   ELEMENT_WATER, ELEMENT_STONE, ELEMENT_POISON,
    ELEMENT_CURSE, ELEMENT_CUT,   ELEMENT_HIT};

#if TARGET == TARGET_PSP
extern const char** D_us_801818C0;
#else
static const char* D_us_801818C0[] = {
    _S("LV"),         _S("HP"),       "$EF",       _S("Exp"),
    _S("Drop Items"), _S("No."),      "\x1F\x1F",  _S("Strong VS."),
    _S("Immune"),     _S("Weak VS."), _S("Absorb")};
#endif

static const char* D_us_801818EC = _S("????????");
static const char* D_us_801818F0 = _S("????");

#ifdef PLATFORM_PSYZ
#define BEST_NONE 11 // BestWord: "None"
// uk: the bestiary words of ua_port.json (SHOP_W_BEST + the D_us_801818C0
// index, BEST_NONE for "None"); en keeps the stock strings
static const char* BestWord(int k) {
    const char* w = ShopWord(SHOP_W_BEST + k, 0, 0);
    return w ? w : k == BEST_NONE ? D_us_8018181C[0] : D_us_801818C0[k];
}
#define BEST_WORD(k) BestWord(k)
#define BEST_NONE_WORD BestWord(BEST_NONE)
// 16:9: the window grows BEST_G on each side, like the shop's item list
// (x -64..320), and BEST_DY up and down. Its content draws on screen over
// the open window (BestShow), not into the 256-texel page: the name and
// the number on top; the portrait, then the LV, HP and Exp block under it;
// right of it the resistances (BestResist, a 2x2 grid) and the drops; the
// description (two lines) at the bottom. A text row's ink is y-3 (й, ї) to y+7 (descenders):
// rows BEST_ROW apart (2..3 px between them), the next block BEST_NEXT
// under a row (6..7 px between them).
#define BEST_G MAX(SHOP_G - 4, 0)
#define BEST_DY 17
#define BEST_L (0x18 - BEST_G)  // the content's left edge
#define BEST_R (0xE8 + BEST_G)  // the content's right edge
#define BEST_GX (BEST_L + 0x68) // the grid, right of the 96 px portrait
#define BEST_C2 (BEST_GX + 0x90) // the grid's 2nd column, 18 cells right:
                                 // 13 cells for "STN, PSN, CUR" (en)
#define BEST_ROW 13
#define BEST_NEXT 18
#define BEST_TOP 0x1C    // the name and the number
#define BEST_PORT_Y 0x2A // the 112 px portrait
#define BEST_STAT_Y 0x9E // LV, HP, Exp
#define BEST_DESC_Y 0xC5 // the description's two lines (ink from y 0xC6)
#else
#define BEST_G 0
#define BEST_DY 0
#endif

const char* func_us_801B7C94(u16 itemId) {
    const char* name;
#ifdef PLATFORM_PSYZ
    if (!itemId) {
        return BEST_NONE_WORD;
    }
#endif
    if (itemId >= 0x80) {
        itemId -= 0x80;
#ifdef PLATFORM_PSYZ
        if (itemId >= SATURN_DROP_BASE) { // the Saturn's own (items.h)
            name = g_api.equipDefs[SATURN_DROP_HAND(itemId)].name;
        } else
#endif
        if (itemId < NUM_HAND_ITEMS) {
            name = g_api.equipDefs[itemId].name;
        } else {
            itemId -= NUM_HAND_ITEMS;
            name = g_api.accessoryDefs[itemId].name;
        }
    } else {
        name = D_us_8018181C[itemId];
    }
    return name;
}

Primitive* func_us_801B7D10(Primitive* prim, u16 arg1, s16 posY) {
    s16 x = 0x84;
    s16 y = 8;
    s32 i;
    if ((arg1 & ELEMENT_ALL) == 0) {
        prim = func_us_801B1064(prim, 0x84, posY, D_us_8018181C[0], 0x159);
    } else {
        for (i = 0; i < LEN(D_us_801818A8); i++) {
            if (arg1 & D_us_801818A8[i]) {
                prim = func_us_801B1064(prim, x, posY, D_us_8018187C[i], 0x15C);
                x += 0x1C;
            }
        }
    }
    return prim;
}

#ifdef PLATFORM_PSYZ

// the cells of a word (FF end)
static s32 BestLen(const char* w) {
    s32 n;

    for (n = 0; (u8)w[n] != 0xFF; n++) {
    }
    return n;
}

// The elements of mask from x0 in a row w px wide, from row y: each its icon
// and word in its colour, a cell apart, a new row when one would pass the
// row; "None" for none. Draws when pp is set; returns the number of rows.
static s32 BestElems(
    Primitive** pp, u16 mask, s16 x0, s16 w, s16 y) {
    s32 i, n, rows = 1;
    s16 x = x0;
    const char* s;

    if (!(mask & ELEMENT_ALL)) {
        if (pp) {
            *pp = func_us_801B1064(*pp, x, y, BEST_NONE_WORD, 0x159);
        }
        return 1;
    }
    for (i = 0; i < LEN(D_us_801818A8); i++) {
        if (!(mask & D_us_801818A8[i])) {
            continue;
        }
        s = ShopWord(SHOP_W_ELEM + i, 0, 0);
        if (!s) {
            s = D_us_8018187C[i];
        }
        n = BestLen(s);
        if (x > x0 && x + (n + 1) * 8 > x0 + w) { // the icon and the name
            x = x0;
            y += BEST_ROW;
            rows++;
        }
        if (pp) {
            Primitive* p;

            if (LANG_MENU_FONT_ON()) { // the icon, in the atlas
                p = *pp;
                p->clut = PAL_UNK_196;
                p->drawMode = DRAW_DEFAULT;
                p->x0 = x;
                ShopCellY(p, y);
                p->y0 += 2;
                p->y3 = p->y0;
                p->tpage = 0x1D;
                p->u0 = i * 8;
                p->v0 = ELEM_ICONS_V;
                p->v1 = 8;
                ShopTint(p, Elem_Tint(g_ElemRgb[i]));
                *pp = p->next;
            }
            p = *pp;
            *pp = func_us_801B1064(*pp, x + 9, y, s, 0x196);
            for (; p != *pp; p = p->next) {
                ShopTint(p, Elem_Tint(g_ElemRgb[i]));
            }
        }
        x += (n + 2) * 8;
    }
    return rows;
}

// Strong VS. | Immune, Weak VS. | Absorb right of the portrait from *py:
// the values under the label, ", " between them, wrapped inside the cell
// (column 1 stays 2 cells clear of column 2); *py becomes the next block's y
static Primitive* BestResist(Primitive* prim, EnemyDef* e, s16* py) {
    u16 masks[4];
    s16 xs[2], ws[2];
    s32 i, c, rows;
    s16 y = *py;

    masks[0] = e->strengths;
    masks[1] = e->immunes;
    masks[2] = e->weaknesses;
    masks[3] = e->absorbs;
    xs[0] = BEST_GX;
    ws[0] = BEST_C2 - BEST_GX - 16;
    xs[1] = BEST_C2;
    ws[1] = BEST_R - BEST_C2;
    for (i = 0; i < 4; i += 2) {
        rows = MAX(BestElems(NULL, masks[i], 0, ws[0], 0),
                   BestElems(NULL, masks[i + 1], 0, ws[1], 0));
        for (c = 0; c < 2; c++) {
            Primitive* p = prim;

            prim = func_us_801B1064(
                prim, xs[c], y, BEST_WORD(7 + i + c), 0x196);
            for (; p != prim; p = p->next) { // a weakness red, else blue
                ShopTint(p, i + c == 2 ? TINT_BONUS_DOWN : TINT_BONUS_UP);
            }
            BestElems(&prim, masks[i + c], xs[c], ws[c], y + BEST_ROW);
        }
        y += BEST_ROW * rows + BEST_NEXT;
    }
    *py = y;
    return prim;
}

// len digit cells of value (or of str), right-aligned to x
static Primitive* BestNum(
    Primitive* prim, u32 value, const char* str, s32 len, s16 x, s16 y) {
    s32 i;

    if (str) {
        func_us_801B3FB4(prim, str, len, 1);
    } else {
        func_us_801B3EC8(prim, value, len);
    }
    for (i = 0; i < len; i++) {
        prim->clut = PAL_UNK_196;
        prim->x0 = x - (len - i) * 8;
        SHOP_Y(prim, y);
        prim = prim->next;
    }
    return prim;
}

// The description (Shift-JIS, '@' a new line) in the menu font's cells like
// the rest of the page, white, BEST_ROW a line: the stock 12x16 text
// (shaded, with a shadow) looked smeared. Parsed as ShopDescLine does.
static Primitive* BestDesc(Primitive* prim, const char* str, s16 y) {
    s16 x = BEST_L;
    s32 ch, c;

    while (prim && (u8)*str >= 8) {
        ch = (u8)*str++;
        if (ch == '@') {
            x = BEST_L;
            y += BEST_ROW;
            continue;
        }
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              ch == ' ')) {
            ch = ch << 8 | (u8)*str++;
            if (ch == 0x8168) {
                str += 2; // the stock ”” pair is one mark
            }
        }
        c = Lang_SjisCell(ch);
        if (c > 0) {
            prim->clut = PAL_UNK_196;
            prim->drawMode = DRAW_DEFAULT;
            prim->x0 = x;
            ShopCellY(prim, y);
            ShopCell(prim, c);
            prim = prim->next;
        }
        x += 8;
    }
    return prim;
}

void func_us_801B7DF8(Primitive* prim, Entity* arg1, s16 enemyId) {
    EnemyDef* e = &g_api.enemyDefs[enemyId];
    u8 params = arg1->params;
    Primitive* p;
    const char* w;
    s16 y;

    prim->drawMode = DRAW_DEFAULT; // the portrait
    prim->x0 = BEST_L;
    prim->y0 = BEST_PORT_Y;
    prim = prim->next;
    // the description: the stock texture only without the menu font
    prim->drawMode = LANG_MENU_FONT_ON() ? DRAW_HIDE : DRAW_DEFAULT;
    prim->x0 = BEST_L;
    prim->y0 = BEST_DESC_Y;
    prim = prim->next;

    // the name left, the number right
    prim = func_us_801B1064(prim, BEST_L, BEST_TOP, e->name, 0x196);
    prim = func_us_801B1064(
        prim, BEST_R - 0x30, BEST_TOP, BEST_WORD(5), 0x196); // "No."
    prim = BestNum(prim, params + 1, NULL, 3, BEST_R, BEST_TOP);

    // under the portrait: LV, HP (red, as on the status page), Exp; the
    // numbers on its right edge
    y = BEST_STAT_Y;
    prim = func_us_801B1064(prim, BEST_L, y, BEST_WORD(0), 0x196); // "LV"
    prim = BestNum(prim, e->level, params ? NULL : D_us_801818C0[6], 2,
                   BEST_L + 0x60, y); // "??"
    y += BEST_ROW;
    p = prim;
    prim = func_us_801B1064(prim, BEST_L, y, BEST_WORD(1), 0x196); // "HP"
    for (; p != prim; p = p->next) {
        ShopTint(p, TINT_HP);
    }
    prim = BestNum(prim, e->hitPoints,
                   e->hitPoints > 9999 ? D_us_801818F0 : NULL, 4,
                   BEST_L + 0x60, y); // "????"
    y += BEST_ROW;
    prim = func_us_801B1064(prim, BEST_L, y, BEST_WORD(3), 0x196); // "Exp"
    prim = BestNum(prim, e->exp, NULL, 4, BEST_L + 0x60, y);

    y = BEST_TOP + BEST_NEXT;
    prim = BestResist(prim, e, &y);

    // the drops, one a row; uk: one line for none («Здобичі немає»)
    w = ShopWord(SHOP_W_NO_DROPS, 0, 0);
    if (!e->uncommonItemId && !e->rareItemId && w) {
        prim = func_us_801B1064(prim, BEST_GX, y, w, 0x159);
    } else {
        prim = func_us_801B1064(
            prim, BEST_GX, y, BEST_WORD(4), 0x196); // "Drop Items"
        if (!e->uncommonItemId && !e->rareItemId) {
            prim = func_us_801B1064(
                prim, BEST_GX, y + BEST_ROW, BEST_NONE_WORD, 0x159);
        }
    }
    if (e->uncommonItemId) {
        y += BEST_ROW;
        prim = func_us_801B1064(
            prim, BEST_GX, y, func_us_801B7C94(e->uncommonItemId), 0x196);
    }
    if (e->rareItemId) {
        y += BEST_ROW;
        prim = func_us_801B1064(
            prim, BEST_GX, y,
            g_CastleFlags[(params >> 3) + ENEMY_LIST_RAREDROP_1B0] &
                    (1 << (params & 7))
                ? func_us_801B7C94(e->rareItemId)
                : D_us_801818EC, // "????????"
            0x196);
    }
    if (LANG_MENU_FONT_ON()) {
        prim = BestDesc(
            prim, LANG_SJIS(BEST_ABOUT(params)), BEST_DESC_Y + 4);
    }
    while (prim != NULL) {
        prim->drawMode = DRAW_HIDE;
        prim = prim->next;
    }
}

// The content (prims 10 on: portrait, description, text) draws on screen
// over the window: drawn once the window is open, hidden while it moves.
static void BestShow(Entity* self, u16 enemyId, s32 show) {
    Primitive* prim = &g_PrimBuf[self->primIndex];
    Primitive* p;
    s32 i;

    for (i = 0; i < 10; i++) {
        prim = prim->next;
    }
    if (show) {
        func_us_801B7DF8(prim, self, enemyId);
    }
    for (p = prim; p != NULL; p = p->next) {
        p->priority = 0x1FD;
        if (!show) {
            p->drawMode = DRAW_HIDE;
        }
    }
}
#else
void func_us_801B7DF8(Primitive* prim, Entity* arg1, s16 enemyId) {
    s16 posX, posY;
    s32 i;
    EnemyDef* enemyDef;
    u8 params;
    u16 clut;

    enemyDef = &g_api.enemyDefs[enemyId];
    prim->drawMode = DRAW_DEFAULT;
    prim = prim->next;
    prim->drawMode = DRAW_DEFAULT;
    prim = prim->next;

    posX = 0x80;
    posY = 0x34;
    prim = func_us_801B1064(
        prim, posX, posY, D_us_801818C0[7], 0x196); // "Strong VS."
    prim = func_us_801B7D10(prim, enemyDef->strengths, 0x3D);
    posY += 0x14;
    prim =
        func_us_801B1064(prim, posX, posY, D_us_801818C0[8], 0x196); // "Immune"
    prim = func_us_801B7D10(prim, enemyDef->immunes, 0x51);
    posY += 0x14;
    prim = func_us_801B1064(
        prim, posX, posY, D_us_801818C0[9], 0x196); // "Weak VS."
    prim = func_us_801B7D10(prim, enemyDef->weaknesses, 0x65);
    posY += 0x14;
    prim = func_us_801B1064(
        prim, posX, posY, D_us_801818C0[10], 0x196); // "Absorb"
    prim = func_us_801B7D10(prim, enemyDef->absorbs, 0x79);

    posX = 0x18;
    prim = func_us_801B1064(prim, posX, 0x28, enemyDef->name, 0x196);

    posX += 0xA0;
    prim = func_us_801B1064(prim, posX, 0x28, D_us_801818C0[5], 0x196); // "No."

    posX = 0xD0;
    func_us_801B3EC8(prim, arg1->params + 1, 3);
    for (i = 0; i < 3; i++) {
        prim->clut = PAL_UNK_196;
        prim->x0 = posX;
        prim->y0 = 0x28;
        prim = prim->next;
        posX += 8;
    }
    posX = 0x1C;
    prim = func_us_801B1064(prim, posX, 0x34, D_us_801818C0[0], 0x196); // "LV"
    posX += 0x12;
    if (arg1->params) {
        func_us_801B3EC8(prim, enemyDef->level, 2);
    } else {
        func_us_801B3FB4(prim, D_us_801818C0[6], 2, 1); // "??"
    }
    for (i = 0; i < 2; i++) {
        prim->clut = PAL_UNK_196;
        prim->x0 = posX;
        prim->y0 = 0x34;
        if (prim->drawMode != DRAW_HIDE) {
            posX += 8;
        }
        prim = prim->next;
    }
    posX = 0x44;
    prim = func_us_801B1064(prim, posX, 0x34, D_us_801818C0[1], 0x196); // "HP"
    posX += 0x12;
    if (enemyDef->hitPoints > 9999) {
        func_us_801B3FB4(prim, D_us_801818F0, 4, 1); // "????"
    } else {
        func_us_801B3EC8(prim, enemyDef->hitPoints, 4);
    }
    for (i = 0; i < 4; i++) {
        prim->clut = PAL_UNK_196;
        prim->x0 = posX;
        prim->y0 = 0x34;
        if (prim->drawMode != DRAW_HIDE) {
            posX += 8;
        }
        prim = prim->next;
    }
    posX = 0x80;
    prim = func_us_801B1064(prim, posX, 0xA6, D_us_801818C0[3], 0x196); // "Exp"
    posX += 0x1C;
    func_us_801B3EC8(prim, enemyDef->exp, 4);
    for (i = 0; i < 4; i++) {
        prim->clut = PAL_UNK_196;
        prim->x0 = posX;
        prim->y0 = 0xA6;
        prim = prim->next;
        posX += 8;
    }
    posX = 0x80;
    prim = func_us_801B1064(
        prim, posX, 0x85, D_us_801818C0[4], 0x196); // "Drop Items"
    posX = enemyDef->uncommonItemId;
    if (posX != 0) {
        clut = 0x196;
    } else {
        clut = 0x159;
    }
    prim = func_us_801B1064(prim, 0x84, 0x8F, func_us_801B7C94(posX), clut);
    params = arg1->params;
    if ((g_CastleFlags[(params >> 3) + ENEMY_LIST_RAREDROP_1B0] &
         (1 << (params & 7))) ||
        !enemyDef->rareItemId) {
        prim = func_us_801B1064(
            prim, 0x84, 0x99, func_us_801B7C94(enemyDef->rareItemId), clut);
    } else {
        prim = func_us_801B1064(
            prim, 0x84, 0x99, D_us_801818EC, 0x196); // "????????"
    }
    while (prim != NULL) {
        prim->drawMode = DRAW_HIDE;
        prim = prim->next;
    }
}
#endif

void func_us_801B8234(Entity* self) {
    Primitive* prim;
    s32 primIndex;
    s32 i;
    s16 enemyIndex;
    u16 enemyId;
    u16 pads;
    u8* pix;
    const char* s3;
    EnemyDef* enemyDef;
    s32 pad[12];

    enemyId = BEST_ID(self->params);
    switch (self->step) {
    case 0:
#if TARGET == TARGET_PSP
        primIndex = g_api.AllocPrimitives(PRIM_SPRT, 0xAE);
#else
#ifdef PLATFORM_PSYZ
        // the longer uk words and element names, the description's cells
        // (BestDesc, up to 57): 12 + about 250 cells
        primIndex = g_api.AllocPrimitives(PRIM_SPRT, 0x118);
#else
        primIndex = g_api.AllocPrimitives(PRIM_SPRT, 0x86);
#endif
#endif
        if (primIndex != -1) {
            InitializeEntity(g_EInitCommon);
            i = 0;
            self->flags |= FLAG_HAS_PRIMS;
            self->primIndex = primIndex;
            prim = &g_PrimBuf[primIndex];
            for (; prim != NULL; i++) {
                if (i < 6) {
                    prim->type = PRIM_LINE_G2;
                    prim->r0 = prim->r1 = 0x80;
                    prim->g0 = prim->g1 = 0x80;
                    prim->b0 = prim->b1 = 0x80;
                    prim->priority = 0x1FA;
                    prim->drawMode = DRAW_HIDE;
                } else if (i < 8) {
                    prim->type = PRIM_G4;
                    prim->x0 = prim->x1 = prim->x2 = prim->x3 = 0x80;
                    prim->y0 = prim->y1 = 0x1E - BEST_DY;
                    prim->y2 = prim->y3 = 0xDE + BEST_DY;
                    prim->priority = 0x1FA;
                    prim->drawMode = DRAW_HIDE;
#if TARGET == TARGET_PSP
                } else if (i < 10) {
                    prim->type = PRIM_GT4;
                    prim->tpage = 0x110;
                    prim->u0 = prim->u2 = (i - 9) * 0x78 + 0x80;
                    prim->u1 = prim->u3 = prim->u0 + 0x78;
                    prim->v0 = prim->v1 = 0x26;
                    prim->v2 = prim->v3 = prim->v0 + 0xB0;
                    prim->x0 = prim->x1 = prim->x2 = prim->x3 = 0x80;
                    prim->y0 = prim->y1 = 0x26;
                    prim->y2 = prim->y3 = 0xD6;
                    prim->priority = 0x1FC;
                    prim->drawMode = DRAW_HIDE;
                } else if (i == 10) {
                    prim->type = PRIM_GT4;
                    prim->tpage = 0x2110;
                    prim->u0 = prim->u2 = 0x20;
                    prim->u1 = prim->u3 = prim->u0 + 0x5F;
                    prim->v0 = prim->v1 = 0;
                    prim->v2 = prim->v3 = prim->v0 + 0x6F;
                    prim->x0 = prim->x2 = 0x1C;
                    prim->x1 = prim->x3 = prim->x0 + (prim->u1 - prim->u0);
                    prim->y0 = prim->y1 = 0x3C;
                    prim->y2 = prim->y3 = prim->y0 + (prim->v2 - prim->v0);
                    prim->priority = 0x11;
                    prim->drawMode = DRAW_HIDE;
                } else if (i == 11) {
                    prim->tpage = 0x10;
                    prim->clut = PAL_UNK_1A1;
                    prim->u0 = 0;
                    prim->v0 = 0x80;
                    prim->u1 = 0x80;
                    prim->v1 = 0x40;
                    prim->x0 = 0x84;
                    prim->y0 = 0x38;
                    prim->priority = 0x12;
                    prim->drawMode = DRAW_HIDE;
                } else if (i == 12) {
                    prim->tpage = 0x10;
                    prim->clut = PAL_UNK_1A1;
                    prim->u0 = 0;
                    prim->v0 = 0xC0;
                    prim->v1 = 0x20;
                    prim->u1 = 0xF0;
                    prim->x0 = 0xA;
                    prim->y0 = 0xB4;
                    prim->priority = 0x12;
                    prim->drawMode = DRAW_HIDE;
#else
                } else if (i < 10) {
                    prim->type = PRIM_GT4;
                    prim->tpage = 0x114;
                    prim->u0 = prim->u2 = (i - 9) * 0x70 + 0x80;
                    prim->u1 = prim->u3 = prim->u0 + 0x70;
                    prim->v0 = prim->v1 = 0x26;
                    prim->v2 = prim->v3 = prim->v0 + 0xB0;
                    prim->x0 = prim->x1 = prim->x2 = prim->x3 = 0x80;
                    prim->y0 = prim->y1 = 0x26 - BEST_DY;
                    prim->y2 = prim->y3 = 0xD6 + BEST_DY;
                    prim->priority = 0x1FC;
                    prim->drawMode = DRAW_HIDE;
                } else if (i == 10) {
                    prim->tpage = 0x110;
                    prim->u0 = 0x20;
                    prim->v0 = 0;
                    prim->u1 = 0x60;
                    prim->v1 = 0x70;
                    prim->x0 = 0x18;
                    prim->y0 = 0x3C;
                    prim->priority = 0x11;
                    prim->drawMode = DRAW_HIDE;
                } else if (i == 11) {
                    prim->tpage = 0x10;
                    prim->clut = PAL_UNK_1A1;
                    prim->u0 = 0;
                    prim->v0 = 0xC0;
                    prim->v1 = 0x20;
                    prim->u1 = 0xF0;
                    prim->x0 = 0x18;
                    prim->y0 = 0xB4;
                    prim->priority = 0x12;
                    prim->drawMode = DRAW_HIDE;
#endif
                } else {
                    prim->clut = PAL_UNK_196;
                    prim->tpage = 0x1E;
                    prim->u1 = prim->v1 = 8;
                    prim->priority = 0x12;
                    prim->drawMode = DRAW_HIDE;
                }
                prim = prim->next;
            }
        }
        break;

    case 1:
        switch (self->step_s) {
        case 0:
            self->step_s++;
            break;

        case 1:
            if (g_api.LoadMonsterLibrarianPreview(self->params)) {
                self->step_s++;
            }
            break;

        case 2:
            if (!g_IsUsingCd) {
                self->step_s++;
            }
            break;

        case 3:
            func_us_801B11A0(0, 0x180, 0x100, 0x60);
            pix = g_Pix[0];
#if TARGET == TARGET_PSP
            for (i = 0; i < 4; i++) {
                s3 = D_psp_092A5F98[i];
            }
            enemyDef = &g_api.enemyDefs[enemyId];
            s3 = D_psp_092A5F48[self->params];
            func_us_801B0C40(pix, s3, 0, 0x1C0, 0x6E);
            s3 = D_psp_092A5F40[self->params];
            func_us_801B0C40(pix, s3, 0, 0x1D0, 0x6E);
#else
            s3 = LANG_SJIS(BEST_ABOUT(self->params));
            func_us_801B0C40(pix, s3, 0, 0x1C0, 0x6E);
#endif
            self->step_s++;
            break;

        case 4:
            prim = &g_PrimBuf[self->primIndex];
#ifndef PLATFORM_PSYZ // PSYZ: once the window is open (BestShow)
            for (i = 0; i < 10; i++) {
                prim = prim->next;
            }
            func_us_801B7DF8(prim, self, enemyId);
#endif
            self->ext.et_801B6F30.unk7C = 0;
            self->ext.et_801B6F30.unk7E = 0;
            SetStep(2);
        }
        break;

    case 2:
        self->ext.et_801B6F30.unk7C++;
        self->ext.et_801B6F30.unk7E += 0x40;
        prim = &g_PrimBuf[self->primIndex];
#if TARGET == TARGET_PSP
        func_us_801B245C(prim, self->ext.et_801B6F30.unk7E,
                         self->ext.et_801B6F30.unk7C * 2, 0x80, 0x20, 7, 0);
#else
        func_us_801B245C(prim, self->ext.et_801B6F30.unk7E,
                         self->ext.et_801B6F30.unk7C * 2, 0x78 + BEST_G, 0x20,
                         7, 0);
#endif
        if (self->ext.et_801B6F30.unk7C == 0x10) {
#ifdef PLATFORM_PSYZ
            BestShow(self, enemyId, 1);
#endif
            SetStep(3);
        }
        break;

    case 3:
        pads = g_pads[0].repeat;
        if (pads & PAD_RIGHT) {
#if TARGET == TARGET_PSP
            for (enemyIndex = self->params + 1; enemyIndex < 0x94;
                 enemyIndex++) {
#else
            for (enemyIndex = self->params + 1; enemyIndex < BEST_COUNT;
                 enemyIndex++) {
#endif
                if (g_CastleFlags[(enemyIndex >> 3) + ENEMY_LIST_190] &
                        (1 << (enemyIndex & 7)) &&
                    BEST_ID(self->params) != 0xFFFF) {
                    self->params = enemyIndex;
                    SetStep(4);
                    break;
                }
            }
        } else if (pads & PAD_LEFT) {
            for (enemyIndex = self->params - 1; enemyIndex >= 0; enemyIndex--) {
                if (g_CastleFlags[(enemyIndex >> 3) + ENEMY_LIST_190] &
                        (1 << (enemyIndex & 7)) &&
                    BEST_ID(self->params) != 0xFFFF) {
                    self->params = enemyIndex;
                    SetStep(4);
                    break;
                }
            }
        }
        pads = g_pads[0].tapped;
        if (pads & BUTTON_CANCEL) {
            SetStep(7);
        }
        break;

    case 4:
#ifdef PLATFORM_PSYZ
        BestShow(self, enemyId, 0);
#endif
        self->ext.et_801B6F30.unk7E = 0x400;
        self->ext.et_801B6F30.unk7C = 0x10;
        SetStep(5);
        break;

    case 5:
        self->ext.et_801B6F30.unk7C--;
        self->ext.et_801B6F30.unk7E -= 0x40;
        prim = &g_PrimBuf[self->primIndex];
#if TARGET == TARGET_PSP
        func_us_801B245C(prim, self->ext.et_801B6F30.unk7E,
                         self->ext.et_801B6F30.unk7C, 0x80, 0x20, 7, 0);
#else
        func_us_801B245C(prim, self->ext.et_801B6F30.unk7E,
                         self->ext.et_801B6F30.unk7C, 0x74 + BEST_G, 0x20, 7,
                         0);
#endif
        if (!self->ext.et_801B6F30.unk7C) {
            SetStep(1);
        }
        break;

    case 7:
        if ((g_CutsceneFlags & 0x200) == 0) {
#ifdef PLATFORM_PSYZ
            BestShow(self, enemyId, 0);
#endif
            self->ext.et_801B6F30.unk7E = 0x400;
            self->ext.et_801B6F30.unk7C = 0x10;
            self->step++;
        }
        break;

    case 8:
        self->ext.et_801B6F30.unk7C--;
        self->ext.et_801B6F30.unk7E -= 0x40;
        prim = &g_PrimBuf[self->primIndex];
#if TARGET == TARGET_PSP
        func_us_801B245C(prim, self->ext.et_801B6F30.unk7E,
                         self->ext.et_801B6F30.unk7C * 2, 0x80, 0x20, 7, 0);
#else
        func_us_801B245C(prim, self->ext.et_801B6F30.unk7E,
                         self->ext.et_801B6F30.unk7C * 2, 0x74 + BEST_G, 0x20,
                         7, 0);
#endif
        if (!self->ext.et_801B6F30.unk7C) {
            g_CutsceneFlags |= 0x400;
            DestroyEntity(self);
        }
        break;
    }
}

#if TARGET == TARGET_PSP
extern const char** D_us_801818F4;
#else
static const char* D_us_801818F4[] = {
    _S("Metamorphosis 1"),
    _S("Prologue"),
    _S("Dance of Illusions"),
    _S("Moonlight Nocturne"),
    _S("Prayer"),
    _S("Dracula's Castle"),
    _S("Dance of Gold"),
    _S("Marble Gallery"),
    _S("Tower of Mist"),
    _S("Wood Carving Partita"),
    _S("Door of Holy Spirits"),
    _S("Festival of Servants"),
    _S("Land of Benediction"),
    _S("Requiem for the Gods"),
    _S("Crystal Teardrop"),
    _S("Abandoned Pit"),
    _S("Rainbow Cemetery"),
    _S("Silence"),
    _S("Lost Painting"),
    _S("Dance of Pales"),
    _S("Curse Zone"),
    _S("Enchanted Banquet"),
    _S("Wandering Ghosts"),
    _S("The Tragic Prince"),
    _S("Door to the Abyss"),
    _S("Heavenly Doorway"),
    _S("Death Ballad"),
    _S("Blood Relations"),
    _S("Metamorphosis 2"),
    _S("Finale Toccata"),
    _S("Black Banquet"),
    _S("Metamorphosis 3"),
    _S("I am the wind"),
};
#endif

static u16 D_us_80181978[] = {
    MU_METAMORPHOSIS,
    MU_PROLOGUE,
    MU_DANCE_OF_ILLUSIONS,
    MU_MOONLIGHT_NOCTURNE,
    MU_PRAYER,
    MU_DRACULAS_CASTLE,
    MU_DANCE_OF_GOLD,
    MU_MARBLE_GALLERY,
    MU_TOWER_OF_MIST,
    MU_WOOD_CARVING_PARTITA,
    MU_DOOR_OF_HOLY_SPIRITS,
    MU_FESTIVAL_OF_SERVANTS,
    MU_LAND_OF_BENEDICTION,
    MU_REQUIEM_FOR_THE_GODS,
    MU_CRYSTAL_TEARDROPS,
    MU_ABANDONED_PIT,
    MU_RAINBOW_CEMETERY,
    MU_SILENCE,
    MU_LOST_PAINTING,
    MU_DANCE_OF_PALES,
    MU_CURSE_ZONE,
    MU_ENCHANTED_BANQUET,
    MU_WANDERING_GHOSTS,
    MU_THE_TRAGIC_PRINCE,
    MU_THE_DOOR_TO_THE_ABYSS,
    MU_HEAVENLY_DOORWAY,
    MU_DEATH_BALLAD,
    MU_BLOOD_RELATIONS,
    MU_METAMORPHOSIS_II,
    MU_FINAL_TOCATTA,
    MU_BLACK_BANQUET,
    MU_METAMORPHOSIS_III,
    MU_STAFF_CREDITS,
};

void func_us_801B8958(Primitive* prim, Entity* self) {
    s16 posY;
    s32 i, j;

    posY = 16;
    j = self->ext.et_801B6F30.unk82;
    for (i = 0; i < 7; i++, j++) {
        prim = func_us_801B1064(prim, 16, posY, D_us_801818F4[j], 0x196);
        posY += 12;
    }
    while (prim != NULL) {
        prim->drawMode = DRAW_HIDE;
        prim = prim->next;
    }
}

void func_us_801B8A00(Entity* self) {
    DRAWENV drawEnv;
    DR_ENV* dr_env;
    Primitive* prim;
    s32 primIndex;
    s32 i;
    u16 pads;
    s16 sfxIndex;
    u8* pix;

    RECT clipRect = {.x = 0x100, .y = 0x100, .w = 0x100, .h = 0x100};
    switch (self->step) {
    case 0:
        primIndex = g_api.AllocPrimitives(PRIM_SPRT, 0x140);
        if (primIndex != -1) {
            InitializeEntity(g_EInitCommon);
            i = 0;
#if TARGET == TARGET_PSP
            self->ext.et_801B6F30.unk86 = 0;
#endif
            self->flags |= FLAG_HAS_PRIMS;
            self->primIndex = primIndex;
            prim = &g_PrimBuf[primIndex];
            for (; prim != NULL; i++) {
                if (i < 6) {
                    prim->type = PRIM_LINE_G2;
                    prim->r0 = prim->r1 = 0x80;
                    prim->g0 = prim->g1 = 0x80;
                    prim->b0 = prim->b1 = 0x80;
                    prim->priority = 0x1FA;
                    prim->drawMode = DRAW_HIDE;
                } else if (i < 8) {
                    prim->type = PRIM_G4;
                    prim->x0 = prim->x1 = prim->x2 = prim->x3 = 0x80;
                    prim->y0 = prim->y1 = 0x16;
                    prim->y2 = prim->y3 = 0x7A;
                    prim->priority = 0x1FA;
                    prim->drawMode = DRAW_HIDE;
                } else if (i < 10) {
                    prim->type = PRIM_GT4;
#if TARGET == TARGET_PSP
                    prim->tpage = 0x110;
#else
                    prim->tpage = 0x114;
#endif
                    prim->u0 = prim->u2 = (i - 8) * 0x6C + 8;
                    prim->u1 = prim->u3 = prim->u0 + 0x6C;
                    prim->v0 = prim->v1 = 0xE;
                    prim->v2 = prim->v3 = 0x62;
                    prim->x0 = prim->x1 = prim->x2 = prim->x3 = 0x80;
                    prim->y0 = prim->y1 = 0x1E;
                    prim->y2 = prim->y3 = 0x72;
                    prim->priority = 0x1FC;
                    prim->drawMode = DRAW_HIDE;
                } else if (i == 10) {
                    prim->type = PRIM_G4;
                    prim->y0 = prim->y1 = 0x4B;
                    prim->y2 = prim->y3 = 0x57;
#if TARGET == TARGET_PSP
                    PRED(prim) = 0x40;
                    PGRN(prim) = 0x10;
                    PBLU(prim) = 0x10;
#else
                    PRED(prim) = 0;
                    PGRN(prim) = 0x20;
                    PBLU(prim) = 0x40;
#endif
                    prim->priority = 0x1FB;
                    prim->drawMode = DRAW_HIDE;
                } else if (i < 13) {
                    prim->type = PRIM_GT4;
                    prim->tpage = 0x1E;
                    prim->clut = 0x17F;
                    prim->u0 = prim->u2 = 0x58;
                    prim->u1 = prim->u3 = 0x60;
                    prim->v0 = prim->v1 = (i - 11) * 8 + 0x70;
                    prim->v2 = prim->v3 = 0x78 - (i - 11) * 8;
                    prim->x0 = prim->x2 = 0x7C;
                    prim->x1 = prim->x3 = prim->x0 + 8;
                    prim->y0 = prim->y1 = (i - 11) * 0x60 + 0x14;
                    prim->y2 = prim->y3 = prim->y0 + 8;
                    prim->priority = 0x1FC;
                    prim->drawMode = DRAW_HIDE;
                } else if (i == 13) {
                    dr_env = g_api.func_800EDB08((POLY_GT4*)prim);
                    if (dr_env != NULL) {
                        prim->type = PRIM_ENV;
                        prim->priority = 0x10;
                        prim->drawMode = DRAW_DEFAULT;
                        drawEnv = g_CurrentBuffer->draw;
                        drawEnv.isbg = 1;
                        drawEnv.clip = clipRect;
#if TARGET == TARGET_PSP
                        drawEnv.ofs[0] = 0;
#else
                        drawEnv.ofs[0] = 0x100;
#endif
                        drawEnv.ofs[1] = 0x100;
                        SHOP_CAPTURE_ENV(dr_env, &drawEnv);
                    } else {
                        self->step = 0;
                        g_api.FreePrimitives(self->primIndex);
                        self->flags &= ~FLAG_HAS_PRIMS;
                        return;
                    }
                    prim = prim->next;
                    dr_env = g_api.func_800EDB08((POLY_GT4*)prim);
                    if (dr_env != NULL) {
                        prim->type = PRIM_ENV;
                        prim->priority = 0x13;
                        prim->drawMode = DRAW_UNK_800;
                    } else {
                        self->step = 0;
                        g_api.FreePrimitives(self->primIndex);
                        self->flags &= ~FLAG_HAS_PRIMS;
                        return;
                    }
#if TARGET == TARGET_PSP
                } else if (i == 14) {
                    prim->tpage = 0x10;
                    prim->clut = PAL_UNK_1A1;
                    prim->u0 = 0;
                    prim->v0 = 0x80;
                    prim->u1 = 0xE0;
                    prim->v1 = 0x20;
                    prim->x0 = 0x10;
                    prim->y0 = 0x14;
                    prim->priority = 0x12;
                    prim->drawMode = DRAW_HIDE;
#endif
                } else {
                    prim->clut = PAL_UNK_196;
                    prim->tpage = 0x1E;
                    prim->u1 = prim->v1 = 8;
                    prim->priority = 0x11;
                    prim->drawMode = DRAW_HIDE;
                }
                prim = prim->next;
            }
            self->ext.et_801B6F30.unk80 = 0;
            self->ext.et_801B6F30.unk82 = 0;
#if TARGET == TARGET_PSP
            self->ext.et_801B6F30.unk84 = 0;
#endif
        }
        break;

    case 1:
#if TARGET == TARGET_PSP
        if (!self->step_s) {
            func_us_801B11A0(0, 0x180, 0x100, 0x60);
            pix = g_Pix[0];
            pix = func_psp_09269FF0(D_psp_092A4CC8, pix, 0, 0x180);
            self->step_s++;
            break;
        }
#endif
        if (g_CutsceneFlags & 0x400) {
            SetStep(2);
            self->ext.et_801B6F30.unk7C = 0;
            self->ext.et_801B6F30.unk7E = 0;
        }
        break;

    case 2:
        self->ext.et_801B6F30.unk7C++;
        self->ext.et_801B6F30.unk7E += 0x40;
        prim = &g_PrimBuf[self->primIndex];
        func_us_801B245C(prim, self->ext.et_801B6F30.unk7E,
                         self->ext.et_801B6F30.unk7C * 2, 0x74, 0x20, 7, 1);
        for (i = 0; i < 15; i++) {
            prim = prim->next;
        }
#if TARGET == TARGET_PSP
        func_psp_0926ADD8(prim, self);
#else
        func_us_801B8958(prim, self);
#endif
        if (self->ext.et_801B6F30.unk7C == 0x10) {
            g_api.PlaySfx(SET_STOP_SEQ);
            SetStep(3);
        }
        break;

    case 3:
#if TARGET == TARGET_PSP
        pads = g_pads[0].repeat;
        if (pads & PAD_DOWN) {
            if (self->ext.et_801B6F30.unk80 < 3) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk80++;
            }
        } else if (pads & PAD_UP) {
            if (self->ext.et_801B6F30.unk80 > 0) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk80--;
            }
        }
        if (pads & (PAD_LEFT | PAD_RIGHT)) {
            if (self->ext.et_801B6F30.unk84) {
                self->ext.et_801B6F30.unk84 = 0;
            } else {
                self->ext.et_801B6F30.unk84 = 1;
            }
            g_api.PlaySfx(SFX_UI_MOVE);
        }
#else
        pads = g_pads[0].repeat;
        if (pads & PAD_DOWN) {
            if (self->ext.et_801B6F30.unk80 < 6) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk80++;
            } else if (self->ext.et_801B6F30.unk82 < 0x1A) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk82++;
            }
        } else if (pads & PAD_UP) {
            if (self->ext.et_801B6F30.unk80 > 0) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk80--;
            } else if (self->ext.et_801B6F30.unk82) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk82--;
            }
        }
        if (pads & (PAD_R1 | PAD_R2)) {
            if (self->ext.et_801B6F30.unk80 < 6) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk80 = 6;
            } else if (self->ext.et_801B6F30.unk82 < 0x1A) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk82 += 7;
                if (self->ext.et_801B6F30.unk82 > 0x1A) {
                    self->ext.et_801B6F30.unk82 = 0x1A;
                }
            }
        } else if (pads & (PAD_L1 | PAD_L2)) {
            if (self->ext.et_801B6F30.unk80 > 0) {
                g_api.PlaySfx(SFX_UI_MOVE);
                self->ext.et_801B6F30.unk80 = 0;
            } else if (self->ext.et_801B6F30.unk82) {
                g_api.PlaySfx(SFX_UI_MOVE);
                if (self->ext.et_801B6F30.unk82 > 7) {
                    self->ext.et_801B6F30.unk82 -= 7;
                } else {
                    self->ext.et_801B6F30.unk82 = 0;
                }
            }
        }
#endif
        pads = g_pads[0].tapped;
        if (pads & BUTTON_CONFIRM) {
            g_api.PlaySfx(SFX_UI_CONFIRM);
            SetStep(4);
        } else if (pads & BUTTON_CANCEL) {
            SetStep(6);
        }
        prim = &g_PrimBuf[self->primIndex];
        for (i = 0; i < 10; i++) {
            prim = prim->next;
        }
#if TARGET == TARGET_PSP
        if (!self->ext.et_801B6F30.unk84) {
            prim->x0 = prim->x2 = 0x11;
            prim->x1 = prim->x3 = 0x80;
        } else {
            prim->x0 = prim->x2 = 0x80;
            prim->x1 = prim->x3 = 0xEF;
        }
        prim->y0 = prim->y1 = self->ext.et_801B6F30.unk80 * 12 + 0x3F;
#else
        prim->x0 = prim->x2 = 0x11;
        prim->x1 = prim->x3 = 0xEF;
        prim->y0 = prim->y1 = self->ext.et_801B6F30.unk80 * 12 + 0x1E;
#endif
        prim->y2 = prim->y3 = prim->y0 + 12;
        prim->drawMode = DRAW_COLORS;
        prim = prim->next;
#if TARGET == TARGET_PSP
        prim->drawMode = DRAW_HIDE;
        prim = prim->next;
        prim->drawMode = DRAW_HIDE;
#else
        if (self->ext.et_801B6F30.unk82) {
            prim->drawMode = DRAW_DEFAULT;
        } else {
            prim->drawMode = DRAW_HIDE;
        }
        prim = prim->next;
        if (self->ext.et_801B6F30.unk82 < 0x1A) {
            prim->drawMode = DRAW_DEFAULT;
        } else {
            prim->drawMode = DRAW_HIDE;
        }
#endif
        prim = prim->next;
        prim = prim->next;
        prim = prim->next;
#if TARGET == TARGET_PSP
        func_psp_0926ADD8(prim, self);
#else
        func_us_801B8958(prim, self);
#endif
        break;

    case 4:
#if TARGET == TARGET_PSP
        switch (self->step_s) {
        case 0:
            func_psp_0892A620(1, true);
            g_api.PlaySfx(SET_STOP_MUSIC);
            self->ext.et_801B6F30.unk86 = 1;
            self->step_s++;
            break;

        case 1:
            if (!g_api.func_80131F68() && (g_CutsceneFlags & 0x200) == 0) {
                sfxIndex = self->ext.et_801B6F30.unk84 +
                           self->ext.et_801B6F30.unk80 * 2;
                g_api.PlaySfx(D_us_80181978[sfxIndex]);
                SetStep(3);
            }
            break;
        }
        break;
#else
        FntPrint("step_s %x\n", self->step_s);
        switch (self->step_s) {
        case 0:
            g_api.PlaySfx(SET_STOP_MUSIC);
            self->poseTimer = 0x30;
            self->step_s++;
            break;

        case 1:
            if (!--self->poseTimer) {
                self->step_s++;
            }
            break;

        case 2:
            if (!g_api.func_80131F68() && (g_CutsceneFlags & 0x200) == 0) {
                sfxIndex =
                    self->ext.et_801B6F30.unk80 + self->ext.et_801B6F30.unk82;
                g_api.PlaySfx(D_us_80181978[sfxIndex]);
                SetStep(3);
            }
            break;
        }
        break;
#endif

    case 6:
        if (g_api.func_80131F68()) {
            g_api.PlaySfx(SET_STOP_MUSIC);
        }
        self->step++;
        break;

    case 7:
        if ((g_CutsceneFlags & 0x200) == 0) {
            prim = &g_PrimBuf[self->primIndex];
            for (i = 0; i < 10; i++) {
                prim = prim->next;
            }
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
            prim->drawMode = DRAW_HIDE;
            self->ext.et_801B6F30.unk7E = 0x400;
            self->ext.et_801B6F30.unk7C = 0x10;
            self->step++;
            g_api.PlaySfx(MU_SEQ_LIBRARIAN);
            g_CutsceneFlags |= 0x200;
        }
        break;

    case 8:
        self->ext.et_801B6F30.unk7C--;
        self->ext.et_801B6F30.unk7E -= 0x40;
        prim = &g_PrimBuf[self->primIndex];
        func_us_801B245C(prim, self->ext.et_801B6F30.unk7E,
                         self->ext.et_801B6F30.unk7C * 2, 0x74, 0x20, 7, 1);
        if (!self->ext.et_801B6F30.unk7C) {
            prim = &g_PrimBuf[self->primIndex];
            for (i = 0; i < 15; i++) {
                prim = prim->next;
            }
            while (prim != NULL) {
                prim->drawMode = DRAW_HIDE;
                prim = prim->next;
            }
            SetStep(9);
        }
        break;

    case 9:
#if TARGET == TARGET_PSP
        if (self->ext.et_801B6F30.unk86) {
            g_api.PlaySfx(MU_SEQ_LIBRARIAN_PSP);
        }
#endif
        g_CutsceneFlags &= ~0x400;
        DestroyEntity(self);
        return;
    }
}
