// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef GLITCH_RING_H
#define GLITCH_RING_H

#include <stdbool.h>

extern int g_GlitchRing;

void GlitchRing_Init(const char* version);
void GlitchRing_Shutdown(void);
void GlitchRing_Save(void);

// The overlay uses the brief save result after the worker finishes.
typedef struct {
    const char* message;
    char folder[32];
} GlitchNotice;

const GlitchNotice* GlitchRing_Notice(void);
int PortMenu_Room(void);
void GlitchRing_MenuDrawn(void);

// Extend the protected wide settings file at its existing entry points.
void PortIni_Load(const char* path);
void PortIni_Save(void);
void PortIni_WriteGlitchRing(void);

#endif
