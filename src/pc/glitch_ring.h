// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef GLITCH_RING_H
#define GLITCH_RING_H

#include <stdbool.h>

extern int g_GlitchRing;
// sotn.ini: the bug frame ring (frames per second, seconds) and the save
// when the HOME menu opens on the Switch.
extern int g_AlbumRingFps, g_AlbumRingSecs, g_AlbumRingHome;

// The self-check of the feedback path: "ok", "not run", "no persistent map",
// "no pack pass" or "N of M values wrong".
const char* GlitchRing_FeedbackCheck(void);
// The ring's render thread time of the last present: the blit, and the read
// (the feedback draw or glReadPixels).
void GlitchRing_FrameUs(unsigned* blit_us, unsigned* read_us);
// For the speed report: the time of each GPU part of a capture alone,
// "blit X.XX pack X.XX feedback X.XX ms", or "-". Call between presents.
const char* GlitchRing_Parts(void);

void GlitchRing_Init(const char* version);
void GlitchRing_Shutdown(void);
void GlitchRing_Save(void);
#ifndef __SWITCH__
void GlitchRing_CheckHotkey(void);
#endif
void GlitchRing_SaveHome(void); // the Switch HOME menu: recordings/glitch_*/

// ua_port.json words of the notice
enum {
    GLITCH_W_SAVED = 478, // SAVED (count) ...
    GLITCH_W_FRAMES,      // ... FRAMES
    GLITCH_W_NONE,
    GLITCH_W_FAILED,
    GLITCH_W_UNAVAILABLE,
    GLITCH_W_SAVING = 739, // the worker is saving (736-738: hints, spells)
};

// The overlay shows "Saving frames..." while the worker saves, then the brief
// save result.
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

#endif
