// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef INI_WRITER_H
#define INI_WRITER_H
#include <stddef.h>

// Writes text (malloc, the writer frees it) to path on a thread. path must stay
// valid. A newer text replaces one that no write took yet.
void IniWriter_Put(const char* path, char* text, size_t len);
void IniWriter_Flush(void); // returns when the newest text is in the file
void IniWriter_Stop(void);  // writes what waits, ends the thread
void IniWriter_CrashWait(int ms); // Flush for a crash handler, with a limit
void IniWriter_Recover(const char* path); // before a read of path
#endif
