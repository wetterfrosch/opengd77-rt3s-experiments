/*
 * Fork: SSTV picture receive screen (main menu > SSTV), by Marcin SP7TQ.
 *
 * Open it on an FM channel / VFO, or step through the presets with UP / DOWN
 * (the channel / VFO, ISS 145.800, 437.800, ISS 437.550; RX only, the channel itself is not
 * changed). 1-9 starts typing an own frequency (MHz.kHz, 6 digits, GREEN takes it, LEFT
 * deletes, RED drops it); it joins the UP / DOWN presets until power off. Opened from a satellite (satellite screen, '9') it keeps the
 * Doppler retune of that satellite running.
 * The RX audio goes to the SSTV decoder (functions/sstvRx.c), the mode comes
 * from the VIS header and the picture (160 x 120) is drawn line by line under
 * a one line status bar. Every complete picture is saved to the flash
 * (functions/sstvStore.h, 8 newest kept, read by the web tools) at once,
 * before anything can draw over it (about half a second). '0' clears
 * and waits for the next VIS, GREEN / RED leave. APRS / DTMF / CW decoding is
 * paused meanwhile (the SSTV decoder borrows their memory), and so are the
 * APRS beacons and message replies.
 *
 * Use of this source code or binary releases for commercial purposes is
 * strictly forbidden (see license.txt).
 */
#include "user_interface/uiGlobals.h"
#include "functions/trx.h"
#include "user_interface/menuSystem.h"
#include "user_interface/uiUtilities.h"
#include "user_interface/uiLocalisation.h"
#include "functions/sound.h"
#include "interfaces/i2s.h"
#include "functions/aprsRx.h"
#include "functions/sstvRx.h"
#include "functions/eventLog.h"
#include "functions/ticks.h"
#include "functions/sstvStore.h"
#include "functions/settings.h"
#include "user_interface/uiEmcom.h"

#if defined(HAS_SSTV_MENU) && defined(I2S_APRS_RX)

#define SSTV_Y0          (DISPLAY_SIZE_Y - SSTV_RX_ROWS) // picture under a one line status bar
// Screens of only 120 lines (DM-1701): the status line covers the top of the picture
#define SSTV_STATUS_H    ((SSTV_Y0 >= FONT_SIZE_1_HEIGHT) ? SSTV_Y0 : FONT_SIZE_1_HEIGHT)
#define SSTV_REDRAW_MS   250U
#define SSTV_CHARS       26

static uint32_t lastDraw = 0;
static sstvRxState_t lastState = SSTV_RX_IDLE;
static bool hasPicture = false;
static bool doppler = false;        // opened from the satellite screen
static uint32_t nextDopplerTime = 0;
static uint8_t preset = 0;          // 0: the channel / VFO as it was
static bool savedPicture = false;   // the picture on screen is in the flash
static CodeplugChannel_t *presetChannel = NULL; // RX only copy used by the presets (txFreq 0: PTT does nothing)

// RX frequencies in 10 Hz units (codeplug units)
static const struct
{
	uint32_t    freq;
	const char *name;
} SSTV_PRESETS[] =
{
	{ 0U,        NULL  },  // channel / VFO
	{ 14580000U, "ISS" },  // ISS SSTV events, 2 m
	{ 43780000U, NULL  },  // ISS 70 cm downlink (cross band repeater, some SSTV events)
	{ 43755000U, "ISS" },  // ISS SSTV on 70 cm (issue #46; '4' on the satellite screen with the Doppler retune)
};
#define SSTV_NUM_PRESETS  (sizeof(SSTV_PRESETS) / sizeof(SSTV_PRESETS[0]))
#define SSTV_CUSTOM       SSTV_NUM_PRESETS // the typed frequency, after the fixed presets
#define SSTV_ENTRY_DIGITS 6U               // MMM.kkk

static uint32_t customFreq = 0U;           // typed frequency (10 Hz units), 0: none yet
static bool entering = false;              // typing a frequency
static char entry[SSTV_ENTRY_DIGITS + 1U];
static uint8_t entryLen = 0U;
static bool sk1Used = false;              // SK1 held for the squelch: its release does not say the state

static uint32_t presetFreq(uint8_t p)
{
	return ((p < SSTV_NUM_PRESETS) ? SSTV_PRESETS[p].freq : customFreq);
}

static const char *presetName(uint8_t p)
{
	return ((p < SSTV_NUM_PRESETS) ? SSTV_PRESETS[p].name : "SET");
}

static uint8_t presetCount(void)
{
	return (uint8_t)(SSTV_NUM_PRESETS + ((customFreq != 0U) ? 1U : 0U));
}

// IRQ context: the decoder writes the pixels straight into the screen buffer
static void sstvPixel(uint16_t x, uint16_t row, uint8_t r, uint8_t g, uint8_t b)
{
	uint16_t *fb = displayGetPrimaryScreenBuffer();

	fb[((SSTV_Y0 + row) * DISPLAY_SIZE_X) + x] = displayConvertRGB888ToNative(((uint32_t)r << 16) | ((uint32_t)g << 8) | b);
}

// Coloured field with the text in the background colour; returns its width
static int16_t chip(int16_t x, int16_t y, int16_t h, const char *text, themeItem_t colour, themeItem_t bg)
{
	int16_t w = (int16_t)((strlen(text) * 6) + 4);

	displayThemeApply(colour, bg);
	displayFillRect(x, y, w, h, false);
	displayThemeApply(colour, THEME_ITEM_BG);
	displayPrintCore((x + 2), (y + ((h - FONT_SIZE_1_HEIGHT) / 2)), text, FONT_SIZE_1_BOLD, TEXT_ALIGN_LEFT, true);
	return w;
}

// "145.800 ISS", "437.7963 ISS DOP": the frequency the screen listens on
static void freqText(char *buf, size_t size)
{
	uint32_t f = currentChannelData->rxFreq; // 10 Hz units
	uint32_t mhz = (f / 100000U);
	uint32_t frac = (f % 100000U);

	if (entering)
	{
		char d[SSTV_ENTRY_DIGITS + 1U];

		for (uint8_t i = 0U; i < SSTV_ENTRY_DIGITS; i++)
		{
			d[i] = ((i < entryLen) ? entry[i] : '_');
		}
		d[SSTV_ENTRY_DIGITS] = 0;
		snprintf(buf, size, "%.3s.%.3s MHz", d, &d[3]);
	}
	else if (doppler)
	{
		snprintf(buf, size, "%u.%04u %.8s DOP", (unsigned)mhz, (unsigned)(frac / 10U), menuSatelliteActiveName());
	}
	else
	{
		const char *name = presetName(preset);

		snprintf(buf, size, "%u.%03u MHz%s%s", (unsigned)mhz, (unsigned)(frac / 100U), ((name != NULL) ? " " : ""), ((name != NULL) ? name : ""));
	}
}

// "123\xb0 45\xb0": direction of the satellite (Doppler from the satellite screen only)
static void azElText(char *buf, size_t size)
{
	int az;
	int el;

	menuSatelliteGetAzEl(&az, &el);
	snprintf(buf, size, "%d%c %d%c", az, 176, el, 176);
}

// Back to the channel / VFO the screen was opened on (as the satellite screen does)
static void restoreChannel(void)
{
	if (menuSystemGetRootMenuNumber() == UI_CHANNEL_MODE)
	{
		currentChannelData = &channelScreenChannelData;
		uiChannelModeLoadChannelData(true, false);
	}
	else
	{
		currentChannelData = &settingsVFOChannel[nonVolatileSettings.currentVFONumber];
		uiVFOModeLoadChannelData(false);
	}
}

static void applyPreset(uint8_t newPreset)
{
	if (newPreset == 0U)
	{
		if (preset != 0U)
		{
			restoreChannel();
		}
		presetChannel = NULL;
	}
	else
	{
		if (preset == 0U)
		{
			presetChannel = menuSatelliteBorrowChannelData();
			memcpy(presetChannel, currentChannelData, sizeof(CodeplugChannel_t));
		}
		presetChannel->rxFreq = presetFreq(newPreset);
		presetChannel->txFreq = 0U; // RX only: a downlink is never transmitted on
		presetChannel->chMode = RADIO_MODE_ANALOG;
		presetChannel->rxTone = CODEPLUG_CSS_TONE_NONE;
		codeplugChannelSetFlag(presetChannel, CHANNEL_FLAG_BW_25K, 1);

		currentChannelData = presetChannel;
		trxSetModeAndBandwidth(RADIO_MODE_ANALOG, true);
		trxSetRxCSS(RADIO_DEVICE_PRIMARY, CODEPLUG_CSS_TONE_NONE);
		trxSetFrequency(presetChannel->rxFreq, presetChannel->rxFreq, DMR_MODE_AUTO);
		trxPostponeReadRSSIAndNoise(100);
	}
	preset = newPreset;
}

static const char *keyBarText(void)
{
	if (entering)
	{
		return "GREEN OK LEFT DEL RED BACK";
	}
#if defined(HAS_SSTV_STORE)
	return (doppler ? "DOPPLER  0 CLR  * PICTURES" : "UP/DN 1-9 QRG 0 CLR * PICS");
#else
	return (doppler ? "DOPPLER  0 CLEAR  RED EXIT" : "UP/DN 1-9 QRG 0 CLR RED EX");
#endif
}

#if defined(HAS_EMCOM_UI)
const char *rxStateText(const aprsRxStatus_t *rx, themeItem_t *colour); // menuDecoders.c
static void drawIdle(const sstvRxStatus_t *st);
static void drawPictureBarEmcom(const sstvRxStatus_t *st, const aprsRxStatus_t *rx);
#endif

// No picture yet: the full layout of the other screens (title, status strip, hint, key bar)
// Picture shown: compact bar above it (state field, mode, line / done)
static void drawPictureBar(const sstvRxStatus_t *st, const aprsRxStatus_t *rx)
{
	char line[SSTV_CHARS + 1];
	themeItem_t colour;
	const char *state = rxStateText(rx, &colour);

#if defined(HAS_EMCOM_UI)
	if (emcomStyleEnabled())
	{
		drawPictureBarEmcom(st, rx);
		return;
	}
#endif

	if ((st->state == SSTV_RX_DONE) && (rx->state == APRS_RX_STATE_LISTENING))
	{
		state = "DONE";
		colour = THEME_ITEM_FG_RX_FREQ;
	}

	displayThemeApply(THEME_ITEM_BG_HEADER_TEXT, THEME_ITEM_BG);
	displayFillRect(0, 0, DISPLAY_SIZE_X, SSTV_STATUS_H, false);
	int16_t x = (int16_t)(chip(0, 0, SSTV_STATUS_H, state, colour, THEME_ITEM_BG_HEADER_TEXT) + 4);

	char azEl[SSTV_CHARS + 1];
	azEl[0] = 0;
	if (doppler)
	{
		azElText(azEl, sizeof(azEl));
	}

	if (st->state == SSTV_RX_RECEIVING)
	{
		snprintf(line, sizeof(line), "%u/%u", (unsigned)(st->row + 1), (unsigned)SSTV_RX_ROWS);
	}
#if defined(HAS_SSTV_STORE)
	else if (sstvStoreBusy())
	{
		snprintf(line, sizeof(line), "SAVING");
	}
	else if (savedPicture)
	{
		snprintf(line, sizeof(line), "SAVED 0 NEW");
	}
#endif
	else
	{
		snprintf(line, sizeof(line), "0 NEW");
	}
	int16_t ty = ((SSTV_STATUS_H - FONT_SIZE_1_HEIGHT) / 2);
	int16_t right = (int16_t)(DISPLAY_SIZE_X - 2 - (int16_t)(strlen(line) * 6));
	displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG_HEADER_TEXT);
	displayPrintCore(right, ty, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);

	// mode and satellite direction; when both do not fit, the direction wins (the mode is said on SK1)
	int16_t modeW = (int16_t)(strlen(st->modeName) * 6);
	int16_t azElW = (int16_t)(strlen(azEl) * 6);
	bool showMode = ((azEl[0] == 0) || ((x + modeW + 6 + azElW + 4) <= right));
	if (showMode)
	{
		displayThemeApply(THEME_ITEM_FG_HEADER_TEXT, THEME_ITEM_BG_HEADER_TEXT);
		displayPrintCore(x, ty, st->modeName, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		x = (int16_t)(x + modeW + 6);
	}
	if ((azEl[0] != 0) && ((x + azElW + 4) <= right))
	{
		displayThemeApply(THEME_ITEM_FG_RX_FREQ, THEME_ITEM_BG_HEADER_TEXT);
		displayPrintCore(x, ty, azEl, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
	}
	displayThemeResetToDefault();
}

#if defined(HAS_EMCOM_UI)
// EMCOM style, no picture yet: title with the pictures saved, status strip (state, DOPPLER,
// tone / VIS, level), the frequency big, the key bar
static void drawIdle(const sstvRxStatus_t *st)
{
	char line[SSTV_CHARS + 1];
	int16_t y = EMCOM_UI_BODY_Y;

	displayClearBuf();
	menuDisplayTitle("SSTV");

	int16_t x = rxStrip();
	int16_t right = rxStripFrequency();
	if (doppler)
	{
		azElText(line, sizeof(line)); // the satellite direction
		x = (int16_t)(x + emcomUiChip(x, (EMCOM_UI_STRIP_Y + 2), line, THEME_ITEM_FG_RX_FREQ, EMCOM_CHIP_OUTLINE, false) + 3);
	}
	if (st->lastVis)
	{
		snprintf(line, sizeof(line), "VIS %u ?", (unsigned)st->lastVis); // not a known mode
	}
	else if (st->freqHz)
	{
		snprintf(line, sizeof(line), "%uHz", (unsigned)st->freqHz);
	}
	else
	{
		snprintf(line, sizeof(line), "%ddBm", trxGetRSSIdBm(RADIO_DEVICE_PRIMARY));
	}
	if ((x + (int16_t)(strlen(line) * 6) + 4) <= right)
	{
		emcomUiText(x, (EMCOM_UI_STRIP_Y + 2), line, FONT_SIZE_1, THEME_ITEM_FG_HEADER_TEXT, false);
	}

	if ((trxGetMode() != RADIO_MODE_ANALOG) && (entering == false))
	{
		displayThemeApply(THEME_ITEM_FG_RSSI_BAR_S9P, THEME_ITEM_BG);
		displayPrintCentered((y + 14), "FM only", FONT_SIZE_3);
		displayThemeResetToDefault();
		emcomUiText(4, (y + 38), "Switch to an FM channel", FONT_SIZE_1, THEME_ITEM_FG_DEFAULT, false);
		emcomUiText(4, (y + 48), "or UP/DN, 1-9: FM QRG", FONT_SIZE_1, THEME_ITEM_FG_DEFAULT, false);
	}
	else
	{
		displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
		displayPrintCentered((y + 6), "Waiting for", FONT_SIZE_3);
		displayPrintCentered((y + 22), "SSTV picture", FONT_SIZE_3);
		emcomUiDivider(y + 42);
		freqText(line, sizeof(line)); // with the name of the preset or satellite, or what is typed
		displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
		displayPrintCentered((y + 49), line, (entering ? FONT_SIZE_3 : FONT_SIZE_1_BOLD));
		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
		displayPrintCentered((y + 66), "ROBOT MARTIN SCOTTIE PD", FONT_SIZE_1);
#if defined(HAS_SSTV_STORE)
		snprintf(line, sizeof(line), "%u of %u pictures saved", (unsigned)sstvStoreCount(), (unsigned)SSTV_STORE_SLOTS);
		displayPrintCentered((y + 77), line, FONT_SIZE_1);
#endif
		displayThemeResetToDefault();
	}

	emcomUiKeyBar(keyBarText());
}

// EMCOM style, picture shown: the one line bar above it only (state, mode, frequency or DOPPLER,
// progress / saved), the progress as a block filling up behind "row/120"
static void drawPictureBarEmcom(const sstvRxStatus_t *st, const aprsRxStatus_t *rx)
{
	char right[SSTV_CHARS + 1];
	char middle[SSTV_CHARS + 1];
	themeItem_t colour;
	themeItem_t middleColour = THEME_ITEM_FG_HEADER_TEXT;
	const char *state = rxStateText(rx, &colour);
	int16_t ty = ((SSTV_STATUS_H - FONT_SIZE_1_HEIGHT) / 2);

	if ((st->state == SSTV_RX_DONE) && (rx->state == APRS_RX_STATE_LISTENING))
	{
		state = "DONE";
		colour = THEME_ITEM_FG_RX_FREQ;
	}

	if (doppler)
	{
		azElText(middle, sizeof(middle)); // the satellite direction
		middleColour = THEME_ITEM_FG_RX_FREQ;
	}
	else
	{
		uint32_t f = currentChannelData->rxFreq; // 10 Hz units

		snprintf(middle, sizeof(middle), "%u.%03u", (unsigned)(f / 100000U), (unsigned)((f % 100000U) / 100U));
	}

	if (st->state == SSTV_RX_RECEIVING)
	{
		snprintf(right, sizeof(right), "%u/%u", (unsigned)(st->row + 1), (unsigned)SSTV_RX_ROWS);
	}
#if defined(HAS_SSTV_STORE)
	else if (sstvStoreBusy())
	{
		snprintf(right, sizeof(right), "SAVING");
	}
	else if (savedPicture)
	{
		snprintf(right, sizeof(right), "SAVED %u/%u", (unsigned)sstvStoreCount(), (unsigned)SSTV_STORE_SLOTS);
		snprintf(middle, sizeof(middle), "0 NEW");
		middleColour = THEME_ITEM_FG_DECORATION;
	}
#endif
	else
	{
		snprintf(right, sizeof(right), "0 NEW");
	}

	displayThemeApply(THEME_ITEM_BG_HEADER_TEXT, THEME_ITEM_BG);
	displayFillRect(0, 0, DISPLAY_SIZE_X, SSTV_STATUS_H, false);
	int16_t x = (int16_t)(chip(0, 0, SSTV_STATUS_H, state, colour, THEME_ITEM_BG_HEADER_TEXT) + 4);
	int16_t rw = (int16_t)(strlen(right) * 6);

	// with the Doppler the satellite direction wins over the mode when both do not fit (the mode is said on SK1)
	if ((doppler == false) || (savedPicture) ||
			((x + (int16_t)(strlen(st->modeName) * 6) + 6 + (int16_t)(strlen(middle) * 6) + 6) <= (DISPLAY_SIZE_X - 4 - rw)))
	{
		x = (int16_t)(x + emcomUiText(x, ty, st->modeName, FONT_SIZE_1, THEME_ITEM_FG_HEADER_TEXT, false) + 6);
	}
	if (st->state == SSTV_RX_RECEIVING)
	{
		// progress: a block filling up behind "row/120" (no line near the other text or over the picture),
		// each character in the background colour once the block is under its middle
		int16_t bx = (int16_t)(DISPLAY_SIZE_X - rw - 4);
		int16_t fill = (int16_t)((((uint32_t)st->row + 1U) * (uint32_t)(rw + 4)) / SSTV_RX_ROWS);
		char ch[2] = { 0, 0 };

		displayThemeApply(THEME_ITEM_FG_RSSI_BAR, THEME_ITEM_BG);
		displayFillRect(bx, 0, fill, SSTV_STATUS_H, false);
		for (size_t i = 0; right[i]; i++)
		{
			int16_t cx = (int16_t)(bx + 2 + (i * 6));

			ch[0] = right[i];
			emcomUiText(cx, ty, ch, FONT_SIZE_1, (((cx + 3) < (bx + fill)) ? THEME_ITEM_BG : THEME_ITEM_FG_HEADER_TEXT), false);
		}
		rw += 2;
	}
	else
	{
		emcomUiText((DISPLAY_SIZE_X - 2), ty, right, FONT_SIZE_1, THEME_ITEM_FG_DECORATION, true);
	}
	if ((x + (int16_t)(strlen(middle) * 6) + 6) <= (DISPLAY_SIZE_X - 2 - rw))
	{
		emcomUiText(x, ty, middle, FONT_SIZE_1, middleColour, false);
	}
	displayThemeResetToDefault();
}
#endif

// --- Voice prompts, spelled where there is no recording. Not while a picture comes in: a
// prompt pauses the decoder (the audio path). SK1 says the current state.
static void announce(bool header)
{
	char line[40];
	sstvRxStatus_t st;
	aprsRxStatus_t rx;
	themeItem_t colour;

	sstvRxGetStatus(&st);
	aprsRxGetStatus(&rx);

	voicePromptsInit();
	if (header)
	{
		voicePromptsAppendPrompt(PROMPT_SILENCE);
		voicePromptsAppendLanguageString(currentLanguage->sstv);
		voicePromptsAppendPrompt(PROMPT_SILENCE);
	}

	if (hasPicture)
	{
		voicePromptsAppendString(st.modeName);
		voicePromptsAppendPrompt(PROMPT_SILENCE);
		if (st.state == SSTV_RX_RECEIVING)
		{
			snprintf(line, sizeof(line), "%u/%u", (unsigned)(st.row + 1), (unsigned)SSTV_RX_ROWS);
			voicePromptsAppendString(line);
		}
		else
		{
			voicePromptsAppendString(savedPicture ? "DONE SAVED" : "DONE");
		}
		voicePromptsAppendPrompt(PROMPT_SILENCE);
	}

	voicePromptsAppendString(rxStateText(&rx, &colour));
	voicePromptsAppendPrompt(PROMPT_SILENCE);
	freqText(line, sizeof(line));
	voicePromptsAppendString(line);
}

static void updateScreen(void);

#if defined(HAS_SSTV_STORE)
// --- Fork: viewer of the pictures saved in the flash ('*'). The decoder is stopped meanwhile
// (it draws into the screen buffer), the Doppler retune keeps running.
static bool gallery = false;
static uint8_t gallerySlots[SSTV_STORE_SLOTS];
static uint32_t galleryCount = 0U;
static uint32_t galleryIndex = 0U;       // 0: newest
static bool galleryInfo = false;         // details box over the picture
static bool galleryConfirmDelete = false;
static bool galleryStandalone = false;   // opened from the main menu (SSTV pictures), not over the receiver

static bool galleryHeader(sstvStoreHeader_t *h, char *mode, size_t modeSize)
{
	if ((galleryIndex >= galleryCount) || (sstvStoreReadHeader(gallerySlots[galleryIndex], h) == false))
	{
		return false;
	}
	size_t n = ((sizeof(h->mode) < (modeSize - 1U)) ? sizeof(h->mode) : (modeSize - 1U));
	memcpy(mode, h->mode, n);
	mode[n] = 0;
	return true;
}

// "12-18 20:31Z" (short) or "2026-12-18 20:31:05Z", "NO CLOCK" without a clock
static void galleryTimeText(uint32_t utc, bool full, char *buf, size_t size)
{
	struct tm tmv;
	time_t_custom secs = utc;

	if (utc == 0U)
	{
		snprintf(buf, size, "NO CLOCK");
		return;
	}
	gmtime_r_Custom(&secs, &tmv);
	if (full)
	{
		snprintf(buf, size, "%04d-%02d-%02d %02d:%02d:%02dZ", (tmv.tm_year + 1900), (tmv.tm_mon + 1), tmv.tm_mday, tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
	}
	else
	{
		snprintf(buf, size, "%02d-%02d %02d:%02dZ", (tmv.tm_mon + 1), tmv.tm_mday, tmv.tm_hour, tmv.tm_min);
	}
}

static void galleryFreqText(uint32_t f, bool full, char *buf, size_t size)
{
	if (f == 0U)
	{
		snprintf(buf, size, "---");
	}
	else if (full)
	{
		snprintf(buf, size, "%u.%04u MHz", (unsigned)(f / 100000U), (unsigned)((f % 100000U) / 10U));
	}
	else
	{
		snprintf(buf, size, "%u.%03u", (unsigned)(f / 100000U), (unsigned)((f % 100000U) / 100U));
	}
}

static void galleryDraw(void)
{
	char line[SSTV_CHARS + 1];
	char mode[sizeof(((sstvStoreHeader_t *)0)->mode) + 1U];
	sstvStoreHeader_t h;
	int16_t ty = ((SSTV_STATUS_H - FONT_SIZE_1_HEIGHT) / 2);

	if ((galleryCount == 0U) || (galleryHeader(&h, mode, sizeof(mode)) == false))
	{
		displayClearBuf();
		menuDisplayTitle("SSTV");
		displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
		displayPrintCentered(50, "No pictures", FONT_SIZE_3);
		displayThemeApply(THEME_ITEM_BG_HEADER_TEXT, THEME_ITEM_BG);
		displayFillRect(0, (DISPLAY_SIZE_Y - 11), DISPLAY_SIZE_X, 11, false);
		displayThemeApply(THEME_ITEM_FG_HEADER_TEXT, THEME_ITEM_BG_HEADER_TEXT);
		displayPrintCore(3, (DISPLAY_SIZE_Y - 9), "RED / * BACK", FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		displayThemeResetToDefault();
		displayRender();
		return;
	}

	// the picture straight from the flash into the screen buffer (same layout as when it was received)
	if (sstvStoreReadPixels(gallerySlots[galleryIndex], &displayGetPrimaryScreenBuffer()[SSTV_Y0 * DISPLAY_SIZE_X]) == false)
	{
		displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
		displayFillRect(0, SSTV_Y0, DISPLAY_SIZE_X, SSTV_RX_ROWS, true);
	}

	// bar: "3/8", time, frequency (or the delete question)
	displayThemeApply(THEME_ITEM_BG_HEADER_TEXT, THEME_ITEM_BG);
	displayFillRect(0, 0, DISPLAY_SIZE_X, SSTV_STATUS_H, false);
	if (galleryConfirmDelete)
	{
		int16_t x = (int16_t)(chip(0, 0, SSTV_STATUS_H, "DELETE?", THEME_ITEM_FG_TX_COUNTER, THEME_ITEM_BG_HEADER_TEXT) + 4);
		displayThemeApply(THEME_ITEM_FG_HEADER_TEXT, THEME_ITEM_BG_HEADER_TEXT);
		displayPrintCore(x, ty, "GREEN YES  RED NO", FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
	}
	else
	{
		snprintf(line, sizeof(line), "%u/%u", (unsigned)(galleryIndex + 1U), (unsigned)galleryCount);
		int16_t x = (int16_t)(chip(0, 0, SSTV_STATUS_H, line, THEME_ITEM_FG_RX_FREQ, THEME_ITEM_BG_HEADER_TEXT) + 4);
		galleryTimeText(h.utc, false, line, sizeof(line));
		displayThemeApply(THEME_ITEM_FG_HEADER_TEXT, THEME_ITEM_BG_HEADER_TEXT);
		displayPrintCore(x, ty, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		x = (int16_t)(x + (strlen(line) * 6) + 6);
		// the satellite (picture received from the satellite screen), else the frequency
		char sat[SSTV_STORE_SATELLITE_LEN];
		if (sstvStoreReadSatellite(gallerySlots[galleryIndex], sat))
		{
			size_t room = (size_t)(((DISPLAY_SIZE_X - 2) - x) / 6);
			snprintf(line, sizeof(line), "%.*s", (int)((room < sizeof(line)) ? room : (sizeof(line) - 1U)), sat);
		}
		else
		{
			galleryFreqText(h.rxFreq, false, line, sizeof(line));
		}
		int16_t rx = (int16_t)(DISPLAY_SIZE_X - 2 - (int16_t)(strlen(line) * 6));
		if (rx >= x)
		{
			displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG_HEADER_TEXT);
			displayPrintCore(rx, ty, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		}
	}

	if (galleryInfo)
	{
		const int16_t bx = 6;
		const int16_t by = (SSTV_STATUS_H + 10);
		const int16_t bw = (DISPLAY_SIZE_X - 12);
		const int16_t bh = 86;
		char sat[SSTV_STORE_SATELLITE_LEN];
		bool hasSat = sstvStoreReadSatellite(gallerySlots[galleryIndex], sat);
		int16_t y = (by + 4);

		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
		displayFillRect(bx, by, bw, bh, true);
		displayDrawRect(bx, by, bw, bh, true);
		displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
		snprintf(line, sizeof(line), "Picture #%u", (unsigned)h.seq);
		displayPrintCore((bx + 4), y, line, FONT_SIZE_1_BOLD, TEXT_ALIGN_LEFT, false);
		y += 10;
		galleryTimeText(h.utc, true, line, sizeof(line));
		displayPrintCore((bx + 4), y, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		y += 10;
		galleryFreqText(h.rxFreq, true, line, sizeof(line));
		displayPrintCore((bx + 4), y, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		y += 10;
		snprintf(line, sizeof(line), "%s", (hasSat ? sat : "No satellite"));
		displayPrintCore((bx + 4), y, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		y += 10;
		snprintf(line, sizeof(line), "%s  %u lines", mode, (unsigned)h.rows);
		displayPrintCore((bx + 4), y, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		y += 14;
		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
		displayPrintCore((bx + 4), y, "UP/DN NEXT  0 DELETE", FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		y += 10;
		displayPrintCore((bx + 4), y, "GREEN CLOSE  RED BACK", FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
	}
	displayThemeResetToDefault();
	displayRender();
}

static void galleryAnnounce(void)
{
	char line[32];
	char mode[sizeof(((sstvStoreHeader_t *)0)->mode) + 1U];
	sstvStoreHeader_t h;

	voicePromptsInit();
	if ((galleryCount == 0U) || (galleryHeader(&h, mode, sizeof(mode)) == false))
	{
		voicePromptsAppendLanguageString(currentLanguage->list_empty);
		return;
	}
	if (galleryConfirmDelete)
	{
		voicePromptsAppendString("DELETE?");
		return;
	}
	snprintf(line, sizeof(line), "%u/%u", (unsigned)(galleryIndex + 1U), (unsigned)galleryCount);
	voicePromptsAppendString(line);
	voicePromptsAppendPrompt(PROMPT_SILENCE);
	voicePromptsAppendString(mode);
	voicePromptsAppendPrompt(PROMPT_SILENCE);
	galleryTimeText(h.utc, false, line, sizeof(line));
	voicePromptsAppendString(line);
	voicePromptsAppendPrompt(PROMPT_SILENCE);
	char sat[SSTV_STORE_SATELLITE_LEN];
	if (sstvStoreReadSatellite(gallerySlots[galleryIndex], sat))
	{
		voicePromptsAppendString(sat);
	}
	else
	{
		galleryFreqText(h.rxFreq, false, line, sizeof(line));
		voicePromptsAppendString(line);
	}
}

static void galleryRefresh(void)
{
	galleryCount = sstvStoreList(gallerySlots);
	if ((galleryCount > 0U) && (galleryIndex >= galleryCount))
	{
		galleryIndex = (galleryCount - 1U);
	}
	else if (galleryCount == 0U)
	{
		galleryIndex = 0U;
	}
}

static void galleryOpen(void)
{
	sstvStoreFinish();           // a picture being saved is completed first
	if (galleryStandalone == false)
	{
		aprsRxSetSstv(false, NULL);  // the decoder draws into the screen buffer: stopped while viewing
		aprsRxSetMonitor(false);
	}
	gallery = true;
	galleryInfo = false;
	galleryConfirmDelete = false;
	galleryIndex = 0U;
	galleryRefresh();
	galleryDraw();
	galleryAnnounce();
	voicePromptsPlay();
}

static void galleryClose(void)
{
	gallery = false;
	galleryInfo = false;
	galleryConfirmDelete = false;
	if (galleryStandalone)
	{
		menuSystemPopPreviousMenu();
		return;
	}
	hasPicture = false;
	savedPicture = false;
	lastState = SSTV_RX_IDLE;
	aprsRxSetMonitor(true);
	aprsRxSetSstv(true, sstvPixel);
	updateScreen();
	announce(false);
	voicePromptsPlay();
}

// Returns true when the key was used
static bool galleryKey(uiEvent_t *ev)
{
	bool redraw = false;

	if (galleryConfirmDelete)
	{
		if (KEYCHECK_SHORTUP(ev->keys, KEY_GREEN))
		{
			bool ok = sstvStoreDelete(gallerySlots[galleryIndex]);

			soundSetMelody(ok ? MELODY_ACK_BEEP : MELODY_ERROR_BEEP);
			galleryRefresh();
			galleryConfirmDelete = false;
			galleryInfo = false;
			redraw = true;
		}
		else if (KEYCHECK_SHORTUP(ev->keys, KEY_RED))
		{
			galleryConfirmDelete = false;
			redraw = true;
		}
		else
		{
			return (ev->keys.key != 0);
		}
	}
	else if (KEYCHECK_SHORTUP(ev->keys, KEY_STAR) || (KEYCHECK_SHORTUP(ev->keys, KEY_RED) && (galleryInfo == false)))
	{
		galleryClose();
		return true;
	}
	else if (KEYCHECK_SHORTUP(ev->keys, KEY_RED) || KEYCHECK_SHORTUP(ev->keys, KEY_GREEN))
	{
		galleryInfo = ((galleryInfo == false) && (galleryCount > 0U));
		redraw = true;
	}
	else if ((galleryCount > 1U) &&
			(KEYCHECK_PRESS(ev->keys, KEY_UP) || KEYCHECK_PRESS(ev->keys, KEY_LEFT) ||
					KEYCHECK_PRESS(ev->keys, KEY_DOWN) || KEYCHECK_PRESS(ev->keys, KEY_RIGHT)))
	{
		bool newer = (KEYCHECK_PRESS(ev->keys, KEY_UP) || KEYCHECK_PRESS(ev->keys, KEY_LEFT));

		galleryIndex = (newer ? ((galleryIndex + galleryCount - 1U) % galleryCount) : ((galleryIndex + 1U) % galleryCount));
		redraw = true;
	}
	else if (KEYCHECK_SHORTUP(ev->keys, KEY_0) && (galleryCount > 0U))
	{
		galleryConfirmDelete = true;
		redraw = true;
	}
	else
	{
		return (ev->keys.key != 0); // nothing else does anything here
	}

	if (redraw)
	{
		galleryDraw();
		galleryAnnounce();
		voicePromptsPlay();
	}
	return true;
}
#endif

static void updateScreen(void)
{
	sstvRxStatus_t st;
	aprsRxStatus_t rx;

	sstvRxGetStatus(&st);
	aprsRxGetStatus(&rx);

	bool finished = ((st.state == SSTV_RX_DONE) && (lastState == SSTV_RX_RECEIVING));

	// a new picture starts: the whole screen goes to the picture
	if ((st.state == SSTV_RX_RECEIVING) && (lastState != SSTV_RX_RECEIVING))
	{
		displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
		displayFillRect(0, 0, DISPLAY_SIZE_X, DISPLAY_SIZE_Y, true);
		displayThemeResetToDefault();
		hasPicture = true;
	}
	if ((st.state == SSTV_RX_DONE) && (lastState == SSTV_RX_RECEIVING))
	{
#if defined(HAS_EVENT_LOG)
		eventLogAdd(EVENT_LOG_SSTV, "%s %u lines", st.modeName, (unsigned)(st.row + 1));
#endif
#if defined(HAS_SSTV_STORE)
		// Saved right away, from the screen buffer: a key, a new picture or a screen pushed on
		// top would draw over it if the save were spread over the next ticks
		sstvStoreSetSatellite(doppler ? menuSatelliteActiveName() : NULL); // shown by the viewer
		if (((uint32_t)(st.row + 1U) >= SSTV_STORE_MIN_ROWS) &&
				sstvStoreBegin(&displayGetPrimaryScreenBuffer()[SSTV_Y0 * DISPLAY_SIZE_X], (uint16_t)(st.row + 1U), st.modeName,
						currentChannelData->rxFreq, uiDataGlobal.dateTimeSecs))
		{
			lastState = st.state;
			drawPictureBar(&st, &rx); // "SAVING"
			displayRender();
			sstvStoreFinish();
			savedPicture = true;
		}
#endif
	}
	if (st.state == SSTV_RX_RECEIVING)
	{
		savedPicture = false;
	}
	lastState = st.state;

	if (hasPicture && (entering == false))
	{
		drawPictureBar(&st, &rx);
	}
	else
	{
		drawIdle(&st);
	}
	displayRender();

	if (finished && (voicePromptsIsPlaying() == false)) // the picture is in: "<mode> DONE"
	{
		announce(false);
		voicePromptsPlay();
	}
}

static void exitCallback(void *data)
{
	UNUSED_PARAMETER(data);
#if defined(HAS_SSTV_STORE)
	sstvStoreFinish(); // the picture is still in the screen buffer
	gallery = false;
#endif
	aprsRxSetSstv(false, NULL);
	aprsRxSetMonitor(false);
	sk1Used = false;
	if ((doppler == false) && (preset != 0U))
	{
		restoreChannel();
	}
	presetChannel = NULL;
	preset = 0U;
	doppler = false;
	entering = false;
}

static void sstvScreenStart(uint32_t now)
{
	hasPicture = false;
	savedPicture = false;
	lastState = SSTV_RX_IDLE;
	lastDraw = 0;
	entering = false;
#if defined(HAS_SSTV_STORE)
	gallery = false; // back from a screen pushed on top of the viewer: receiving again
	galleryInfo = false;
	galleryConfirmDelete = false;
#endif
	if ((presetChannel == NULL) || (currentChannelData != presetChannel))
	{
		preset = 0U; // else back from a screen pushed on top (PTT message ...): still on the preset
	}
	doppler = ((menuSystemGetPreviousMenuNumber() == MENU_SATELLITE) && menuSatelliteDopplerAvailable());
	nextDopplerTime = now;
	if (doppler)
	{
		currentChannelData->txFreq = 0U;
	}
	menuSystemRegisterExitCallback(exitCallback, NULL);
	aprsRxSetMonitor(true);
	aprsRxSetSstv(true, sstvPixel);
	updateScreen();
}

static void tunePreset(uint8_t p)
{
	applyPreset(p);
	sstvRxRestart(); // a picture half received on the old frequency is of no use
	hasPicture = false;
	savedPicture = false;
	lastState = SSTV_RX_IDLE;
	updateScreen();
}

// Typing a frequency: digits, LEFT deletes, GREEN takes it (missing digits are zeros), RED drops it
static void entryKey(uiEvent_t *ev)
{
	if (KEYCHECK_SHORTUP(ev->keys, KEY_RED))
	{
		entering = false;
	}
	else if (KEYCHECK_SHORTUP(ev->keys, KEY_GREEN))
	{
		uint32_t mhz = 0U;
		uint32_t khz = 0U;

		for (uint8_t i = 0U; i < SSTV_ENTRY_DIGITS; i++)
		{
			uint32_t d = ((i < entryLen) ? (uint32_t)(entry[i] - '0') : 0U);

			if (i < 3U)
			{
				mhz = ((mhz * 10U) + d);
			}
			else
			{
				khz = ((khz * 10U) + d);
			}
		}

		uint32_t f = ((mhz * 100000U) + (khz * 100U)); // 10 Hz units

		if (trxGetBandFromFrequency(f) == FREQUENCY_OUT_OF_BAND)
		{
			soundSetMelody(MELODY_ERROR_BEEP);
			return; // keep the digits for a fix
		}
		entering = false;
		customFreq = f;
		soundSetMelody(MELODY_ACK_BEEP);
		tunePreset(SSTV_CUSTOM);
		announce(false);
		voicePromptsPlay();
		return;
	}
	else if (KEYCHECK_PRESS(ev->keys, KEY_LEFT))
	{
		if (entryLen > 0U)
		{
			entryLen--;
		}
		if (entryLen == 0U)
		{
			entering = false;
		}
	}
	else if (KEYCHECK_SHORTUP_NUMBER(ev->keys) && (entryLen < SSTV_ENTRY_DIGITS))
	{
		entry[entryLen++] = (char)ev->keys.key;
	}
	else
	{
		return;
	}
	updateScreen();
}

menuStatus_t menuSSTV(uiEvent_t *ev, bool isFirstRun)
{
	if (isFirstRun)
	{
		menuDataGlobal.numItems = 0;
		sstvScreenStart(ev->time);
		announce(true);
		promptsPlayNotAfterTx();
		return MENU_STATUS_SUCCESS;
	}

	if (ev->hasEvent)
	{
		if ((ev->events & BUTTON_EVENT) && (BUTTONCHECK_DOWN(ev, BUTTON_SK1) == 0) && sk1Used)
		{
			sk1Used = false; // SK1 released after setting the squelch
			if (BUTTONCHECK_SHORTUP(ev, BUTTON_SK1))
			{
				return MENU_STATUS_SUCCESS;
			}
		}

		// Fork: SK1 + LEFT / RIGHT (the rotary on the RT3S) sets the FM squelch, as on the satellite screen
		if ((ev->events & KEY_EVENT) && (ev->keys.event & KEY_MOD_PRESS) &&
				BUTTONCHECK_DOWN(ev, BUTTON_SK1) && (BUTTONCHECK_DOWN(ev, BUTTON_SK2) == 0) &&
				((ev->keys.key == KEY_LEFT) || (ev->keys.key == KEY_RIGHT) ||
						(ev->keys.key == KEY_ROTARY_DECREMENT) || (ev->keys.key == KEY_ROTARY_INCREMENT)))
		{
			sk1Used = true;
			trxStepAnalogSquelch((((ev->keys.key == KEY_RIGHT) || (ev->keys.key == KEY_ROTARY_INCREMENT)) ? +1 : -1));
			announceItem(PROMPT_SQUENCE_SQUELCH, PROMPT_THRESHOLD_3);
			uiNotificationShow(NOTIFICATION_TYPE_SQUELCH, NOTIFICATION_ID_SQUELCH, 1000, NULL, true);
			return MENU_STATUS_SUCCESS;
		}

		if ((ev->events & BUTTON_EVENT) && BUTTONCHECK_SHORTUP(ev, BUTTON_SK1) && (BUTTONCHECK_DOWN(ev, BUTTON_SK2) == 0) &&
				(ev->keys.key == 0) && (nonVolatileSettings.audioPromptMode >= AUDIO_PROMPT_MODE_VOICE_THRESHOLD))
		{
			if (voicePromptsIsPlaying())
			{
				voicePromptsTerminate();
			}
			else
			{
#if defined(HAS_SSTV_STORE)
				if (gallery)
				{
					galleryAnnounce();
				}
				else
#endif
				{
					announce(false);
				}
				voicePromptsPlay();
			}
			return MENU_STATUS_SUCCESS;
		}

#if defined(HAS_SSTV_STORE)
		if (gallery)
		{
			if ((ev->events & FUNCTION_EVENT) && (ev->function == FUNC_REDRAW))
			{
				galleryDraw();
			}
			else if ((ev->events & KEY_EVENT) && galleryKey(ev))
			{
				return MENU_STATUS_SUCCESS;
			}
		}
		else
#endif
		if ((ev->events & FUNCTION_EVENT) && (ev->function == FUNC_REDRAW))
		{
			updateScreen();
		}
		else if (ev->events & KEY_EVENT)
		{
			if (entering)
			{
				entryKey(ev);
				return MENU_STATUS_SUCCESS;
			}
			if (KEYCHECK_SHORTUP(ev->keys, KEY_RED) || KEYCHECK_SHORTUP(ev->keys, KEY_GREEN))
			{
				menuSystemPopPreviousMenu(); // exitCallback() stops the decoder and restores the channel
				return MENU_STATUS_SUCCESS;
			}
			else if ((doppler == false) && (KEYCHECK_PRESS(ev->keys, KEY_UP) || KEYCHECK_PRESS(ev->keys, KEY_DOWN)))
			{
				uint8_t n = presetCount();
				uint8_t p = (KEYCHECK_PRESS(ev->keys, KEY_UP) ? ((preset + 1U) % n) : ((preset + n - 1U) % n));

				tunePreset(p);
				announce(false);
				voicePromptsPlay();
			}
			else if (KEYCHECK_SHORTUP_NUMBER(ev->keys) && BUTTONCHECK_DOWN(ev, BUTTON_SK2))
			{
				saveQuickkeyMenuIndex(ev->keys.key, menuSystemGetCurrentMenuNumber(), 0, 0);
			}
			else if ((doppler == false) && KEYCHECK_SHORTUP_NUMBER(ev->keys) && (ev->keys.key != KEY_0))
			{
				entering = true;
				entry[0] = (char)ev->keys.key;
				entryLen = 1U;
				hasPicture = false; // a finished picture is already in the flash
				updateScreen();
			}
#if defined(HAS_SSTV_STORE)
			else if (KEYCHECK_SHORTUP(ev->keys, KEY_STAR) && (BUTTONCHECK_DOWN(ev, BUTTON_SK2) == 0))
			{
				galleryStandalone = false;
				galleryOpen();
				return MENU_STATUS_SUCCESS;
			}
#endif
			else if (KEYCHECK_SHORTUP(ev->keys, KEY_0))
			{
				sstvRxRestart();
				hasPicture = false;
				lastState = SSTV_RX_IDLE;
				soundSetMelody(MELODY_ACK_BEEP);
				updateScreen();
				announce(false);
				voicePromptsPlay();
			}
		}
	}

	if (doppler && ((int32_t)(ev->time - nextDopplerTime) >= 0))
	{
		nextDopplerTime = (ev->time + 1000U);
		menuSatelliteDopplerTick();
		currentChannelData->txFreq = 0U; // RX only here too (the satellite screen sets the uplink again on return)
	}

	if (((ev->time - lastDraw) >= SSTV_REDRAW_MS)
#if defined(HAS_SSTV_STORE)
			&& (gallery == false) // the viewer draws on a key only
#endif
	)
	{
		lastDraw = ev->time;
		updateScreen();
	}

	return MENU_STATUS_SUCCESS;
}

#if defined(HAS_SSTV_STORE)
// Fork: main menu > SSTV pictures: the viewer alone, the decoder is not started
static void picturesExitCallback(void *data)
{
	UNUSED_PARAMETER(data);
	gallery = false;
	galleryStandalone = false;
}

menuStatus_t menuSSTVPictures(uiEvent_t *ev, bool isFirstRun)
{
	if (isFirstRun)
	{
		menuDataGlobal.numItems = 0;
		menuSystemRegisterExitCallback(picturesExitCallback, NULL);
		galleryStandalone = true;
		galleryOpen();
		return MENU_STATUS_SUCCESS;
	}

	if (ev->hasEvent)
	{
		if ((ev->events & BUTTON_EVENT) && BUTTONCHECK_SHORTUP(ev, BUTTON_SK1) && (BUTTONCHECK_DOWN(ev, BUTTON_SK2) == 0) &&
				(ev->keys.key == 0) && (nonVolatileSettings.audioPromptMode >= AUDIO_PROMPT_MODE_VOICE_THRESHOLD))
		{
			if (voicePromptsIsPlaying())
			{
				voicePromptsTerminate();
			}
			else
			{
				galleryAnnounce();
				voicePromptsPlay();
			}
		}
		else if ((ev->events & FUNCTION_EVENT) && (ev->function == FUNC_REDRAW))
		{
			galleryDraw();
		}
		else if (ev->events & KEY_EVENT)
		{
			(void)galleryKey(ev);
		}
	}
	return MENU_STATUS_SUCCESS;
}
#else
menuStatus_t menuSSTVPictures(uiEvent_t *ev, bool isFirstRun)
{
	UNUSED_PARAMETER(ev);
	UNUSED_PARAMETER(isFirstRun);
	menuSystemPopPreviousMenu();
	return MENU_STATUS_SUCCESS;
}
#endif

#else
menuStatus_t menuSSTV(uiEvent_t *ev, bool isFirstRun)
{
	UNUSED_PARAMETER(ev);
	UNUSED_PARAMETER(isFirstRun);
	menuSystemPopPreviousMenu();
	return MENU_STATUS_SUCCESS;
}

menuStatus_t menuSSTVPictures(uiEvent_t *ev, bool isFirstRun)
{
	UNUSED_PARAMETER(ev);
	UNUSED_PARAMETER(isFirstRun);
	menuSystemPopPreviousMenu();
	return MENU_STATUS_SUCCESS;
}
#endif
