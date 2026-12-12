// SPDX-License-Identifier: AGPL-3.0-or-later
// What the title menu (src/st/sel/title_menu.h) takes from the port menu: the
// rows of the menu.json page "title_options", with the same texts and the
// same handlers as in the L3+R3 menu (src/pc/port_menu.c).
#ifndef TITLE_OPTIONS_H
#define TITLE_OPTIONS_H

enum { TITLE_ROW_LABEL, TITLE_ROW_VALUE, TITLE_ROW_HELP };

// PortMenu_TitleConfirm: nothing, a value or action done, the BACK row, a
// submenu opened
enum { TITLE_NOTHING, TITLE_CHANGED, TITLE_LEAVE, TITLE_ENTERED };

int PortMenu_TitleMenuOn(void); // title_menu = 1, and no replay or recording
void PortMenu_TitleOpen(void);  // read menu.json again when it is new
int PortMenu_TitleRows(void);   // the rows of the open page it may show
int PortMenu_TitleConfirm(int row);
// one submenu up: the row that opened it; -1: this is "title_options"
int PortMenu_TitleBack(void);
int PortMenu_TitleRestartPending(void); // 1: a setting needs a restart
int PortMenu_TitleRestart(void);        // 0: it could not restart
// 1: menu.json "title_fonts" gives this part (TITLE_ROW_*) the serif font,
// 0: the gothic one
int PortMenu_TitleSerif(int part);
// UTF-8: the name of the open submenu, "" on "title_options"
void PortMenu_TitleHeading(char* out, int cap);
// UTF-8 text of a row; "" for the value of BACK, a submenu or an action
void PortMenu_TitleRowText(int row, int part, char* out, int cap);
int PortMenu_TitleRowChange(int row, int dir); // 1: it had a value
// line 0 or 1 of the warning of a cheat that is on, else NULL
const char* PortMenu_TitleWarning(int row, int line);

#endif
