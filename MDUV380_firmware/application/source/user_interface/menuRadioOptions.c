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
#include "interfaces/wdog.h"
#include "utils.h"
#include "functions/rxPowerSaving.h"

static void updateScreen(bool isFirstRun);
static void handleEvent(uiEvent_t *ev);
static void applySettings(void);
static void exitCallback(void *data);

static menuStatus_t menuOptionsExitCode = MENU_STATUS_SUCCESS;

enum
{
	RADIO_OPTIONS_MENU_TX_FREQ_LIMITS = 0U,
	RADIO_OPTIONS_TX_INHIBIT,
	RADIO_OPTIONS_MENU_DMR_MONITOR_CAPTURE_TIMEOUT,
	RADIO_OPTIONS_MENU_SCAN_DELAY,
	RADIO_OPTIONS_MENU_SCAN_STEP_TIME,
	RADIO_OPTIONS_MENU_SCAN_MODE,
	RADIO_OPTIONS_MENU_SCAN_ON_BOOT,
#if defined(HAS_GLOBAL_SQUELCH)
	RADIO_OPTIONS_MENU_GLOBAL_SQUELCH,
#endif
	RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_VHF,
#if ! (defined(PLATFORM_MD9600) || defined(PLATFORM_MD380))
	RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_220MHz,
#endif
	RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_UHF,
	RADIO_OPTIONS_MENU_PTT_TOGGLE,
	RADIO_OPTIONS_MENU_PRIVATE_CALLS,
	RADIO_OPTIONS_MENU_USER_POWER,
	RADIO_OPTIONS_MENU_DMR_CRC,
#if defined(PLATFORM_MDUV380) && !defined(PLATFORM_VARIANT_UV380_PLUS_10W)
	RADIO_OPTIONS_MENU_FORCE_10W,
#endif
	NUM_RADIO_OPTIONS_MENU_ITEMS
};

static bool isBandSquelchLocked(int item)
{
#if defined(HAS_GLOBAL_SQUELCH)
	return (nonVolatileSettings.globalSquelch != 0U) &&
			(item >= RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_VHF) && (item <= RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_UHF);
#else
	return false;
#endif
}

#if defined(HAS_MENU_TILES)
// Fork: the tiles of this page, see menuTiles.h
static bool tileItemApplies(int item)
{
	return (isBandSquelchLocked(item) == false);
}

#if defined(PLATFORM_MDUV380) && !defined(PLATFORM_VARIANT_UV380_PLUS_10W)
#define RADIO_TILE_10W    MENU_TILE_BIT(RADIO_OPTIONS_MENU_FORCE_10W)
#else
#define RADIO_TILE_10W    0
#endif

static themeItem_t tileColour(int item, bool onTile)
{
	switch (item)
	{
		case RADIO_OPTIONS_TX_INHIBIT: // no transmission
			return (settingsIsOptionBitSet(BIT_TX_INHIBIT) ? TILE_WARNING : TILE_NEUTRAL);
		case RADIO_OPTIONS_MENU_TX_FREQ_LIMITS: // on, CPS
			return ((nonVolatileSettings.txFreqLimited != BAND_LIMITS_NONE) ? TILE_GOOD : TILE_NEUTRAL);
		case RADIO_OPTIONS_MENU_PTT_TOGGLE: // keeps transmitting after PTT is released
			return (settingsIsOptionBitSet(BIT_PTT_LATCH) ? TILE_WARNING : TILE_NEUTRAL);
#if defined(PLATFORM_MDUV380) && !defined(PLATFORM_VARIANT_UV380_PLUS_10W)
		case RADIO_OPTIONS_MENU_FORCE_10W: // power table of the 10 W radio
			return (settingsIsOptionBitSet(BIT_FORCE_10W_RADIO) ? TILE_WARNING : TILE_GOOD);
#endif
		default:
			return TILE_NEUTRAL;
	}
}

static const menuTileRowName_t rowNames[] MENU_TILE_CONST =
{
	{ RADIO_OPTIONS_MENU_USER_POWER, "User" },
#if defined(PLATFORM_MDUV380) && !defined(PLATFORM_VARIANT_UV380_PLUS_10W)
	{ RADIO_OPTIONS_MENU_FORCE_10W, "Mode" },
#endif
	{ RADIO_OPTIONS_MENU_SCAN_MODE, "Mode" },
	{ RADIO_OPTIONS_MENU_SCAN_DELAY, "Delay" },
	{ RADIO_OPTIONS_MENU_SCAN_STEP_TIME, "Dwell" },
	{ RADIO_OPTIONS_MENU_SCAN_ON_BOOT, "Boot" },
	{ RADIO_OPTIONS_MENU_GLOBAL_SQUELCH, "Global" },
	{ RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_VHF, "VHF" },
#if !defined(PLATFORM_MD380)
	{ RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_220MHz, "220" },
#endif
	{ RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_UHF, "UHF" },
	{ 0, "" }
};

static const menuTile_t pageTilesTable[] MENU_TILE_CONST =
{
	{ "TXlock", { RADIO_OPTIONS_TX_INHIBIT, MENU_TILE_END } },
	{ "Limits", { RADIO_OPTIONS_MENU_TX_FREQ_LIMITS, MENU_TILE_END } },
	{ "PTT",    { RADIO_OPTIONS_MENU_PTT_TOGGLE, MENU_TILE_END } },
#if defined(PLATFORM_MDUV380) && !defined(PLATFORM_VARIANT_UV380_PLUS_10W)
	{ "Power",  { RADIO_OPTIONS_MENU_USER_POWER, RADIO_OPTIONS_MENU_FORCE_10W, MENU_TILE_END } },
#else
	{ "Power",  { RADIO_OPTIONS_MENU_USER_POWER, MENU_TILE_END } },
#endif
	{ "Scan",   { RADIO_OPTIONS_MENU_SCAN_MODE, RADIO_OPTIONS_MENU_SCAN_DELAY, RADIO_OPTIONS_MENU_SCAN_STEP_TIME, RADIO_OPTIONS_MENU_SCAN_ON_BOOT, MENU_TILE_END } },
#if !defined(PLATFORM_MD380)
	{ "SQL",    { RADIO_OPTIONS_MENU_GLOBAL_SQUELCH, RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_VHF, RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_220MHz, RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_UHF, MENU_TILE_END } },
#else
	{ "SQL",    { RADIO_OPTIONS_MENU_GLOBAL_SQUELCH, RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_VHF, RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_UHF, MENU_TILE_END } },
#endif
	{ "DMRflt", { RADIO_OPTIONS_MENU_DMR_MONITOR_CAPTURE_TIMEOUT, MENU_TILE_END } },
	{ "DMRcrc", { RADIO_OPTIONS_MENU_DMR_CRC, MENU_TILE_END } },
	{ "PrivC.", { RADIO_OPTIONS_MENU_PRIVATE_CALLS, MENU_TILE_END } },
};
_Static_assert(NUM_RADIO_OPTIONS_MENU_ITEMS == (14
#if defined(PLATFORM_MDUV380) && !defined(PLATFORM_VARIANT_UV380_PLUS_10W)
		+ 1
#endif
#if !defined(PLATFORM_MD380)
		+ 1
#endif
		), "a new entry needs a place in pageTilesTable");

static const menuTiles_t pageTiles MENU_TILE_CONST =
{
	.tiles = pageTilesTable,
	.numTiles = (sizeof(pageTilesTable) / sizeof(pageTilesTable[0])),
	.rowNames = rowNames,
	.colour = tileColour,
	.toggles = (MENU_TILE_BIT(RADIO_OPTIONS_TX_INHIBIT) | MENU_TILE_BIT(RADIO_OPTIONS_MENU_PTT_TOGGLE) | RADIO_TILE_10W |
			MENU_TILE_BIT(RADIO_OPTIONS_MENU_SCAN_ON_BOOT) | MENU_TILE_BIT(RADIO_OPTIONS_MENU_GLOBAL_SQUELCH) | MENU_TILE_BIT(RADIO_OPTIONS_MENU_DMR_CRC)),
	.applies = tileItemApplies
};
#endif

menuStatus_t menuRadioOptions(uiEvent_t *ev, bool isFirstRun)
{
	if (isFirstRun)
	{
		menuDataGlobal.menuOptionsSetQuickkey = 0;
		menuDataGlobal.menuOptionsTimeout = 0;
		menuDataGlobal.newOptionSelected = true;
		menuDataGlobal.numItems = NUM_RADIO_OPTIONS_MENU_ITEMS;

		if (originalNonVolatileSettings.magicNumber == 0xDEADBEEF)
		{
			// Store original settings, used on cancel event.
			memcpy(&originalNonVolatileSettings, &nonVolatileSettings, sizeof(settingsStruct_t));
		}

		voicePromptsInit();
		voicePromptsAppendPrompt(PROMPT_SILENCE);
		voicePromptsAppendLanguageString(currentLanguage->radio_options);
		voicePromptsAppendLanguageString(currentLanguage->menu);
		voicePromptsAppendPrompt(PROMPT_SILENCE);

		menuSystemRegisterExitCallback(exitCallback, NULL);

		MENU_PAGE_OPEN(&pageTiles);
		updateScreen(true);
		return (MENU_STATUS_LIST_TYPE | MENU_STATUS_SUCCESS);
	}
	else
	{
		menuOptionsExitCode = MENU_STATUS_SUCCESS;

		if (ev->hasEvent || (menuDataGlobal.menuOptionsTimeout > 0))
		{
			MENU_PAGE_EVENT(ev, handleEvent);
		}
	}
	return menuOptionsExitCode;
}

static void updateScreen(bool isFirstRun)
{
	int mNum = 0;
	char buf[SCREEN_LINE_BUFFER_SIZE];
	const char *leftSide = NULL;// initialize to please the compiler
	const char *rightSideConst = NULL;// initialize to please the compiler
	char rightSideVar[SCREEN_LINE_BUFFER_SIZE];
	voicePrompt_t rightSideUnitsPrompt;
	const char *rightSideUnitsStr;

	displayClearBuf();
	bool settingOption = uiQuickKeysShowChoices(buf, SCREEN_LINE_BUFFER_SIZE, MENU_PAGE_TITLE(currentLanguage->radio_options));

	for (int i = MENU_START_ITERATION_VALUE; i <= MENU_PAGE_LAST_ITERATION; i++)
	{
		if ((settingOption == false) || (i == 0))
		{
			mNum = MENU_PAGE_ITEM(NUM_RADIO_OPTIONS_MENU_ITEMS, i);
			if (mNum == MENU_OFFSET_BEFORE_FIRST_ENTRY)
			{
				continue;
			}
			else if (mNum == MENU_OFFSET_AFTER_LAST_ENTRY)
			{
				break;
			}

			buf[0] = 0;
			buf[2] = 0;
			leftSide = NULL;
			rightSideConst = NULL;
			rightSideVar[0] = 0;
			rightSideUnitsPrompt = PROMPT_SILENCE;// use PROMPT_SILENCE as flag that the unit has not been set
			rightSideUnitsStr = NULL;
			int squelchBand = -1;

			switch(mNum)
			{
				case RADIO_OPTIONS_MENU_TX_FREQ_LIMITS:// Tx Freq limits
					leftSide = currentLanguage->band_limits;
					switch(nonVolatileSettings.txFreqLimited)
					{
						case BAND_LIMITS_NONE:
							rightSideConst = currentLanguage->off;
							break;
						case BAND_LIMITS_ON_LEGACY_DEFAULT:
							rightSideConst = currentLanguage->on;
							break;
						case BAND_LIMITS_FROM_CPS:
							strcpy(rightSideVar,"CPS");
							break;
					}

					break;
				case RADIO_OPTIONS_TX_INHIBIT:
					leftSide = currentLanguage->tx_inhibit;
					rightSideConst = (settingsIsOptionBitSet(BIT_TX_INHIBIT) ? currentLanguage->on : currentLanguage->off);
					break;
				case RADIO_OPTIONS_MENU_DMR_MONITOR_CAPTURE_TIMEOUT:// DMR filtr timeout repeat
					leftSide = currentLanguage->dmr_filter_timeout;
					snprintf(rightSideVar, SCREEN_LINE_BUFFER_SIZE, "%d", nonVolatileSettings.dmrCaptureTimeout);
					rightSideUnitsPrompt = PROMPT_SECONDS;
					rightSideUnitsStr = "s";
					break;
				case RADIO_OPTIONS_MENU_SCAN_DELAY:// Scan hold and pause time
					leftSide = currentLanguage->scan_delay;
					snprintf(rightSideVar, SCREEN_LINE_BUFFER_SIZE, "%d", nonVolatileSettings.scanDelay);
					rightSideUnitsPrompt = PROMPT_SECONDS;
					rightSideUnitsStr = "s";
					break;
				case RADIO_OPTIONS_MENU_SCAN_STEP_TIME:// Scan step time
					leftSide = currentLanguage->scan_dwell_time;
					snprintf(rightSideVar, SCREEN_LINE_BUFFER_SIZE, "%d", settingsGetScanStepTimeMilliseconds());
					rightSideUnitsPrompt = PROMPT_MILLISECONDS;
					rightSideUnitsStr = "ms";
					break;
				case RADIO_OPTIONS_MENU_SCAN_MODE:// scanning mode
					leftSide = currentLanguage->scan_mode;
					{
						const char *scanModes[] = { currentLanguage->hold, currentLanguage->pause, currentLanguage->stop };
						rightSideConst = scanModes[nonVolatileSettings.scanModePause];
					}
					break;
				case RADIO_OPTIONS_MENU_SCAN_ON_BOOT:
					leftSide = currentLanguage->scan_on_boot;
					rightSideConst = (settingsIsOptionBitSet(BIT_SCAN_ON_BOOT_ENABLED) ? currentLanguage->on : currentLanguage->off);
					break;
#if defined(HAS_GLOBAL_SQUELCH)
				case RADIO_OPTIONS_MENU_GLOBAL_SQUELCH:
					leftSide = currentLanguage->global_squelch;
					rightSideConst = ((nonVolatileSettings.globalSquelch != 0U) ? currentLanguage->on : currentLanguage->off);
					break;
#endif
				case RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_VHF:
					leftSide = currentLanguage->squelch_VHF;
					squelchBand = RADIO_BAND_VHF;
					break;
#if ! (defined(PLATFORM_MD9600) || defined(PLATFORM_MD380))
				case RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_220MHz:
					leftSide = currentLanguage->squelch_220;
					squelchBand = RADIO_BAND_220MHz;
					break;
#endif
				case RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_UHF:
					leftSide = currentLanguage->squelch_UHF;
					squelchBand = RADIO_BAND_UHF;
					break;
				case RADIO_OPTIONS_MENU_PTT_TOGGLE:
					leftSide = currentLanguage->ptt_toggle;
					rightSideConst = (settingsIsOptionBitSet(BIT_PTT_LATCH) ? currentLanguage->on : currentLanguage->off);
					break;
				case RADIO_OPTIONS_MENU_PRIVATE_CALLS:
					leftSide = currentLanguage->private_call_handling;
					const char *allowPCOptions[] = { currentLanguage->off, currentLanguage->on, currentLanguage->ptt, currentLanguage->Auto};
					rightSideConst = allowPCOptions[nonVolatileSettings.privateCalls];
					break;
				case RADIO_OPTIONS_MENU_USER_POWER:
					leftSide = currentLanguage->user_power;
					snprintf(rightSideVar, SCREEN_LINE_BUFFER_SIZE, "%d", (nonVolatileSettings.userPower));
					break;
				case RADIO_OPTIONS_MENU_DMR_CRC:
					leftSide = currentLanguage->dmr_crc;
					rightSideConst = (settingsIsOptionBitSet(BIT_DMR_CRC_IGNORED) ? currentLanguage->off : currentLanguage->on);
					break;
#if defined(PLATFORM_MDUV380) && !defined(PLATFORM_VARIANT_UV380_PLUS_10W)
				case RADIO_OPTIONS_MENU_FORCE_10W:
					leftSide = currentLanguage->mode;
					snprintf(rightSideVar, SCREEN_LINE_BUFFER_SIZE, "%s", (settingsIsOptionBitSet(BIT_FORCE_10W_RADIO) ? "10" : "5"));
					rightSideUnitsPrompt = PROMPT_WATTS;
					rightSideUnitsStr = "W";
					break;
#endif
			}

			if (isBandSquelchLocked(mNum))
			{
				rightSideConst = currentLanguage->n_a;
			}
			else if (squelchBand >= 0)
			{
				snprintf(rightSideVar, SCREEN_LINE_BUFFER_SIZE, "%d%%", (nonVolatileSettings.squelchDefaults[squelchBand] - 1) * 5);
			}

			snprintf(buf, SCREEN_LINE_BUFFER_SIZE, "%s:%s", leftSide, (rightSideVar[0] ? rightSideVar : (rightSideConst ? rightSideConst : "")));

			if (mNum == menuDataGlobal.currentItemIndex)
			{
				bool wasPlaying = voicePromptsIsPlaying();

				if (!isFirstRun && (menuDataGlobal.menuOptionsSetQuickkey == 0))
				{
					voicePromptsInit();
				}

				if (!wasPlaying || (menuDataGlobal.newOptionSelected || (menuDataGlobal.menuOptionsTimeout > 0)))
				{
					voicePromptsAppendLanguageString(leftSide);
				}

				if ((rightSideVar[0] != 0) || ((rightSideVar[0] == 0) && (rightSideConst == NULL)))
				{
					voicePromptsAppendString(rightSideVar);
				}
				else
				{
					voicePromptsAppendLanguageString(rightSideConst);
				}

				if (rightSideUnitsPrompt != PROMPT_SILENCE)
				{
					voicePromptsAppendPrompt(rightSideUnitsPrompt);
				}

				if (rightSideUnitsStr != NULL)
				{
					strncat(rightSideVar, rightSideUnitsStr, SCREEN_LINE_BUFFER_SIZE);
				}

				if (menuDataGlobal.menuOptionsTimeout != -1)
				{
					promptsPlayNotAfterTx();
				}
				else
				{
					menuDataGlobal.menuOptionsTimeout = 0;// clear flag indicating that a QuickKey has just been set
				}
			}

			// QuickKeys
			if (menuDataGlobal.menuOptionsTimeout > 0)
			{
				menuDisplaySettingOption(leftSide, (rightSideVar[0] ? rightSideVar : rightSideConst));
			}
			else
			{
				if (rightSideUnitsStr != NULL)
				{
					strncat(buf, rightSideUnitsStr, SCREEN_LINE_BUFFER_SIZE);
				}

				menuDisplayEntry(i, mNum, buf, (strlen(leftSide) + 1), THEME_ITEM_FG_MENU_ITEM, THEME_ITEM_FG_OPTIONS_VALUE, THEME_ITEM_BG);
			}
		}
	}

	MENU_PAGE_FINISH();
	displayRender();
}

static void handleEvent(uiEvent_t *ev)
{
	bool isDirty = false;

	if (ev->events & BUTTON_EVENT)
	{
		if (repeatVoicePromptOnSK1(ev))
		{
			return;
		}
	}

	if ((menuDataGlobal.menuOptionsTimeout > 0) && (!BUTTONCHECK_DOWN(ev, BUTTON_SK2)))
	{
		if (voicePromptsIsPlaying() == false)
		{
			menuDataGlobal.menuOptionsTimeout--;
			if (menuDataGlobal.menuOptionsTimeout == 0)
			{
				applySettings();
				menuSystemPopPreviousMenu();
				return;
			}
		}
	}

	if (ev->events & FUNCTION_EVENT)
	{
		isDirty = true;
		if (ev->function == FUNC_REDRAW)
		{
			updateScreen(false);
			return;
		}
		else if ((QUICKKEY_TYPE(ev->function) == QUICKKEY_MENU) && (QUICKKEY_ENTRYID(ev->function) < NUM_RADIO_OPTIONS_MENU_ITEMS))
		{
			menuDataGlobal.currentItemIndex = QUICKKEY_ENTRYID(ev->function);
		}

		if ((QUICKKEY_FUNCTIONID(ev->function) != 0))
		{
			menuDataGlobal.menuOptionsTimeout = 1000;
		}
	}

	if ((ev->events & KEY_EVENT) && (menuDataGlobal.menuOptionsSetQuickkey == 0) && (menuDataGlobal.menuOptionsTimeout == 0))
	{
		if (KEYCHECK_PRESS(ev->keys, KEY_DOWN) && (menuDataGlobal.numItems != 0))
		{
			isDirty = true;
			menuSystemMenuIncrement(&menuDataGlobal.currentItemIndex, NUM_RADIO_OPTIONS_MENU_ITEMS);
			menuDataGlobal.newOptionSelected = true;
			menuOptionsExitCode |= MENU_STATUS_LIST_TYPE;
		}
		else if (KEYCHECK_PRESS(ev->keys, KEY_UP))
		{
			isDirty = true;
			menuSystemMenuDecrement(&menuDataGlobal.currentItemIndex, NUM_RADIO_OPTIONS_MENU_ITEMS);
			menuDataGlobal.newOptionSelected = true;
			menuOptionsExitCode |= MENU_STATUS_LIST_TYPE;
		}
		else if (KEYCHECK_SHORTUP(ev->keys, KEY_GREEN))
		{
			applySettings();
			menuSystemPopAllAndDisplayRootMenu();
			return;
		}
		else if (KEYCHECK_SHORTUP(ev->keys, KEY_RED))
		{
			menuSystemPopPreviousMenu();
			return;
		}
		else if (KEYCHECK_SHORTUP_NUMBER(ev->keys) && BUTTONCHECK_DOWN(ev, BUTTON_SK2))
		{
				menuDataGlobal.menuOptionsSetQuickkey = ev->keys.key;
				isDirty = true;
		}
	}

	if ((ev->events & (KEY_EVENT | FUNCTION_EVENT)) && (menuDataGlobal.menuOptionsSetQuickkey == 0))
	{
		const bool increase = KEYCHECK_PRESS(ev->keys, KEY_RIGHT)
#if defined(PLATFORM_RT84_DM1701) || defined(PLATFORM_MD2017)
				|| KEYCHECK_SHORTUP(ev->keys, KEY_ROTARY_INCREMENT)
#endif
					|| (QUICKKEY_FUNCTIONID(ev->function) == FUNC_RIGHT);
		const bool decrease = KEYCHECK_PRESS(ev->keys, KEY_LEFT)
#if defined(PLATFORM_RT84_DM1701) || defined(PLATFORM_MD2017)
					|| KEYCHECK_SHORTUP(ev->keys, KEY_ROTARY_DECREMENT)
#endif
					|| (QUICKKEY_FUNCTIONID(ev->function) == FUNC_LEFT);

		if ((increase || decrease) && isBandSquelchLocked(menuDataGlobal.currentItemIndex))
		{
			isDirty = true;
		}
		else if (increase)
		{
			isDirty = true;
			menuDataGlobal.newOptionSelected = false;
			switch(menuDataGlobal.currentItemIndex)
			{
				case RADIO_OPTIONS_MENU_TX_FREQ_LIMITS:
					if (nonVolatileSettings.txFreqLimited < BAND_LIMITS_FROM_CPS)
					{
						settingsIncrement(nonVolatileSettings.txFreqLimited, 1);
					}
					break;
				case RADIO_OPTIONS_TX_INHIBIT:
					if (settingsIsOptionBitSet(BIT_TX_INHIBIT) == false)
					{
						settingsSetOptionBit(BIT_TX_INHIBIT, true);
					}
					break;
				case RADIO_OPTIONS_MENU_DMR_MONITOR_CAPTURE_TIMEOUT:
					if (nonVolatileSettings.dmrCaptureTimeout < 90)
					{
						settingsIncrement(nonVolatileSettings.dmrCaptureTimeout, 1);
					}
					break;
				case RADIO_OPTIONS_MENU_SCAN_DELAY:
					if (nonVolatileSettings.scanDelay < 30)
					{
						settingsIncrement(nonVolatileSettings.scanDelay, 1);
					}
					break;
				case RADIO_OPTIONS_MENU_SCAN_STEP_TIME:
					if (nonVolatileSettings.scanStepTime < 15)  // <30> + (15 * 30ms) MAX
					{
						settingsIncrement(nonVolatileSettings.scanStepTime, 1);
					}
					break;
				case RADIO_OPTIONS_MENU_SCAN_MODE:
					if (nonVolatileSettings.scanModePause < SCAN_MODE_STOP)
					{
						settingsIncrement(nonVolatileSettings.scanModePause, 1);
					}
					break;
				case RADIO_OPTIONS_MENU_SCAN_ON_BOOT:
					if (settingsIsOptionBitSet(BIT_SCAN_ON_BOOT_ENABLED) == false)
					{
						settingsSetOptionBit(BIT_SCAN_ON_BOOT_ENABLED, true);
					}
					break;
#if defined(HAS_GLOBAL_SQUELCH)
				case RADIO_OPTIONS_MENU_GLOBAL_SQUELCH:
					if (nonVolatileSettings.globalSquelch == 0U)
					{
						settingsSet(nonVolatileSettings.globalSquelch, trxGetSquelchLevel(currentRadioDevice->trxCurrentBand[TRX_RX_FREQ_BAND], trxGetMode()));
					}
					break;
#endif
				case RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_VHF:
					if (nonVolatileSettings.squelchDefaults[RADIO_BAND_VHF] < CODEPLUG_MAX_VARIABLE_SQUELCH)
					{
						settingsIncrement(nonVolatileSettings.squelchDefaults[RADIO_BAND_VHF], 1);
					}
					break;
#if ! (defined(PLATFORM_MD9600) || defined(PLATFORM_MD380))
				case RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_220MHz:
					if (nonVolatileSettings.squelchDefaults[RADIO_BAND_220MHz] < CODEPLUG_MAX_VARIABLE_SQUELCH)
					{
						settingsIncrement(nonVolatileSettings.squelchDefaults[RADIO_BAND_220MHz], 1);
					}
					break;
#endif
				case RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_UHF:
					if (nonVolatileSettings.squelchDefaults[RADIO_BAND_UHF] < CODEPLUG_MAX_VARIABLE_SQUELCH)
					{
						settingsIncrement(nonVolatileSettings.squelchDefaults[RADIO_BAND_UHF], 1);
					}
					break;
				case RADIO_OPTIONS_MENU_PTT_TOGGLE:
					if (settingsIsOptionBitSet(BIT_PTT_LATCH) == false)
					{
						settingsSetOptionBit(BIT_PTT_LATCH, true);
					}
					break;
				case RADIO_OPTIONS_MENU_PRIVATE_CALLS:
					// Note. Currently the "AUTO" option is not available
					if (nonVolatileSettings.privateCalls < ALLOW_PRIVATE_CALLS_PTT)
					{
						settingsIncrement(nonVolatileSettings.privateCalls, 1);
					}
					break;
				case RADIO_OPTIONS_MENU_USER_POWER:
					{
						int newVal = (int)nonVolatileSettings.userPower;

						// Not the real max value of 4096, but trxUpdate_PA_DAC_Drive() will auto limit it to 4096
						// and it makes the logic easier and there is no functional difference
						newVal = SAFE_MIN((newVal + (BUTTONCHECK_DOWN(ev, BUTTON_SK2) ? 10 : 100)), 4100);

						settingsSet(nonVolatileSettings.userPower, newVal);
						MENU_PAGE_EFFECT(trxUpdate_PA_DAC_Drive());
					}
					break;
				case RADIO_OPTIONS_MENU_DMR_CRC:
					if (settingsIsOptionBitSet(BIT_DMR_CRC_IGNORED))
					{
						settingsSetOptionBit(BIT_DMR_CRC_IGNORED, false);
					}
					break;
#if defined(PLATFORM_MDUV380) && !defined(PLATFORM_VARIANT_UV380_PLUS_10W)
				case RADIO_OPTIONS_MENU_FORCE_10W:
					if (settingsIsOptionBitSet(BIT_FORCE_10W_RADIO) == false)
					{
						settingsSetOptionBit(BIT_FORCE_10W_RADIO, true);
					}
					break;
#endif
			}
		}
		else if (decrease)
		{
			isDirty = true;
			menuDataGlobal.newOptionSelected = false;
			switch(menuDataGlobal.currentItemIndex)
			{
				case RADIO_OPTIONS_MENU_TX_FREQ_LIMITS:
					if (nonVolatileSettings.txFreqLimited > BAND_LIMITS_NONE)
					{
						settingsDecrement(nonVolatileSettings.txFreqLimited, 1);
					}
					break;
				case RADIO_OPTIONS_TX_INHIBIT:
					if (settingsIsOptionBitSet(BIT_TX_INHIBIT))
					{
						settingsSetOptionBit(BIT_TX_INHIBIT, false);
					}
					break;
				case RADIO_OPTIONS_MENU_DMR_MONITOR_CAPTURE_TIMEOUT:
					if (nonVolatileSettings.dmrCaptureTimeout > 2) // min 2s
					{
						settingsDecrement(nonVolatileSettings.dmrCaptureTimeout, 1);
					}
					break;
				case RADIO_OPTIONS_MENU_SCAN_DELAY:
					if (nonVolatileSettings.scanDelay > 1)
					{
						settingsDecrement(nonVolatileSettings.scanDelay, 1);
					}
					break;
				case RADIO_OPTIONS_MENU_SCAN_STEP_TIME:
					if (nonVolatileSettings.scanStepTime > 0)
					{
						settingsDecrement(nonVolatileSettings.scanStepTime, 1);
					}
					break;
				case RADIO_OPTIONS_MENU_SCAN_MODE:
					if (nonVolatileSettings.scanModePause > SCAN_MODE_HOLD)
					{
						settingsDecrement(nonVolatileSettings.scanModePause, 1);
					}
					break;
				case RADIO_OPTIONS_MENU_SCAN_ON_BOOT:
					if (settingsIsOptionBitSet(BIT_SCAN_ON_BOOT_ENABLED))
					{
						settingsSetOptionBit(BIT_SCAN_ON_BOOT_ENABLED, false);
					}
					break;
#if defined(HAS_GLOBAL_SQUELCH)
				case RADIO_OPTIONS_MENU_GLOBAL_SQUELCH:
					if (nonVolatileSettings.globalSquelch != 0U)
					{
						settingsSet(nonVolatileSettings.globalSquelch, (uint8_t)0U);
					}
					break;
#endif
				case RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_VHF:
					if (nonVolatileSettings.squelchDefaults[RADIO_BAND_VHF] > 1)
					{
						settingsDecrement(nonVolatileSettings.squelchDefaults[RADIO_BAND_VHF], 1);
					}
					break;
#if ! (defined(PLATFORM_MD9600) || defined(PLATFORM_MD380))
				case RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_220MHz:
					if (nonVolatileSettings.squelchDefaults[RADIO_BAND_220MHz] > 1)
					{
						settingsDecrement(nonVolatileSettings.squelchDefaults[RADIO_BAND_220MHz], 1);
					}
					break;
#endif
				case RADIO_OPTIONS_MENU_SQUELCH_DEFAULT_UHF:
					if (nonVolatileSettings.squelchDefaults[RADIO_BAND_UHF] > 1)
					{
						settingsDecrement(nonVolatileSettings.squelchDefaults[RADIO_BAND_UHF], 1);
					}
					break;
				case RADIO_OPTIONS_MENU_PTT_TOGGLE:
					if (settingsIsOptionBitSet(BIT_PTT_LATCH))
					{
						settingsSetOptionBit(BIT_PTT_LATCH, false);
					}
					break;
				case RADIO_OPTIONS_MENU_PRIVATE_CALLS:
					if (nonVolatileSettings.privateCalls > 0)
					{
						settingsDecrement(nonVolatileSettings.privateCalls, 1);
					}
					break;
				case RADIO_OPTIONS_MENU_USER_POWER:
					{
						int newVal = (int)nonVolatileSettings.userPower;

						// Not the real max value of 4096, but trxUpdate_PA_DAC_Drive() will auto limit it to 4096
						// and it makes the logic easier and there is no functional difference
						newVal = SAFE_MAX((newVal - (BUTTONCHECK_DOWN(ev, BUTTON_SK2) ? 10 : 100)), 0);

						settingsSet(nonVolatileSettings.userPower, newVal);
						MENU_PAGE_EFFECT(trxUpdate_PA_DAC_Drive());
					}
					break;
				case RADIO_OPTIONS_MENU_DMR_CRC:
					if (settingsIsOptionBitSet(BIT_DMR_CRC_IGNORED) == false)
					{
						settingsSetOptionBit(BIT_DMR_CRC_IGNORED, true);
					}
					break;
#if defined(PLATFORM_MDUV380) && !defined(PLATFORM_VARIANT_UV380_PLUS_10W)
				case RADIO_OPTIONS_MENU_FORCE_10W:
					if (settingsIsOptionBitSet(BIT_FORCE_10W_RADIO))
					{
						settingsSetOptionBit(BIT_FORCE_10W_RADIO, false);
					}
					break;
#endif
			}
		}
		else if ((ev->keys.event & KEY_MOD_PRESS) && (menuDataGlobal.menuOptionsTimeout > 0))
		{
			menuDataGlobal.menuOptionsTimeout = 0;
			resetOriginalSettingsData();
			menuSystemPopPreviousMenu();
			return;
		}
	}

	if (uiQuickKeysIsStoring(ev))
	{
		uiQuickKeysStore(ev, &menuOptionsExitCode);
		isDirty = true;
	}

	if (isDirty)
	{
		updateScreen(false);
	}
}

static void applySettings(void)
{
	settingsSaveIfNeeded(true);
	resetOriginalSettingsData();
}

static void exitCallback(void *data)
{
	if (originalNonVolatileSettings.magicNumber != 0xDEADBEEF)
	{
		// Restore original settings.
		memcpy(&nonVolatileSettings, &originalNonVolatileSettings, sizeof(settingsStruct_t));
#if defined(PLATFORM_RD5R)
		settingsSetDirty();
#endif
		settingsSaveIfNeeded(true);
		trxUpdate_PA_DAC_Drive();

		resetOriginalSettingsData();
	}
}

