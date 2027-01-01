// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef SOTN_PREFLIGHT_H
#define SOTN_PREFLIGHT_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
typedef enum { PF_SD_WRITE, PF_NO_DATA, PF_DATA_PART, PF_NO_MUSIC,
               PF_NO_ES, PF_NO_HD, PF_APPLET } PreflightId;
typedef enum { PF_WARNING, PF_FATAL } PreflightLevel;
typedef struct { PreflightId id; PreflightLevel level; const char* file; } PreflightMessage;
#define PREFLIGHT_MAX_MESSAGES 10
size_t Preflight_Check(const char* base, int spanish, int applet, int romfs_ok,
                       int logs_ok, PreflightMessage out[PREFLIGHT_MAX_MESSAGES]);

// What the game puts on screen: every fatal problem, or (with none) the
// warnings whose bit is not in `warned`. `warned_next` is the mask to keep.
size_t Preflight_Shown(const PreflightMessage* all, size_t n, unsigned warned,
                       PreflightMessage out[PREFLIGHT_MAX_MESSAGES],
                       unsigned* warned_next);
// Turns spaces into newlines so no line is longer than width.
void Preflight_Wrap(char* text, size_t width);

enum { PREFLIGHT_STAGE_COUNT = 6, PREFLIGHT_STAGE_WIDTH = 32 };
extern const char* const Preflight_Stages[PREFLIGHT_STAGE_COUNT];
typedef struct {
    long stage_offset;
    long clean_offset;
    char path[1024];
} PreflightReport;
typedef struct {
    int found;
    int unclean;
    unsigned warned; // warnings the player already saw
    char last_stage[PREFLIGHT_STAGE_WIDTH];
} PreflightPrevious;
int Preflight_ReportBegin(PreflightReport* report, const char* path,
                          const char* mode, const char* details,
                          PreflightPrevious* previous);
int Preflight_ReportStage(PreflightReport* report, const char* stage);
int Preflight_ReportEnd(PreflightReport* report, const char* stage);
typedef enum { PF_NRO_OK = 0, PF_NRO_NONE = 1, PF_NRO_TOO_SMALL = 2, PF_NRO_BOTH = 4 } PreflightNroVerdict;
PreflightNroVerdict Preflight_NroVerdict(unsigned count, unsigned small,
                                         int switch1, int switch2);
// deep also walks data/ and the crash reports: one stat per file, slow on SD.
int Preflight_WriteInventory(FILE* out, const char* base, const char* crash_dir,
                             int spanish, int applet, int romfs_ok, int logs_ok,
                             int deep, PreflightNroVerdict* verdict);

// The heap from the loader can have pages that no program can use. Set start
// and end, zero the rest, then give every memory region in address order.
// best/best_size is the largest contiguous usable run (size 0: none).
enum { PREFLIGHT_HEAP_BLOCKS = 32 };
typedef struct {
    uint64_t start, end;
    uint64_t best, best_size;
    uint64_t run, run_end;
    uint64_t blocked; // bytes
    unsigned blocks;  // all blocked regions, also those not in range[]
    struct { uint64_t addr, size; } range[PREFLIGHT_HEAP_BLOCKS];
} PreflightHeap;
void Preflight_HeapRegion(PreflightHeap* heap, uint64_t addr, uint64_t size,
                          int usable);
#endif
