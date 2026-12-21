/*
 * Fork: Decoders screen (main menu > Decoders), by Marcin SP7TQ. The tone decoders that run on
 * the FM RX audio next to the APRS decoder (functions/aprsRx.c, toneRxDecoders.c), one view each,
 * cycled with '#':
 *   DTMF  decoded digits (large font), sequences also go to the event log
 *   CW    decoded text, speed and tone
 *   STQC  Digitex / Platan selcalls (receive only): address / command and the tones as sent
 *   POCSAG pagers (receive only, 512 / 1200 / 2400 baud): RIC, function and text, newest first; UP / DOWN scroll
 * '0' clears the current view. The capture runs while this screen is open (as on APRS RX) and,
 * with APRS RX in the background, all the time.
 *
 * Use of this source code or binary releases for commercial purposes is
 * strictly forbidden (see license.txt).
 */
#include "user_interface/uiGlobals.h"
#include "functions/trx.h"
#include "interfaces/hr-c6000_spi.h"
#include "user_interface/menuSystem.h"
#include "user_interface/uiUtilities.h"
#include "user_interface/uiLocalisation.h"
#include "interfaces/i2s.h"
#include "functions/aprsRx.h"
#include "functions/toneRxDecoders.h"
#include "functions/ticks.h"
#include "functions/pocsagRic.h"
#include "functions/fieldData.h"
#include "functions/sound.h"
#include "user_interface/uiTextEdit.h"

#if defined(HAS_APRS_RX_MENU) && defined(I2S_APRS_RX)

#define DEC_REDRAW_MS     1000U
#define DEC_CHARS         26     // 160 px / 6 px font
#define DEC_STATUS_Y      (MENU_HEADER_HEIGHT + 2)
#define DEC_LIST_Y        (DEC_STATUS_Y + FONT_SIZE_1_HEIGHT + 3)
#define DEC_FOOTER_H      10
#define DEC_STQC_BLOCK_H  ((2 * FONT_SIZE_1_HEIGHT) + 2)
#define DEC_STQC_BLOCKS   ((DISPLAY_SIZE_Y - DEC_FOOTER_H - DEC_LIST_Y) / DEC_STQC_BLOCK_H)

typedef enum
{
	DEC_VIEW_DTMF = 0,
	DEC_VIEW_CW,
	DEC_VIEW_STQC,
	DEC_VIEW_POCSAG,
	DEC_VIEW_MAX
} decView_t;

static decView_t decView = DEC_VIEW_DTMF;
static uint32_t decLastDraw;
static uint32_t decToneSerial;
static uint32_t decStqcSerial;
static uint32_t decPocsagSerial;
static uint32_t decPocsagFirst; // first page shown in the POCSAG view
static bool decPocsagDetail;    // key 5: the page in full (text, decoder, errors)
static bool decPocsagHex;       // key 6 in that view: the text as hex bytes (to see what a garbled page really holds)

static int16_t decChip(int16_t x, int16_t y, const char *text, themeItem_t colour)
{
	int16_t w = (int16_t)((strlen(text) * 6) + 4);

	displayThemeApply(colour, THEME_ITEM_BG);
	displayFillRect(x, (y - 1), w, (FONT_SIZE_1_HEIGHT + 1), false);
	displayPrintCore((x + 2), y, text, FONT_SIZE_1_BOLD, TEXT_ALIGN_LEFT, true);
	displayThemeResetToDefault();
	return w;
}

static void decFooter(const char *text, const char *chip, themeItem_t chipColour)
{
	int16_t y = (DISPLAY_SIZE_Y - DEC_FOOTER_H);

	displayThemeApply(THEME_ITEM_BG_HEADER_TEXT, THEME_ITEM_BG);
	displayFillRect(0, y, DISPLAY_SIZE_X, DEC_FOOTER_H, false);
	displayThemeApply(THEME_ITEM_FG_HEADER_TEXT, THEME_ITEM_BG_HEADER_TEXT);
	displayPrintCore(3, (y + 1), text, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
	if (chip)
	{
		decChip((DISPLAY_SIZE_X - 2 - (int16_t)((strlen(chip) * 6) + 4)), (y + 1), chip, chipColour);
	}
	displayThemeResetToDefault();
}

static void decAge(uint32_t ms, char *buf, size_t size)
{
	uint32_t s = (ms / 1000U);

	if (s < 60U)
	{
		snprintf(buf, size, "%us", (unsigned)s);
	}
	else if (s < 3600U)
	{
		snprintf(buf, size, "%um", (unsigned)(s / 60U));
	}
	else
	{
		snprintf(buf, size, "%uh", (unsigned)(s / 3600U));
	}
}

// Empty view: a heading and a hint (on a DMR channel: the radio must be on FM)
static void decHint(const char *line1, const char *line2)
{
	if (trxGetMode() != RADIO_MODE_ANALOG)
	{
		line1 = "FM only";
		line2 = "Switch to an FM channel";
	}

	displayThemeApply(((trxGetMode() != RADIO_MODE_ANALOG) ? THEME_ITEM_FG_RSSI_BAR_S9P : THEME_ITEM_FG_DEFAULT), THEME_ITEM_BG);
	displayPrintCentered((DEC_LIST_Y + 22), line1, FONT_SIZE_3);
	displayThemeApply(THEME_ITEM_FG_RX_FREQ, THEME_ITEM_BG);
	displayPrintCentered((DEC_LIST_Y + 44), line2, FONT_SIZE_1);
	displayThemeResetToDefault();
}

// --- DTMF / CW -------------------------------------------------------------------
static void decDrawToneText(bool cw)
{
	char text[APRS_RX_TONE_TEXT_LEN + 1];
	char line[24];
	uint32_t perLine = (DISPLAY_SIZE_X / 8); // FONT_SIZE_3: 8 px wide
	uint32_t lines = ((DISPLAY_SIZE_Y - DEC_LIST_Y - DEC_FOOTER_H - 2) / FONT_SIZE_3_HEIGHT);
	uint32_t len = aprsRxToneText(cw, text, sizeof(text), NULL);

	if (cw)
	{
		uint8_t wpm = cwRxGetWpm();

		if (wpm)
		{
			snprintf(line, sizeof(line), "%u WPM  %u Hz", (unsigned)wpm, (unsigned)cwRxGetToneHz());
		}
		else
		{
			snprintf(line, sizeof(line), "# VIEW  0 CLR  RED EXIT");
		}
		decFooter(line, (cwRxIsKeyed() ? "KEY" : NULL), THEME_ITEM_FG_RSSI_BAR);
	}
	else
	{
		decFooter("# VIEW  0 CLR  RED EXIT", NULL, THEME_ITEM_FG_DEFAULT);
	}

	if (len == 0)
	{
		decHint((cw ? "Waiting for CW" : "Waiting for DTMF"), "FM RX audio");
		return;
	}

	// Last 'lines' lines of text
	uint32_t maxChars = (perLine * lines);
	uint32_t start = ((len > maxChars) ? (len - maxChars) : 0);
	if (start)
	{
		start += ((perLine - ((len - start) % perLine)) % perLine); // keep line alignment stable
	}

	displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
	for (uint32_t l = 0; l < lines; l++)
	{
		uint32_t off = (start + (l * perLine));
		uint32_t n = 0;

		if (off >= len)
		{
			break;
		}
		while ((n < perLine) && ((off + n) < len))
		{
			line[n] = text[off + n];
			n++;
		}
		line[n] = 0;
		displayPrintAt(0, (DEC_LIST_Y + (l * FONT_SIZE_3_HEIGHT)), line, FONT_SIZE_3);
	}
	displayThemeResetToDefault();
}

// --- STQC: the last selcalls, newest first -----------------------------------------
static void decDrawStqc(void)
{
	char line[DEC_CHARS + 1];
	char age[8];
	uint32_t count = aprsRxStqcCount();
	uint32_t now = ticksGetMillis();

	decFooter("# VIEW  0 CLR  RED EXIT", NULL, THEME_ITEM_FG_DEFAULT);
	if (count == 0)
	{
		decHint("Waiting for STQC", "selcall, receive only");
		return;
	}

	for (uint32_t b = 0; (b < DEC_STQC_BLOCKS) && (b < count); b++)
	{
		const aprsRxStqcCall_t *call = aprsRxStqcGet(b);
		int16_t y = (DEC_LIST_Y + (b * DEC_STQC_BLOCK_H));
		char addr[STQC_MAX_SYMBOLS + 1];
		char cmd[STQC_MAX_SYMBOLS + 1];

		decAge((now - call->ms), age, sizeof(age));
		aprsRxStqcFormat(call, line, sizeof(line));
		displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
		displayPrintCore(4, y, line, FONT_SIZE_1_BOLD, TEXT_ALIGN_LEFT, false);
		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
		displayPrintCore(0, y, age, FONT_SIZE_1, TEXT_ALIGN_RIGHT, false);

		// the tones as sent (0..4, 4 = repeat), to compare with other decoders
		addr[0] = cmd[0] = 0;
		if (call->addrLen)
		{
			stqcValueToSymbolText(call->addr, call->addrLen, addr);
		}
		if (call->cmdLen)
		{
			stqcValueToSymbolText(call->cmd, call->cmdLen, cmd);
		}
		snprintf(line, sizeof(line), "%s%s%s", addr, ((addr[0] && cmd[0]) ? " " : ""), cmd);
		displayPrintCore(4, (y + FONT_SIZE_1_HEIGHT), line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		displayThemeResetToDefault();
	}
}

// --- POCSAG RIC list editor (Decoders > POCSAG): the own RICs and the filter mode, kept in the SPI flash
// (functions/fieldData.c). Default: every page is shown ("ALL"). The editor state lives in the CCM scratch.
#if defined(HAS_FIELD_TOOLS)
#define DEC_RIC_ROW_H     10

typedef enum
{
	DEC_RIC_PAGES = 0,   // the page list: 1 saves the RIC of the page, 2 filter mode, * the RIC list
	DEC_RIC_LIST,        // the saved RICs
	DEC_RIC_DIGITS,      // typing a new RIC
	DEC_RIC_NAME,        // name (new or rename)
	DEC_RIC_CONFIRM_DELETE
} decRicMode_t;

typedef struct
{
	uint8_t  mode;
	int8_t   sel;
	bool     renaming;
	uint32_t value;                           // the RIC typed
	char     digits[POCSAG_RIC_DIGITS + 1];
	char     name[POCSAG_RIC_NAME_LEN + 1];
} decRicUi_t;

_Static_assert(sizeof(decRicUi_t) <= FIELD_SCRATCH_SIZE, "RIC editor state too big");
_Static_assert((DEC_LIST_Y + (POCSAG_RIC_SLOTS * DEC_RIC_ROW_H)) <= (128 - DEC_FOOTER_H), "RIC list does not fit the screen");
#define decRic (*(decRicUi_t *)fieldToolsScratch)

static void decRicNotify(uiAlertKind_t kind, const char *text, bool ok)
{
	soundSetMelody(ok ? MELODY_ACK_BEEP : MELODY_ERROR_BEEP);
	uiNotificationShowKind(kind, NOTIFICATION_TYPE_MESSAGE, NOTIFICATION_ID_MESSAGE, 2000U, text, false);
	voicePromptsSayString(text);
}

static bool decRicTextEditing(void)
{
	return ((decView == DEC_VIEW_POCSAG) && (decRic.mode == DEC_RIC_NAME));
}

static void decRicDrawList(void)
{
	pocsagRicRecord_t list[POCSAG_RIC_SLOTS];
	char buf[DEC_CHARS + 1];
	bool selUsed;

	fieldPocsagRicLoad(list);
	selUsed = pocsagRicRecordValid(&list[decRic.sel]);

	for (int i = 0; i < POCSAG_RIC_SLOTS; i++)
	{
		int16_t y = (int16_t)(DEC_LIST_Y + (i * DEC_RIC_ROW_H));
		bool sel = (i == decRic.sel);
		themeItem_t text = (sel ? THEME_ITEM_BG : THEME_ITEM_FG_DEFAULT);
		themeItem_t muted = (sel ? THEME_ITEM_BG : THEME_ITEM_FG_DECORATION);

		if (sel)
		{
			displayThemeApply(THEME_ITEM_BG_MENU_ITEM_SELECTED, THEME_ITEM_BG);
			displayFillRect(0, y, DISPLAY_SIZE_X, (DEC_RIC_ROW_H - 1), false);
		}

		snprintf(buf, sizeof(buf), "%d", (i + 1));
		displayThemeApply(muted, (sel ? THEME_ITEM_BG_MENU_ITEM_SELECTED : THEME_ITEM_BG));
		displayPrintCore(2, (y + 1), buf, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);

		if (pocsagRicRecordValid(&list[i]))
		{
			snprintf(buf, sizeof(buf), "%u", (unsigned)list[i].ric);
			displayThemeApply(text, (sel ? THEME_ITEM_BG_MENU_ITEM_SELECTED : THEME_ITEM_BG));
			displayPrintCore(14, (y + 1), buf, FONT_SIZE_1_BOLD, TEXT_ALIGN_LEFT, false);
			pocsagRicName(&list[i], buf);
			displayPrintCore(68, (y + 1), buf, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		}
		else
		{
			displayThemeApply(muted, (sel ? THEME_ITEM_BG_MENU_ITEM_SELECTED : THEME_ITEM_BG));
			displayPrintCore(14, (y + 1), "-- empty", FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		}
		displayThemeResetToDefault();
	}

	if (decRic.mode == DEC_RIC_CONFIRM_DELETE)
	{
		snprintf(buf, sizeof(buf), "DELETE %d? GREEN = yes", (decRic.sel + 1));
		decFooter(buf, NULL, THEME_ITEM_FG_DEFAULT);
	}
	else
	{
		decFooter((selUsed ? "RGT NAME  0 DEL  RED BACK" : "GRN ADD RIC  RED BACK"), NULL, THEME_ITEM_FG_DEFAULT);
	}
}

static void decRicDrawDigits(void)
{
	char buf[DEC_CHARS + 1];

	displayThemeApply(THEME_ITEM_FG_RX_FREQ, THEME_ITEM_BG);
	displayPrintCentered((DEC_LIST_Y + 8), "NEW RIC", FONT_SIZE_1);
	displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
	snprintf(buf, sizeof(buf), "%s_", decRic.digits);
	displayPrintCentered((DEC_LIST_Y + 24), buf, FONT_SIZE_3);
	displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
	displayPrintCentered((DEC_LIST_Y + 54), "0 .. 2097151", FONT_SIZE_1);
	displayThemeResetToDefault();
	decFooter("GRN OK  LEFT DEL  RED BACK", NULL, THEME_ITEM_FG_DEFAULT);
}

// One key in the RIC editor. true: the key was used (the caller redraws), false: not for the editor.
static bool decRicKey(uiEvent_t *ev)
{
	pocsagRicRecord_t rec;
	char buf[DEC_CHARS + 1];

	switch (decRic.mode)
	{
		case DEC_RIC_PAGES:
		{
			if (BUTTONCHECK_DOWN(ev, BUTTON_SK2)) // SK2 + digit: quickkey
			{
				return false;
			}
			if (KEYCHECK_SHORTUP(ev->keys, KEY_1))
			{
				const aprsRxPocsag_t *p = aprsRxPocsagGet(decPocsagFirst);
				int existing = -1;

				if (p == NULL)
				{
					decRicNotify(UI_ALERT_WARNING, "No page yet", false);
					return true;
				}
				switch (fieldPocsagRicAdd(p->page.ric, NULL, &existing))
				{
					case -1:
						decRicNotify(UI_ALERT_WARNING, "All 8 RICs used\n* opens the list", false);
						break;
					case -2:
						decRicNotify(UI_ALERT_INFO, "Already saved", false);
						break;
					default:
						snprintf(buf, sizeof(buf), "Saved %u", (unsigned)p->page.ric);
						decRicNotify(UI_ALERT_INFO, buf, true);
						break;
				}
				return true;
			}
			if (KEYCHECK_SHORTUP(ev->keys, KEY_2))
			{
				if (fieldPocsagFilterGet() == POCSAG_FILTER_MINE)
				{
					fieldPocsagFilterSet(POCSAG_FILTER_ALL);
					decRicNotify(UI_ALERT_INFO, "Show ALL pages", true);
				}
				else
				{
					pocsagRicRecord_t list[POCSAG_RIC_SLOTS];

					fieldPocsagRicLoad(list);
					if (pocsagRicCount(list) == 0)
					{
						decRicNotify(UI_ALERT_WARNING, "Save a RIC first\n1 = this page", false);
					}
					else
					{
						fieldPocsagFilterSet(POCSAG_FILTER_MINE);
						decRicNotify(UI_ALERT_INFO, "Show MINE only", true);
					}
				}
				return true;
			}
			if (KEYCHECK_SHORTUP(ev->keys, KEY_STAR))
			{
				decRic.mode = DEC_RIC_LIST;
				decRic.sel = 0;
				voicePromptsSayString("RIC list");
				return true;
			}
			return false;
		}

		case DEC_RIC_LIST:
		{
			bool used = fieldPocsagRicGet(decRic.sel, &rec);

			if (KEYCHECK_SHORTUP(ev->keys, KEY_RED))
			{
				decRic.mode = DEC_RIC_PAGES;
			}
			else if (KEYCHECK_PRESS(ev->keys, KEY_DOWN))
			{
				decRic.sel = (int8_t)((decRic.sel + 1) % POCSAG_RIC_SLOTS);
			}
			else if (KEYCHECK_PRESS(ev->keys, KEY_UP))
			{
				decRic.sel = (int8_t)((decRic.sel + POCSAG_RIC_SLOTS - 1) % POCSAG_RIC_SLOTS);
			}
			else if (KEYCHECK_SHORTUP(ev->keys, KEY_GREEN) || KEYCHECK_SHORTUP(ev->keys, KEY_HASH))
			{
				if (used == false)
				{
					decRic.digits[0] = 0;
					decRic.mode = DEC_RIC_DIGITS;
				}
				else
				{
					soundSetMelody(MELODY_ERROR_BEEP);
				}
			}
			else if (KEYCHECK_SHORTUP(ev->keys, KEY_RIGHT))
			{
				if (used)
				{
					pocsagRicName(&rec, decRic.name);
					decRic.renaming = true;
					decRic.value = rec.ric;
					uiTextEditStart(decRic.name, POCSAG_RIC_NAME_LEN, true);
					decRic.mode = DEC_RIC_NAME;
				}
				else
				{
					soundSetMelody(MELODY_ERROR_BEEP);
				}
			}
			else if (KEYCHECK_SHORTUP(ev->keys, KEY_0))
			{
				if (used)
				{
					decRic.mode = DEC_RIC_CONFIRM_DELETE;
				}
				else
				{
					soundSetMelody(MELODY_ERROR_BEEP);
				}
			}
			return true; // GREEN / RED never leave the screen from the list
		}

		case DEC_RIC_CONFIRM_DELETE:
		{
			// decided on the key release (the press of GREEN would cancel); anything else cancels
			if (ev->keys.event & KEY_MOD_UP)
			{
				if (KEYCHECK_SHORTUP(ev->keys, KEY_GREEN))
				{
					fieldPocsagRicSet(decRic.sel, NULL);
					soundSetMelody(MELODY_ACK_BEEP);
					if (fieldPocsagFilterGet() == POCSAG_FILTER_MINE)
					{
						pocsagRicRecord_t list[POCSAG_RIC_SLOTS];

						fieldPocsagRicLoad(list);
						if (pocsagRicCount(list) == 0)
						{
							fieldPocsagFilterSet(POCSAG_FILTER_ALL); // nothing left to filter for
						}
					}
				}
				decRic.mode = DEC_RIC_LIST;
			}
			return true;
		}

		case DEC_RIC_DIGITS:
		{
			if (KEYCHECK_SHORTUP(ev->keys, KEY_RED))
			{
				decRic.mode = DEC_RIC_LIST;
			}
			else if (KEYCHECK_SHORTUP_NUMBER(ev->keys))
			{
				if (pocsagRicEntryAppend(decRic.digits, sizeof(decRic.digits), (char)ev->keys.key) == false)
				{
					soundSetMelody(MELODY_ERROR_BEEP);
				}
			}
			else if (KEYCHECK_SHORTUP(ev->keys, KEY_LEFT))
			{
				size_t len = strlen(decRic.digits);

				if (len > 0)
				{
					decRic.digits[len - 1U] = 0;
				}
			}
			else if (KEYCHECK_SHORTUP(ev->keys, KEY_GREEN))
			{
				pocsagRicRecord_t list[POCSAG_RIC_SLOTS];

				fieldPocsagRicLoad(list);
				if (pocsagRicEntryValue(decRic.digits, &decRic.value) == false)
				{
					soundSetMelody(MELODY_ERROR_BEEP);
				}
				else if (pocsagRicMatch(list, decRic.value) >= 0)
				{
					decRicNotify(UI_ALERT_WARNING, "Already saved", false);
				}
				else
				{
					decRic.name[0] = 0;
					decRic.renaming = false;
					uiTextEditStart(decRic.name, POCSAG_RIC_NAME_LEN, true);
					decRic.mode = DEC_RIC_NAME;
				}
			}
			return true;
		}

		case DEC_RIC_NAME:
		{
			textEditResult_t r = uiTextEditHandleEvent(ev);

			if ((r == TEXT_EDIT_DONE) || (r == TEXT_EDIT_CANCEL))
			{
				if (r == TEXT_EDIT_DONE)
				{
					pocsagRicRecordMake(&rec, decRic.value, decRic.name);
					fieldPocsagRicSet(decRic.sel, &rec); // a new RIC (empty slot) or the new name of the selected one
					soundSetMelody(MELODY_ACK_BEEP);
				}
				uiTextEditStop();
				decRic.mode = DEC_RIC_LIST;
			}
			return true;
		}

		default:
			decRic.mode = DEC_RIC_PAGES;
			return false;
	}
}
#endif

// --- POCSAG debug view (key 3 in the POCSAG view): what the decoders see, to find out why a signal that can be
// heard does not decode. Page 1: numbers per decoder, page 2: the raw audio as a small oscilloscope.
#define DEC_DBG_REDRAW_MS   250U
#define DEC_SCOPE_H         60
#define DEC_SCOPE1_H        40   // the scope page: shorter, the bits read by the channels go below the curve

static bool decDbgOn;
static uint8_t decDbgPage;       // 0 numbers, 1 scope, 2 zero crossing histogram, 3 sliced bits, 4 raw samples (hex)
static uint8_t decRawPart;       // page 4: 0 = samples 0..95, 1 = 96..159
static uint8_t decRawCaught;     // page 4: the window of the frozen capture (decRawWindow only changes the NEXT capture)
static uint8_t decRawWindow;     // page 4: the window the scope freezes at: 0..3 = 11, 21, 31, 41 bits after the preamble
static bool decBitLive;          // page 3: the running bits instead of the end of the last preamble
static bool decDbgArmed;         // scope waits for the receive level
static int16_t decDbgRssiTrig = -110; // dBm that starts the capture
static uint32_t decDbgLastSamples;
static uint32_t decDbgLastMs;
static uint32_t decDbgRate;      // measured samples per second

// The HR-C6000 audio filter (register 0x04/0x34, 0x3C normally) turns the data into slow, rounded pulses.
// With 0x00 the bit edges come through as sharp pulses and the decoder can integrate them (field test).
// Active while the POCSAG view is shown; key 1 in the debug view switches back for comparison.
#define DEC_HR_FILTER_NORMAL 0x3CU
#define DEC_HR_FILTER_OPEN   0x00U
static bool decHrOpen;               // register currently 0x00
static bool decHrWanted = true;      // key 1 in the debug view

static void decHrFilterSet(bool open)
{
	if (open != decHrOpen)
	{
		SPI0WritePageRegByte(0x04, 0x34, open ? DEC_HR_FILTER_OPEN : DEC_HR_FILTER_NORMAL);
		decHrOpen = open;
	}
}

static void decDrawPocsagDebug(void)
{
	pocsagRxDebug_t d;
	char line[DEC_CHARS + 8];
	uint32_t now = ticksGetMillis();
	int16_t y = DEC_LIST_Y;

	pocsagRxGetDebug(&d);
	if ((decDbgLastMs == 0U) || ((now - decDbgLastMs) >= 1000U))
	{
		if (decDbgLastMs != 0U)
		{
			decDbgRate = (uint32_t)(((uint64_t)(d.samples - decDbgLastSamples) * 1000U) / (now - decDbgLastMs));
		}
		decDbgLastSamples = d.samples;
		decDbgLastMs = (now ? now : 1U);
	}

	// the same line on both pages: the sample rate the decoders really get (8000 expected), level, DC offset
	snprintf(line, sizeof(line), "fs%u pk%u av%u dc%d", (unsigned)decDbgRate, (unsigned)d.peak, (unsigned)d.avg, (int)d.mean);
	displayThemeApply(THEME_ITEM_FG_RX_FREQ, THEME_ITEM_BG);
	displayPrintCore(2, y, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
	y += (FONT_SIZE_1_HEIGHT + 2);

	if (decDbgPage == 0U)
	{
		uint32_t batches = 0U, bad = 0U;

		for (uint32_t i = 0U; i < POCSAG_RX_CHANNELS; i++)
		{
			const pocsagRxChannelDebug_t *c = &d.ch[i];

			batches += c->batches;
			bad += c->badCodewords;
			// baud + variant, amplitude, edges per window, closest sync word (0 = found), '*' while locked
			snprintf(line, sizeof(line), "%u%c a%u e%u s%u%s", (unsigned)c->baud, c->variant, (unsigned)c->amp, (unsigned)c->edges,
					(unsigned)c->syncDist, (c->locked ? " LOCK" : ""));
			displayThemeApply((c->locked ? THEME_ITEM_FG_RSSI_BAR : ((c->syncDist <= 6U) ? THEME_ITEM_FG_RX_FREQ : THEME_ITEM_FG_DEFAULT)), THEME_ITEM_BG);
			displayPrintCore(2, y, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
			y += FONT_SIZE_1_HEIGHT;
		}
		snprintf(line, sizeof(line), "bat %u bad %u dup %u rej %u", (unsigned)batches, (unsigned)bad, (unsigned)d.duplicates, (unsigned)d.rejected);
		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
		displayPrintCore(2, (y + 1), line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		y += (FONT_SIZE_1_HEIGHT + 1);
		// FLEX sync patterns heard on the 1600 baud channels (recognised only, not decoded), with the mode code
		snprintf(line, sizeof(line), "FLEX %u A%04X hr:%u", (unsigned)d.flexHits, (unsigned)d.flexCode, (decHrOpen ? 1U : 0U));
		displayThemeApply(((d.flexHits > 0U) ? THEME_ITEM_FG_RSSI_BAR : THEME_ITEM_FG_DECORATION), THEME_ITEM_BG);
		displayPrintCore(2, (y + 1), line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		decFooter("1=filter 3=page 0=arm", NULL, THEME_ITEM_FG_DEFAULT);
	}
	else if (decDbgPage == 1U)
	{
		int16_t mid = (int16_t)(y + 2 + (DEC_SCOPE1_H / 2));
		int32_t range = 4; // autoscale to the largest sample in the window (1 unit = 192 raw)

		if (decDbgArmed && (trxGetRSSIdBm(RADIO_DEVICE_PRIMARY) > decDbgRssiTrig))
		{
			pocsagRxScopeFreeze(true); // a signal is there: keep this window
			decDbgArmed = false;
			pocsagRxIntervalGate(false);
		}

		for (uint32_t i = 0U; i < POCSAG_RX_SCOPE_LEN; i++)
		{
			int32_t v = pocsagRxScopeSample(i);

			if (v < 0)
			{
				v = -v;
			}
			if (v > range)
			{
				range = v;
			}
		}
		int16_t prevY = mid;


		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
		displayDrawFastHLine(0, mid, DISPLAY_SIZE_X, true);
		displayThemeApply(THEME_ITEM_FG_RSSI_BAR, THEME_ITEM_BG);
		for (uint32_t i = 0U; i < POCSAG_RX_SCOPE_LEN; i++)
		{
			int16_t sy = (int16_t)(mid - (int16_t)(((int32_t)pocsagRxScopeSample(i) * ((DEC_SCOPE1_H / 2) - 1)) / range));

			if (i > 0U)
			{
				displayDrawLine((int16_t)(i - 1U), prevY, (int16_t)i, sy, true);
			}
			prevY = sy;
		}
		// 20 ms window: one tick per 2.5 ms
		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
		for (uint32_t t = 0U; t <= 8U; t++)
		{
			displayDrawFastVLine((int16_t)(t * 20U), (int16_t)(mid + (DEC_SCOPE1_H / 2)), 3, true);
		}
		displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
		{
			uint8_t st = pocsagRxScopeState();

			// state, full scale of the window in raw units, receive level that starts the capture
			snprintf(line, sizeof(line), "%s +-%d >%ddBm", ((st == POCSAG_SCOPE_FROZEN) ? "CAUGHT" : (decDbgArmed ? "WAIT" : "LIVE")), (int)(range * 192), (int)decDbgRssiTrig);
			displayPrintCore(2, (int16_t)(mid + (DEC_SCOPE1_H / 2) + 4 + (POCSAG_RX_CHANNELS * FONT_SIZE_1_HEIGHT)), line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		}
		// how each channel (G, H, I from the top) read the sections of the curve: one digit per bit, at the middle of the bit
		for (uint32_t n = 0U; n < POCSAG_RX_CHANNELS; n++)
		{
			int16_t ry = (int16_t)(mid + (DEC_SCOPE1_H / 2) + 3 + (int16_t)(n * FONT_SIZE_1_HEIGHT));
			uint8_t age;
			bool bit;

			displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
			snprintf(line, sizeof(line), "%c", d.ch[n].variant);
			displayPrintCore(0, ry, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
			displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
			for (uint32_t k = 0U; pocsagRxBitLog(n, k, &age, &bit); k++)
			{
				int16_t bx = (int16_t)((POCSAG_RX_SCOPE_LEN - 1U) - (uint32_t)age - 3U);

				if ((age < POCSAG_RX_SCOPE_LEN) && (bx >= 8))
				{
					snprintf(line, sizeof(line), "%c", (bit ? '1' : '0'));
					displayPrintCore(bx, ry, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
				}
			}
		}
		decFooter("0 TRIG UP/DN LEVEL 3 NUM", NULL, THEME_ITEM_FG_DEFAULT);
	}
	else if (decDbgPage == 2U)
	{
		// zero crossing distances: where the bars stand tells the bit length (1200 baud: 7, 512 baud: 16, 2400 baud: 3)
		int16_t base = (int16_t)(y + 2 + DEC_SCOPE_H);
		int16_t barH = (int16_t)(DEC_SCOPE_H - 4);
		bool gate = (trxGetRSSIdBm(RADIO_DEVICE_PRIMARY) > decDbgRssiTrig);
		uint32_t top = 1U;

		pocsagRxIntervalGate(gate);
		for (uint32_t b = 2U; b < POCSAG_RX_IV_BINS; b++)
		{
			if (pocsagRxIntervalBin(b) > top)
			{
				top = pocsagRxIntervalBin(b);
			}
		}
		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
		displayDrawFastHLine(0, base, DISPLAY_SIZE_X, true);
		displayThemeApply(THEME_ITEM_FG_RSSI_BAR, THEME_ITEM_BG);
		for (uint32_t b = 2U; b < POCSAG_RX_IV_BINS; b++)
		{
			int16_t h = (int16_t)(((uint32_t)pocsagRxIntervalBin(b) * (uint32_t)barH) / top);

			if ((h < 1) && (pocsagRxIntervalBin(b) > 0U))
			{
				h = 1;
			}
			if (h > 0)
			{
				displayFillRect((int16_t)(b * 3U), (int16_t)(base - h), 2, h, false);
			}
		}
		// marks under the axis: 2400 baud (bin 3), 1200 baud (7), 512 baud (16), every 8 bins a long mark
		displayThemeApply(THEME_ITEM_FG_RX_FREQ, THEME_ITEM_BG);
		displayDrawFastVLine((int16_t)(3 * 3), (int16_t)(base + 1), 3, true);
		displayDrawFastVLine((int16_t)(7 * 3), (int16_t)(base + 1), 3, true);
		displayDrawFastVLine((int16_t)(16 * 3), (int16_t)(base + 1), 3, true);
		displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
		{
			unsigned est = (unsigned)pocsagRxIntervalEstimate();

			// estimated baud rate, receive level that opens the counting, counting now
			if (est > 0U)
			{
				snprintf(line, sizeof(line), "%ubd >%ddBm %s", est, (int)decDbgRssiTrig, (gate ? "ON" : "off"));
			}
			else
			{
				snprintf(line, sizeof(line), "? >%ddBm %s", (int)decDbgRssiTrig, (gate ? "ON" : "off"));
			}
			displayPrintCore(2, (int16_t)(base + 5), line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		}
		decFooter("0 CLEAR UP/DN LEVEL 3 NUM", NULL, THEME_ITEM_FG_DEFAULT);
	}
	else if (decDbgPage == 4U)
	{
		// the frozen scope window as raw numbers (signed bytes, raw / 192, two hex digits each, 12 per line)
		uint32_t first = (decRawPart == 0U) ? 0U : 96U;
		uint32_t last = (decRawPart == 0U) ? 96U : POCSAG_RX_SCOPE_LEN;

		for (uint32_t i = first; i < last; i += 12U)
		{
			uint32_t n = 0U;

			for (uint32_t k = 0U; (k < 12U) && ((i + k) < last); k++)
			{
				snprintf(&line[n], 3U, "%02X", (unsigned)(uint8_t)pocsagRxScopeSample(i + k));
				n += 2U;
			}
			line[n] = '\0';
			displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
			displayPrintCore(2, y, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
			y += FONT_SIZE_1_HEIGHT;
		}
		if (pocsagRxScopeState() == POCSAG_SCOPE_FROZEN)
		{
			snprintf(line, sizeof(line), "CAUGHT W%u %s NEXT W%u", (unsigned)(decRawCaught), ((decRawPart == 0U) ? "0-95" : "96-159"), (unsigned)(decRawWindow));
		}
		else
		{
			decRawCaught = decRawWindow;
			snprintf(line, sizeof(line), "WAIT W%u %s", (unsigned)(decRawWindow), ((decRawPart == 0U) ? "0-95" : "96-159"));
		}
		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
		displayPrintCore(2, (y + 1), line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		decFooter("0 FREE 1 PART 2 WIN 3 NUM", NULL, THEME_ITEM_FG_DEFAULT);
	}
	else
	{
		// All channels: the 44 bits (two lines of 22) up to 40 bits after the end of the last preamble, so the
		// sync word 0111 1100 1101 0010 0001 0101 1101 1000 and the start of the first code word should be readable.
		// Key 0: the running bits instead.
		uint8_t taken = 0U;

		for (uint32_t i = 0U; i < POCSAG_RX_CHANNELS; i++)
		{
			uint32_t lo, hi;
			uint64_t v;
			char bits[2][24];

			if (decBitLive)
			{
				pocsagRxBits(i, &lo, &hi);
			}
			else
			{
				taken = pocsagRxPreambleSnapshot(i, &lo, &hi);
			}
			v = ((uint64_t)hi << 32) | lo;
			for (uint32_t k = 0U; k < 44U; k++)
			{
				bits[k / 22U][k % 22U] = (char)('0' + (int)((v >> (43U - k)) & 1U));
			}
			bits[0][22] = 0;
			bits[1][22] = 0;
			displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
			for (uint32_t r = 0U; r < 2U; r++)
			{
				snprintf(line, sizeof(line), "%c %s", ((r == 0U) ? d.ch[i].variant : ' '), bits[r]);
				displayPrintCore(2, y, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
				y += FONT_SIZE_1_HEIGHT;
			}
		}
		if (decBitLive)
		{
			snprintf(line, sizeof(line), "LIVE");
		}
		else
		{
			snprintf(line, sizeof(line), "END OF PREAMBLE n=%u", (unsigned)taken);
		}
		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
		displayPrintCore(2, (y + 1), line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		decFooter("0 LIVE/PRE 3 NUM", NULL, THEME_ITEM_FG_DEFAULT);
	}
	displayThemeResetToDefault();
}

// Keys of the debug view. true: used.
static bool decDbgKey(uiEvent_t *ev)
{
	if (BUTTONCHECK_DOWN(ev, BUTTON_SK2))
	{
		return false; // SK2 + digit: quickkey
	}

	if (decDbgOn == false)
	{
#if defined(HAS_FIELD_TOOLS)
		if (decRic.mode != DEC_RIC_PAGES)
		{
			return false; // the RIC editor is open
		}
#endif
		if (KEYCHECK_SHORTUP(ev->keys, KEY_3))
		{
			decDbgOn = true;
			decDbgPage = 0U;
			pocsagRxScopeFreeze(false);
			decDbgArmed = false;
			pocsagRxIntervalGate(false);
			decDbgLastMs = 0U;
			return true;
		}
		return false;
	}

	if (KEYCHECK_SHORTUP(ev->keys, KEY_3))
	{
		decDbgPage = (uint8_t)((decDbgPage + 1U) % 5U); // numbers -> scope -> crossing histogram -> bits
		decBitLive = false;
		pocsagRxScopeFreeze(false);
		decDbgArmed = false;
		pocsagRxIntervalGate(false);
		return true;
	}
	if (decDbgPage == 4U)
	{
		if (KEYCHECK_SHORTUP(ev->keys, KEY_1))
		{
			decRawPart ^= 1U;
			return true;
		}
		if (KEYCHECK_SHORTUP(ev->keys, KEY_2))
		{
			decRawWindow = (uint8_t)((decRawWindow + 1U) % 4U); // takes effect for the next capture, the frozen one stays
			return true;
		}
		if (KEYCHECK_SHORTUP(ev->keys, KEY_0))
		{
			pocsagRxScopeFreeze(false);
			return true;
		}
	}
	if ((decDbgPage == 3U) && KEYCHECK_SHORTUP(ev->keys, KEY_0))
	{
		decBitLive = !decBitLive;
		return true;
	}
	if ((decDbgPage == 2U) && KEYCHECK_SHORTUP(ev->keys, KEY_0))
	{
		pocsagRxIntervalReset();
		return true;
	}
	if (KEYCHECK_SHORTUP(ev->keys, KEY_1))
	{
		decHrWanted = !decHrWanted; // test: audio filter open / normal
		return true;
	}
	if (KEYCHECK_SHORTUP(ev->keys, KEY_0))
	{
		// live -> armed (freezes when the receive level is high enough) -> back to live
		if ((decDbgArmed == false) && (pocsagRxScopeState() == POCSAG_SCOPE_LIVE))
		{
			decDbgArmed = true;
		}
		else
		{
			decDbgArmed = false;
			pocsagRxIntervalGate(false);
			pocsagRxScopeFreeze(false);
		}
		return true;
	}
	if ((decDbgPage != 0U) && (KEYCHECK_PRESS(ev->keys, KEY_UP) || KEYCHECK_PRESS(ev->keys, KEY_DOWN)))
	{
		decDbgRssiTrig = (int16_t)(decDbgRssiTrig + (KEYCHECK_PRESS(ev->keys, KEY_UP) ? 5 : -5));
		if (decDbgRssiTrig > -60)
		{
			decDbgRssiTrig = -60;
		}
		else if (decDbgRssiTrig < -140)
		{
			decDbgRssiTrig = -140;
		}
		return true;
	}
	if (KEYCHECK_SHORTUP(ev->keys, KEY_RED) || KEYCHECK_SHORTUP(ev->keys, KEY_GREEN))
	{
		decDbgOn = false;
		pocsagRxScopeFreeze(false);
		decDbgArmed = false;
		pocsagRxIntervalGate(false);
		return true;
	}
	return false;
}

// --- POCSAG: the last pages, newest first (a block is RIC / function / baud / age and 2 lines of text) ---
#define DEC_POCSAG_BLOCK_H  ((3 * FONT_SIZE_1_HEIGHT) + 2)
#define DEC_POCSAG_BLOCKS   ((DISPLAY_SIZE_Y - DEC_FOOTER_H - DEC_LIST_Y) / DEC_POCSAG_BLOCK_H)

// One page in full: the list shows two lines of text, this shows all that was kept
static void decDrawPocsagDetail(const aprsRxPocsag_t *p, uint32_t now)
{
	char line[DEC_CHARS + 1];
	char age[8];
	const char *text = p->page.text;
	size_t len = strlen(text);
	int16_t y = DEC_LIST_Y;

	decAge((now - p->ms), age, sizeof(age));
	snprintf(line, sizeof(line), "%u F%u %u %c", (unsigned)p->page.ric, (unsigned)p->page.function, (unsigned)p->page.baud, p->page.variant);
	displayThemeApply(((p->ownSlot >= 0) ? THEME_ITEM_FG_RSSI_BAR : THEME_ITEM_FG_DEFAULT), THEME_ITEM_BG);
	displayPrintCore(4, y, line, FONT_SIZE_1_BOLD, TEXT_ALIGN_LEFT, false);
	displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
	displayPrintCore(0, y, age, FONT_SIZE_1, TEXT_ALIGN_RIGHT, false);
	y += FONT_SIZE_1_HEIGHT;
	snprintf(line, sizeof(line), "%s%s fix %u bad %u%s%s", (p->page.numeric ? "NUM" : "TXT"), (p->page.inverted ? " INV" : ""),
			(unsigned)p->page.corrected, (unsigned)p->page.damaged, (p->page.truncated ? " CUT" : ""), ((p->ownSlot >= 0) ? p->ownName : ""));
	displayPrintCore(4, y, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
	y += (FONT_SIZE_1_HEIGHT + 2);
	if (len == 0U)
	{
		displayPrintCore(4, y, "(tone only)", FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		displayThemeResetToDefault();
		return;
	}
	displayThemeApply(THEME_ITEM_FG_RX_FREQ, THEME_ITEM_BG);
	if (decPocsagHex)
	{
		// the 7 bit values of the text, 13 per line
		for (size_t off = 0U; (off < len) && ((y + FONT_SIZE_1_HEIGHT) <= (DISPLAY_SIZE_Y - DEC_FOOTER_H)); off += (DEC_CHARS / 2U))
		{
			size_t n = 0U;

			for (size_t k = off; (k < len) && (k < (off + (DEC_CHARS / 2U))); k++)
			{
				n += (size_t)snprintf(&line[n], 3U, "%02X", (unsigned)(uint8_t)text[k]);
			}
			displayPrintCore(0, y, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
			y += FONT_SIZE_1_HEIGHT;
		}
		displayThemeResetToDefault();
		return;
	}
	for (size_t off = 0U; (off < len) && ((y + FONT_SIZE_1_HEIGHT) <= (DISPLAY_SIZE_Y - DEC_FOOTER_H)); off += DEC_CHARS)
	{
		size_t cut = (len - off);

		if (cut > DEC_CHARS)
		{
			cut = DEC_CHARS;
		}
		memcpy(line, &text[off], cut);
		line[cut] = 0;
		displayPrintCore(0, y, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		y += FONT_SIZE_1_HEIGHT;
	}
	displayThemeResetToDefault();
}

static void decDrawPocsag(void)
{
	char line[DEC_CHARS + 1];
	char age[8];
	uint32_t count = aprsRxPocsagCount();
	uint32_t now = ticksGetMillis();
	uint16_t baud = aprsRxPocsagLockedBaud();

	if (decDbgOn)
	{
		decDrawPocsagDebug();
		return;
	}

#if defined(HAS_FIELD_TOOLS)
	if (decRic.mode != DEC_RIC_PAGES)
	{
		if (decRic.mode == DEC_RIC_DIGITS)
		{
			decRicDrawDigits();
		}
		else
		{
			decRicDrawList();
		}
		return;
	}
	bool mineOnly = (fieldPocsagFilterGet() == POCSAG_FILTER_MINE);

	decFooter("1ADD 2MODE *LIST 3DBG", (mineOnly ? "MINE" : "ALL"), (mineOnly ? THEME_ITEM_FG_RSSI_BAR_S9P : THEME_ITEM_FG_RSSI_BAR));
#else
	bool mineOnly = false;

	decFooter("UP/DN  # VIEW  0 CLR  3DBG", NULL, THEME_ITEM_FG_DEFAULT);
#endif
	if (decPocsagFirst >= count)
	{
		decPocsagFirst = ((count > 0U) ? (count - 1U) : 0U);
	}

	if (baud)
	{
		snprintf(line, sizeof(line), "%u", (unsigned)baud); // locked on a POCSAG signal, between the level bar and the dBm value
		decChip(((DISPLAY_SIZE_X / 2) - 2), (MENU_HEADER_HEIGHT + 2), line, THEME_ITEM_FG_RSSI_BAR);
	}

	if (count == 0)
	{
		decHint("Waiting for POCSAG", (mineOnly ? "own RICs only (2 = all)" : "512 / 1200 / 2400 baud"));
		return;
	}

	if (decPocsagDetail)
	{
		decFooter("UP/DN PAGE 5 BACK 6 HEX", NULL, THEME_ITEM_FG_DEFAULT);
		decDrawPocsagDetail(aprsRxPocsagGet(decPocsagFirst), now);
		return;
	}

	for (uint32_t b = 0; (b < DEC_POCSAG_BLOCKS) && ((decPocsagFirst + b) < count); b++)
	{
		const aprsRxPocsag_t *p = aprsRxPocsagGet(decPocsagFirst + b);
		int16_t y = (DEC_LIST_Y + (b * DEC_POCSAG_BLOCK_H));
		const char *text = p->page.text;
		size_t len = strlen(text);
		size_t cut;

		decAge((now - p->ms), age, sizeof(age));
		if (p->ownSlot >= 0)
		{
			// a saved RIC: '*' and its name first (shape, not only colour)
			snprintf(line, sizeof(line), "*%s %u F%u %c c%u d%u", p->ownName, (unsigned)p->page.ric, (unsigned)p->page.function,
					p->page.variant, (unsigned)p->page.corrected, (unsigned)p->page.damaged);
		}
		else
		{
			// decoder variant, corrected (c) and damaged (d) code words
			snprintf(line, sizeof(line), "%u F%u %u %c c%u d%u", (unsigned)p->page.ric, (unsigned)p->page.function, (unsigned)p->page.baud,
					p->page.variant, (unsigned)p->page.corrected, (unsigned)p->page.damaged);
		}
		displayThemeApply(((p->ownSlot >= 0) ? THEME_ITEM_FG_RSSI_BAR : THEME_ITEM_FG_DEFAULT), THEME_ITEM_BG);
		displayPrintCore(4, y, line, FONT_SIZE_1_BOLD, TEXT_ALIGN_LEFT, false);
		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
		displayPrintCore(0, y, age, FONT_SIZE_1, TEXT_ALIGN_RIGHT, false);

		if (len == 0U)
		{
			displayPrintCore(4, (y + FONT_SIZE_1_HEIGHT), "(tone only)", FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		}
		else
		{
			// two lines of text, "..." when there is more
			displayThemeApply(THEME_ITEM_FG_RX_FREQ, THEME_ITEM_BG);
			for (uint32_t l = 0; l < 2U; l++)
			{
				size_t off = (l * DEC_CHARS);

				if (off >= len)
				{
					break;
				}
				cut = (len - off);
				if (cut > DEC_CHARS)
				{
					cut = DEC_CHARS;
				}
				memcpy(line, &text[off], cut);
				line[cut] = 0;
				if ((l == 1U) && (len > (2U * DEC_CHARS)))
				{
					line[DEC_CHARS - 3U] = '.';
					line[DEC_CHARS - 2U] = '.';
					line[DEC_CHARS - 1U] = '.';
				}
				displayPrintCore(0, (y + ((l + 1U) * FONT_SIZE_1_HEIGHT)), line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
			}
		}
		displayThemeResetToDefault();
	}
}

static void decDraw(void)
{
	static const char *titles[] = { "DTMF decoder", "CW decoder", "STQC selcall", "POCSAG pager" };
	char line[DEC_CHARS + 1];
	aprsRxStatus_t st;
	int16_t sy = DEC_STATUS_Y;
	int16_t x = 2;

#if defined(HAS_FIELD_TOOLS)
	if (decRicTextEditing())
	{
		// name of a RIC: the whole screen is the text editor
		snprintf(line, sizeof(line), "RIC %u", (unsigned)decRic.value);
		displayClearBuf();
		uiTextEditDraw("RIC NAME", line);
		displayRender();
		return;
	}
#endif

	aprsRxGetStatus(&st);

	displayClearBuf();
	menuDisplayTitle(titles[decView]);

	// Status strip: state chip, audio level, dBm
	displayThemeApply(THEME_ITEM_BG_HEADER_TEXT, THEME_ITEM_BG);
	displayFillRect(0, MENU_HEADER_HEIGHT, DISPLAY_SIZE_X, (DEC_LIST_Y - 2 - MENU_HEADER_HEIGHT), false);

	if (st.state == APRS_RX_STATE_LISTENING)
	{
		x += decChip(x, sy, "RX", THEME_ITEM_FG_RSSI_BAR) + 4;
		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG_HEADER_TEXT);
		displayDrawRect(x, (sy + 1), 42, 6, true);
		displayThemeApply(THEME_ITEM_FG_RSSI_BAR, THEME_ITEM_BG_HEADER_TEXT);
		displayFillRect((x + 1), (sy + 2), (int16_t)((st.levelPercent * 40U) / 100U), 4, false);
	}
	else
	{
		decChip(x, sy, ((trxGetMode() != RADIO_MODE_ANALOG) ? "FM ONLY" : "PAUSE"), THEME_ITEM_FG_RSSI_BAR_S9P);
	}

	snprintf(line, sizeof(line), "%ddBm", trxGetRSSIdBm(RADIO_DEVICE_PRIMARY));
	displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG_HEADER_TEXT);
	displayPrintCore((DISPLAY_SIZE_X - 2 - (int16_t)(strlen(line) * 6)), sy, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);

	displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
	displayDrawFastHLine(0, (DEC_LIST_Y - 2), DISPLAY_SIZE_X, true);

	// view position in the title bar
	snprintf(line, sizeof(line), "%d/%d", (int)(decView + 1), (int)DEC_VIEW_MAX);
	displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG_MENU_NAME);
	displayPrintCore((DISPLAY_SIZE_X - 3 - (int16_t)(strlen(line) * 6)), 4, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
	displayThemeResetToDefault();

	switch (decView)
	{
		case DEC_VIEW_CW:
			decDrawToneText(true);
			break;
		case DEC_VIEW_STQC:
			decDrawStqc();
			break;
		case DEC_VIEW_POCSAG:
			decDrawPocsag();
			break;
		default:
			decDrawToneText(false);
			break;
	}

	displayRender();
}

static void decUpdate(uint32_t now)
{
	char tmp[2];
	uint32_t serial;

	if (decView == DEC_VIEW_STQC)
	{
		serial = aprsRxStqcSerial();
		if (serial != decStqcSerial)
		{
			decStqcSerial = serial;
			decLastDraw = 0;
		}
	}
	else if (decView == DEC_VIEW_POCSAG)
	{
		serial = aprsRxPocsagSerial();
		if (serial != decPocsagSerial)
		{
			decPocsagSerial = serial;
			decPocsagFirst = 0U; // show the new page
			decLastDraw = 0;
		}
	}
	else
	{
		aprsRxToneText((decView == DEC_VIEW_CW), tmp, sizeof(tmp), &serial);
		if (serial != decToneSerial)
		{
			decToneSerial = serial;
			decLastDraw = 0;
		}
	}

	decHrFilterSet((decView == DEC_VIEW_POCSAG) && decHrWanted && (trxGetMode() == RADIO_MODE_ANALOG));
	pocsagRxScopeAutoPreamble((decView == DEC_VIEW_POCSAG) && decDbgOn && ((decDbgPage == 1U) || (decDbgPage == 4U)));
	pocsagRxScopeFreezeAfter((decDbgPage == 4U) ? (uint8_t)(11U + (10U * decRawWindow)) : 11U);

	if ((decLastDraw == 0) || ((now - decLastDraw) >= ((decDbgOn && (decView == DEC_VIEW_POCSAG)) ? DEC_DBG_REDRAW_MS : DEC_REDRAW_MS)))
	{
		decLastDraw = (now ? now : 1);
		decDraw();
	}
}

// --- Voice prompts, on entry, '#' and SK1 only: a prompt pauses the decoders (the audio
// path), so new text is not said while it is received. Spelled where there is no recording.
// Not on entry after a transmission: it would talk after every over, when the other station answers.
#define DEC_VOICE_CHARS   60U // the end of the decoded text

static void decAnnounce(bool header, bool onEntry)
{
	static const char *titles[] = { "DTMF", "CW", "STQC", "POCSAG" };
	uint32_t now = ticksGetMillis();

	voicePromptsInit();
	if (header)
	{
		voicePromptsAppendPrompt(PROMPT_SILENCE);
		voicePromptsAppendString(titles[decView]);
		voicePromptsAppendPrompt(PROMPT_SILENCE);
	}

	if (trxGetMode() != RADIO_MODE_ANALOG)
	{
		voicePromptsAppendString("FM ONLY");
	}
	else if (decView == DEC_VIEW_POCSAG)
	{
		const aprsRxPocsag_t *p = aprsRxPocsagGet(decPocsagFirst);

		if (p == NULL)
		{
			voicePromptsAppendLanguageString(currentLanguage->list_empty);
		}
		else
		{
			voicePromptsAppendString("RIC");
			voicePromptsAppendInteger((int32_t)p->page.ric);
			voicePromptsAppendPrompt(PROMPT_SILENCE);
			voicePromptsAppendString(p->page.text);
			voicePromptsAppendPrompt(PROMPT_SILENCE);
			voicePromptsAppendAge((now - p->ms) / 1000U);
		}
	}
	else if (decView == DEC_VIEW_STQC)
	{
		if (aprsRxStqcCount() == 0)
		{
			voicePromptsAppendLanguageString(currentLanguage->list_empty);
		}
		else
		{
			const aprsRxStqcCall_t *call = aprsRxStqcGet(0);
			char line[DEC_CHARS + 1];

			aprsRxStqcFormat(call, line, sizeof(line));
			voicePromptsAppendString(line);
			voicePromptsAppendPrompt(PROMPT_SILENCE);
			voicePromptsAppendAge((now - call->ms) / 1000U);
		}
	}
	else
	{
		char text[APRS_RX_TONE_TEXT_LEN + 1];
		uint32_t len = aprsRxToneText((decView == DEC_VIEW_CW), text, sizeof(text), NULL);

		if (len == 0)
		{
			voicePromptsAppendLanguageString(currentLanguage->list_empty);
		}
		else
		{
			voicePromptsAppendString(&text[(len > DEC_VOICE_CHARS) ? (len - DEC_VOICE_CHARS) : 0]);
		}
		if ((decView == DEC_VIEW_CW) && cwRxGetWpm())
		{
			voicePromptsAppendPrompt(PROMPT_SILENCE);
			voicePromptsAppendInteger((int32_t)cwRxGetWpm());
			voicePromptsAppendString("WPM");
		}
	}

	if (onEntry)
	{
		promptsPlayNotAfterTx();
	}
	else
	{
		voicePromptsPlay();
	}
}

// Also called when the screen is left by a long RED or a jump to the main screen
static void decExitCallback(void *data)
{
	UNUSED_PARAMETER(data);
#if defined(HAS_FIELD_TOOLS)
	uiTextEditStop();
#endif
	decHrFilterSet(false);
	pocsagRxScopeAutoPreamble(false);
	aprsRxSetMonitor(false);
}

menuStatus_t menuDecoders(uiEvent_t *ev, bool isFirstRun)
{
	if (isFirstRun)
	{
		menuDataGlobal.numItems = 0;
		decHrOpen = false;
		decHrWanted = true;
		decDbgOn = false;
		decPocsagDetail = false;
		decPocsagHex = false;
		pocsagRxScopeFreeze(false);
		decDbgArmed = false;
		pocsagRxIntervalGate(false);
#if defined(HAS_FIELD_TOOLS)
		memset(&decRic, 0, sizeof(decRic)); // the RIC editor starts in the page list
		uiTextEditStop();
#endif
		menuSystemRegisterExitCallback(decExitCallback, NULL);
		aprsRxSetMonitor(true);
		decLastDraw = 0;
		decDraw();
		decAnnounce(true, true);
		return MENU_STATUS_SUCCESS;
	}

	if (ev->hasEvent)
	{
		if ((ev->events & BUTTON_EVENT) && BUTTONCHECK_SHORTUP(ev, BUTTON_SK1) && (BUTTONCHECK_DOWN(ev, BUTTON_SK2) == 0) &&
				(ev->keys.key == 0) && (nonVolatileSettings.audioPromptMode >= AUDIO_PROMPT_MODE_VOICE_THRESHOLD))
		{
			// SK1: the text decoded until now (not the old prompt)
			if (voicePromptsIsPlaying())
			{
				voicePromptsTerminate();
			}
			else
			{
				decAnnounce(false, false);
			}
			return MENU_STATUS_SUCCESS;
		}

		if ((ev->events & FUNCTION_EVENT) && (ev->function == FUNC_REDRAW))
		{
			decDraw();
		}
		else if (ev->events & KEY_EVENT)
		{
			bool ricKey = false;

			if (decView == DEC_VIEW_POCSAG)
			{
				ricKey = decDbgKey(ev); // POCSAG debug view
#if defined(HAS_FIELD_TOOLS)
				if ((ricKey == false) && (decDbgOn == false))
				{
					ricKey = decRicKey(ev); // POCSAG: RIC list editor and filter keys
				}
#endif
			}
			if (ricKey)
			{
				decLastDraw = 0;
				decDraw();
			}
			else if (KEYCHECK_SHORTUP(ev->keys, KEY_GREEN) || KEYCHECK_SHORTUP(ev->keys, KEY_RED))
			{
				aprsRxSetMonitor(false);
				menuSystemPopPreviousMenu();
				return MENU_STATUS_SUCCESS;
			}
			else if (KEYCHECK_SHORTUP_NUMBER(ev->keys) && BUTTONCHECK_DOWN(ev, BUTTON_SK2))
			{
				saveQuickkeyMenuIndex(ev->keys.key, menuSystemGetCurrentMenuNumber(), 0, 0);
			}
			else if (KEYCHECK_SHORTUP(ev->keys, KEY_HASH))
			{
				decView = (decView + 1) % DEC_VIEW_MAX;
				decDbgOn = false;
				decPocsagDetail = false;
				pocsagRxScopeFreeze(false);
				decDbgArmed = false;
				pocsagRxIntervalGate(false);
				decLastDraw = 0;
				decAnnounce(true, false);
			}
			else if ((decView == DEC_VIEW_POCSAG) && (KEYCHECK_PRESS(ev->keys, KEY_UP) || KEYCHECK_PRESS(ev->keys, KEY_DOWN)))
			{
				if (KEYCHECK_PRESS(ev->keys, KEY_UP) && (decPocsagFirst > 0U))
				{
					decPocsagFirst--;
				}
				else if (KEYCHECK_PRESS(ev->keys, KEY_DOWN) && ((decPocsagFirst + 1U) < aprsRxPocsagCount()))
				{
					decPocsagFirst++;
				}
				decLastDraw = 0;
			}
			else if ((decView == DEC_VIEW_POCSAG) && (decDbgOn == false) && KEYCHECK_SHORTUP(ev->keys, KEY_5))
			{
				decPocsagDetail = !decPocsagDetail;
				decLastDraw = 0;
			}
			else if ((decView == DEC_VIEW_POCSAG) && (decDbgOn == false) && decPocsagDetail && KEYCHECK_SHORTUP(ev->keys, KEY_6))
			{
				decPocsagHex = !decPocsagHex;
				decLastDraw = 0;
			}
			else if (KEYCHECK_SHORTUP(ev->keys, KEY_0))
			{
				if (decView == DEC_VIEW_STQC)
				{
					aprsRxStqcClear();
				}
				else if (decView == DEC_VIEW_POCSAG)
				{
					aprsRxPocsagClear();
				}
				else
				{
					aprsRxToneTextClear();
				}
				decLastDraw = 0;
				decAnnounce(false, false);
			}
		}
	}

	if (menuSystemGetCurrentMenuNumber() == MENU_DECODERS) // still here (not left by a key above)
	{
		decUpdate(ev->time);
	}

	return MENU_STATUS_SUCCESS;
}

#else
menuStatus_t menuDecoders(uiEvent_t *ev, bool isFirstRun)
{
	UNUSED_PARAMETER(ev);
	UNUSED_PARAMETER(isFirstRun);
	menuSystemPopPreviousMenu();
	return MENU_STATUS_SUCCESS;
}
#endif
