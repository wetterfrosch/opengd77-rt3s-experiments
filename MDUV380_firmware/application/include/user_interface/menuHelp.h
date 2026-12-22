/*
 * Fork: help for the pages with tiles. '#' (held, where it has a tile): every position of the page with an explanation
 */
#ifndef _OPENGD77_MENUHELP_H_
#define _OPENGD77_MENUHELP_H_

#include <stdbool.h>
#include "user_interface/menuSystem.h"

// A position of the page. key 0: a setting on the second page of the tile before it
typedef struct
{
	char        key;
	const char *name;
	int         item;     // entry of the page. Menus: menu number, for the locks and decoders the string number
	bool        selected;
} menuHelpItem_t;

// Position n, false: after the last one, or no tiles
bool menuTilesHelpItem(int n, menuHelpItem_t *help);       // settings
bool menuDisplayListHelpItem(int n, menuHelpItem_t *help); // menus

bool menuTilesUseHash(void); // a settings page where '#' is something else
void menuHelpOpen(void);
bool menuHelpHandlesEvent(uiEvent_t *ev); // true: the help is on the screen, the menu does not get the event

#endif
