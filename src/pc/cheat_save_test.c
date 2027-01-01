// SPDX-License-Identifier: AGPL-3.0-or-later
// A cheated save must never overwrite a clean one. Runs in an empty folder:
// the card files are made here.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "cheat_save.h"

#define ID "BASLUS-00067DRAX00"

// "bu00:NAME" -> "NAME" in the current folder, one folder a port
void Psyz_AdjustPath(char* dst, const char* src, int maxlen) {
    snprintf(dst, maxlen, "%.4s_%s", src, src + 5);
}

static const char* Path(int slot) {
    static char p[32];
    snprintf(p, sizeof(p), "bu00:BASLUS-00067DRAX%d%d", slot / 10, slot % 10);
    return p;
}

static unsigned char s_block[0x2000];

static void Make(int marked, int origin, const char* name) {
    memset(s_block, 0, sizeof(s_block));
    s_block[0] = 'S';
    s_block[1] = 'C';
    strcpy((char*)s_block + 0x200, name);
    CheatSave_Set(s_block, marked, origin);
}

// the coat mark: off in an old save, kept when the cheat mark is rewritten
static void TestCoat(void) {
    Make(0, -1, "RICHTER");
    assert(!RicCoat_Get(s_block));
    RicCoat_Set(s_block, 1);
    CheatSave_Set(s_block, 1, 3);
    assert(RicCoat_Get(s_block) && CheatSave_Origin(s_block) == 3);
    RicCoat_Set(s_block, 0);
    assert(!RicCoat_Get(s_block));
}

static void Put(int slot, int marked, int origin, const char* name) {
    char host[64];
    FILE* f;
    Make(marked, origin, name);
    Psyz_AdjustPath(host, Path(slot), sizeof(host));
    f = fopen(host, "wb");
    assert(f && fwrite(s_block, 1, sizeof(s_block), f) == sizeof(s_block));
    fclose(f);
}

static int Slot(int want, const char* name, int canCreate, int* origin) {
    return CheatSave_Slot(0, ID, want, name, 0, canCreate, origin);
}

int main(void) {
    int origin, i, port, retrySlot;
    unsigned char retryBlock[0x2000];
    char dir[] = "/tmp/cheat_save_XXXXXX";

    // never the card files or lastload.bin of the game folder
    assert(mkdtemp(dir) && !chdir(dir));
    TestCoat();
    assert(!SaveRetry_Read(ID, retryBlock, &port, &retrySlot));

    // an old save (zeros) is clean; the mark round-trips and clears
    Make(0, -1, "alucard ");
    assert(!CheatSave_Marked(s_block) && CheatSave_Origin(s_block) == -1);
    CheatSave_Set(s_block, 1, 14);
    assert(CheatSave_Marked(s_block) && CheatSave_Origin(s_block) == 14);
    CheatSave_Set(s_block, 0, 3);
    assert(!CheatSave_Marked(s_block));

    // THE RULE: a marked block never goes over a clean save
    Put(0, 0, -1, "alucard ");
    Make(1, -1, "alucard ");
    assert(!CheatSave_MayWrite(Path(0), s_block));
    assert(CheatSave_MayWrite(Path(1), s_block)); // no file
    Make(0, -1, "alucard ");
    assert(CheatSave_MayWrite(Path(0), s_block)); // clean over clean

    // clean target -> the first free block, which remembers the origin
    assert(Slot(0, "alucard ", 1, &origin) == 1 && origin == 0);
    Put(1, 1, origin, "alucard ");
    // Game Over retry reads the checkpoint only, not other files on the card
    assert(!SaveRetry_Read(ID, retryBlock, &port, &retrySlot));
    SaveCheckpoint_Set(0, 1);
    assert(SaveRetry_Read(ID, retryBlock, &port, &retrySlot));
    assert(port == 0 && retrySlot == 1 && CheatSave_Marked(retryBlock));
    SaveCheckpoint_Set(-1, -1); // new game
    assert(!SaveRetry_Read(ID, retryBlock, &port, &retrySlot));
    // the next save of the cheated game stays there
    assert(Slot(1, "alucard ", 1, &origin) == 1 && origin == 0);
    // loaded the clean file again: the own cheat file, not a new one
    assert(Slot(0, "alucard ", 1, &origin) == 1 && origin == 0);
    // another name in block 0 does not take that cheat file
    assert(Slot(0, "other   ", 1, &origin) == 2);
    // a marked file may be replaced by a clean or a cheated save
    Make(1, -1, "x");
    assert(CheatSave_MayWrite(Path(1), s_block));
    // an empty target is kept
    assert(Slot(7, "alucard ", 1, &origin) == 7 && origin == -1);

    // a full card: no slot, never a clean one
    for (i = 2; i < 15; i++) {
        Put(i, 0, -1, "alucard ");
    }
    assert(Slot(2, "alucard ", 1, &origin) == -1);
    assert(Slot(0, "alucard ", 1, &origin) == 1); // the own file still works
    Put(1, 0, -1, "alucard "); // now clean: the mark is gone with it
    assert(Slot(0, "alucard ", 1, &origin) == -1);
    assert(Slot(0, "alucard ", 0, &origin) == -1);
    char date[17];
    SaveDate_Text(s_block, date);
    assert(!date[0]); // an old save has no date
    SaveDate_Set(s_block);
    SaveDate_Text(s_block, date);
    assert(strlen(date) == 16 && date[13] == 58);
    assert(SaveDate_Key(s_block) > 200000000000LL);
    // a load writes its time beside the card; a save or a new date drops it
    remove("lastload.bin");
    assert(SaveLast_Get() == -1);
    SaveLast_Set(0, ID, 1);
    assert(SaveLast_Get() == 1);
    long long key = 0; // Put(1) has no date
    assert(SaveLast_Apply(0, 1, date, &key) && strlen(date) == 16 && key > 0);
    key = 202601010000LL; // another save in that block
    assert(!SaveLast_Apply(0, 1, date, &key));
    SaveLast_Saved(0, 1);
    key = 0;
    assert(!SaveLast_Apply(0, 1, date, &key) && SaveLast_Get() == 1);
    SaveLast_Set(0, ID, 1);
    SaveLast_Drop(0, 1);
    assert(!SaveLast_Apply(0, 1, date, &key));
    puts("cheat save ok");
    return 0;
}
