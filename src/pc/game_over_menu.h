// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef GAME_OVER_MENU_H
#define GAME_OVER_MENU_H

// 0: no title menu art; the port overlay draws the rows (port_menu.c)
int GameOverMenu_Open(void);
void GameOverMenu_Close(void); // after a successful Open
void GameOverMenu_Draw(int mainMenu, int arrows); // once a frame

#endif
