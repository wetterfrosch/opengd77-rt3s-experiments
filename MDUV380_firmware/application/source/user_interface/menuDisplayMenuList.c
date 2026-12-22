/*
 * Copyright (C) 2019-2025 Roger Clark, VK3KYY / G4KYF
 *                         Daniel Caujolle-Bert, F1RMB
 *
 *
 * Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions
 * are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer
 *    in the documentation and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its contributors may be used to endorse or promote products derived
 *    from this software without specific prior written permission.
 *
 * 4. Use of this source code or binary releases for commercial purposes is strictly forbidden. This includes, without limitation,
 *    incorporation in a commercial product or incorporation into a product or project which allows commercial use.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON
 * ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE
 * USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 */
#include "user_interface/uiGlobals.h"
#include "user_interface/menuSystem.h"
#include "user_interface/uiLocalisation.h"
#include "user_interface/uiUtilities.h"
#include "user_interface/menuTiles.h"
#include "user_interface/menuHelp.h"
#include "user_interface/uiEmcom.h"
#include "user_interface/uiIcons.h"

static void updateScreen(bool isFirstRun);
static void handleEvent(uiEvent_t *ev);

static menuStatus_t menuDisplayListExitCode = MENU_STATUS_SUCCESS;

// Opened by SK2 + digit from the main screen: while SK2 is still held, the next digit opens an entry
// (it would be stored as a quickkey otherwise)
static bool quickkeySk2Held = false;

#if defined(HAS_EMCOM_UI)
// Icon tiles: in the EMCOM style, and always for the Data and Signal menus (made to be used as quick menus)
static bool useTiles(void)
{
#if defined(HAS_SSTV_MENU)
	if ((menuSystemGetCurrentMenuNumber() == MENU_GROUP_DATA) || (menuSystemGetCurrentMenuNumber() == MENU_GROUP_SIGNAL))
	{
		return true;
	}
#endif
	return emcomStyleEnabled();
}
#endif

menuStatus_t menuDisplayMenuList(uiEvent_t *ev, bool isFirstRun)
{
	if (isFirstRun)
	{
		const char *menuName = NULL;
		int currentMenuNumber = menuSystemGetCurrentMenuNumber();

		menuDataGlobal.currentMenuList = (menuItemNewData_t *)menuDataGlobal.data[currentMenuNumber]->items;
		menuDataGlobal.numItems = menuDataGlobal.data[currentMenuNumber]->numItems;
		quickkeySk2Held = ((currentMenuNumber != MENU_MAIN_MENU) && (menuDataGlobal.controlData.stackPosition == 1));

		if ((currentMenuNumber != MENU_MAIN_MENU) && (menuDataGlobal.controlData.stackPosition >= 1))
		{
			if (menuDataGlobal.data[menuDataGlobal.controlData.stack[menuDataGlobal.controlData.stackPosition - 1]] != NULL)
			{
				int lastIndex = menuSystemGetLastItemIndex(menuDataGlobal.controlData.stackPosition - 1);

				if ((lastIndex != -1) && (menuDataGlobal.data[menuDataGlobal.controlData.stack[menuDataGlobal.controlData.stackPosition - 1]]->items[lastIndex].stringOffset >= 0))
				{
					menuName = menuItemName(&menuDataGlobal.data[menuDataGlobal.controlData.stack[menuDataGlobal.controlData.stackPosition - 1]]->items[lastIndex]);
				}
			}
		}

		voicePromptsInit();
		if (menuName)
		{
			voicePromptsAppendPrompt(PROMPT_SILENCE);
			voicePromptsAppendLanguageString((const char *)menuName);
		}
		voicePromptsAppendLanguageString(currentLanguage->menu);
		voicePromptsAppendPrompt(PROMPT_SILENCE);

		updateScreen(true);

		return (MENU_STATUS_LIST_TYPE | MENU_STATUS_SUCCESS);
	}
	else
	{
		menuDisplayListExitCode = MENU_STATUS_SUCCESS;

		if (BUTTONCHECK_DOWN(ev, BUTTON_SK2) == 0)
		{
			quickkeySk2Held = false;
		}

		if (ev->hasEvent)
		{
			handleEvent(ev);
		}
	}
	return menuDisplayListExitCode;
}

#if defined(HAS_EMCOM_UI)
// Fork: launcher: tiles with an icon, a short name and the key, in the geometry of the keypad (menuTiles.h),
// the full name of the selected entry below them, then the soft keys.

static uiIcon_t menuIcon(const menuItemNewData_t *item)
{
	// entries that share one screen
	switch (item->stringOffset)
	{
		case MENU_STRING_DECODER_CW:   return UI_ICON_CW;
		case MENU_STRING_DECODER_STQC: return UI_ICON_STQC;
		case MENU_STRING_DECODER_POCSAG: return UI_ICON_POCSAG;
		case MENU_STRING_KEYPAD_LOCK:  return UI_ICON_LOCK;
		case MENU_STRING_HELP:         return UI_ICON_HELP;
		default:                       break;
	}

	switch (item->menuNum)
	{
		case MENU_ZONE_LIST:          return UI_ICON_ZONE;
		case MENU_CONTACTS_MENU:      return UI_ICON_CONTACTS;
		case MENU_CHANNEL_DETAILS:    return UI_ICON_CHANNEL;
		case MENU_RSSI_SCREEN:        return UI_ICON_RSSI;
		case MENU_FIRMWARE_INFO:      return UI_ICON_FIRMWARE;
		case MENU_OPTIONS:            return UI_ICON_OPTIONS;
		case MENU_LAST_HEARD:         return UI_ICON_LASTHEARD;
		case MENU_RADIO_INFOS:        return UI_ICON_RADIOINFO;
		case MENU_SATELLITE:          return UI_ICON_SATELLITE;
#if defined(HAS_GPS)
		case MENU_GPS:                return UI_ICON_GPS;
#endif
#if defined(HAS_SSTV_MENU)
		case MENU_SSTV:               return UI_ICON_SSTV;
		case MENU_SSTV_PICTURES:      return UI_ICON_SSTV;
		case MENU_APRS_RX:            return UI_ICON_APRS;
		case MENU_EVENT_LOG:          return UI_ICON_LOG;
		case MENU_PACE:               return UI_ICON_PACE;
		case MENU_POSITION:           return UI_ICON_POSITION;
		case MENU_COVERAGE:           return UI_ICON_COVERAGE;
		case MENU_RADIO_CHECK:        return UI_ICON_RADIOCHECK;
		case MENU_NET_CONTROL:        return UI_ICON_NET;
		case MENU_DECODERS:           return UI_ICON_DTMF;
		case MENU_DMR_SMS:            return UI_ICON_MAIL;
		case MENU_WAYPOINTS:          return UI_ICON_WAYPOINTS;
		case MENU_SKED:               return UI_ICON_SKED;
		case MENU_GROUP_SIGNAL:       return UI_ICON_SIGNAL;
		case MENU_GROUP_DATA:         return UI_ICON_DATA;
		case MENU_GROUP_LOCATION:     return UI_ICON_LOCATION;
		case MENU_GROUP_EMERGENCY:    return UI_ICON_EMERGENCY;
		case MENU_GROUP_INFO:         return UI_ICON_INFO;
#endif
		case MENU_CONTACT_LIST:       return UI_ICON_CONTACTLIST;
		case MENU_DTMF_CONTACT_LIST:  return UI_ICON_DTMF;
		case MENU_CONTACT_NEW:        return UI_ICON_NEWCONTACT;
		case MENU_GENERAL:            return UI_ICON_GENERAL;
		case MENU_RADIO:              return UI_ICON_RADIO;
		case MENU_DISPLAY:            return UI_ICON_DISPLAY;
		case MENU_SOUND:              return UI_ICON_SOUND;
		case MENU_LANGUAGE:           return UI_ICON_LANGUAGE;
		case MENU_CALIBRATION:        return UI_ICON_CALIBRATION;
#if defined(HAS_COLOURS)
		case MENU_THEME:              return UI_ICON_THEME;
#endif
#if !defined(PLATFORM_GD77S)
		case MENU_APRS:               return UI_ICON_APRSCFG;
#endif
		case MENU_RESET_CUSTOM_DATA:  return UI_ICON_RESET;
		case MENU_QUICKKEYS:          return UI_ICON_QUICKKEYS;
		default:                      return UI_ICON_DEFAULT;
	}
}

static void drawIcon(int16_t x, int16_t y, uiIcon_t icon, bool inverted)
{
	for (int16_t r = 0; r < 16; r++)
	{
		uint16_t bits = uiIcons[icon][r];

		for (int16_t b = 0; b < 16; b++)
		{
			if (bits & (0x8000U >> b))
			{
				displaySetPixel((x + b), (y + r), inverted);
			}
		}
	}
}

// Name under the icon, FONT_SIZE_1: 6 characters in a 38 pixel tile
#define TILE_NAME_MAX     6

typedef struct
{
	uint8_t menuNum;
	char    name[TILE_NAME_MAX];
} tileName_t;

// English names that are too long for the tile (the info line shows the full name)
static const tileName_t tileNames[] =
{
	{ MENU_CONTACTS_MENU,     "Cont." },
	{ MENU_CHANNEL_DETAILS,   "Chan." },
	{ MENU_OPTIONS,           "Option" },
	{ MENU_CONTACT_LIST,      "DMR" },
	{ MENU_DTMF_CONTACT_LIST, "DTMF" },
	{ MENU_CONTACT_NEW,       "New" },
	{ MENU_LAST_HEARD,        "Heard" },
	{ MENU_SATELLITE,         "Sat" },
	{ MENU_RADIO_INFOS,       "Radio" },
	{ MENU_FIRMWARE_INFO,     "Firmw." },
	{ MENU_GENERAL,           "Gen." },
	{ MENU_RADIO,             "Radio" },
	{ MENU_DISPLAY,           "Screen" },
	{ MENU_SOUND,             "Sound" },
	{ MENU_LANGUAGE,          "Lang." },
	{ MENU_CALIBRATION,       "Calib." },
#if defined(HAS_COLOURS)
	{ MENU_THEME,             "Theme" },
#endif
#if !defined(PLATFORM_GD77S)
	{ MENU_APRS,              "APRS" },
#endif
	{ MENU_RESET_CUSTOM_DATA, "Reset" },
	{ MENU_QUICKKEYS,         "Keys" },
#if defined(HAS_SSTV_MENU)
	{ MENU_APRS_RX,           "APRS" },
	{ MENU_DMR_SMS,           "SMS" },
	{ MENU_EVENT_LOG,         "Events" },
	{ MENU_PACE,              "PACE" },
	{ MENU_POSITION,          "Pos." },
	{ MENU_COVERAGE,          "Cover." },
	{ MENU_RADIO_CHECK,       "Check" },
	{ MENU_NET_CONTROL,       "Net" },
	{ MENU_WAYPOINTS,         "Waypts" },
	{ MENU_GROUP_LOCATION,    "Locat." },
	{ MENU_GROUP_EMERGENCY,   "Emerg." },
#endif
};

// Every tile gets a name: the full one when it fits, else the short English one, else (another
// language) the start of the full one with a '.'
static void tileName(const menuItemNewData_t *item, char *buf)
{
	const size_t maxChars = TILE_NAME_MAX;
	const char *name = menuItemName(item);
	size_t n;

	buf[0] = 0;
	if (name == NULL)
	{
		return;
	}

#if defined(HAS_SSTV_MENU)
	if (item->stringOffset == MENU_STRING_KEYPAD_LOCK)
	{
		name = "Lock";
	}
#endif

	if (strlen(name) <= maxChars)
	{
		strcpy(buf, name);
		return;
	}

	if ((item->stringOffset < 0) || (currentLanguage == &languages[0]))
	{
		for (size_t i = 0; i < (sizeof(tileNames) / sizeof(tileNames[0])); i++)
		{
			if (tileNames[i].menuNum == item->menuNum)
			{
				memcpy(buf, tileNames[i].name, TILE_NAME_MAX);
				buf[TILE_NAME_MAX] = 0;
				return;
			}
		}
	}

	n = (maxChars - 1);
	memcpy(buf, name, n);
	while ((n > 1) && (buf[n - 1] == ' '))
	{
		n--;
	}
	buf[n] = '.';
	buf[n + 1] = 0;
}

static void updateGridScreen(const char *title)
{
	int sel = menuDataGlobal.currentItemIndex;

	displayClearBuf();
	menuDisplayTitleCounter(title, "#?"); // hold #: help

	for (int k = 0; (k < menuDataGlobal.numItems) && (k < MENU_TILES_MAX); k++)
	{
		const menuItemNewData_t *item = &menuDataGlobal.currentMenuList[k];
		char num[2] = { menuTilesKey(k), 0 };
		char name[TILE_NAME_MAX + 1];
		bool selected = (k == sel);
		int16_t x, y;

		menuTilesPosition(k, &x, &y);
		displayThemeApply((selected ? THEME_ITEM_BG_MENU_ITEM_SELECTED : THEME_ITEM_BG_HEADER_TEXT), THEME_ITEM_BG);
		displayFillRect(x, y, TILE_W, TILE_H, false);

		// icon: foreground colour, or the background colour on the selected tile
		// (displaySetPixel(..., true) draws the foreground colour)
		displayThemeApply(THEME_ITEM_FG_MENU_ITEM, THEME_ITEM_BG);
		drawIcon((x + ((TILE_W - 16) / 2)), (y + 2), menuIcon(item), (selected == false));

		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
		displayPrintCore((x + 2), (y + 1), num, FONT_SIZE_1, TEXT_ALIGN_LEFT, selected);

		tileName(item, name);
		displayThemeApply(THEME_ITEM_FG_MENU_ITEM, THEME_ITEM_BG);
		displayPrintCore((x + ((TILE_W - ((int16_t)strlen(name) * 6)) / 2)), (y + 18), name, FONT_SIZE_1, TEXT_ALIGN_LEFT, selected);
	}

	if ((sel < menuDataGlobal.numItems) && (menuItemName(&menuDataGlobal.currentMenuList[sel]) != NULL))
	{
		menuTilesInfo(menuItemName(&menuDataGlobal.currentMenuList[sel]));
	}
	menuTilesSoftKeys(((menuDataGlobal.currentMenuList[sel].menuNum == -1) ? "OK" : "OPEN"), true, "BACK");

	displayThemeResetToDefault();
	displayRender();
}
#endif

// '*' and '#' of the main menu
static void lockFromMenu(void)
{
	keypadLocked = true;
	menuSystemPopAllAndDisplayRootMenu();
	menuSystemPushNewMenu(UI_LOCK_SCREEN);
}

// See menuHelp.h
bool menuDisplayListHelpItem(int n, menuHelpItem_t *help)
{
	int menu = menuSystemGetCurrentMenuNumber();
	bool isMenu = ((menu == MENU_MAIN_MENU) || (menu == MENU_CONTACTS_MENU) || (menu == MENU_OPTIONS)
#if defined(HAS_SSTV_MENU)
			|| ((menu >= MENU_GROUP_SIGNAL) && (menu <= MENU_GROUP_INFO))
#endif
			);

	if ((isMenu == false) || (n >= menuDataGlobal.numItems))
	{
		return false;
	}

	const menuItemNewData_t *item = &menuDataGlobal.currentMenuList[n];
	help->item = (((item->menuNum == -1) || (item->menuNum == MENU_DECODERS)) ? item->stringOffset : item->menuNum);
	help->key = menuTilesKey(n);
	help->name = menuItemName(item);
	help->selected = (n == menuDataGlobal.currentItemIndex);
	return true;
}

static void openEntry(const menuItemNewData_t *item)
{
#if defined(HAS_SSTV_MENU)
	if (item->menuNum == MENU_DECODERS)
	{
		menuDecodersSelectView(item->stringOffset);
	}
#endif
	if (item->menuNum != -1)
	{
		menuSystemPushNewMenu(item->menuNum);
	}
#if defined(HAS_SSTV_MENU)
	else if (item->stringOffset == MENU_STRING_KEYPAD_LOCK)
	{
		lockFromMenu();
	}
	else
	{
		menuHelpOpen();
	}
#endif
}

static void updateScreen(bool isFirstRun)
{
	int mNum;
	const char *mName = currentLanguage->menu;

	displayClearBuf();

	// Apply some menu title override(s)
	switch (menuSystemGetCurrentMenuNumber())
	{
		case MENU_CONTACTS_MENU:
			mName = currentLanguage->contacts;
			break;
		case MENU_OPTIONS:
			mName = currentLanguage->options;
			break;
#if defined(HAS_SSTV_MENU)
		case MENU_GROUP_SIGNAL:
			mName = "Rx log";
			break;
		case MENU_GROUP_DATA:
			mName = "Data";
			break;
		case MENU_GROUP_LOCATION:
			mName = "Location";
			break;
		case MENU_GROUP_EMERGENCY:
			mName = "Emergency";
			break;
		case MENU_GROUP_INFO:
			mName = "Info";
			break;
#endif
	}

#if defined(HAS_EMCOM_UI)
	if (useTiles())
	{
		updateGridScreen(mName);

		if ((menuDataGlobal.currentItemIndex < menuDataGlobal.numItems) && (menuItemName(&menuDataGlobal.currentMenuList[menuDataGlobal.currentItemIndex]) != NULL))
		{
			if (!isFirstRun)
			{
				voicePromptsInit();
			}
			menuItemNamePrompt(&menuDataGlobal.currentMenuList[menuDataGlobal.currentItemIndex]);
			promptsPlayNotAfterTx();
		}
		return;
	}
#endif

	menuDisplayTitle(mName);

	for (int i = MENU_START_ITERATION_VALUE; i <= MENU_END_ITERATION_VALUE; i++)
	{
		mNum = menuGetMenuOffset(menuDataGlobal.numItems, i);
		if (mNum == MENU_OFFSET_BEFORE_FIRST_ENTRY)
		{
			continue;
		}
		else if (mNum == MENU_OFFSET_AFTER_LAST_ENTRY)
		{
			break;
		}

		if (mNum < menuDataGlobal.numItems)
		{
			if (menuItemName(&menuDataGlobal.currentMenuList[mNum]) != NULL)
			{
				const char *menuName = menuItemName(&menuDataGlobal.currentMenuList[mNum]);
				menuDisplayEntry(i, mNum, menuName, 0, THEME_ITEM_FG_MENU_ITEM, THEME_ITEM_COLOUR_NONE, THEME_ITEM_BG);

				if (i == 0)
				{
					if (!isFirstRun)
					{
						voicePromptsInit();
					}

					menuItemNamePrompt(&menuDataGlobal.currentMenuList[mNum]);
					promptsPlayNotAfterTx();
				}
			}
		}
	}

	displayRender();
}

static void handleEvent(uiEvent_t *ev)
{
	if (ev->events & BUTTON_EVENT)
	{
		if (repeatVoicePromptOnSK1(ev))
		{
			return;
		}
	}

	if (ev->events & FUNCTION_EVENT)
	{
		if (ev->function == FUNC_REDRAW)
		{
			updateScreen(false);
		}
		else if ((QUICKKEY_TYPE(ev->function) == QUICKKEY_MENU) && (QUICKKEY_ENTRYID(ev->function) < menuDataGlobal.numItems))
		{
			menuDataGlobal.currentItemIndex = QUICKKEY_ENTRYID(ev->function);
			updateScreen(false);
		}
		return;
	}

	if (KEYCHECK_PRESS(ev->keys, KEY_DOWN))
	{
#if defined(HAS_MENU_TILES)
		if (useTiles())
		{
			menuDataGlobal.currentItemIndex = menuTilesStep(menuDataGlobal.currentItemIndex, menuDataGlobal.numItems, 1);
		}
		else
#endif
		{
			menuSystemMenuIncrement(&menuDataGlobal.currentItemIndex, menuDataGlobal.numItems);
		}
		updateScreen(false);
		menuDisplayListExitCode |= MENU_STATUS_LIST_TYPE;
	}
	else if (KEYCHECK_PRESS(ev->keys, KEY_UP))
	{
#if defined(HAS_MENU_TILES)
		if (useTiles())
		{
			menuDataGlobal.currentItemIndex = menuTilesStep(menuDataGlobal.currentItemIndex, menuDataGlobal.numItems, -1);
		}
		else
#endif
		{
			menuSystemMenuDecrement(&menuDataGlobal.currentItemIndex, menuDataGlobal.numItems);
		}
		updateScreen(false);
		menuDisplayListExitCode |= MENU_STATUS_LIST_TYPE;
	}
	else if (KEYCHECK_SHORTUP(ev->keys, KEY_GREEN))
	{
		openEntry(&menuDataGlobal.currentMenuList[menuDataGlobal.currentItemIndex]);
		return;
	}
	else if (KEYCHECK_SHORTUP(ev->keys, KEY_RED))
	{
		menuSystemPopPreviousMenu();
		return;
	}
	else if (KEYCHECK_SHORTUP(ev->keys, KEY_STAR) && (menuSystemGetCurrentMenuNumber() == MENU_MAIN_MENU))
	{
		lockFromMenu();
		return;
	}
	else if (KEYCHECK_SHORTUP_NUMBER(ev->keys) && (BUTTONCHECK_DOWN(ev, BUTTON_SK2)) && (quickkeySk2Held == false))
	{
#if defined(HAS_SSTV_MENU)
		if (menuDataGlobal.currentMenuList[menuDataGlobal.currentItemIndex].menuNum == MENU_DECODERS)
		{
			saveQuickkeyAction(ev->keys.key, quickkeyActionForDecoder(menuDataGlobal.currentMenuList[menuDataGlobal.currentItemIndex].stringOffset));
			return;
		}
#endif
		if (menuDataGlobal.currentMenuList[menuDataGlobal.currentItemIndex].menuNum != -1)
		{
			saveQuickkeyMenuIndex(ev->keys.key, menuDataGlobal.currentMenuList[menuDataGlobal.currentItemIndex].menuNum, 0, 0);
		}
		return;
	}
#if defined(HAS_EMCOM_UI)
	else if (useTiles() && KEYCHECK_SHORTUP_NUMBER(ev->keys) && (BUTTONCHECK_DOWN(ev, BUTTON_SK1) == false))
	{
		// Fork: the key opens its tile directly (1..9, 0; '*' and '#' of the main menu: above)
		int idx = menuTilesFromKey(ev->keys.key);

		if ((idx >= 0) && (idx < menuDataGlobal.numItems))
		{
			menuDataGlobal.currentItemIndex = idx;
			openEntry(&menuDataGlobal.currentMenuList[idx]);
		}
		return;
	}
#endif
}
