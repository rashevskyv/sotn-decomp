// SPDX-License-Identifier: AGPL-3.0-or-later
// Saves made with cheats (src/pc/cheat_save.c). The mark is in the unused
// bytes of the PS1 card header (MemcardHeader.reserve, offset 0x44): "CHT"
// and the clean block this file branched from + 1 (0: none). A save without
// it (every old and PS1 save) is clean.
#ifndef CHEAT_SAVE_H
#define CHEAT_SAVE_H

// When the block was saved: "DT", year (2 bytes, low first), month, day,
// hour, minute at MemcardHeader.reserve + 4. Older saves have no date.
#define SAVE_DATE_AT 0x48 // in the block; SAVE_DATE_LEN bytes
#define SAVE_DATE_LEN 8
void SaveDate_Set(void* block); // now, local time
// "DD.MM.YYYY HH:MM" into out[17]; "" for a save without a date
void SaveDate_Text(const void* block, char* out);
// file select: the date of each shown file (src/st/sel/memcard.c)
extern char g_SaveDate[2][15][17];
// file select starts on the file with the newest activity: its save date, or
// the date of a later load (lastload.bin)
long long SaveDate_Key(const void* block); // sortable; 0: no date
extern long long g_SaveKey[2][15];          // as g_SaveDate
extern unsigned char g_SaveLoaded[2][15];   // g_SaveDate is a load date
void SaveLast_Set(int port, const char* id, int block); // a file was loaded
void SaveLast_Saved(int port, int block);  // a real save to the card
void SaveLast_Drop(int port, int block);   // copied over: no load time
int SaveLast_Get(void);                    // port * 15 + block, or -1
// a file loaded after its save: date and key become the load's, returns 1
int SaveLast_Apply(int port, int block, char* date, long long* key);
// set on every load and every good save; (-1, -1): a new game
void SaveCheckpoint_Set(int port, int block);
int SaveRetry_Read(const char* id, void* block, int* port, int* slot);

// 1: the save block (at least 0x48 bytes) has the cheat mark
int CheatSave_Marked(const void* block);
// writes or clears the mark; origin: a block 0..14, or -1
void CheatSave_Set(void* block, int marked, int origin);
int CheatSave_Origin(const void* block); // -1: none
// Saturn Richter (ric_saturn.h), at reserve + 12; old saves read as off
void RicCoat_Set(void* block, int on);
int RicCoat_Get(const void* block);
// path: "bu00:NAME". 1: the file is a game save without the mark
int CheatSave_IsClean(const char* path);
int CheatSave_Exists(const char* path);
// the last guard of MemcardWriteFile: 0 = a marked block over a clean save
int CheatSave_MayWrite(const char* path, const void* block);
// Where a cheated game may go when it wants `slot` of card `port`: `slot`
// itself if no clean save is there; else this game's own cheat file (same
// origin, name and character); else a free block if canCreate; else -1.
// id: MEMCARD_ID. origin: out, for CheatSave_Set.
int CheatSave_Slot(int port, const char* id, int slot, const char* name,
                   int character, int canCreate, int* origin);

// file select: the mark of each shown file (src/st/sel/memcard.c)
extern unsigned char g_SaveCheat[2][15];

#endif
