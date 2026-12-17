// SPDX-License-Identifier: AGPL-3.0-or-later
// The Game Over menu, drawn as the title menu: one entry in the gold frame.
// The sel overlay is not loaded during a stage, so the drawing code of
// src/st/sel/title_menu.h is built here too.
// ponytail: the atlas is in the program twice (~800 KB); move the Tm* drawing
// to the host if that matters.
#include <game.h>
#include "game_over_menu.h"
#define TM_CORE_ONLY
#include "../st/sel/title_menu.h"

#if TITLE_MENU_ART
int GameOverMenu_Open(void) { return TmUpload(); }

void GameOverMenu_Close(void) {
    RECT rect = {TM_VRAM_X, TM_VRAM_Y, TM_VRAM_W, TM_ROWS};

    LoadImage(&rect, (u_long*)s_TmUnder);
    DrawSync(0);
}

void GameOverMenu_Draw(int mainMenu, int arrows) {
    // sotn_str writes this source as Shift-JIS: text outside ASCII must be
    // \u escapes (as in title_menu.h). Holovne menyu / Shche raz
    const char* label =
        mainMenu ? TmWord("Main menu",
                          "\u0413\u043E\u043B\u043E\u0432\u043D\u0435 "
                          "\u043C\u0435\u043D\u044E",
                          "Men\u00FA principal")
                 : TmWord("Retry", "\u0429\u0435 \u0440\u0430\u0437",
                          "Reintentar");
    const bool serif = PortMenu_TitleSerif(TITLE_ROW_LABEL);

    TmLayout();
    // in one OT slot the primitive added first is drawn last, on top
    TmText(label, 0, 688, 46, 0, 1100, TM_WHITE, serif);
    TmFrame(688, MAX(448.0f, TmRun(label, 0, 0, 46, 1, 0, false, serif) + 150),
            80);
    if (arrows) {
        TmArrow(616, TM_UP_U, TM_UP_V, TM_UP_W, TM_UP_H);
        TmArrow(736, TM_DOWN_U, TM_DOWN_V, TM_DOWN_W, TM_DOWN_H);
    }
}
#else
int GameOverMenu_Open(void) { return 0; }
void GameOverMenu_Close(void) {}
void GameOverMenu_Draw(int mainMenu, int arrows) {
    (void)mainMenu;
    (void)arrows;
}
#endif
