/*
 * Copyright (C) 2026 OpenGD77 RT3S experiments contributors
 *
 * Redistribution and use in source and binary forms, with or without modification,
 * are permitted under the terms of the OpenGD77 modified BSD-3-Clause license,
 * non-commercial only — see the project licence for full text.
 */
#include "functions/codeplug.h"
#include "functions/settings.h"
#include "functions/blackout.h"
#if !defined(PLATFORM_GD77S)
#include "functions/aprs.h"
#endif
#include "user_interface/uiGlobals.h"
#include "user_interface/menuSystem.h"
#include "user_interface/uiEmcom.h"
#include "user_interface/uiLocalisation.h"
#include "user_interface/uiUtilities.h"
#include "user_interface/menuTiles.h"
#include "interfaces/i2s.h"
#include "functions/aprsRx.h"

//
// Options -> Quickkeys
//
// Lists the ten SK2 + digit quickkey slots and lets the user (re)assign them
// without having to remember the per-menu "SK2 + digit" recording gesture.
//
//   UP / DOWN       select a slot
//   knob / LEFT/RIGHT  cycle the assignment (None, actions, common menus,
//                      and the slot's original assignment if it was custom)
//   GREEN           store the changed slots in the codeplug, then exit
//   RED             discard the changes and exit
//
// Quickkey *actions* are a fork extension: see QUICKKEY_ACTION_* in menuSystem.h.
//

_Static_assert(MENU_QUICKKEYS < 32, "Quickkey-addressable menus must have an ID below 32");

#define QUICKKEYS_NUM_SLOTS  10
#define QUICKKEY_EMPTY       0x8000 // Same value as saveQuickkeyMenuLongValue(key, 0, 0) writes

static uint16_t slotValues[QUICKKEYS_NUM_SLOTS];
static uint16_t slotOriginalValues[QUICKKEYS_NUM_SLOTS];
static menuStatus_t menuQuickkeysExitCode = MENU_STATUS_SUCCESS;

// Assignments offered when cycling a slot.
static const uint16_t quickkeyChoices[] =
{
	QUICKKEY_EMPTY,
#if !defined(PLATFORM_GD77S)
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_APRS_BEACON),
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_APRS_TOGGLE),
#endif
#if defined(HAS_COLOURS)
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_DAY_NIGHT),
#endif
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_BAND_SCOPE),
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_SWEEP_TUNE_PEAK),
#if defined(I2S_APRS_RX)
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_APRS_RX_TOGGLE),
#endif
#if defined(HAS_EMCOM_UI)
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_SOS),
#endif
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_BLACKOUT),
	QUICKKEY_MENUVALUE_CHECKED(MENU_RSSI_SCREEN, 0, 0),
	QUICKKEY_MENUVALUE_CHECKED(MENU_LAST_HEARD, 0, 0),
	QUICKKEY_MENULONGVALUE(MENU_ZONE_LIST, 0),
	QUICKKEY_MENUVALUE_CHECKED(MENU_CONTACTS_MENU, 0, 0),
	QUICKKEY_MENUVALUE_CHECKED(MENU_RADIO_INFOS, 0, 0),
	QUICKKEY_MENUVALUE_CHECKED(MENU_SATELLITE, 0, 0),
#if defined(HAS_GPS)
	QUICKKEY_MENUVALUE_CHECKED(MENU_GPS, 0, 0),
#endif
#if !defined(PLATFORM_GD77S)
	QUICKKEY_MENUVALUE_CHECKED(MENU_APRS, 0, 0),
#endif
#if defined(HAS_SSTV_MENU)
	QUICKKEY_MENUVALUE_CHECKED(MENU_APRS_RX, 0, 0),
	QUICKKEY_MENUVALUE_CHECKED(MENU_EVENT_LOG, 0, 0),
	QUICKKEY_MENUVALUE_CHECKED(MENU_PACE, 0, 0),
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_MENU_POSITION),   // menu IDs >= 32: actions
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_MENU_COVERAGE),
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_MENU_RADIO_CHECK),
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_MENU_NET_CONTROL),
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_MENU_WAYPOINTS),
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_MENU_SKED),
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_MENU_SIGNAL),
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_MENU_DATA),
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_MENU_DECODERS),
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_DECODER_POCSAG),
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_DECODER_DTMF),
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_DECODER_CW),
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_DECODER_STQC),
	QUICKKEY_ACTIONVALUE(QUICKKEY_ACTION_MENU_DMR_SMS),
	QUICKKEY_MENUVALUE_CHECKED(MENU_SSTV, 0, 0),
#endif
};
#define QUICKKEYS_NUM_CHOICES ((int)(sizeof(quickkeyChoices) / sizeof(quickkeyChoices[0])))

static void updateScreen(bool isFirstRun);
static void handleEvent(uiEvent_t *ev);

// ---------------------------------------------------------------------------
// Actions
// ---------------------------------------------------------------------------

const char *quickkeyActionGetName(quickkeyAction_t action)
{
	switch (action)
	{
		case QUICKKEY_ACTION_APRS_BEACON:
			return "APRS beacon";
		case QUICKKEY_ACTION_APRS_TOGGLE:
			return "APRS on/off";
		case QUICKKEY_ACTION_DAY_NIGHT:
			return "Day/Night";
		case QUICKKEY_ACTION_BAND_SCOPE:
			return "Band scope";
		case QUICKKEY_ACTION_SWEEP_TUNE_PEAK:
			return "Scope: to peak";
		case QUICKKEY_ACTION_APRS_RX_TOGGLE:
			return "APRS RX on/off";
		case QUICKKEY_ACTION_SOS:
			return "SOS (press x2)";
		case QUICKKEY_ACTION_BLACKOUT:
			return "Blackout";
#if defined(HAS_SSTV_MENU)
		case QUICKKEY_ACTION_MENU_POSITION:
			return currentLanguage->position;
		case QUICKKEY_ACTION_MENU_COVERAGE:
			return currentLanguage->coverage;
		case QUICKKEY_ACTION_MENU_RADIO_CHECK:
			return currentLanguage->radio_check;
		case QUICKKEY_ACTION_MENU_NET_CONTROL:
			return "Net control";
		case QUICKKEY_ACTION_MENU_WAYPOINTS:
			return "Waypoints";
		case QUICKKEY_ACTION_MENU_SKED:
			return "Sked";
		case QUICKKEY_ACTION_MENU_DECODERS:
			return "Decoders";
		case QUICKKEY_ACTION_MENU_DMR_SMS:
			return "DMR SMS";
		case QUICKKEY_ACTION_MENU_DATA:
			return "Data menu";
		case QUICKKEY_ACTION_MENU_SIGNAL:
			return "Signal menu";
		case QUICKKEY_ACTION_DECODER_DTMF:
			return "DTMF decoder";
		case QUICKKEY_ACTION_DECODER_CW:
			return "CW decoder";
		case QUICKKEY_ACTION_DECODER_STQC:
			return "STQC decoder";
		case QUICKKEY_ACTION_DECODER_POCSAG:
			return "POCSAG";
#endif
		default:
			break;
	}

	return currentLanguage->none;
}

// Fork: menu opened by a QUICKKEY_ACTION_MENU_* action, -1: not a menu action
static int quickkeyActionMenu(quickkeyAction_t action)
{
	switch (action)
	{
#if defined(HAS_SSTV_MENU)
		case QUICKKEY_ACTION_MENU_POSITION:     return MENU_POSITION;
		case QUICKKEY_ACTION_MENU_COVERAGE:     return MENU_COVERAGE;
		case QUICKKEY_ACTION_MENU_RADIO_CHECK:  return MENU_RADIO_CHECK;
		case QUICKKEY_ACTION_MENU_NET_CONTROL:  return MENU_NET_CONTROL;
		case QUICKKEY_ACTION_MENU_WAYPOINTS:    return MENU_WAYPOINTS;
		case QUICKKEY_ACTION_MENU_SKED:         return MENU_SKED;
		case QUICKKEY_ACTION_MENU_DECODERS:     return MENU_DECODERS;
		case QUICKKEY_ACTION_MENU_DMR_SMS:      return MENU_DMR_SMS;
		case QUICKKEY_ACTION_MENU_DATA:         return MENU_GROUP_DATA;
		case QUICKKEY_ACTION_MENU_SIGNAL:       return MENU_GROUP_SIGNAL;
#endif
		default:                                return -1;
	}
}

quickkeyAction_t quickkeyActionForMenu(int menuId)
{
	for (int a = (QUICKKEY_ACTION_NONE + 1); a < QUICKKEY_ACTION_MAX; a++)
	{
		if ((menuId >= 32) && (quickkeyActionMenu((quickkeyAction_t)a) == menuId))
		{
			return (quickkeyAction_t)a;
		}
	}
	return QUICKKEY_ACTION_NONE;
}

#if defined(HAS_SSTV_MENU)
// Fork: the decoders share one screen, each view has its own action
quickkeyAction_t quickkeyActionForDecoder(int stringOffset)
{
	switch (stringOffset)
	{
		case MENU_STRING_DECODER_DTMF: return QUICKKEY_ACTION_DECODER_DTMF;
		case MENU_STRING_DECODER_CW:   return QUICKKEY_ACTION_DECODER_CW;
		case MENU_STRING_DECODER_STQC: return QUICKKEY_ACTION_DECODER_STQC;
		case MENU_STRING_DECODER_POCSAG: return QUICKKEY_ACTION_DECODER_POCSAG;
		default:                       return QUICKKEY_ACTION_MENU_DECODERS; // the view used last
	}
}

static bool openDecoder(int stringOffset)
{
	menuDecodersSelectView(stringOffset);
	menuSystemPushNewMenu(MENU_DECODERS);
	return true;
}
#endif

// Runs a quickkey action from the Channel or VFO screen.
// Returns false when the action is not applicable right now (caller beeps NACK).
bool quickkeyActionExecute(quickkeyAction_t action, bool isChannelMode)
{
	switch (action)
	{
#if !defined(PLATFORM_GD77S)
		case QUICKKEY_ACTION_APRS_BEACON:
			// Same as SK1 + 2
			switch (aprsBeaconingGetMode())
			{
				case APRS_BEACONING_MODE_MANUAL:
				case APRS_BEACONING_MODE_AUTO:
				case APRS_BEACONING_MODE_SMART_BEACONING:
					if (txInhibitCheckAndWarn() == false)
					{
						return aprsBeaconingSendBeacon(false, true);
					}
					return true; // txInhibitCheckAndWarn() already told the user

				default:
					return false;
			}
			break;

		case QUICKKEY_ACTION_APRS_TOGGLE:
			// Same as SK1 + 1
			aprsBeaconingToggles();
			return true;
#endif

#if defined(HAS_COLOURS)
		case QUICKKEY_ACTION_DAY_NIGHT:
			// Same as SK1 + RED
			uiChannelModeOrVFOModeThemeDaytimeChange(true, isChannelMode);
			return true;
#endif

		case QUICKKEY_ACTION_BAND_SCOPE:
			if (trxTransmissionEnabled)
			{
				return false;
			}

			if (uiVFOModeSweepScanning(true))
			{
				return true; // Already there
			}

			// The VFO screen starts the sweep on its next tick (same as long #).
			uiVFOModeRequestSweep();
			if (isChannelMode)
			{
				if (uiChannelModeIsScanning())
				{
					uiChannelModeStopScanning();
				}
				menuSystemPopAllAndDisplaySpecificRootMenu(UI_VFO_MODE, true);
			}
			return true;

		case QUICKKEY_ACTION_SWEEP_TUNE_PEAK:
			// Same as SK1 + 0 while sweeping
			return ((isChannelMode == false) && uiVFOModeSweepTuneToPeak());

#if defined(I2S_APRS_RX)
		case QUICKKEY_ACTION_APRS_RX_TOGGLE:
			// Same as SK1 + 4
			aprsRxToggleBackground();
			return true;
#endif
#if defined(HAS_EMCOM_UI)
		case QUICKKEY_ACTION_SOS:
			emcomSosRequest();
			return true;
#endif
		case QUICKKEY_ACTION_BLACKOUT:
			// Same as SK1 + 5
			blackoutToggle();
			return true;
#if defined(HAS_SSTV_MENU)
		case QUICKKEY_ACTION_MENU_POSITION:
		case QUICKKEY_ACTION_MENU_COVERAGE:
		case QUICKKEY_ACTION_MENU_RADIO_CHECK:
		case QUICKKEY_ACTION_MENU_NET_CONTROL:
		case QUICKKEY_ACTION_MENU_WAYPOINTS:
		case QUICKKEY_ACTION_MENU_SKED:
		case QUICKKEY_ACTION_MENU_DECODERS:
		case QUICKKEY_ACTION_MENU_DMR_SMS:
		case QUICKKEY_ACTION_MENU_DATA:
		case QUICKKEY_ACTION_MENU_SIGNAL:
			// called from the Channel / VFO screen only (applicationMain.c), as the menu quickkeys
			menuSystemPushNewMenu(quickkeyActionMenu(action));
			return true;

		case QUICKKEY_ACTION_DECODER_DTMF:
			return openDecoder(MENU_STRING_DECODER_DTMF);
		case QUICKKEY_ACTION_DECODER_CW:
			return openDecoder(MENU_STRING_DECODER_CW);
		case QUICKKEY_ACTION_DECODER_STQC:
			return openDecoder(MENU_STRING_DECODER_STQC);
		case QUICKKEY_ACTION_DECODER_POCSAG:
			return openDecoder(MENU_STRING_DECODER_POCSAG);
#endif

		default:
			break;
	}

	return false;
}

// ---------------------------------------------------------------------------
// Slot description
// ---------------------------------------------------------------------------

static bool quickkeyValueIsEmpty(uint16_t value)
{
	if (value == QUICKKEY_EMPTY)
	{
		return true;
	}

	if (QUICKKEY_TYPE(value) == QUICKKEY_CONTACT)
	{
		if (QUICKKEY_IS_ACTION(value))
		{
			return ((QUICKKEY_ACTIONID(value) == QUICKKEY_ACTION_NONE) || (QUICKKEY_ACTIONID(value) >= QUICKKEY_ACTION_MAX));
		}

		return ((value < CODEPLUG_CONTACTS_MIN) || (value > CODEPLUG_CONTACTS_MAX));
	}

	return false;
}

const char *menuTitleOf(int menuId)
{
	const menuItemsList_t *lists[] = { &menuDataMainMenu, &menuDataOptions, &menuDataContact,
#if defined(HAS_SSTV_MENU)
			&menuDataGroupSignal, &menuDataGroupData, &menuDataGroupLocation, &menuDataGroupEmergency, &menuDataGroupInfo
#endif
	};

	for (int l = 0; l < (int)(sizeof(lists) / sizeof(lists[0])); l++)
	{
		for (int i = 0; i < lists[l]->numItems; i++)
		{
			if ((lists[l]->items[i].menuNum == menuId) && (menuItemName(&lists[l]->items[i]) != NULL))
			{
				return menuItemName(&lists[l]->items[i]);
			}
		}
	}

	switch (menuId)
	{
		case MENU_CONTACTS_MENU:
			return currentLanguage->contacts;
		case UI_CHANNEL_QUICK_MENU:
		case UI_VFO_QUICK_MENU:
			return currentLanguage->quick_menu;
		default:
			break;
	}

	return NULL;
}

static void quickkeyDescribe(uint16_t value, char *buf, size_t bufLen)
{
	if (quickkeyValueIsEmpty(value))
	{
		snprintf(buf, bufLen, "%s", currentLanguage->none);
		return;
	}

	if (QUICKKEY_TYPE(value) == QUICKKEY_CONTACT)
	{
		if (QUICKKEY_IS_ACTION(value))
		{
			snprintf(buf, bufLen, "%s", quickkeyActionGetName((quickkeyAction_t)QUICKKEY_ACTIONID(value)));
		}
		else
		{
			CodeplugContact_t contact;
			char nameBuf[17];

			if (codeplugContactGetDataForIndex(value, &contact))
			{
				codeplugUtilConvertBufToString(contact.name, nameBuf, 16);
				snprintf(buf, bufLen, "%s", nameBuf);
			}
			else
			{
				snprintf(buf, bufLen, "%s %d", currentLanguage->contact, value);
			}
		}
		return;
	}

	int menuId = QUICKKEY_MENUID(value);

	if (menuId == MENU_ZONE_LIST)
	{
		int zoneEntry = QUICKKEY_LONGENTRYID(value);
		CodeplugZone_t zone;
		char nameBuf[17];

		if ((zoneEntry > 0) && (zoneEntry <= codeplugZonesGetCount()) && codeplugZoneGetDataForNumber((zoneEntry - 1), &zone))
		{
			codeplugUtilConvertBufToString(zone.name, nameBuf, 16);
			snprintf(buf, bufLen, "%s", nameBuf);
		}
		else
		{
			snprintf(buf, bufLen, "%s", currentLanguage->zones);
		}
		return;
	}

	const char *title = menuTitleOf(menuId);
	int entry = QUICKKEY_ENTRYID(value);

	if (title == NULL)
	{
		snprintf(buf, bufLen, "%s %d", currentLanguage->menu, menuId);
	}
	else if ((entry != 0) || (QUICKKEY_FUNCTIONID(value) != 0))
	{
		snprintf(buf, bufLen, "%s %d", title, (entry + 1));
	}
	else
	{
		snprintf(buf, bufLen, "%s", title);
	}
}

// ---------------------------------------------------------------------------
// Choice cycling
// ---------------------------------------------------------------------------

static int quickkeyChoiceIndex(uint16_t value)
{
	if (quickkeyValueIsEmpty(value))
	{
		return 0;
	}

	for (int i = 0; i < QUICKKEYS_NUM_CHOICES; i++)
	{
		if (quickkeyChoices[i] == value)
		{
			return i;
		}
	}

	return -1;
}

static void quickkeyCycle(int slot, bool forward)
{
	// A custom original assignment (contact, a specific zone, a menu entry...)
	// is kept reachable as an extra virtual choice at position 0.
	bool hasCustomOriginal = (quickkeyChoiceIndex(slotOriginalValues[slot]) < 0);
	int numPositions = QUICKKEYS_NUM_CHOICES + (hasCustomOriginal ? 1 : 0);
	int choice = quickkeyChoiceIndex(slotValues[slot]);
	int position = ((choice < 0) ? 0 : (choice + (hasCustomOriginal ? 1 : 0)));

#if defined(HAS_MENU_TILES)
	if (menuTilesCounting() && (position == (forward ? (numPositions - 1) : 0)))
	{
		return; // the list of the choices has an end
	}
#endif
	position = (position + (forward ? 1 : (numPositions - 1))) % numPositions;

	if (hasCustomOriginal)
	{
		slotValues[slot] = ((position == 0) ? slotOriginalValues[slot] : quickkeyChoices[position - 1]);
	}
	else
	{
		slotValues[slot] = quickkeyChoices[position];
	}
}

static bool quickkeysAreDirty(void)
{
	for (int i = 0; i < QUICKKEYS_NUM_SLOTS; i++)
	{
		if (slotValues[i] != slotOriginalValues[i])
		{
			return true;
		}
	}

	return false;
}

static bool quickkeysStore(void)
{
	bool ok = true;

	for (int i = 0; i < QUICKKEYS_NUM_SLOTS; i++)
	{
		if (slotValues[i] != slotOriginalValues[i])
		{
			char key = ('0' + i);

			// codeplugSetQuickkeyFunctionID() only writes into empty slots, so clear first.
			if (codeplugSetQuickkeyFunctionID(key, QUICKKEY_EMPTY) == false)
			{
				ok = false;
				continue;
			}

			if ((quickkeyValueIsEmpty(slotValues[i]) == false) && (codeplugSetQuickkeyFunctionID(key, slotValues[i]) == false))
			{
				ok = false;
			}
		}
	}

	return ok;
}

// ---------------------------------------------------------------------------
// Menu
// ---------------------------------------------------------------------------

#if defined(HAS_MENU_TILES)
// Fork: the tiles of this page, see menuTiles.h
// Each slot is on its own key
static const menuTileState_t pageState[] MENU_TILE_CONST =
{
	{ &slotValues, sizeof(slotValues) },
	{ NULL, 0 }
};

static const menuTile_t pageTilesTable[] MENU_TILE_CONST =
{
	{ "SK2 1",  { 1, MENU_TILE_END } },
	{ "SK2 2",  { 2, MENU_TILE_END } },
	{ "SK2 3",  { 3, MENU_TILE_END } },
	{ "SK2 4",  { 4, MENU_TILE_END } },
	{ "SK2 5",  { 5, MENU_TILE_END } },
	{ "SK2 6",  { 6, MENU_TILE_END } },
	{ "SK2 7",  { 7, MENU_TILE_END } },
	{ "SK2 8",  { 8, MENU_TILE_END } },
	{ "SK2 9",  { 9, MENU_TILE_END } },
	{ "SK2 0",  { 0, MENU_TILE_END } },
};
_Static_assert(QUICKKEYS_NUM_SLOTS == 10, "one tile per slot");

static const menuTiles_t pageTiles MENU_TILE_CONST =
{
	.tiles = pageTilesTable,
	.state = pageState,
	.numTiles = (sizeof(pageTilesTable) / sizeof(pageTilesTable[0])),
	.noQuickkeys = true
};
#endif

menuStatus_t menuQuickkeys(uiEvent_t *ev, bool isFirstRun)
{
	if (isFirstRun)
	{
		for (int i = 0; i < QUICKKEYS_NUM_SLOTS; i++)
		{
			uint16_t value = codeplugGetQuickkeyFunctionID('0' + i);

			slotValues[i] = slotOriginalValues[i] = (quickkeyValueIsEmpty(value) ? QUICKKEY_EMPTY : value);
		}

		menuDataGlobal.numItems = QUICKKEYS_NUM_SLOTS;
		menuDataGlobal.currentItemIndex = 0;

		voicePromptsInit();
		voicePromptsAppendPrompt(PROMPT_SILENCE);
		voicePromptsAppendLanguageString(currentLanguage->quickkeys);
		voicePromptsAppendLanguageString(currentLanguage->menu);
		voicePromptsAppendPrompt(PROMPT_SILENCE);

		MENU_PAGE_OPEN(&pageTiles);
		updateScreen(true);
		return (MENU_STATUS_LIST_TYPE | MENU_STATUS_SUCCESS);
	}
	else
	{
		menuQuickkeysExitCode = MENU_STATUS_SUCCESS;

		if (ev->hasEvent)
		{
			MENU_PAGE_EVENT(ev, handleEvent);
		}
	}

	return menuQuickkeysExitCode;
}

static void updateScreen(bool isFirstRun)
{
	char buf[SCREEN_LINE_BUFFER_SIZE];
	char desc[SCREEN_LINE_BUFFER_SIZE];
	int mNum;

	displayClearBuf();
	menuDisplayTitle(MENU_PAGE_TITLE(currentLanguage->quickkeys));

	for (int i = MENU_START_ITERATION_VALUE; i <= MENU_PAGE_LAST_ITERATION; i++)
	{
		mNum = MENU_PAGE_ITEM(QUICKKEYS_NUM_SLOTS, i);
		if (mNum == MENU_OFFSET_BEFORE_FIRST_ENTRY)
		{
			continue;
		}
		else if (mNum == MENU_OFFSET_AFTER_LAST_ENTRY)
		{
			break;
		}

		quickkeyDescribe(slotValues[mNum], desc, sizeof(desc));
		// "5*APRS beacon": '*' flags a slot changed but not stored yet.
		snprintf(buf, SCREEN_LINE_BUFFER_SIZE, "%d%c%s", mNum, ((slotValues[mNum] != slotOriginalValues[mNum]) ? '*' : ' '), desc);

		menuDisplayEntry(i, mNum, buf, 2, THEME_ITEM_FG_MENU_ITEM, THEME_ITEM_FG_OPTIONS_VALUE, THEME_ITEM_BG);

		if (mNum == menuDataGlobal.currentItemIndex)
		{
			if (isFirstRun == false)
			{
				voicePromptsInit();
			}

			voicePromptsAppendPrompt(PROMPT_0 + mNum);
			voicePromptsAppendString(desc);
			promptsPlayNotAfterTx();
		}
	}

	MENU_PAGE_FINISH();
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
		return;
	}

	if ((ev->events & KEY_EVENT) == 0)
	{
		return;
	}

	if (KEYCHECK_PRESS(ev->keys, KEY_DOWN))
	{
		menuSystemMenuIncrement(&menuDataGlobal.currentItemIndex, QUICKKEYS_NUM_SLOTS);
		updateScreen(false);
		menuQuickkeysExitCode |= MENU_STATUS_LIST_TYPE;
	}
	else if (KEYCHECK_PRESS(ev->keys, KEY_UP))
	{
		menuSystemMenuDecrement(&menuDataGlobal.currentItemIndex, QUICKKEYS_NUM_SLOTS);
		updateScreen(false);
		menuQuickkeysExitCode |= MENU_STATUS_LIST_TYPE;
	}
	else if (KEYCHECK_PRESS(ev->keys, KEY_RIGHT)
#if defined(PLATFORM_RT84_DM1701) || defined(PLATFORM_MD2017)
			|| KEYCHECK_SHORTUP(ev->keys, KEY_ROTARY_INCREMENT)
#endif
	)
	{
		quickkeyCycle(menuDataGlobal.currentItemIndex, true);
		updateScreen(false);
	}
	else if (KEYCHECK_PRESS(ev->keys, KEY_LEFT)
#if defined(PLATFORM_RT84_DM1701) || defined(PLATFORM_MD2017)
			|| KEYCHECK_SHORTUP(ev->keys, KEY_ROTARY_DECREMENT)
#endif
	)
	{
		quickkeyCycle(menuDataGlobal.currentItemIndex, false);
		updateScreen(false);
	}
	else if (KEYCHECK_SHORTUP_NUMBER(ev->keys) && (BUTTONCHECK_DOWN(ev, BUTTON_SK2) == 0))
	{
		// Jump straight to a slot with its digit.
		menuDataGlobal.currentItemIndex = (ev->keys.key - '0');
		updateScreen(false);
		menuQuickkeysExitCode |= MENU_STATUS_LIST_TYPE;
	}
	else if (KEYCHECK_SHORTUP(ev->keys, KEY_GREEN))
	{
		if (quickkeysAreDirty())
		{
			bool ok = quickkeysStore();

			nextKeyBeepMelody = (int16_t *)(ok ? MELODY_ACK_BEEP : MELODY_ERROR_BEEP);
		}

		menuSystemPopPreviousMenu();
	}
	else if (KEYCHECK_SHORTUP(ev->keys, KEY_RED))
	{
		menuSystemPopPreviousMenu();
	}
}
