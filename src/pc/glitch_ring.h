// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef GLITCH_RING_H
#define GLITCH_RING_H

#include <stdbool.h>

extern int g_GlitchRing;
// sotn.ini: the bug frame ring (frames per second, seconds) and the save
// when the HOME menu opens on the Switch.
extern int g_AlbumRingFps, g_AlbumRingSecs, g_AlbumRingHome;

void GlitchRing_Init(const char* version);
void GlitchRing_Shutdown(void);
void GlitchRing_Save(void);
void GlitchRing_SaveHome(void); // the Switch HOME menu: recordings/ring_home.bin

// ua_port.json words of the notice
enum {
    GLITCH_W_SAVED = 478, // SAVED (count) ...
    GLITCH_W_FRAMES,      // ... FRAMES
    GLITCH_W_NONE,
    GLITCH_W_FAILED,
    GLITCH_W_UNAVAILABLE,
};

// The overlay uses the brief save result after the worker finishes.
// word: the uk port word of message; count > 0: "SAVED <count> FRAMES".
typedef struct {
    const char* message;
    int word;
    unsigned count;
    char folder[40];
} GlitchNotice;

const GlitchNotice* GlitchRing_Notice(void);
int PortMenu_Room(void);
void GlitchRing_MenuDrawn(void);

// Extend the protected wide settings file at its existing entry points.
void PortIni_Load(const char* path);
void PortIni_Save(void);
void PortIni_WriteGlitchRing(void);

#endif
