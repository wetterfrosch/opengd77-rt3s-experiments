/*
 * Fork: APRS RX screen (main menu > APRS RX), by Marcin SP7TQ. APRS frames,
 * stations, radar and messages, fed by the FM RX audio (functions/aprsRx.c).
 * The DTMF / CW / STQC decoders have their own screen (menuDecoders.c).
 * Moved out of the RSSI screen, where '9' still opens it.
 *
 * Use of this source code or binary releases for commercial purposes is
 * strictly forbidden (see license.txt).
 */
#include <math.h>
#include "user_interface/uiGlobals.h"
#include "functions/trx.h"
#include "user_interface/menuSystem.h"
#include "user_interface/uiUtilities.h"
#include "user_interface/uiLocalisation.h"
#include "functions/sound.h"
#include "interfaces/i2s.h"
#include "functions/aprsRx.h"
#include "functions/aprsRxDecode.h"
#include "functions/aprs.h"
#include "functions/ticks.h"
#include "functions/aprsText.h"
#include "functions/fieldData.h"
#include "user_interface/uiTextEdit.h"
#include "user_interface/uiEmcom.h"
#if defined(HAS_GPS)
#include "interfaces/gps.h"
#endif

#if defined(HAS_APRS_RX_MENU) && defined(I2S_APRS_RX)
// Fork: APRS RX monitor (main menu > APRS RX, or '9' on the RSSI screen):
// status line + one of the views, cycled with '#': received frames (UP/DOWN select,
// '*' decoded: the values in the payload, '*' again raw: full TNC2 text + hex dump), stations (distance / bearing / age),
// radar (north up, own position in the centre) and APRS messages (the DTMF / CW / STQC
// decoders: menuDecoders.c, SSTV: menuSSTV.c). '0' clears the current view. GREEN on a message / station:
// reply / new message (canned texts, editable in Options > APRS, or a text typed on the keypad;
// GREEN sends a canned text as it is, RIGHT edits it first);
// '1': new message to a callsign typed on the keypad; '*' on a station: GPS waypoint, long '*': also
// saved in the waypoint list (fieldData.h) under the callsign.
#define APRS_MON_REDRAW_MS      1000U
#define APRS_MON_CHARS          26     // 160 px / 6 px font
#define APRS_MON_STATUS_Y       (MENU_HEADER_HEIGHT + 2)
#define APRS_MON_LIST_Y         (APRS_MON_STATUS_Y + FONT_SIZE_1_HEIGHT + 3)
#define APRS_MON_BLOCK_H        ((3 * FONT_SIZE_1_HEIGHT) + 1)
#define APRS_MON_FOOTER_H       10     // key bar at the bottom of every view
#define APRS_MON_BLOCKS         ((DISPLAY_SIZE_Y - APRS_MON_FOOTER_H - APRS_MON_LIST_Y) / APRS_MON_BLOCK_H)
#define APRS_MON_RAW_LINES      ((DISPLAY_SIZE_Y - APRS_MON_FOOTER_H - APRS_MON_LIST_Y) / FONT_SIZE_1_HEIGHT)
#define APRS_MON_HEX_PER_LINE   8U
#define APRS_MON_FRAME_H        18     // frame list: station line, line of values, separator
#define APRS_MON_FRAMES         ((DISPLAY_SIZE_Y - APRS_MON_FOOTER_H - APRS_MON_LIST_Y) / APRS_MON_FRAME_H)
#define APRS_MON_DEC_Y          (APRS_MON_LIST_Y + FONT_SIZE_1_HEIGHT + 4) // decoded view: path, under the name
#define APRS_MON_DEC_ROW_H      9
#define APRS_MON_DEC_COL1       27     // keys end here (right aligned, 4 characters), values start 3 px after
#define APRS_MON_DEC_COL2       118
#define APRS_MON_DEC_VAL1       10U    // longest value next to a second one
#define APRS_MON_DEC_VAL2       6U     // longest value in the second column
#define APRS_MON_DEC_VAL        21U    // characters from the first value column to the edge
typedef enum
{
	APRS_MON_VIEW_FRAMES = 0,
	APRS_MON_VIEW_STATIONS,
	APRS_MON_VIEW_RADAR,
	APRS_MON_VIEW_MESSAGES,
	APRS_MON_VIEW_MAX
} aprsMonView_t;
#if defined(HAS_GPS) && (defined(PLATFORM_MDUV380) || defined(PLATFORM_MD380) || defined(PLATFORM_RT84_DM1701))
#define APRS_MON_WAYPOINT
#endif
#define APRS_MON_NUM_REPLIES    (APRS_REPLY_SLOTS + 1) // row 0: type a text, then the canned replies (fieldData.c)
#define APRS_MON_SAVED_TO       (&aprsMonText[200])    // recipient before editing it (aprsMonText is free then)
typedef enum
{
	APRS_MON_EDIT_NONE = 0,
	APRS_MON_EDIT_TO,     // recipient, in aprsMonReplyTo
	APRS_MON_EDIT_TEXT    // free text, in aprsMonText
} aprsMonEdit_t;
static uint32_t aprsMonMsgSelected = 0;
static bool aprsMonReplyActive = false;
static uint8_t aprsMonEditStage = APRS_MON_EDIT_NONE;
static uint32_t aprsMonReplyIndex = 0;
static char aprsMonReplyTo[APRS_RX_CALL_LEN];
#if defined(HAS_EMCOM_UI)
// Fork: EMCOM styles: '*' on a message opens it on its own screen (whole text, wrapped)
#define APRS_MON_READ_VIEW
static bool aprsMonReadView = false;
static uint32_t aprsMonReadTimeMs = 0; // the message shown (found again when newer ones arrive):
static uint16_t aprsMonReadHash = 0;   // its time and a hash of peer + text
#endif

static bool aprsMonEnabled = false;
static aprsMonView_t aprsMonView = APRS_MON_VIEW_FRAMES;
static char aprsMonStationName[APRS_RX_CALL_LEN]; // selection in the stations / radar views
static uint32_t aprsMonLastGen = 0;
static bool aprsMonRawView = false;
static bool aprsMonDecView = false;    // decoded view (stays set while the raw view is open on top of it)
static uint32_t aprsMonDecScroll = 0;
static bool aprsMonDecMore = false;    // lines below the visible ones
static uint32_t aprsMonSelected = 0;   // 0 = newest
static uint32_t aprsMonRawScroll = 0;
static uint32_t aprsMonLastDraw = 0;
static aprsRxFrame_t aprsMonRawFrame; // copy of the frame shown in decoded / raw view: new frames do not change it (issue #35)
static bool aprsMonRawGone = false; // that frame has left the history
static APRS_RX_CCMRAM char aprsMonText[APRS_DECODE_TEXT_LEN]; // decoded / TNC2 text of the frame shown (CCM, always written before use)
static void aprsMonSetEnabled(bool enable);
static void aprsMonUpdate(uint32_t now);
static void aprsMonDraw(void);
static void aprsMonFooter(const char *text, const char *chip, themeItem_t chipColour);
static bool aprsMonHandleEvent(uiEvent_t *ev);
static void aprsMonBuildPrompt(bool header);

static void aprsMonSetEnabled(bool enable)
{
	aprsMonEnabled = enable;
	aprsMonView = APRS_MON_VIEW_FRAMES;
	aprsMonRawView = false;
	aprsMonDecView = false;
	aprsMonSelected = 0;
	aprsMonRawScroll = 0;
	aprsMonStationName[0] = 0;
	aprsMonLastDraw = 0;
	aprsMonLastGen = aprsRxGetGeneration();
	aprsMonMsgSelected = 0;
	aprsMonReplyActive = false;
	aprsMonEditStage = APRS_MON_EDIT_NONE;
#if defined(APRS_MON_READ_VIEW)
	aprsMonReadView = false;
#endif
	uiTextEditStop();
	aprsRxSetMonitor(enable);
}

static void aprsMonUpdate(uint32_t now)
{
	uint32_t gen = aprsRxGetGeneration();

	if (gen != aprsMonLastGen)
	{
		// Keep the same frame selected (and shown in decoded / raw view) when new ones arrive
		if ((aprsMonSelected != 0) || aprsMonDecView)
		{
			aprsMonSelected += (gen - aprsMonLastGen);
		}
		if (aprsMonSelected >= aprsRxHistoryCount())
		{
			aprsMonRawGone = aprsMonDecView;
			aprsMonSelected = ((aprsRxHistoryCount() > 0) ? (aprsRxHistoryCount() - 1) : 0);
		}
		aprsMonLastGen = gen;
		aprsMonLastDraw = 0; // redraw now
	}

	if ((aprsMonLastDraw == 0) || ((now - aprsMonLastDraw) >= APRS_MON_REDRAW_MS))
	{
		aprsMonLastDraw = (now ? now : 1);
		aprsMonDraw();
	}
}

static void aprsMonAge(uint32_t ms, char *buf, size_t size)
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

// Copy up to APRS_MON_CHARS chars of 'text' starting at 'offset' into 'line'
static void aprsMonSlice(const char *text, uint32_t textLen, uint32_t offset, char *line)
{
	uint32_t n = 0;

	while ((n < APRS_MON_CHARS) && ((offset + n) < textLen))
	{
		line[n] = text[offset + n];
		n++;
	}
	line[n] = 0;
}

// Line with left and right parts, the left one truncated. Selected: full width bar with a
// marker (as in the menus). Left part bold, right part muted.
static void aprsMonPrintRow(int16_t y, char *left, const char *right, bool selected)
{
	size_t maxLeft = (APRS_MON_CHARS - strlen(right) - 1);

	if (strlen(left) > maxLeft)
	{
		left[maxLeft] = 0;
	}

	if (selected)
	{
		displayThemeApply(THEME_ITEM_BG_MENU_ITEM_SELECTED, THEME_ITEM_BG);
		displayFillRect(0, y, DISPLAY_SIZE_X, FONT_SIZE_1_HEIGHT, false);
		displayThemeApply(THEME_ITEM_BG, THEME_ITEM_BG);
		displayFillRect(0, (y + 2), 2, (FONT_SIZE_1_HEIGHT - 4), false);
		displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
		displayPrintCore(4, y, left, FONT_SIZE_1_BOLD, TEXT_ALIGN_LEFT, true);
		displayPrintCore(0, y, right, FONT_SIZE_1, TEXT_ALIGN_RIGHT, true);
	}
	else
	{
		displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
		displayPrintCore(4, y, left, FONT_SIZE_1_BOLD, TEXT_ALIGN_LEFT, false);
		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
		displayPrintCore(0, y, right, FONT_SIZE_1, TEXT_ALIGN_RIGHT, false);
	}
	displayThemeResetToDefault();
}

// Empty view: a heading, a hint, the keys (on a DMR channel: the radio must be on FM)
static void aprsMonDrawHint(const char *line1, const char *line2)
{
	if (trxGetMode() != RADIO_MODE_ANALOG)
	{
		line1 = "FM only";
		line2 = "Switch to an FM channel";
	}

	displayThemeApply(((trxGetMode() != RADIO_MODE_ANALOG) ? THEME_ITEM_FG_RSSI_BAR_S9P : THEME_ITEM_FG_DEFAULT), THEME_ITEM_BG);
	displayPrintCentered((APRS_MON_LIST_Y + 22), line1, FONT_SIZE_3);
	displayThemeApply(THEME_ITEM_FG_RX_FREQ, THEME_ITEM_BG);
	displayPrintCentered((APRS_MON_LIST_Y + 44), line2, FONT_SIZE_1);
	displayThemeResetToDefault();
	aprsMonFooter("# VIEW  1 MSG  RED EXIT", NULL, THEME_ITEM_FG_DEFAULT);
}

// Small filled field with the text in the background colour ("chip")
static int16_t aprsMonChip(int16_t x, int16_t y, const char *text, themeItem_t colour)
{
	int16_t w = (int16_t)((strlen(text) * 6) + 4);

	displayThemeApply(colour, THEME_ITEM_BG);
	displayFillRect(x, (y - 1), w, (FONT_SIZE_1_HEIGHT + 1), false);
	displayPrintCore((x + 2), y, text, FONT_SIZE_1_BOLD, TEXT_ALIGN_LEFT, true);
	displayThemeResetToDefault();
	return w;
}

// Bottom bar (as the EMCOM footer): text on the left, optional chip on the right
static void aprsMonFooter(const char *text, const char *chip, themeItem_t chipColour)
{
	int16_t y = (DISPLAY_SIZE_Y - APRS_MON_FOOTER_H);

	displayThemeApply(THEME_ITEM_BG_HEADER_TEXT, THEME_ITEM_BG);
	displayFillRect(0, y, DISPLAY_SIZE_X, APRS_MON_FOOTER_H, false);
	displayThemeApply(THEME_ITEM_FG_HEADER_TEXT, THEME_ITEM_BG_HEADER_TEXT);
	displayPrintCore(3, (y + 1), text, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
	if (chip)
	{
		aprsMonChip((DISPLAY_SIZE_X - 2 - (int16_t)((strlen(chip) * 6) + 4)), (y + 1), chip, chipColour);
	}
	displayThemeResetToDefault();
}

// "KEY value" with the key muted
static int16_t aprsMonKeyValue(int16_t x, int16_t y, const char *key, const char *value, themeItem_t valueColour)
{
	int16_t w = (int16_t)((strlen(key) * 6) + 3);

	displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
	displayPrintCore(x, y, key, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
	displayThemeApply(valueColour, THEME_ITEM_BG);
	displayPrintCore((x + w), y, value, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
	displayThemeResetToDefault();
	return (int16_t)(w + (strlen(value) * 6));
}

// --- Frames view ---------------------------------------------------------------
// Decodes the frame into aprsMonText and adds the values that need more than the frame
static void aprsMonDecode(const aprsRxFrame_t *frame, aprsRxDecoded_t *d, char *locator, size_t locatorSize, char *dist, size_t distSize)
{
	double myLat, myLon;

	aprsRxDecode(frame, d, aprsMonText, sizeof(aprsMonText));
	locator[0] = 0;
	dist[0] = 0;
	if (d->hasPos)
	{
		uint8_t buf[8];

		memset(buf, 0, sizeof(buf));
		coordsToMaidenhead(buf, d->lat, d->lon);
		snprintf(locator, locatorSize, "%.6s", (char *)buf);
		if (aprsRxOwnPosition(&myLat, &myLon))
		{
			aprsRxFormatDistance(aprsRxDistanceKm(myLat, myLon, d->lat, d->lon), dist, distSize);
		}
	}
}

typedef struct
{
	const char *key;
	uint32_t    keyLen;
	const char *value;
	uint32_t    valueLen;
} aprsMonField_t;

// Next field of the decoder's text, false at the end
static bool aprsMonNextField(const char **fields, aprsMonField_t *field)
{
	if (**fields == 0)
	{
		return false;
	}
	field->key = *fields;
	field->value = (strchr(field->key, APRS_DECODE_FIELD_SEP) + 1);
	field->keyLen = (uint32_t)(field->value - field->key - 1);
	field->valueLen = strcspn(field->value, "\n");
	*fields = (field->value + field->valueLen + 1);
	return true;
}

// Adds a value to the line of a frame in the list, if it fits as a whole
static void aprsMonAddValue(char *line, const char *prefix, const char *value, uint32_t valueLen)
{
	uint32_t n = strlen(line);
	uint32_t gap = ((n > 0U) ? 1U : 0U);

	if ((valueLen > 0U) && ((n + gap + strlen(prefix) + valueLen) <= APRS_MON_CHARS))
	{
		snprintf(&line[n], (APRS_MON_CHARS + 1U - n), "%s%s%.*s", (gap ? " " : ""), prefix, (int)valueLen, value);
	}
}

// The main values of a frame in one line: what says most for its type, then the distance
static void aprsMonSummary(const aprsRxDecoded_t *d, const char *locator, const char *dist, char *line)
{
	static const char *const keys[] = { "STAT", "FREQ", "TONE", "TO", "TEMP", "HUM", "WIND", "PRES" };
	bool telemetry = (strcmp(d->type, "TELEMETRY") == 0);
	const char *fields = d->fields;
	const char *speed = NULL;
	uint32_t speedLen = 0U;
	aprsMonField_t f;

	line[0] = 0;
	while (aprsMonNextField(&fields, &f))
	{
		if ((f.keyLen == 3U) && (memcmp(f.key, "SPD", 3) == 0))
		{
			speed = f.value;
			speedLen = f.valueLen;
		}
		else if (telemetry && (f.keyLen == 2U) && (f.key[0] == 'A'))
		{
			while ((f.valueLen > 1U) && (f.value[0] == '0') && (f.value[1] != '.')) // "073"
			{
				f.value++;
				f.valueLen--;
			}
			aprsMonAddValue(line, "", f.value, f.valueLen);
		}

		for (uint32_t i = 0U; i < (sizeof(keys) / sizeof(keys[0])); i++)
		{
			if ((strlen(keys[i]) != f.keyLen) || (memcmp(keys[i], f.key, f.keyLen) != 0))
			{
				continue;
			}

			const char *prefix = "";

			if (i == 0U)
			{
				if ((d->emergency == false) && (memcmp(f.value, "deleted", 7) != 0))
				{
					break; // "Off duty" and the like: in the decoded view
				}
			}
			else if (i == 2U)
			{
				prefix = "T";
			}
			else if (i == 3U)
			{
				prefix = ">";
			}
			else if (i == 6U) // the speed, without the direction
			{
				const char *space = memchr(f.value, ' ', f.valueLen);

				if (space != NULL)
				{
					f.valueLen -= (uint32_t)(space + 1 - f.value);
					f.value = (space + 1);
				}
			}
			else if (i == 7U) // without the tenths
			{
				char hpa[10];

				snprintf(hpa, sizeof(hpa), "%.*shPa", (int)strcspn(f.value, "."), f.value);
				aprsMonAddValue(line, "", hpa, strlen(hpa));
				break;
			}
			aprsMonAddValue(line, prefix, f.value, f.valueLen);
			break;
		}
	}
	aprsMonAddValue(line, "", (dist[0] ? dist : locator), strlen(dist[0] ? dist : locator));
	if (speed != NULL)
	{
		aprsMonAddValue(line, "", speed, speedLen);
	}
}

static void aprsMonDrawFrames(void)
{
	char line[APRS_MON_CHARS + 1];
	char age[8];
	char right[24];
	uint32_t count = aprsRxHistoryCount();
	uint32_t now = ticksGetMillis();
	uint32_t first = ((aprsMonSelected >= APRS_MON_FRAMES) ? (aprsMonSelected - APRS_MON_FRAMES + 1) : 0);

	if (count == 0)
	{
		aprsMonDrawHint("Listening...", "FM, e.g. 144.800 MHz");
		return;
	}

	for (uint32_t b = 0; b < APRS_MON_FRAMES; b++)
	{
		uint32_t idx = (first + b);
		const aprsRxFrame_t *f = aprsRxHistoryGet(idx);
		aprsRxDecoded_t d;
		char locator[8];
		char dist[12];
		int16_t y = (APRS_MON_LIST_Y + (b * APRS_MON_FRAME_H));

		if (f == NULL)
		{
			break;
		}

		aprsMonDecode(f, &d, locator, sizeof(locator), dist, sizeof(dist));
		aprsMonAge((now - f->timeMs), age, sizeof(age));
		snprintf(right, sizeof(right), "%s %4s", d.type, age);
		aprsMonPrintRow(y, d.name, right, (idx == aprsMonSelected));

		// Decoded values, then the text as received as far as it fits
		aprsMonSummary(&d, locator, dist, line);

		uint32_t n = strlen(line);

		displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
		displayPrintCore(4, (y + FONT_SIZE_1_HEIGHT + 1), line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		if (d.emergency)
		{
			line[strcspn(line, " ")] = 0; // only the word
			displayThemeApply(THEME_ITEM_FG_TX_COUNTER, THEME_ITEM_BG);
			displayPrintCore(4, (y + FONT_SIZE_1_HEIGHT + 1), line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		}
		if (n > 0U)
		{
			n++;
		}
		if (((n + strlen(d.rest)) <= APRS_MON_CHARS) || ((n + 8U) <= APRS_MON_CHARS)) // no scraps of a few characters
		{
			snprintf(line, sizeof(line), "%.*s", (int)(APRS_MON_CHARS - n), d.rest);
			displayThemeApply(THEME_ITEM_FG_CHANNEL_CONTACT_INFO, THEME_ITEM_BG);
			displayPrintCore((int16_t)(4 + (n * 6U)), (y + FONT_SIZE_1_HEIGHT + 1), line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		}
		displayThemeApply(THEME_ITEM_BG_HEADER_TEXT, THEME_ITEM_BG);
		displayDrawFastHLine(0, (y + APRS_MON_FRAME_H - 1), DISPLAY_SIZE_X, true);
		displayThemeResetToDefault();
	}

	aprsMonFooter("*OPEN #VIEW 0CLR RED EXIT", NULL, THEME_ITEM_FG_DEFAULT);
}

// Decoded view -------------------------------------------------------------------
// Copy the selected frame: new ones do not change what is shown (issue #35)
static bool aprsMonDecOpen(void)
{
	const aprsRxFrame_t *f = aprsRxHistoryGet(aprsMonSelected);

	if (f == NULL)
	{
		return false;
	}
	memcpy(&aprsMonRawFrame, f, sizeof(aprsRxFrame_t));
	aprsMonRawGone = false;
	aprsMonDecView = true;
	aprsMonDecScroll = 0;
	aprsMonRawScroll = 0;
	return true;
}

// Key right aligned to the column edge, value left aligned after it
static void aprsMonDecField(int16_t edge, int16_t y, const aprsMonField_t *f, bool alert)
{
	char text[APRS_MON_DEC_VAL + 1U];

	snprintf(text, sizeof(text), "%.*s", (int)f->keyLen, f->key);
	displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
	displayPrintCore((int16_t)(edge - (int16_t)(strlen(text) * 6U)), y, text, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
	snprintf(text, sizeof(text), "%.*s", (int)f->valueLen, f->value);
	displayThemeApply((alert ? THEME_ITEM_FG_TX_COUNTER : THEME_ITEM_FG_DEFAULT), THEME_ITEM_BG);
	displayPrintCore((int16_t)(edge + 3), y, text, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
}

// Digipeater path under the name, always visible. Returns the lines used.
static uint32_t aprsMonDrawPath(void)
{
	aprsRxParsed_t p;
	char text[APRS_MON_DEC_VAL + 1U];
	uint32_t lines = 0U;
	uint32_t n = 0U;

	if (aprsRxParse(&aprsMonRawFrame, &p) == false)
	{
		return 0U;
	}

	displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
	displayPrintCore((APRS_MON_DEC_COL1 - (4 * 6)), APRS_MON_DEC_Y, "PATH", FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
	displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);

	strcpy(text, ((p.pathCount == 0U) ? "direct" : ""));
	for (uint32_t i = 0U; i < p.pathCount; i++)
	{
		bool last = ((i + 1U) == p.pathCount);
		uint32_t len = (strlen(p.path[i]) + (last ? 0U : 1U));

		if ((n + len) > APRS_MON_DEC_VAL) // no call is split
		{
			displayPrintCore((APRS_MON_DEC_COL1 + 3), (int16_t)(APRS_MON_DEC_Y + (lines * APRS_MON_DEC_ROW_H)), text, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
			lines++;
			n = 0U;
		}
		snprintf(&text[n], (sizeof(text) - n), "%s%s", p.path[i], (last ? "" : ","));
		n += len;
	}
	displayPrintCore((APRS_MON_DEC_COL1 + 3), (int16_t)(APRS_MON_DEC_Y + (lines * APRS_MON_DEC_ROW_H)), text, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
	return (lines + 1U);
}

static void aprsMonDrawDecoded(void)
{
	aprsRxDecoded_t d;
	char locator[8];
	char dist[12];
	char text[APRS_MON_CHARS + 1];
	uint32_t line = 0U;

	aprsMonDecode(&aprsMonRawFrame, &d, locator, sizeof(locator), dist, sizeof(dist));

	displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
	displayPrintCore(3, (APRS_MON_LIST_Y + 2), d.name, FONT_SIZE_1_BOLD, TEXT_ALIGN_LEFT, false);
	aprsMonChip((int16_t)(DISPLAY_SIZE_X - 2 - (int16_t)((strlen(d.type) * 6) + 4)), (APRS_MON_LIST_Y + 2), d.type,
			(d.emergency ? THEME_ITEM_FG_TX_COUNTER : THEME_ITEM_FG_RX_FREQ));

	// Name and path stay, the lines under them scroll
	int16_t top = (int16_t)(APRS_MON_DEC_Y + (aprsMonDrawPath() * APRS_MON_DEC_ROW_H));

	displayThemeApply(THEME_ITEM_BG_HEADER_TEXT, THEME_ITEM_BG);
	displayDrawFastHLine(0, top, DISPLAY_SIZE_X, true);
	top += 3;

	uint32_t visible = (uint32_t)((DISPLAY_SIZE_Y - APRS_MON_FOOTER_H - 3 - top) / APRS_MON_DEC_ROW_H); // 3: line above the text
	uint32_t end = (aprsMonDecScroll + visible);

	// Distance and position fill free places in the second column, else they come last
	aprsMonField_t extra[2];
	uint32_t extraCount = 0U;
	uint32_t extraNext = 0U;

	if (dist[0])
	{
		extra[extraCount++] = (aprsMonField_t){ "DIST", 4U, dist, strlen(dist) };
	}
	if (locator[0])
	{
		extra[extraCount++] = (aprsMonField_t){ "POS", 3U, locator, strlen(locator) };
	}

	for (const char *fields = d.fields; ; line++)
	{
		aprsMonField_t left, right;
		bool hasRight = false;

		if (aprsMonNextField(&fields, &left) == false)
		{
			if (extraNext >= extraCount)
			{
				break;
			}
			left = extra[extraNext++];
		}

		if (left.valueLen <= APRS_MON_DEC_VAL1)
		{
			const char *after = fields;

			if (aprsMonNextField(&after, &right) && (right.valueLen <= APRS_MON_DEC_VAL2))
			{
				fields = after;
				hasRight = true;
			}
			else if ((extraNext < extraCount) && (extra[extraNext].valueLen <= APRS_MON_DEC_VAL2))
			{
				right = extra[extraNext++];
				hasRight = true;
			}
		}

		if ((line >= aprsMonDecScroll) && (line < end))
		{
			int16_t y = (int16_t)(top + ((line - aprsMonDecScroll) * APRS_MON_DEC_ROW_H));

			aprsMonDecField(APRS_MON_DEC_COL1, y, &left, (d.emergency && (strncmp(left.value, "EMERGENCY", 9) == 0)));
			if (hasRight)
			{
				aprsMonDecField(APRS_MON_DEC_COL2, y, &right, false);
			}
		}
	}

	// The comment and all that was not decoded, wrapped, under a line
	if (d.rest[0])
	{
		if ((line > 0U) && (line >= aprsMonDecScroll) && (line < end))
		{
			displayThemeApply(THEME_ITEM_BG_HEADER_TEXT, THEME_ITEM_BG);
			displayDrawFastHLine(0, (int16_t)(top + ((line - aprsMonDecScroll) * APRS_MON_DEC_ROW_H)), DISPLAY_SIZE_X, true);
		}
		displayThemeApply(THEME_ITEM_FG_CHANNEL_CONTACT_INFO, THEME_ITEM_BG);

		for (const char *t = d.rest; *t != 0; )
		{
			uint32_t n = strlen(t);

			if (n > APRS_MON_CHARS)
			{
				n = APRS_MON_CHARS;
				while ((n > 0U) && (t[n] != ' '))
				{
					n--;
				}
				if (n == 0U)
				{
					n = APRS_MON_CHARS; // one long word
				}
			}
			if ((line >= aprsMonDecScroll) && (line < end))
			{
				memcpy(text, t, n);
				text[n] = 0;
				displayPrintCore(3, (int16_t)(top + 3 + ((line - aprsMonDecScroll) * APRS_MON_DEC_ROW_H)), text, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
			}
			line++;
			t += n;
			while (*t == ' ')
			{
				t++;
			}
		}
	}
	displayThemeResetToDefault();

	aprsMonDecMore = (line > end);
	aprsMonFooter((aprsMonDecMore ? "* RAW  DOWN MORE RED BACK" : "* RAW UP/DN NEXT RED BACK"), NULL, THEME_ITEM_FG_DEFAULT);
}

// Raw view: TNC2 text lines, a separator, then the hex dump
static void aprsMonDrawRaw(void)
{
	char line[APRS_MON_CHARS + 1];
	const aprsRxFrame_t *f = &aprsMonRawFrame;

	uint32_t textLen = aprsRxFormatTnc2(f, aprsMonText, sizeof(aprsMonText));
	uint32_t textLines = ((textLen + APRS_MON_CHARS - 1) / APRS_MON_CHARS);
	uint32_t hexLines = ((f->len + APRS_MON_HEX_PER_LINE - 1) / APRS_MON_HEX_PER_LINE);
	uint32_t totalLines = (textLines + 1 + hexLines);
	uint32_t maxScroll = ((totalLines > APRS_MON_RAW_LINES) ? (totalLines - APRS_MON_RAW_LINES) : 0);

	if (aprsMonRawScroll > maxScroll)
	{
		aprsMonRawScroll = maxScroll;
	}

	for (uint32_t r = 0; r < APRS_MON_RAW_LINES; r++)
	{
		uint32_t l = (aprsMonRawScroll + r);
		int16_t y = (APRS_MON_LIST_Y + (r * FONT_SIZE_1_HEIGHT));

		if (l >= totalLines)
		{
			break;
		}

		if (l < textLines)
		{
			aprsMonSlice(aprsMonText, textLen, (l * APRS_MON_CHARS), line);
			displayPrintAt(0, y, line, FONT_SIZE_1);
		}
		else if (l == textLines)
		{
			snprintf(line, sizeof(line), "-- hex, %u bytes%s --", (unsigned)f->len, (f->truncated ? "+" : ""));
			displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
			displayPrintCentered(y, line, FONT_SIZE_1);
			displayThemeResetToDefault();
		}
		else
		{
			uint32_t off = ((l - textLines - 1) * APRS_MON_HEX_PER_LINE);
			uint32_t n = 0;

			for (uint32_t i = 0; (i < APRS_MON_HEX_PER_LINE) && ((off + i) < f->len); i++)
			{
				n += snprintf(&line[n], (sizeof(line) - n), "%s%02X", (i ? " " : ""), f->data[off + i]);
			}
			displayPrintAt(0, y, line, FONT_SIZE_1);
		}
	}

	aprsMonFooter("UP/DN SCROLL  RED BACK", NULL, THEME_ITEM_FG_DEFAULT);
}

// --- Stations / radar helpers -------------------------------------------------------
static uint32_t aprsMonStationIndex(void)
{
	for (uint32_t i = 0; i < aprsRxStationCount(); i++)
	{
		if (strcmp(aprsRxStationGet(i)->name, aprsMonStationName) == 0)
		{
			return i;
		}
	}
	return 0;
}

static void aprsMonStationSelect(uint32_t index)
{
	const aprsRxStation_t *st = aprsRxStationGet(index);

	if (st)
	{
		strcpy(aprsMonStationName, st->name);
	}
}

// Moves the station selection by 'dir'; for the radar only stations with a position count
static void aprsMonStationMove(int dir, bool needPos)
{
	int32_t count = (int32_t)aprsRxStationCount();
	int32_t i = (int32_t)aprsMonStationIndex();

	for (int32_t n = 0; n < count; n++)
	{
		i += dir;
		if ((i < 0) || (i >= count))
		{
			return; // no wrap
		}
		if ((needPos == false) || aprsRxStationGet(i)->hasPos)
		{
			aprsMonStationSelect(i);
			return;
		}
	}
}

// --- Stations view -------------------------------------------------------------------
#define APRS_MON_STATION_ROWS   ((DISPLAY_SIZE_Y - APRS_MON_LIST_Y - APRS_MON_FOOTER_H - 1) / (FONT_SIZE_1_HEIGHT + 1))

static void aprsMonDrawStations(void)
{
	char left[APRS_MON_CHARS + 1];
	char right[APRS_MON_CHARS + 1];
	char age[8];
	char dist[12];
	uint32_t count = aprsRxStationCount();
	uint32_t now = ticksGetMillis();
	uint32_t sel = aprsMonStationIndex();
	uint32_t first = ((sel >= APRS_MON_STATION_ROWS) ? (sel - APRS_MON_STATION_ROWS + 1) : 0);
	double myLat, myLon;
	bool hasOwn = aprsRxOwnPosition(&myLat, &myLon);

	if (count == 0)
	{
		aprsMonDrawHint("No stations", "FM, e.g. 144.800 MHz");
		return;
	}

	for (uint32_t r = 0; r < APRS_MON_STATION_ROWS; r++)
	{
		const aprsRxStation_t *st = aprsRxStationGet(first + r);

		if (st == NULL)
		{
			break;
		}

		aprsMonAge((now - st->lastMs), age, sizeof(age));
		if (st->hasPos && hasOwn)
		{
			aprsRxFormatDistance(aprsRxDistanceKm(myLat, myLon, st->lat, st->lon), dist, sizeof(dist));
			snprintf(right, sizeof(right), "%s %03u %3s", dist, (unsigned)(aprsRxBearingDeg(myLat, myLon, st->lat, st->lon) + 0.5) % 360U, age);
		}
		else
		{
			snprintf(right, sizeof(right), "%s %3s", (st->hasPos ? "pos" : "-"), age);
		}
		snprintf(left, sizeof(left), "%s", st->name);
		aprsMonPrintRow((APRS_MON_LIST_Y + (r * (FONT_SIZE_1_HEIGHT + 1))), left, right, ((first + r) == sel));
	}

	// Details of the selected station
	const aprsRxStation_t *st = aprsRxStationGet(sel);
	if (st)
	{
		if (st->speedKmh >= 0)
		{
			snprintf(left, sizeof(left), "%ukm/h %03u  x%u", (unsigned)st->speedKmh, (unsigned)st->courseDeg, (unsigned)st->count);
		}
		else
		{
			snprintf(left, sizeof(left), "x%u%s", (unsigned)st->count, (st->hasPos ? (hasOwn ? "" : "  no own pos") : "  no position"));
		}
		aprsMonFooter(left, "GRN MSG", THEME_ITEM_FG_RX_FREQ);
	}
}

// --- Radar view (north up, own position in the centre) --------------------------------
#define RADAR_R    39 // bottom of the ring stays above the key bar
#define RADAR_CX   (RADAR_R + 3)
#define RADAR_CY   (APRS_MON_LIST_Y + 9 + RADAR_R)
#define RADAR_TX   (RADAR_CX + RADAR_R + 6)

static void aprsMonDrawRadar(void)
{
	static const float ranges[] = { 0.5f, 1.0f, 2.0f, 5.0f, 10.0f, 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f };
	char buf[APRS_MON_CHARS + 1];
	char age[8];
	double myLat, myLon;
	double maxDist = 0.0;
	uint32_t count = aprsRxStationCount();
	uint32_t sel = aprsMonStationIndex();
	uint32_t now = ticksGetMillis();

	if (aprsRxOwnPosition(&myLat, &myLon) == false)
	{
		aprsMonDrawHint("No own pos", "needs GPS fix/location");
		return;
	}

	for (uint32_t i = 0; i < count; i++)
	{
		const aprsRxStation_t *st = aprsRxStationGet(i);
		if (st->hasPos)
		{
			double d = aprsRxDistanceKm(myLat, myLon, st->lat, st->lon);
			if (d > maxDist)
			{
				maxDist = d;
			}
		}
	}

#if defined(APRS_MON_WAYPOINT)
	double wpLat, wpLon;
	bool hasWp = gpsWaypointGet(&wpLat, &wpLon);
	if (hasWp)
	{
		double d = aprsRxDistanceKm(myLat, myLon, wpLat, wpLon);
		if (d > maxDist)
		{
			maxDist = d;
		}
	}
#endif

	float range = ranges[(sizeof(ranges) / sizeof(ranges[0])) - 1];
	for (uint32_t i = 0; i < (sizeof(ranges) / sizeof(ranges[0])); i++)
	{
		if (maxDist <= ranges[i])
		{
			range = ranges[i];
			break;
		}
	}

	// Rings, dotted cross, north, own position
	displayThemeApply(THEME_ITEM_FG_POLAR_DRAWING, THEME_ITEM_BG);
	displayDrawCircle(RADAR_CX, RADAR_CY, RADAR_R, true);
	displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
	displayDrawCircle(RADAR_CX, RADAR_CY, (RADAR_R / 2), true);
	for (int16_t d = -RADAR_R + 2; d <= (RADAR_R - 2); d += 3)
	{
		displaySetPixel((RADAR_CX + d), RADAR_CY, true);
		displaySetPixel(RADAR_CX, (RADAR_CY + d), true);
	}
	displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
	displayPrintAt((RADAR_CX - 2), (RADAR_CY - RADAR_R - 8), "N", FONT_SIZE_1_BOLD);
	displayThemeApply(THEME_ITEM_FG_RX_FREQ, THEME_ITEM_BG);
	displayFillTriangle(RADAR_CX, (RADAR_CY - 4), (RADAR_CX - 3), (RADAR_CY + 3), (RADAR_CX + 3), (RADAR_CY + 3), true);
	displayThemeResetToDefault();

	// Stations
	const aprsRxStation_t *selSt = aprsRxStationGet(sel);
	if (selSt && (selSt->hasPos == false))
	{
		selSt = NULL;
	}

	for (uint32_t i = 0; i < count; i++)
	{
		const aprsRxStation_t *st = aprsRxStationGet(i);

		if (st->hasPos == false)
		{
			continue;
		}

		if (selSt == NULL)
		{
			selSt = st; // nothing (with a position) selected yet: first one
			aprsMonStationSelect(i);
		}

		double d = aprsRxDistanceKm(myLat, myLon, st->lat, st->lon);
		double a = (aprsRxBearingDeg(myLat, myLon, st->lat, st->lon) * (M_PI / 180.0));
		double r = ((d / range) * RADAR_R);
		int16_t x = (int16_t)(RADAR_CX + (sin(a) * r));
		int16_t y = (int16_t)(RADAR_CY - (cos(a) * r));

		displayThemeApply(THEME_ITEM_FG_SATELLITE_COLOUR, THEME_ITEM_BG);
		displayFillCircle(x, y, 2, true);
		if (st == selSt)
		{
			displayThemeApply(THEME_ITEM_FG_RX_FREQ, THEME_ITEM_BG);
			displayDrawCircle(x, y, 5, true);
		}
		displayThemeResetToDefault();
	}

#if defined(APRS_MON_WAYPOINT)
	if (hasWp)
	{
		double d = aprsRxDistanceKm(myLat, myLon, wpLat, wpLon);
		double a = (aprsRxBearingDeg(myLat, myLon, wpLat, wpLon) * (M_PI / 180.0));
		double r = ((d / range) * RADAR_R);
		int16_t x = (int16_t)(RADAR_CX + (sin(a) * r));
		int16_t y = (int16_t)(RADAR_CY - (cos(a) * r));

		displayThemeApply(THEME_ITEM_FG_RSSI_BAR_S9P, THEME_ITEM_BG);
		displayDrawRect((x - 3), (y - 3), 7, 7, true); // waypoint: square
		displayThemeResetToDefault();
	}
#endif

	// Selected station panel
	int16_t ty = (APRS_MON_LIST_Y + 1);
	if (selSt)
	{
		char dist[12];
		double d = aprsRxDistanceKm(myLat, myLon, selSt->lat, selSt->lon);

		displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
		snprintf(buf, sizeof(buf), "%s", selSt->name);
		buf[10] = 0;
		displayPrintAt(RADAR_TX, ty, buf, FONT_SIZE_1_BOLD);
		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
		displayDrawFastHLine(RADAR_TX, (ty + 9), (DISPLAY_SIZE_X - RADAR_TX - 2), true);
		displayThemeResetToDefault();

		aprsRxFormatDistance(d, dist, sizeof(dist));
		aprsMonKeyValue(RADAR_TX, (ty + 13), "DST", dist, THEME_ITEM_FG_DEFAULT);
		snprintf(buf, sizeof(buf), "%03u", (unsigned)(aprsRxBearingDeg(myLat, myLon, selSt->lat, selSt->lon) + 0.5) % 360U);
		aprsMonKeyValue(RADAR_TX, (ty + 23), "BRG", buf, THEME_ITEM_FG_DEFAULT);
		aprsMonAge((now - selSt->lastMs), age, sizeof(age));
		aprsMonKeyValue(RADAR_TX, (ty + 33), "AGE", age, THEME_ITEM_FG_DEFAULT);
		if (selSt->speedKmh >= 0)
		{
			snprintf(buf, sizeof(buf), "%u", (unsigned)selSt->speedKmh);
			aprsMonKeyValue(RADAR_TX, (ty + 43), "KMH", buf, THEME_ITEM_FG_DEFAULT);
		}
	}
	else
	{
		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
		displayPrintAt(RADAR_TX, ty, "no position", FONT_SIZE_1);
		displayPrintAt(RADAR_TX, (ty + 10), "heard yet", FONT_SIZE_1);
		displayThemeResetToDefault();
	}

	char rng[12];
	aprsRxFormatDistance(range, rng, sizeof(rng));
	aprsMonKeyValue(RADAR_TX, (DISPLAY_SIZE_Y - APRS_MON_FOOTER_H - FONT_SIZE_1_HEIGHT - 2), "R", rng, THEME_ITEM_FG_RX_FREQ);
	aprsMonFooter("GRN MSG * WPT # VIEW 0 CLR", NULL, THEME_ITEM_FG_DEFAULT);
}

// --- Messages view ---------------------------------------------------------------------
static void aprsMonDrawMessages(void)
{
	static const char *status[] = { "", "BLN", "...", "ACK", "REJ", "FAIL", "noTX" };
	char line[APRS_MON_CHARS + 1];
	char right[APRS_MON_CHARS + 1];
	char age[8];
	uint32_t count = aprsRxMessageCount();
	uint32_t now = ticksGetMillis();

	if (count == 0)
	{
		char own[APRS_RX_CALL_LEN + 4];
		bool canTx = aprsRxGetOwnCall(own, sizeof(own));

		snprintf(line, sizeof(line), "%s%s", (own[0] ? own : "no callsign"), (canTx ? "" : " (no APRS cfg)"));
		aprsMonDrawHint("No messages", line);
		return;
	}

	if (aprsMonMsgSelected >= count)
	{
		aprsMonMsgSelected = (count - 1);
	}

	uint32_t first = ((aprsMonMsgSelected >= APRS_MON_BLOCKS) ? (aprsMonMsgSelected - APRS_MON_BLOCKS + 1) : 0);

	for (uint32_t b = 0; b < APRS_MON_BLOCKS; b++)
	{
		const aprsRxMsgEntry_t *m = aprsRxMessageGet(first + b);
		int16_t y = (APRS_MON_LIST_Y + (b * APRS_MON_BLOCK_H));

		if (m == NULL)
		{
			break;
		}

		static const themeItem_t statusColour[] =
		{
			THEME_ITEM_FG_RSSI_BAR, THEME_ITEM_FG_RSSI_BAR_S9P, THEME_ITEM_FG_RSSI_BAR_S9P, THEME_ITEM_FG_RSSI_BAR,
			THEME_ITEM_FG_TX_COUNTER, THEME_ITEM_FG_TX_COUNTER, THEME_ITEM_FG_TX_COUNTER
		};
		bool out = (m->kind >= APRS_MSG_OUT_PENDING);
		bool selected = ((first + b) == aprsMonMsgSelected);

		aprsMonAge((now - m->timeMs), age, sizeof(age));
		snprintf(line, sizeof(line), "  %s", m->peer);
		aprsMonPrintRow(y, line, age, selected);

		// direction marker: in (green), out (blue), bulletin (amber)
		aprsMonChip(3, y, (out ? ">" : ((m->kind == APRS_MSG_IN_BULLETIN) ? "B" : "<")),
				(out ? THEME_ITEM_FG_RX_FREQ : ((m->kind == APRS_MSG_IN_BULLETIN) ? THEME_ITEM_FG_RSSI_BAR_S9P : THEME_ITEM_FG_RSSI_BAR)));

		if (status[m->kind][0])
		{
			if (m->kind == APRS_MSG_OUT_PENDING)
			{
				snprintf(right, sizeof(right), "%s%u", status[m->kind], (unsigned)m->tries);
			}
			else
			{
				snprintf(right, sizeof(right), "%s", status[m->kind]);
			}
			aprsMonChip((DISPLAY_SIZE_X - 2 - (int16_t)(strlen(age) * 6) - 4 - (int16_t)((strlen(right) * 6) + 4)), y, right, statusColour[m->kind]);
		}

		uint32_t n = strlen(m->text);
		displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
		for (uint32_t l = 0; l < 2; l++)
		{
			aprsMonSlice(m->text, n, (l * APRS_MON_CHARS), line);
			displayPrintAt(4, (y + ((l + 1) * FONT_SIZE_1_HEIGHT)), line, FONT_SIZE_1);
		}
		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
		displayDrawFastHLine(0, (y + APRS_MON_BLOCK_H - 1), DISPLAY_SIZE_X, true);
		displayThemeResetToDefault();
	}

	aprsMonFooter("GRN REPLY 1 NEW # VIEW", NULL, THEME_ITEM_FG_DEFAULT);
}

#if defined(APRS_MON_READ_VIEW)
// --- Messages, EMCOM styles: two line rows (direction, sender, distance, time / ACK state, text) and
// a read view. Direction and ACK state are words and symbols, not only colours.
#define APRS_MSG_ROW_H      22
#define APRS_MSG_ROWS       ((DISPLAY_SIZE_Y - APRS_MON_FOOTER_H - APRS_MON_LIST_Y) / APRS_MSG_ROW_H)

typedef enum
{
	APRS_SYM_NONE = 0,
	APRS_SYM_CHECK, // acknowledged
	APRS_SYM_WAIT,  // hourglass: waiting for the ack
	APRS_SYM_CROSS  // no ack / rejected / not sent
} aprsMsgSymbol_t;

static aprsMsgSymbol_t aprsMsgState(const aprsRxMsgEntry_t *m, char *word, size_t size, themeItem_t *colour)
{
	switch (m->kind)
	{
		case APRS_MSG_OUT_PENDING:
			snprintf(word, size, "WAIT %u", (unsigned)m->tries);
			*colour = THEME_ITEM_FG_RSSI_BAR_S9P;
			return APRS_SYM_WAIT;
		case APRS_MSG_OUT_ACKED:
			snprintf(word, size, "ACK");
			*colour = THEME_ITEM_FG_RSSI_BAR;
			return APRS_SYM_CHECK;
		case APRS_MSG_OUT_REJECTED:
			snprintf(word, size, "REJ");
			*colour = THEME_ITEM_FG_TX_COUNTER;
			return APRS_SYM_CROSS;
		case APRS_MSG_OUT_FAILED:
			snprintf(word, size, "NO ACK");
			*colour = THEME_ITEM_FG_TX_COUNTER;
			return APRS_SYM_CROSS;
		case APRS_MSG_OUT_NOT_SENT:
			snprintf(word, size, "NOT SENT");
			*colour = THEME_ITEM_FG_TX_COUNTER;
			return APRS_SYM_CROSS;
		default:
			word[0] = 0;
			return APRS_SYM_NONE;
	}
}

// 7 x 7 symbol, top left at (x, y)
static void aprsMsgSymbol(int16_t x, int16_t y, aprsMsgSymbol_t sym, themeItem_t colour)
{
	displayThemeApply(colour, THEME_ITEM_BG);
	switch (sym)
	{
		case APRS_SYM_CHECK:
			for (int16_t d = 0; d < 2; d++)
			{
				displayDrawLine(x, (y + 3 + d), (x + 2), (y + 5 + d), false);
				displayDrawLine((x + 2), (y + 5 + d), (x + 6), (y + d), false);
			}
			break;
		case APRS_SYM_WAIT:
			displayFillRect(x, y, 7, 1, false);
			displayFillRect(x, (y + 6), 7, 1, false);
			displayFillTriangle((x + 1), (y + 1), (x + 5), (y + 1), (x + 3), (y + 3), false);
			displayFillTriangle((x + 3), (y + 3), (x + 1), (y + 5), (x + 5), (y + 5), false);
			break;
		case APRS_SYM_CROSS:
			for (int16_t d = 0; d < 2; d++)
			{
				displayDrawLine((x + d), y, (x + 6), (y + 6 - d), false);
				displayDrawLine(x, (y + 6 - d), (x + 6 - d), y, false);
			}
			break;
		default:
			break;
	}
	displayThemeResetToDefault();
}

// "IN" / "OUT" / "BLN" chip, 22 px wide: filled, or outlined on a selected row
static void aprsMsgDirChip(int16_t x, int16_t y, const aprsRxMsgEntry_t *m, bool selected)
{
	bool out = (m->kind >= APRS_MSG_OUT_PENDING);
	const char *word = (out ? "OUT" : ((m->kind == APRS_MSG_IN_BULLETIN) ? "BLN" : "IN"));
	themeItem_t colour = (out ? THEME_ITEM_FG_RX_FREQ : ((m->kind == APRS_MSG_IN_BULLETIN) ? THEME_ITEM_FG_RSSI_BAR_S9P : THEME_ITEM_FG_RSSI_BAR));
	int16_t tx = (int16_t)(x + ((22 - (int16_t)(strlen(word) * 6)) / 2));

	if (selected)
	{
		displayThemeApply(THEME_ITEM_BG, THEME_ITEM_BG);
		displayDrawRect(x, (y - 1), 22, (FONT_SIZE_1_HEIGHT + 1), false);
		displayPrintCore(tx, y, word, FONT_SIZE_1_BOLD, TEXT_ALIGN_LEFT, false);
	}
	else
	{
		displayThemeApply(colour, THEME_ITEM_BG);
		displayFillRect(x, (y - 1), 22, (FONT_SIZE_1_HEIGHT + 1), false);
		displayPrintCore(tx, y, word, FONT_SIZE_1_BOLD, TEXT_ALIGN_LEFT, true);
	}
	displayThemeResetToDefault();
}

// Time of the message: UTC "14:32" when the clock is set, else its age ("12m"); 'age' always set
static void aprsMsgTime(const aprsRxMsgEntry_t *m, uint32_t now, char *clock, size_t size, char *age, size_t ageSize)
{
	uint32_t ago = ((now - m->timeMs) / 1000U);

	aprsMonAge((now - m->timeMs), age, ageSize);
	if (uiDataGlobal.dateTimeSecs > (86400U + ago))
	{
		struct tm t;
		time_t_custom secs = (uiDataGlobal.dateTimeSecs - ago);

		gmtime_r_Custom(&secs, &t);
		snprintf(clock, size, "%02d:%02d", t.tm_hour, t.tm_min);
	}
	else
	{
		snprintf(clock, size, "%s", age);
	}
}

// Distance (and bearing) to the other station, when both positions are known
static bool aprsMsgDistance(const char *peer, char *dist, size_t size, unsigned *bearing)
{
	double myLat, myLon;

	if (aprsRxOwnPosition(&myLat, &myLon) == false)
	{
		return false;
	}
	for (uint32_t i = 0; i < aprsRxStationCount(); i++)
	{
		const aprsRxStation_t *st = aprsRxStationGet(i);

		if (st->hasPos && (strcmp(st->name, peer) == 0))
		{
			aprsRxFormatDistance(aprsRxDistanceKm(myLat, myLon, st->lat, st->lon), dist, size);
			if (bearing)
			{
				*bearing = ((unsigned)(aprsRxBearingDeg(myLat, myLon, st->lat, st->lon) + 0.5) % 360U);
			}
			return true;
		}
	}
	return false;
}

static void aprsMonDrawMessagesEmcom(void)
{
	char line[APRS_MON_CHARS + 1];
	char word[12];
	char clock[8];
	char age[8];
	uint32_t now = ticksGetMillis();
	uint32_t count = aprsRxMessageCount();

	if ((count > 0) && (aprsMonMsgSelected >= count))
	{
		aprsMonMsgSelected = (count - 1);
	}

	uint32_t first = ((aprsMonMsgSelected >= APRS_MSG_ROWS) ? (aprsMonMsgSelected - APRS_MSG_ROWS + 1) : 0);

	for (uint32_t r = 0; r < APRS_MSG_ROWS; r++)
	{
		const aprsRxMsgEntry_t *m = aprsRxMessageGet(first + r);
		int16_t y = (int16_t)(APRS_MON_LIST_Y + (r * APRS_MSG_ROW_H));
		bool selected = ((first + r) == aprsMonMsgSelected);
		themeItem_t text = (selected ? THEME_ITEM_BG : THEME_ITEM_FG_DEFAULT);
		themeItem_t muted = (selected ? THEME_ITEM_BG : THEME_ITEM_FG_DECORATION);
		int16_t right = (DISPLAY_SIZE_X - 2);
		themeItem_t stateColour = THEME_ITEM_FG_DEFAULT;
		aprsMsgSymbol_t sym;

		if (m == NULL)
		{
			break;
		}

		if (selected)
		{
			displayThemeApply(THEME_ITEM_BG_MENU_ITEM_SELECTED, THEME_ITEM_BG);
			displayFillRect(0, y, DISPLAY_SIZE_X, (APRS_MSG_ROW_H - 1), false);
		}

		// line 1: direction, callsign, distance, time
		aprsMsgDirChip(2, (y + 3), m, selected);
		snprintf(line, sizeof(line), "%s", m->peer);
		line[9] = 0;
		displayThemeApply(text, THEME_ITEM_BG);
		displayPrintCore(27, (y + 3), line, FONT_SIZE_1_BOLD, TEXT_ALIGN_LEFT, false);

		aprsMsgTime(m, now, clock, sizeof(clock), age, sizeof(age));
		right -= (int16_t)(strlen(clock) * 6);
		displayThemeApply(text, THEME_ITEM_BG);
		displayPrintCore(right, (y + 3), clock, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		if (aprsMsgDistance(m->peer, word, sizeof(word), NULL))
		{
			right -= (int16_t)((strlen(word) * 6) + 6);
			displayThemeApply(muted, THEME_ITEM_BG);
			displayPrintCore(right, (y + 3), word, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		}

		// line 2: ACK state (symbol + word) for sent messages, then the text
		int16_t x = 4;
		sym = aprsMsgState(m, word, sizeof(word), &stateColour);
		if (sym != APRS_SYM_NONE)
		{
			aprsMsgSymbol(x, (y + 13), sym, (selected ? THEME_ITEM_BG : stateColour));
			x += 9;
			displayThemeApply((selected ? THEME_ITEM_BG : stateColour), THEME_ITEM_BG);
			displayPrintCore(x, (y + 12), word, FONT_SIZE_1_BOLD, TEXT_ALIGN_LEFT, false);
			x += (int16_t)((strlen(word) * 6) + 5);
		}

		size_t maxChars = (size_t)((DISPLAY_SIZE_X - 2 - x) / 6);
		snprintf(line, sizeof(line), "%s", m->text);
		if (strlen(line) > maxChars)
		{
			line[maxChars - 2] = '.';
			line[maxChars - 1] = '.';
			line[maxChars] = 0;
		}
		displayThemeApply(text, THEME_ITEM_BG);
		displayPrintCore(x, (y + 12), line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);

		if (selected == false)
		{
			displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
			displayDrawFastHLine(0, (y + APRS_MSG_ROW_H - 1), DISPLAY_SIZE_X, true);
		}
		displayThemeResetToDefault();
	}

	aprsMonFooter("* READ  GRN REPLY  1 NEW", NULL, THEME_ITEM_FG_DEFAULT);
}

// Word wrap of 'str' in lines of 'perLine' characters, drawn at x 4 from 'y' when 'draw' (at most
// 'maxLines'). Returns the number of lines needed.
static uint32_t aprsMonWrap(const char *str, uint32_t perLine, uint32_t maxLines, int16_t y, int16_t lineH, ucFont_t font, bool draw)
{
	char line[APRS_MON_CHARS + 1];
	uint32_t lines = 0;

	while (*str)
	{
		uint32_t len = strlen(str);
		uint32_t cut = len;

		if (len > perLine)
		{
			cut = perLine;
			while ((cut > 0) && (str[cut] != ' '))
			{
				cut--;
			}
			if (cut == 0)
			{
				cut = perLine;
			}
		}

		if (draw && (lines < maxLines))
		{
			memcpy(line, str, cut);
			line[cut] = 0;
			displayPrintCore(4, (int16_t)(y + (lines * lineH)), line, font, TEXT_ALIGN_LEFT, false);
		}
		lines++;
		str += cut;
		while (*str == ' ')
		{
			str++;
		}
	}
	return lines;
}

static uint16_t aprsMsgHash(const aprsRxMsgEntry_t *m)
{
	uint16_t h = (uint16_t)(m->kind >= APRS_MSG_OUT_PENDING);

	for (const char *p = m->peer; *p; p++)
	{
		h = (uint16_t)((h * 31U) + (uint8_t)*p);
	}
	for (const char *p = m->text; *p; p++)
	{
		h = (uint16_t)((h * 31U) + (uint8_t)*p);
	}
	return h;
}

static void aprsMsgRemember(const aprsRxMsgEntry_t *m)
{
	aprsMonReadTimeMs = (m ? m->timeMs : 0);
	aprsMonReadHash = (m ? aprsMsgHash(m) : 0);
}

// One message: direction and sender in 8x16, ACK state, time, age, distance / bearing, the whole text
static void aprsMonDrawMessageRead(void)
{
	char line[APRS_MON_CHARS + 1];
	char word[12];
	char clock[8];
	char age[8];
	uint32_t count = aprsRxMessageCount();
	uint32_t now = ticksGetMillis();
	const aprsRxMsgEntry_t *m;
	themeItem_t stateColour = THEME_ITEM_FG_DEFAULT;
	aprsMsgSymbol_t sym;
	unsigned bearing = 0;

	// the message shown moves down the list when newer ones arrive
	for (uint32_t i = 0; i < count; i++)
	{
		const aprsRxMsgEntry_t *e = aprsRxMessageGet(i);

		if ((e->timeMs == aprsMonReadTimeMs) && (aprsMsgHash(e) == aprsMonReadHash))
		{
			aprsMonMsgSelected = i;
			break;
		}
	}
	if (aprsMonMsgSelected >= count)
	{
		aprsMonMsgSelected = ((count > 0) ? (count - 1) : 0);
	}
	m = aprsRxMessageGet(aprsMonMsgSelected);
	if (m == NULL)
	{
		aprsMonReadView = false;
		return;
	}
	aprsMsgRemember(m);

	displayClearBuf();
	menuDisplayTitle("APRS message");
	snprintf(line, sizeof(line), "%u/%u", (unsigned)(aprsMonMsgSelected + 1), (unsigned)count);
	displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG_MENU_NAME);
	displayPrintCore((DISPLAY_SIZE_X - 3 - (int16_t)(strlen(line) * 6)), 4, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);

	// header: direction, sender / recipient, ACK state
	int16_t hy = (MENU_HEADER_HEIGHT + 2);
	aprsMsgDirChip(2, (hy + 4), m, false);
	snprintf(line, sizeof(line), "%s", m->peer);
	line[9] = 0;
	displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
	displayPrintCore(28, (hy - 1), line, FONT_SIZE_3, TEXT_ALIGN_LEFT, false);

	sym = aprsMsgState(m, word, sizeof(word), &stateColour);
	if (sym != APRS_SYM_NONE)
	{
		int16_t w = (int16_t)(strlen(word) * 6);

		displayThemeApply(stateColour, THEME_ITEM_BG);
		displayPrintCore((DISPLAY_SIZE_X - 2 - w), (hy + 4), word, FONT_SIZE_1_BOLD, TEXT_ALIGN_LEFT, false);
		aprsMsgSymbol((DISPLAY_SIZE_X - 2 - w - 9), (hy + 5), sym, stateColour);
	}

	// time, age, distance and bearing
	int16_t iy = (hy + 16);
	int16_t x = 2;
	aprsMsgTime(m, now, clock, sizeof(clock), age, sizeof(age));
	if (strcmp(clock, age) != 0)
	{
		snprintf(line, sizeof(line), "%sZ", clock);
		x += aprsMonKeyValue(x, iy, "AT", line, THEME_ITEM_FG_DEFAULT) + 8;
	}
	else
	{
		x += aprsMonKeyValue(x, iy, "AGO", age, THEME_ITEM_FG_DEFAULT) + 8;
	}
	if (aprsMsgDistance(m->peer, word, sizeof(word), &bearing))
	{
		snprintf(line, sizeof(line), "%s %03u", word, bearing);
		aprsMonKeyValue(x, iy, "DST", line, THEME_ITEM_FG_DEFAULT);
	}
	displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
	displayDrawFastHLine(0, (iy + 10), DISPLAY_SIZE_X, true);

	// text: 8x16 when it fits, else the small font
	int16_t ty = (iy + 13);
	uint32_t room = (uint32_t)((DISPLAY_SIZE_Y - APRS_MON_FOOTER_H - 1) - ty);
	uint32_t bigLines = (room / FONT_SIZE_3_HEIGHT);

	displayThemeApply(THEME_ITEM_FG_DEFAULT, THEME_ITEM_BG);
	if (aprsMonWrap(m->text, ((DISPLAY_SIZE_X - 6) / 8), bigLines, ty, FONT_SIZE_3_HEIGHT, FONT_SIZE_3, false) <= bigLines)
	{
		aprsMonWrap(m->text, ((DISPLAY_SIZE_X - 6) / 8), bigLines, ty, FONT_SIZE_3_HEIGHT, FONT_SIZE_3, true);
	}
	else
	{
		ucFont_t small = ((emcomStyleGet() == EMCOM_STYLE_CONTRAST) ? FONT_SIZE_1_BOLD : FONT_SIZE_1);
		aprsMonWrap(m->text, ((DISPLAY_SIZE_X - 6) / 6), (room / (FONT_SIZE_1_HEIGHT + 1)), ty, (FONT_SIZE_1_HEIGHT + 1), small, true);
	}
	displayThemeResetToDefault();

	aprsMonFooter(((m->kind == APRS_MSG_IN_BULLETIN) ? "UP/DN NEXT  RED BACK" : "GRN REPLY UP/DN  RED BACK"), NULL, THEME_ITEM_FG_DEFAULT);
	displayRender();
}
#endif

// Reply / new message: a text typed on the keypad or a canned one
static void aprsMonDrawReply(void)
{
	char line[APRS_MON_CHARS + 1];
	char text[APRS_TEXT_MSG_MAX + 1];
	uint32_t rows = ((DISPLAY_SIZE_Y - APRS_MON_LIST_Y - APRS_MON_FOOTER_H - FONT_SIZE_1_HEIGHT - 2) / FONT_SIZE_1_HEIGHT);
	uint32_t first = ((aprsMonReplyIndex >= rows) ? (aprsMonReplyIndex - rows + 1) : 0);

	aprsMonKeyValue(4, APRS_MON_LIST_Y, "TO", (aprsMonReplyTo[0] ? aprsMonReplyTo : "? (* to type)"), THEME_ITEM_FG_DEFAULT);

	for (uint32_t r = 0; r < rows; r++)
	{
		uint32_t i = (first + r);

		if (i >= APRS_MON_NUM_REPLIES)
		{
			break;
		}

		if (i == 0)
		{
			snprintf(line, sizeof(line), "%s", "> Type a message...");
		}
		else
		{
			fieldAprsReplyGet((int)(i - 1), text);
			snprintf(line, sizeof(line), "%s", text);
		}
		aprsMonPrintRow((APRS_MON_LIST_Y + ((r + 1) * FONT_SIZE_1_HEIGHT) + 2), line, "", (i == aprsMonReplyIndex));
	}

	aprsMonFooter("GRN SEND >EDIT *TO RED", NULL, THEME_ITEM_FG_DEFAULT);
}

// 'text': the text the editor starts with (a canned reply to edit, issue #44), NULL: empty
static void aprsMonEditStart(aprsMonEdit_t stage, const char *text)
{
	aprsMonEditStage = stage;
	if (stage == APRS_MON_EDIT_TO)
	{
		snprintf(APRS_MON_SAVED_TO, APRS_RX_CALL_LEN, "%s", aprsMonReplyTo);
		uiTextEditStart(aprsMonReplyTo, APRS_TEXT_CALL_MAX, true);
	}
	else
	{
		snprintf(aprsMonText, (APRS_TEXT_MSG_MAX + 1), "%s", ((text != NULL) ? text : ""));
		uiTextEditStart(aprsMonText, APRS_TEXT_MSG_MAX, false);
	}
}

// Back to the messages (the new one on top, '?' until the ACK comes) with a notification, as DMR SMS does
static void aprsMonSend(const char *text)
{
	char buf[SCREEN_LINE_BUFFER_SIZE];

	aprsRxSendMessage(aprsMonReplyTo, text);
	snprintf(buf, sizeof(buf), "Sending to\n%s", aprsMonReplyTo);
	uiNotificationShow(NOTIFICATION_TYPE_MESSAGE, NOTIFICATION_ID_MESSAGE, 1500U, buf, false);
	aprsMonReplyActive = false;
	aprsMonEditStage = APRS_MON_EDIT_NONE;
	aprsMonView = APRS_MON_VIEW_MESSAGES;
	aprsMonMsgSelected = 0;
#if defined(APRS_MON_READ_VIEW)
	aprsMonReadView = false;
#endif
}

// Recipient / text editor (modal, every key goes to it)
static void aprsMonEditHandleEvent(uiEvent_t *ev)
{
	textEditResult_t res = uiTextEditHandleEvent(ev);

	if (res == TEXT_EDIT_DONE)
	{
		if (aprsMonEditStage == APRS_MON_EDIT_TO)
		{
			if (aprsTextCallsignIsValid(aprsMonReplyTo))
			{
				aprsMonEditStage = APRS_MON_EDIT_NONE; // back to the texts
			}
			else
			{
				soundSetMelody(MELODY_ERROR_BEEP);
				uiTextEditStart(aprsMonReplyTo, APRS_TEXT_CALL_MAX, true);
			}
		}
		else
		{
			if (aprsTextIsValid(aprsMonText, APRS_TEXT_MSG_MAX))
			{
				aprsMonSend(aprsMonText);
			}
			else
			{
				soundSetMelody(MELODY_ERROR_BEEP);
				uiTextEditStart(aprsMonText, APRS_TEXT_MSG_MAX, false);
			}
		}
	}
	else if (res == TEXT_EDIT_CANCEL)
	{
		if (aprsMonEditStage == APRS_MON_EDIT_TO)
		{
			snprintf(aprsMonReplyTo, sizeof(aprsMonReplyTo), "%s", APRS_MON_SAVED_TO);
			if (aprsMonReplyTo[0] == 0)
			{
				aprsMonReplyActive = false; // new message given up
			}
		}
		aprsMonEditStage = APRS_MON_EDIT_NONE;
	}
	else if (res == TEXT_EDIT_NONE)
	{
		return;
	}

	aprsMonDraw();
	if (res != TEXT_EDIT_CHANGED) // typed chars are said by the editor
	{
		voicePromptsInit();
		if (aprsMonEditStage != APRS_MON_EDIT_NONE) // not accepted, still editing
		{
			voicePromptsAppendLanguageString(currentLanguage->error);
			voicePromptsAppendPrompt(PROMPT_SILENCE);
		}
		aprsMonBuildPrompt(true);
		voicePromptsPlay();
	}
}

static void aprsMonSetView(aprsMonView_t view)
{
	aprsMonRawView = false;
	aprsMonDecView = false;
#if defined(APRS_MON_READ_VIEW)
	aprsMonReadView = false;
#endif
	aprsMonView = view;
}

static void aprsMonDraw(void)
{
	static const char *titles[] = { "APRS frames", "APRS stations", "APRS radar", "APRS messages" };
	char line[APRS_MON_CHARS + 1];
	aprsRxStatus_t st;

	if (aprsMonEditStage != APRS_MON_EDIT_NONE)
	{
		if (aprsMonEditStage == APRS_MON_EDIT_TO)
		{
			uiTextEditDraw("APRS message", "TO: callsign (-SSID)");
		}
		else
		{
			snprintf(line, sizeof(line), "TO %s", aprsMonReplyTo);
			uiTextEditDraw("APRS message", line);
		}
		return;
	}

#if defined(APRS_MON_READ_VIEW)
	if (aprsMonReadView && (aprsMonReplyActive == false) && (aprsMonView == APRS_MON_VIEW_MESSAGES))
	{
		aprsRxMessagesMarkRead();
		aprsMonDrawMessageRead();
		if (aprsMonReadView)
		{
			return;
		}
	}
#endif

	aprsRxGetStatus(&st);

	uint32_t unread = aprsRxMessageUnreadCount();
	const char *title = (aprsMonReplyActive ? "APRS message" : (aprsMonRawView ? "APRS raw" : (aprsMonDecView ? "APRS decoded" : titles[aprsMonView])));

	displayClearBuf();
#if defined(HAS_EMCOM_UI)
	if (emcomStyleEnabled() == false)
#endif
	{
		// Classic style: the title is centred, the MSG field on the right needs the room of "APRS "
		if ((unread != 0) && (aprsMonDecView == false))
		{
			title += 5;
		}
	}
	menuDisplayTitle(title);

	// Status strip: state chip, audio level, frames OK / errors, the RX frequency (issue #45)
	int16_t sy = (MENU_HEADER_HEIGHT + 2);
	int16_t x = 2;

	displayThemeApply(THEME_ITEM_BG_HEADER_TEXT, THEME_ITEM_BG);
	displayFillRect(0, MENU_HEADER_HEIGHT, DISPLAY_SIZE_X, (APRS_MON_LIST_Y - 2 - MENU_HEADER_HEIGHT), false);

	switch (st.state)
	{
		case APRS_RX_STATE_LISTENING:
			x += aprsMonChip(x, sy, "RX", THEME_ITEM_FG_RSSI_BAR) + 4;
			break;
		case APRS_RX_STATE_NO_CLOCK:
			x += aprsMonChip(x, sy, "NO CLK", THEME_ITEM_FG_TX_COUNTER) + 4;
			break;
		default:
			x += aprsMonChip(x, sy, ((trxGetMode() != RADIO_MODE_ANALOG) ? "FM ONLY" : "PAUSE"), THEME_ITEM_FG_RSSI_BAR_S9P) + 4;
			break;
	}

	if (st.state == APRS_RX_STATE_LISTENING)
	{
		// audio level, 20 px
		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG_HEADER_TEXT);
		displayDrawRect(x, (sy + 1), 22, 6, true);
		displayThemeApply(THEME_ITEM_FG_RSSI_BAR, THEME_ITEM_BG_HEADER_TEXT);
		displayFillRect((x + 1), (sy + 2), (int16_t)((st.levelPercent * 20U) / 100U), 4, false);
		x += 26;
	}

	// "144.800" (42 px): the frequency the decoder listens on, right aligned
	uint32_t freq = currentChannelData->rxFreq; // 10 Hz units
	snprintf(line, sizeof(line), "%u.%03u", (unsigned)(freq / 100000U), (unsigned)((freq % 100000U) / 100U));
	int16_t freqX = (int16_t)(DISPLAY_SIZE_X - 2 - (int16_t)(strlen(line) * 6));
	displayThemeApply(THEME_ITEM_FG_RX_FREQ, THEME_ITEM_BG_HEADER_TEXT);
	displayPrintCore(freqX, sy, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);

	aprsBeaconWait_t bcnWait = aprsBeaconingWaitReason();
	if (bcnWait != APRS_BEACON_WAIT_NONE)
	{
		// Fork: an automatic beacon is held, say why instead of the frame counts
		snprintf(line, sizeof(line), "BCN %s", aprsBeaconingWaitText(bcnWait));
		if ((x + (int16_t)((strlen(line) * 6) + 4)) > (freqX - 2))
		{
			snprintf(line, sizeof(line), "%s", aprsBeaconingWaitText(bcnWait));
		}
		aprsMonChip(x, sy, line, THEME_ITEM_FG_RSSI_BAR_S9P);
	}
	else
	{
		snprintf(line, sizeof(line), "OK%u E%u", (unsigned)st.framesOk, (unsigned)st.crcErrors);
		if ((x + (int16_t)(strlen(line) * 6)) > (freqX - 4))
		{
			snprintf(line, sizeof(line), "%u/%u", (unsigned)st.framesOk, (unsigned)st.crcErrors); // big counts
		}
		displayThemeApply(THEME_ITEM_FG_HEADER_TEXT, THEME_ITEM_BG_HEADER_TEXT);
		displayPrintCore(x, sy, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
	}

	displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
	displayDrawFastHLine(0, (APRS_MON_LIST_Y - 2), DISPLAY_SIZE_X, true);
	displayThemeResetToDefault();

	// Right of the title: the position of the open frame, else unread messages, else the view position
	if (aprsMonDecView)
	{
		if (aprsMonRawGone)
		{
			snprintf(line, sizeof(line), "old");
		}
		else
		{
			snprintf(line, sizeof(line), "%u/%u", (unsigned)(aprsMonSelected + 1), (unsigned)aprsRxHistoryCount());
		}
	}
	else if (unread)
	{
		snprintf(line, sizeof(line), "MSG %u", (unsigned)unread);
		aprsMonChip((DISPLAY_SIZE_X - 2 - (int16_t)((strlen(line) * 6) + 4)), 4, line, THEME_ITEM_FG_RX_FREQ);
		line[0] = 0;
	}
	else if (aprsMonReplyActive == false)
	{
		snprintf(line, sizeof(line), "%d/%d", (int)(aprsMonView + 1), (int)APRS_MON_VIEW_MAX);
	}
	else
	{
		line[0] = 0;
	}
	if (line[0] != 0)
	{
		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG_MENU_NAME);
		displayPrintCore((DISPLAY_SIZE_X - 3 - (int16_t)(strlen(line) * 6)), 4, line, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
		displayThemeResetToDefault();
	}

	if (aprsMonReplyActive)
	{
		aprsMonDrawReply();
	}
	else if (aprsMonRawView)
	{
		aprsMonDrawRaw();
	}
	else if (aprsMonDecView)
	{
		aprsMonDrawDecoded();
	}
	else
	{
		switch (aprsMonView)
		{
			case APRS_MON_VIEW_MESSAGES:
				aprsRxMessagesMarkRead();
#if defined(APRS_MON_READ_VIEW)
				if (emcomStyleEnabled() && (aprsRxMessageCount() > 0))
				{
					aprsMonDrawMessagesEmcom();
					break;
				}
#endif
				aprsMonDrawMessages();
				break;
			case APRS_MON_VIEW_STATIONS:
				aprsMonDrawStations();
				break;
			case APRS_MON_VIEW_RADAR:
				aprsMonDrawRadar();
				break;
			default:
				aprsMonDrawFrames();
				break;
		}
	}

	displayRender();
}

// Returns true when the event was consumed by the monitor
// --- Voice prompts: what the screen shows, spelled where there is no recording ----------
static void aprsMonSayMessage(const aprsRxMsgEntry_t *m)
{
	static const char *status[] = { "", "", "WAIT", "ACK", "REJ", "NO ACK", "NOT SENT" };

	if (m->kind == APRS_MSG_IN_BULLETIN)
	{
		voicePromptsAppendString("BLN");
	}
	else
	{
		voicePromptsAppendPrompt((m->kind >= APRS_MSG_OUT_PENDING) ? PROMPT_TRANSMIT : PROMPT_RECEIVE);
	}
	voicePromptsAppendString(m->peer);
	voicePromptsAppendPrompt(PROMPT_SILENCE);
	if (m->kind < (sizeof(status) / sizeof(status[0])))
	{
		voicePromptsAppendString(status[m->kind]);
		voicePromptsAppendPrompt(PROMPT_SILENCE);
	}
	voicePromptsAppendString(m->text);
}

static void aprsMonSayStation(const aprsRxStation_t *st, uint32_t now)
{
	double myLat, myLon;

	voicePromptsAppendString(st->name);
	voicePromptsAppendPrompt(PROMPT_SILENCE);
	if (st->hasPos && aprsRxOwnPosition(&myLat, &myLon))
	{
		voicePromptsAppendDistanceKm(aprsRxDistanceKm(myLat, myLon, st->lat, st->lon));
		voicePromptsAppendInteger((int32_t)((unsigned)(aprsRxBearingDeg(myLat, myLon, st->lat, st->lon) + 0.5) % 360U));
		voicePromptsAppendPrompt(PROMPT_DEGREES);
		voicePromptsAppendPrompt(PROMPT_SILENCE);
	}
	if (st->speedKmh >= 0)
	{
		voicePromptsAppendInteger(st->speedKmh);
		voicePromptsAppendPrompt(PROMPT_KMPH);
		voicePromptsAppendPrompt(PROMPT_SILENCE);
	}
	voicePromptsAppendAge((now - st->lastMs) / 1000U);
}

// Appends the prompt of the current state; 'header': with the view name (entry, view change)
static void aprsMonBuildPrompt(bool header)
{
	static const char *views[] = { "FRAMES", "STATIONS", "RADAR", "MESSAGES" };
	uint32_t now = ticksGetMillis();

	if (aprsMonEditStage != APRS_MON_EDIT_NONE)
	{
		if (aprsMonEditStage == APRS_MON_EDIT_TO)
		{
			voicePromptsAppendString("TO");
			voicePromptsAppendPrompt(PROMPT_SILENCE);
			voicePromptsAppendString(aprsMonReplyTo);
		}
		else
		{
			voicePromptsAppendString("TEXT");
			voicePromptsAppendPrompt(PROMPT_SILENCE);
			voicePromptsAppendString(aprsMonText); // a canned reply opened with RIGHT, as in DMR SMS
		}
		return;
	}

	if (aprsMonReplyActive)
	{
		if (header)
		{
			voicePromptsAppendString("TO");
			voicePromptsAppendPrompt(PROMPT_SILENCE);
			voicePromptsAppendString(aprsMonReplyTo);
			voicePromptsAppendPrompt(PROMPT_SILENCE);
		}
		if (aprsMonReplyIndex == 0)
		{
			voicePromptsAppendString("TYPE MESSAGE");
		}
		else
		{
			char text[APRS_TEXT_MSG_MAX + 1];

			fieldAprsReplyGet((int)(aprsMonReplyIndex - 1), text);
			voicePromptsAppendString(text);
		}
		return;
	}

#if defined(APRS_MON_READ_VIEW)
	if (aprsMonReadView && (aprsMonView == APRS_MON_VIEW_MESSAGES))
	{
		const aprsRxMsgEntry_t *m = aprsRxMessageGet(aprsMonMsgSelected);

		if (m)
		{
			aprsMonSayMessage(m);
			voicePromptsAppendPrompt(PROMPT_SILENCE);
			voicePromptsAppendAge((now - m->timeMs) / 1000U);
		}
		return;
	}
#endif

	if (aprsMonRawView)
	{
		uint32_t textLen = aprsRxFormatTnc2(&aprsMonRawFrame, aprsMonText, sizeof(aprsMonText));
		uint32_t offset = (aprsMonRawScroll * APRS_MON_CHARS);

		if (header)
		{
			voicePromptsAppendString("RAW");
			voicePromptsAppendPrompt(PROMPT_SILENCE);
		}
		if (offset < textLen)
		{
			voicePromptsAppendString(&aprsMonText[offset]); // from the top line on, as long as it fits
		}
		else
		{
			voicePromptsAppendString("HEX");
		}
		return;
	}

	if (aprsMonDecView)
	{
		aprsRxDecoded_t d;
		char locator[8];
		char dist[12];

		aprsMonDecode(&aprsMonRawFrame, &d, locator, sizeof(locator), dist, sizeof(dist));
		voicePromptsAppendString(d.name);
		voicePromptsAppendPrompt(PROMPT_SILENCE);
		voicePromptsAppendString(d.type);
		voicePromptsAppendPrompt(PROMPT_SILENCE);
		for (const char *f = d.fields; *f != 0; )
		{
			char item[40];
			const char *end = strchr(f, '\n');

			snprintf(item, sizeof(item), "%.*s", (int)(end - f), f);
			*strchr(item, APRS_DECODE_FIELD_SEP) = ' ';
			voicePromptsAppendString(item);
			voicePromptsAppendPrompt(PROMPT_SILENCE);
			f = (end + 1);
		}
		if (dist[0])
		{
			voicePromptsAppendString(dist);
			voicePromptsAppendPrompt(PROMPT_SILENCE);
		}
		voicePromptsAppendString(d.rest);
		return;
	}

	if (header)
	{
		voicePromptsAppendPrompt(PROMPT_SILENCE);
		voicePromptsAppendLanguageString(currentLanguage->APRS);
		voicePromptsAppendString(views[aprsMonView]);
		voicePromptsAppendPrompt(PROMPT_SILENCE);
	}

	switch (aprsMonView)
	{
		case APRS_MON_VIEW_FRAMES:
		{
			const aprsRxFrame_t *f = aprsRxHistoryGet(aprsMonSelected);

			if (f == NULL)
			{
				voicePromptsAppendLanguageString(currentLanguage->list_empty);
			}
			else // as in the list: the values, then the text as received
			{
				aprsRxDecoded_t d;
				char locator[8];
				char dist[12];
				char line[APRS_MON_CHARS + 1];

				aprsMonDecode(f, &d, locator, sizeof(locator), dist, sizeof(dist));
				aprsMonSummary(&d, locator, dist, line);
				voicePromptsAppendString(d.name);
				voicePromptsAppendPrompt(PROMPT_SILENCE);
				voicePromptsAppendAge((now - f->timeMs) / 1000U);
				voicePromptsAppendPrompt(PROMPT_SILENCE);
				voicePromptsAppendString(d.type);
				voicePromptsAppendPrompt(PROMPT_SILENCE);
				voicePromptsAppendString(line);
				voicePromptsAppendPrompt(PROMPT_SILENCE);
				snprintf(line, sizeof(line), "%.*s", APRS_MON_CHARS, d.rest);
				voicePromptsAppendString(line);
			}
		}
		break;

		case APRS_MON_VIEW_STATIONS:
		case APRS_MON_VIEW_RADAR:
		{
			const aprsRxStation_t *st = aprsRxStationGet(aprsMonStationIndex());

			if (st == NULL)
			{
				voicePromptsAppendLanguageString(currentLanguage->list_empty);
			}
			else
			{
				aprsMonSayStation(st, now);
			}
		}
		break;

		default:
		{
			const aprsRxMsgEntry_t *m = aprsRxMessageGet(aprsMonMsgSelected);

			if (m == NULL)
			{
				voicePromptsAppendLanguageString(currentLanguage->list_empty);
			}
			else
			{
				aprsMonSayMessage(m);
			}
		}
		break;
	}
}

static void aprsMonAnnounce(bool header)
{
	voicePromptsInit();
	aprsMonBuildPrompt(header);
	voicePromptsPlay();
}

static bool aprsMonHandleEvent(uiEvent_t *ev)
{
	bool header = false; // the view / dialog changed: say its name

	if ((ev->events & KEY_EVENT) == 0)
	{
		return false;
	}

	if (aprsMonEditStage != APRS_MON_EDIT_NONE)
	{
		aprsMonEditHandleEvent(ev);
		return true;
	}

	if (BUTTONCHECK_DOWN(ev, BUTTON_SK2))
	{
		return false; // SK2 + number: quickkeys
	}

	if (aprsMonReplyActive)
	{
		if (KEYCHECK_PRESS(ev->keys, KEY_UP) && (aprsMonReplyIndex > 0))
		{
			aprsMonReplyIndex--;
		}
		else if (KEYCHECK_PRESS(ev->keys, KEY_DOWN) && ((aprsMonReplyIndex + 1) < APRS_MON_NUM_REPLIES))
		{
			aprsMonReplyIndex++;
		}
		else if (KEYCHECK_SHORTUP(ev->keys, KEY_GREEN) || KEYCHECK_SHORTUP(ev->keys, KEY_RIGHT))
		{
			// GREEN sends the canned reply as it is, RIGHT opens it in the editor first (issue #44)
			char text[APRS_TEXT_MSG_MAX + 1];

			text[0] = 0;
			if (aprsMonReplyIndex > 0)
			{
				fieldAprsReplyGet((int)(aprsMonReplyIndex - 1), text);
			}

			if (aprsMonReplyTo[0] == 0)
			{
				aprsMonEditStart(APRS_MON_EDIT_TO, NULL);
			}
			else if (KEYCHECK_SHORTUP(ev->keys, KEY_GREEN) && (text[0] != 0))
			{
				aprsMonSend(text);
			}
			else
			{
				aprsMonEditStart(APRS_MON_EDIT_TEXT, text);
			}
		}
		else if (KEYCHECK_SHORTUP(ev->keys, KEY_STAR))
		{
			aprsMonEditStart(APRS_MON_EDIT_TO, NULL);
		}
		else if (KEYCHECK_SHORTUP(ev->keys, KEY_RED))
		{
			aprsMonReplyActive = false;
			header = true;
		}
		else
		{
			return true; // modal
		}
		aprsMonDraw();
		aprsMonAnnounce(header);
		return true;
	}

#if defined(APRS_MON_READ_VIEW)
	if (aprsMonReadView)
	{
		const aprsRxMsgEntry_t *m = aprsRxMessageGet(aprsMonMsgSelected);

		if ((KEYCHECK_SHORTUP(ev->keys, KEY_RED) || KEYCHECK_SHORTUP(ev->keys, KEY_STAR)))
		{
			aprsMonReadView = false;
			aprsMonDraw();
			aprsMonAnnounce(true);
			return true;
		}
		if (KEYCHECK_PRESS(ev->keys, KEY_UP) || KEYCHECK_PRESS(ev->keys, KEY_DOWN))
		{
			uint32_t sel = aprsMonMsgSelected;

			if (KEYCHECK_PRESS(ev->keys, KEY_UP) && (sel > 0))
			{
				sel--;
			}
			else if (KEYCHECK_PRESS(ev->keys, KEY_DOWN) && ((sel + 1) < aprsRxMessageCount()))
			{
				sel++;
			}
			m = aprsRxMessageGet(sel);
			if (m)
			{
				aprsMonMsgSelected = sel;
				aprsMsgRemember(m);
			}
			aprsMonDraw();
			aprsMonAnnounce(false);
			return true;
		}
		if (KEYCHECK_SHORTUP(ev->keys, KEY_GREEN) && (m != NULL) && (m->kind == APRS_MSG_IN_BULLETIN))
		{
			return true; // no reply to a bulletin (GREEN does not leave the screen from here)
		}
	}
	else if (KEYCHECK_SHORTUP(ev->keys, KEY_STAR) && (aprsMonRawView == false) && (aprsMonView == APRS_MON_VIEW_MESSAGES) &&
			emcomStyleEnabled() && (aprsRxMessageCount() > 0))
	{
		const aprsRxMsgEntry_t *m = aprsRxMessageGet(aprsMonMsgSelected);

		aprsMonReadView = true;
		aprsMsgRemember(m);
		aprsMonDraw();
		aprsMonAnnounce(false);
		return true;
	}
#endif

	if (KEYCHECK_SHORTUP(ev->keys, KEY_GREEN) && (aprsMonDecView == false))
	{
		const char *to = NULL;

		if (aprsMonView == APRS_MON_VIEW_MESSAGES)
		{
			const aprsRxMsgEntry_t *m = aprsRxMessageGet(aprsMonMsgSelected);
			if (m && (m->kind != APRS_MSG_IN_BULLETIN))
			{
				to = m->peer;
			}
		}
		else if ((aprsMonView == APRS_MON_VIEW_STATIONS) || (aprsMonView == APRS_MON_VIEW_RADAR))
		{
			const aprsRxStation_t *st = aprsRxStationGet(aprsMonStationIndex());
			if (st)
			{
				to = st->name;
			}
		}

		if (to == NULL)
		{
			return false; // GREEN: leave the screen
		}
		snprintf(aprsMonReplyTo, sizeof(aprsMonReplyTo), "%s", to);
		aprsMonReplyActive = true;
		aprsMonReplyIndex = 0;
		aprsMonDraw();
		aprsMonAnnounce(true);
		return true;
	}

	if (KEYCHECK_SHORTUP(ev->keys, KEY_1) && (aprsMonDecView == false))
	{
		// New message: recipient typed on the keypad, then a text
		aprsMonReplyTo[0] = 0;
		aprsMonReplyActive = true;
		aprsMonReplyIndex = 0;
		aprsMonEditStart(APRS_MON_EDIT_TO, NULL);
		aprsMonDraw();
		aprsMonAnnounce(true);
		return true;
	}

	if (KEYCHECK_SHORTUP(ev->keys, KEY_9))
	{
		aprsMonSetEnabled(false);
		menuSystemPopPreviousMenu();
		return true;
	}
#if defined(APRS_MON_WAYPOINT)
	else if (KEYCHECK_LONGDOWN(ev->keys, KEY_STAR) && (aprsMonRawView == false) &&
			((aprsMonView == APRS_MON_VIEW_STATIONS) || (aprsMonView == APRS_MON_VIEW_RADAR)))
	{
		// long '*': the waypoint, also saved in the list (GPS > Waypoint > '*') under the callsign
		const aprsRxStation_t *st = aprsRxStationGet(aprsMonStationIndex());
		if (st && st->hasPos)
		{
			char buf[SCREEN_LINE_BUFFER_SIZE];
			int slot;

			gpsWaypointSet(st->lat, st->lon);
			slot = fieldWaypointAdd(st->lat, st->lon, st->name, FIELD_WAYPOINT_FLAG_APRS);
			if (slot >= 0)
			{
				snprintf(buf, sizeof(buf), "Saved WP%d\n%.8s", (slot + 1), st->name);
				soundSetMelody(MELODY_ACK_BEEP);
			}
			else
			{
				snprintf(buf, sizeof(buf), "Waypoint: %s\nlist full", st->name);
				soundSetMelody(MELODY_ERROR_BEEP);
			}
			uiNotificationShow(NOTIFICATION_TYPE_MESSAGE, NOTIFICATION_ID_MESSAGE, 2000U, buf, false);
			aprsMonDraw();
			voicePromptsSayString(buf);
			return true;
		}
		else
		{
			soundSetMelody(MELODY_ERROR_BEEP);
		}
	}
#endif
	else if (KEYCHECK_SHORTUP(ev->keys, KEY_HASH))
	{
		aprsMonSetView((aprsMonView + 1) % APRS_MON_VIEW_MAX);
		header = true;
	}
	else if (KEYCHECK_SHORTUP(ev->keys, KEY_STAR))
	{
		header = true;
		if (aprsMonRawView)
		{
			aprsMonRawView = false;
		}
		else if (aprsMonDecView)
		{
			aprsMonRawView = true;
			aprsMonRawScroll = 0;
		}
		else if (aprsMonView == APRS_MON_VIEW_FRAMES)
		{
			aprsMonDecOpen();
		}
#if defined(APRS_MON_WAYPOINT)
		else if ((aprsMonView == APRS_MON_VIEW_STATIONS) || (aprsMonView == APRS_MON_VIEW_RADAR))
		{
			const aprsRxStation_t *st = aprsRxStationGet(aprsMonStationIndex());
			if (st && st->hasPos)
			{
				char buf[SCREEN_LINE_BUFFER_SIZE];

				gpsWaypointSet(st->lat, st->lon);
				snprintf(buf, sizeof(buf), "Waypoint: %s", st->name);
				uiNotificationShow(NOTIFICATION_TYPE_MESSAGE, NOTIFICATION_ID_MESSAGE, 1500U, buf, false);
				soundSetMelody(MELODY_ACK_BEEP);
				aprsMonDraw();
				voicePromptsSayString(buf);
				return true;
			}
		}
#endif
	}
	else if (KEYCHECK_SHORTUP(ev->keys, KEY_0))
	{
		switch (aprsMonView)
		{
			case APRS_MON_VIEW_MESSAGES:
				aprsRxMessagesClear();
				aprsMonMsgSelected = 0;
				break;

			default:
				aprsRxHistoryClear();
				aprsMonRawView = false;
				aprsMonDecView = false;
				aprsMonSelected = 0;
				aprsMonStationName[0] = 0;
				break;
		}
	}
	else if (KEYCHECK_PRESS(ev->keys, KEY_UP) || KEYCHECK_PRESS(ev->keys, KEY_DOWN))
	{
		int dir = (KEYCHECK_PRESS(ev->keys, KEY_UP) ? -1 : 1);

		if (aprsMonRawView)
		{
			if (dir < 0)
			{
				if (aprsMonRawScroll > 0)
				{
					aprsMonRawScroll--;
				}
			}
			else
			{
				aprsMonRawScroll++; // clamped when drawing
			}
		}
		else if (aprsMonDecView)
		{
			// First through the lines of this frame, then to the next / previous one
			if ((dir > 0) && aprsMonDecMore)
			{
				aprsMonDecScroll++;
			}
			else if ((dir < 0) && (aprsMonDecScroll > 0))
			{
				aprsMonDecScroll--;
			}
			else if (aprsMonRawGone)
			{
				aprsMonDecOpen(); // the frame shown is gone: the oldest one left
			}
			else if ((dir < 0) && (aprsMonSelected > 0))
			{
				aprsMonSelected--;
				aprsMonDecOpen();
			}
			else if ((dir > 0) && ((aprsMonSelected + 1) < aprsRxHistoryCount()))
			{
				aprsMonSelected++;
				aprsMonDecOpen();
			}
		}
		else if (aprsMonView == APRS_MON_VIEW_MESSAGES)
		{
			if ((dir < 0) && (aprsMonMsgSelected > 0))
			{
				aprsMonMsgSelected--;
			}
			else if ((dir > 0) && ((aprsMonMsgSelected + 1) < aprsRxMessageCount()))
			{
				aprsMonMsgSelected++;
			}
		}
		else if (aprsMonView == APRS_MON_VIEW_FRAMES)
		{
			if ((dir < 0) && (aprsMonSelected > 0))
			{
				aprsMonSelected--;
			}
			else if ((dir > 0) && ((aprsMonSelected + 1) < aprsRxHistoryCount()))
			{
				aprsMonSelected++;
			}
		}
		else
		{
			if (aprsMonStationName[0] == 0)
			{
				aprsMonStationSelect(0);
			}
			aprsMonStationMove(dir, (aprsMonView == APRS_MON_VIEW_RADAR));
		}
	}
	else if (KEYCHECK_SHORTUP(ev->keys, KEY_RED) && aprsMonDecView)
	{
		// RED goes back one step: raw, decoded, list
		if (aprsMonRawView)
		{
			aprsMonRawView = false;
		}
		else
		{
			aprsMonDecView = false;
		}
		header = true;
	}
	else if (KEYCHECK_SHORTUP(ev->keys, KEY_GREEN) && aprsMonDecView)
	{
		return true; // GREEN has no function here and does not leave the screen
	}
	else
	{
		return false;
	}

	aprsMonDraw();
	aprsMonAnnounce(header);
	return true;
}

// Also called when the screen is left by a long RED or a jump to the main screen (issue #36)
static void aprsMonExitCallback(void *data)
{
	UNUSED_PARAMETER(data);
	aprsMonSetEnabled(false);
}

menuStatus_t menuAPRSRx(uiEvent_t *ev, bool isFirstRun)
{
	if (isFirstRun)
	{
		menuDataGlobal.numItems = 0;
		menuSystemRegisterExitCallback(aprsMonExitCallback, NULL);
		aprsMonSetEnabled(true);
		aprsMonDraw();
		voicePromptsInit();
		aprsMonBuildPrompt(true);
		promptsPlayNotAfterTx();
		return MENU_STATUS_SUCCESS;
	}

	if (ev->hasEvent)
	{
		if ((ev->events & BUTTON_EVENT) && repeatVoicePromptOnSK1(ev))
		{
			return MENU_STATUS_SUCCESS;
		}

		if ((ev->events & FUNCTION_EVENT) && (ev->function == FUNC_REDRAW))
		{
			aprsMonDraw();
		}
		else if ((ev->events & KEY_EVENT) && (aprsMonHandleEvent(ev) == false))
		{
			if (KEYCHECK_SHORTUP(ev->keys, KEY_GREEN) || KEYCHECK_SHORTUP(ev->keys, KEY_RED))
			{
				aprsMonSetEnabled(false);
				menuSystemPopPreviousMenu();
				return MENU_STATUS_SUCCESS;
			}
			else if (KEYCHECK_SHORTUP_NUMBER(ev->keys) && BUTTONCHECK_DOWN(ev, BUTTON_SK2))
			{
				saveQuickkeyMenuIndex(ev->keys.key, menuSystemGetCurrentMenuNumber(), 0, 0);
			}
		}
	}

	if (menuSystemGetCurrentMenuNumber() == MENU_APRS_RX) // still here (not left by a key above)
	{
		aprsMonUpdate(ev->time);
	}

	return MENU_STATUS_SUCCESS;
}

#else
menuStatus_t menuAPRSRx(uiEvent_t *ev, bool isFirstRun)
{
	UNUSED_PARAMETER(ev);
	UNUSED_PARAMETER(isFirstRun);
	menuSystemPopPreviousMenu();
	return MENU_STATUS_SUCCESS;
}
#endif
