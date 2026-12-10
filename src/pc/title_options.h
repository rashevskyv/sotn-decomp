// SPDX-License-Identifier: AGPL-3.0-or-later
// What the title menu (src/st/sel/title_menu.h) takes from the port menu: the
// rows of the menu.json page "title_options", with the same texts and the
// same handlers as in the L3+R3 menu (src/pc/port_menu.c).
#ifndef TITLE_OPTIONS_H
#define TITLE_OPTIONS_H

enum { TITLE_ROW_LABEL, TITLE_ROW_VALUE, TITLE_ROW_HELP };

int PortMenu_TitleMenuOn(void); // title_menu = 1, and no replay or recording
void PortMenu_TitleOpen(void);  // read menu.json again when it is new
int PortMenu_TitleRows(void);   // the rows the title screen may show
int PortMenu_TitleRowIsBack(int row);
// UTF-8 text of a row; "" for the value of BACK
void PortMenu_TitleRowText(int row, int part, char* out, int cap);
void PortMenu_TitleRowChange(int row, int dir);

#endif
