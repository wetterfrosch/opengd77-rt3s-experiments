/*
 * Fork: Decoders screen (main menu > Decoders), by Marcin SP7TQ. The tone decoders that run on
 * the FM RX audio next to the APRS decoder (functions/aprsRx.c, toneRxDecoders.c), one view each,
 * cycled with '#':
 *   DTMF  decoded digits (large font), sequences also go to the event log
 *   CW    decoded text, speed and tone
 *   STQC  Digitex / Platan selcalls (receive only): address / command and the tones as sent
 * '0' clears the current view. The capture runs while this screen is open (as on APRS RX) and,
 * with APRS RX in the background, all the time.
 *
 * Use of this source code or binary releases for commercial purposes is
 * strictly forbidden (see license.txt).
 */

// Fork: menus as tiles in the geometry of the keypad, see menuTiles.h
#include <string.h>
#include "user_interface/uiGlobals.h"
#include "user_interface/uiUtilities.h"
#include "user_interface/uiLocalisation.h"
#include "user_interface/menuTiles.h"
#include "functions/sound.h"

#if defined(HAS_MENU_TILES)

#define TILE_CHARS        6
#define BOX_MS          2000U  // the box with the values goes away
#define HINT_Y            88  // under the second row of tiles

static const menuTiles_t *layout = NULL; // NULL: the current menu has no tiles
static bool listView;                    // the entries of the tile that holds currentItemIndex
static bool selecting;
static bool knobUsed;                    // on a tile with more settings: GREEN saves instead of opening it
static int8_t pressedTile;               // its number key again: the other settings of the tile
static bool ownTitle;
static const char *pathTitle;
static bool counting;                    // stepping through the values, see valueList()
static bool listShown;                   // the box with the values is on the screen
static int16_t cell;                     // while counting: place of the value in the list, below 0: do not draw
static uint8_t boxX, boxW;
static uint8_t selectedColumn;           // of the selected tile on the screen
static int16_t numbers;                  // while counting: values that are numbers
static uint32_t boxMs;
static int8_t noValues;                  // setting with too many values to count them
static bool quiet;                       // no voice prompts
static int16_t listAt;                   // place of the current value
static uint8_t valueLen;
static bool hold;                        // the screen is not complete yet: displayRender() waits
static uint16_t valueHash;               // text of the selected entry: did a key change it?
static char selectedText[SCREEN_LINE_BUFFER_SIZE + 4];
static bool selectedHasValue;            // the knob changes it
static int8_t selectedValueStart;        // of the value in selectedText, 0: none

// Tile 0 .. 11: key, and its place on the screen (row * 4 + column)
static const char tileKeys[] = "1234567890*#";
static const uint8_t tileCells[MENU_TILES_MAX] = { 0, 1, 2, 4, 5, 6, 8, 9, 10, 7, 3, 11 };

void menuTilesPosition(int tile, int16_t *x, int16_t *y)
{
	*x = (int16_t)(2 + ((tileCells[tile] % 4) * (TILE_W + 1)));
	*y = (int16_t)(MENU_HEADER_HEIGHT + 2 + ((tileCells[tile] / 4) * (TILE_H + 1)));
}

char menuTilesKey(int tile)
{
	return tileKeys[tile];
}

int menuTilesFromKey(char key)
{
	const char *p = ((key != 0) ? strchr(tileKeys, key) : NULL);

	return ((p != NULL) ? (int)(p - tileKeys) : -1);
}

int menuTilesStep(int tile, int numTiles, int step)
{
	int cell = tileCells[tile];

	for (int n = 0; n < MENU_TILES_MAX; n++)
	{
		cell = ((cell + MENU_TILES_MAX + step) % MENU_TILES_MAX);
		for (int t = 0; t < numTiles; t++)
		{
			if (tileCells[t] == cell)
			{
				return t;
			}
		}
	}
	return tile;
}

static void softKeyLabel(int column, const char *text, themeItem_t colour)
{
	int16_t x = (int16_t)(2 + (column * (TILE_W + 1)));

	displayThemeApply(colour, THEME_ITEM_BG_MENU_NAME);
	displayFillRect(x, TILE_SOFTKEYS_Y, TILE_W, 1, false); // the colour of the key
	displayPrintCore((x + ((TILE_W - ((int16_t)strlen(text) * 6)) / 2)), (TILE_SOFTKEYS_Y + 3), text, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
}

void menuTilesSoftKeys(const char *green, bool arrows, const char *red)
{
	displayThemeApply(THEME_ITEM_BG_MENU_NAME, THEME_ITEM_BG);
	displayFillRect(0, TILE_SOFTKEYS_Y, DISPLAY_SIZE_X, (DISPLAY_SIZE_Y - TILE_SOFTKEYS_Y), false);
	softKeyLabel(0, green, THEME_ITEM_FG_RSSI_BAR);
	softKeyLabel(3, red, THEME_ITEM_FG_TX_COUNTER);
	if (arrows)
	{
		int16_t y = (TILE_SOFTKEYS_Y + 3);
		int16_t up = (2 + (TILE_W + 1) + (TILE_W / 2));
		int16_t down = (up + TILE_W + 1);

		displayThemeApply(THEME_ITEM_FG_MENU_NAME, THEME_ITEM_BG_MENU_NAME);
		displayFillTriangle(up, y, (up - 5), (y + 5), (up + 5), (y + 5), true);
		displayFillTriangle(down, (y + 5), (down - 5), y, (down + 5), y, true);
	}
	displayThemeResetToDefault();
}

void menuTilesInfo(const char *text)
{
	displayThemeApply(THEME_ITEM_FG_MENU_NAME, THEME_ITEM_BG);
	displayPrintCore(4, TILE_INFO_Y, text, FONT_SIZE_3, TEXT_ALIGN_LEFT, false);
	displayThemeResetToDefault();
}

static bool isItem(uint32_t mask, int item)
{
	return ((item >= 0) && (item < 32) && ((mask & MENU_TILE_BIT(item)) != 0));
}

static bool applies(int item)
{
	return ((layout->applies == NULL) || layout->applies(item));
}

static int tileOf(int item)
{
	for (int t = 0; t < layout->numTiles; t++)
	{
		for (int i = 0; (i < MENU_TILE_ITEMS_MAX) && (layout->tiles[t].items[i] != MENU_TILE_END); i++)
		{
			if (layout->tiles[t].items[i] == item)
			{
				return t;
			}
		}
	}
	return 0;
}

static int getRows(int tile, uint8_t *rows)
{
	int n = 0;

	for (int i = 0; (i < MENU_TILE_ITEMS_MAX) && (n < MENU_TILE_ROWS_MAX) && (layout->tiles[tile].items[i] != MENU_TILE_END); i++)
	{
		if (applies(layout->tiles[tile].items[i]))
		{
			rows[n++] = layout->tiles[tile].items[i];
		}
	}
	return n;
}

// The entry a tile stands for: the first one that applies (or the first one, n/a)
static int firstItem(int tile)
{
	uint8_t rows[MENU_TILE_ROWS_MAX];

	return ((getRows(tile, rows) > 0) ? rows[0] : layout->tiles[tile].items[0]);
}

// One entry: set on the tile itself. A typed one needs its own screen
static bool isSingle(int tile)
{
	return ((layout->tiles[tile].items[1] == MENU_TILE_END) && (isItem(layout->typed, layout->tiles[tile].items[0]) == false));
}

// The tile has more settings than the one on it
static bool hasMore(int tile)
{
	uint8_t rows[MENU_TILE_ROWS_MAX];

	return (getRows(tile, rows) > 1);
}

// Nothing to set on the tile itself: its key opens it at once
static bool opensAtOnce(int tile)
{
	return ((isSingle(tile) == false) && ((layout->tiles[tile].items[1] == MENU_TILE_END) || isItem(layout->noKnob, firstItem(tile))));
}

// GREEN opens the tile
static bool greenOpens(int tile)
{
	return ((listView == false) && (opensAtOnce(tile) || (hasMore(tile) && (knobUsed == false))));
}

// A line to type in, alone on the screen
static bool isTypingLine(void)
{
	return (listView && (layout->tiles[tileOf(menuDataGlobal.currentItemIndex)].items[1] == MENU_TILE_END));
}

// A quickkey is being set or carried out: the page shows the selected entry alone
static bool isQuickkeyView(void)
{
	return ((menuDataGlobal.menuOptionsSetQuickkey != 0) || (menuDataGlobal.menuOptionsTimeout > 0));
}

void menuTilesOpen(const menuTiles_t *newLayout)
{
	menuDataGlobal.menuOptionsSetQuickkey = 0;
	menuDataGlobal.menuOptionsTimeout = 0;
	layout = newLayout;
	listView = false;
	selecting = false;
	knobUsed = false;
	listShown = true; // the first tick draws the slider
	boxMs = (ticksGetMillis() - BOX_MS);
	noValues = -1;
	pressedTile = -1;
	if (menuDataGlobal.currentItemIndex == 0)
	{
		menuDataGlobal.currentItemIndex = firstItem(0); // start on tile 1, entry 0 can be anywhere
	}
}

void menuTilesSetLayout(const menuTiles_t *newLayout)
{
	layout = newLayout;
}

void menuTilesClose(void)
{
	ownTitle = false;
	layout = NULL;
}

const char *menuTilesPath(void)
{
	return (ownTitle ? pathTitle : NULL);
}

bool menuTilesOwnTitle(void)
{
	bool own = ownTitle;

	ownTitle = false;
	return own;
}

bool menuTilesInList(void)
{
	return listView;
}

void menuTilesSetList(bool list)
{
	listView = list;
}

bool menuTilesSelectingItem(void)
{
	return selecting;
}

const char *menuTilesTitle(const char *pageTitle)
{
	int tile = tileOf(menuDataGlobal.currentItemIndex);

	ownTitle = (counting == false); // no title then
	pathTitle = (listView ? pageTitle : NULL);
	if (listView)
	{
		return layout->tiles[tile].name;
	}
	if (isQuickkeyView() == false)
	{
		menuDataGlobal.currentItemIndex = firstItem(tile);
	}
	return pageTitle;
}

bool menuTilesHoldsRender(void)
{
	return (hold || counting);
}

bool menuTilesQuiet(void)
{
	return (counting || quiet);
}

bool menuTilesCounting(void)
{
	return counting;
}

int menuTilesItem(int loopOffset)
{
	if (counting)
	{
		return ((loopOffset == MENU_START_ITERATION_VALUE) ? menuDataGlobal.currentItemIndex : MENU_OFFSET_AFTER_LAST_ENTRY);
	}
	if (isQuickkeyView())
	{
		return ((loopOffset == 0) ? menuDataGlobal.currentItemIndex : MENU_OFFSET_BEFORE_FIRST_ENTRY);
	}

	if (listView == false)
	{
		int tile = (loopOffset - MENU_START_ITERATION_VALUE);

		return ((tile < layout->numTiles) ? firstItem(tile) : MENU_OFFSET_AFTER_LAST_ENTRY);
	}

	uint8_t rows[MENU_TILE_ROWS_MAX];
	int n = getRows(tileOf(menuDataGlobal.currentItemIndex), rows);
	int r = (isTypingLine() ? loopOffset : (loopOffset - MENU_START_ITERATION_VALUE)); // the line: in the middle, its cursor is there

	if (r < 0)
	{
		return MENU_OFFSET_BEFORE_FIRST_ENTRY;
	}
	return ((r < n) ? rows[r] : MENU_OFFSET_AFTER_LAST_ENTRY);
}

// The selection is grey: green, orange and red are left to the values. The mono and contrast styles
// do not tell anything by colour, they keep the inverse selection.
static bool selectionIsInverse(void)
{
	return (emcomStyleEnabled() && emcomShapeCues());
}

// Between the background and a colour of the theme (tenths of it), so it suits day, night and own themes
static uint16_t greyOf(themeItem_t colour, uint32_t tenths)
{
	uint16_t fg, bg, grey = 0;

	displayThemeApply(colour, THEME_ITEM_BG);
	displayGetForegroundAndBackgroundColours(&fg, &bg);
	fg = __builtin_bswap16(fg);
	bg = __builtin_bswap16(bg);
	for (int shift = 0; shift <= 11; shift += ((shift == 0) ? 5 : 6)) // 5, 6, 5 bits
	{
		uint16_t mask = ((shift == 5) ? 0x3F : 0x1F);

		grey |= (uint16_t)((((((fg >> shift) & mask) * tenths) + (((bg >> shift) & mask) * (10U - tenths))) / 10U) << shift);
	}
	return __builtin_bswap16(grey);
}

static uint16_t selectionGrey(void)
{
	return greyOf(THEME_ITEM_FG_DECORATION, 4);
}

void menuTilesCursorColours(void)
{
	uint16_t fg, bg;

	if (selectionIsInverse())
	{
		displayThemeApply(THEME_ITEM_BG, THEME_ITEM_BG_MENU_ITEM_SELECTED);
		return;
	}
	bg = selectionGrey();
	displayThemeApply(THEME_ITEM_FG_MENU_ITEM, THEME_ITEM_BG);
	displayGetForegroundAndBackgroundColours(&fg, &(uint16_t){ 0 });
	displaySetForegroundAndBackgroundColours(fg, bg);
}

static void drawBackground(int16_t x, int16_t y, int16_t w, int16_t h, bool selected)
{
	if (selected == false)
	{
		return;
	}
	if (selectionIsInverse())
	{
		displayThemeApply(THEME_ITEM_BG_MENU_ITEM_SELECTED, THEME_ITEM_BG);
		displayFillRect(x, y, w, h, false);
		return;
	}
	displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG); // light edge
	displayFillRect(x, y, w, h, false);
	uint16_t grey = selectionGrey();
	displaySetForegroundAndBackgroundColours(grey, grey);
	displayFillRect((x + 1), (y + 1), (w - 2), (h - 2), false);
}

static void drawText(int16_t x, int16_t y, const char *text, ucFont_t font, themeItem_t colour, bool selected)
{
	displayThemeApply(colour, THEME_ITEM_BG);
	displayPrintCore(x, y, text, font, TEXT_ALIGN_LEFT, (selected && selectionIsInverse()));
}

// The value can be cut to the width of a tile (translated words)
static bool isWord(const char *value, const char *word)
{
	return ((strcmp(value, word) == 0) || ((strlen(value) == TILE_CHARS) && (strncmp(value, word, TILE_CHARS) == 0)));
}

static themeItem_t onOffColour(const char *value, themeItem_t other)
{
	if (selectionIsInverse()) // mono, contrast: no colours
	{
		return other;
	}
	return (isWord(value, currentLanguage->on) ? TILE_GOOD : (isWord(value, currentLanguage->off) ? TILE_FAULT : other));
}

static themeItem_t valueColour(int item, bool onTile, const char *value, themeItem_t neutral)
{
	themeItem_t colour = ((layout->colour != NULL) ? layout->colour(item, onTile) : TILE_NEUTRAL);

	if (strcmp(value, currentLanguage->n_a) == 0)
	{
		return THEME_ITEM_FG_DECORATION;
	}
	if (selectionIsInverse())
	{
		return neutral;
	}
	return ((colour == TILE_WARNING) ? colour : onOffColour(value, ((colour != TILE_NEUTRAL) ? colour : neutral)));
}

static void drawTypingLine(int loopOffset, const char *text)
{
	int16_t y = (DISPLAY_Y_POS_MENU_ENTRY_HIGHLIGHT + (loopOffset * MENU_ENTRY_HEIGHT));

	drawBackground(0, y, DISPLAY_SIZE_X, MENU_ENTRY_HEIGHT, true);
	drawText(DISPLAY_X_POS_MENU_TEXT_OFFSET, y, text, FONT_SIZE_3, THEME_ITEM_FG_MENU_ITEM, true); // menuUpdateCursor() counts from here
	displayThemeResetToDefault();
}

static const char *rowName(int item, const char *other)
{
	for (const menuTileRowName_t *r = layout->rowNames; (r != NULL) && (r->name[0] != 0); r++)
	{
		if (r->item == item)
		{
			return r->name;
		}
	}
	return other;
}

static uint16_t hashOf(const char *p)
{
	uint16_t hash = 0;

	for (; *p; p++)
	{
		hash = (uint16_t)((hash * 31U) + (uint8_t)*p);
	}
	return hash;
}

// The values of a setting while the knob is turned, on the page itself: words in a box beside the tile, numbers as a
// slider in the line at the bottom. Nothing has to be closed: all keys work as if it was not there
#define BOX_ROW_H         10
#define BOX_ROWS           8
#define LIST_MAX         320
#define LIST_MAX_MS     150U
#define LIST_STATE_SIZE  256
#define SLIDER_MIN         4  // fewer numbers are a list

// "67.0Hz", "-3dB", "+ 1:00", "D023N"
static bool isNumber(const char *p)
{
	while ((*p == '-') || (*p == '+') || (*p == ' ') || (*p == 'D'))
	{
		p++;
	}
	return ((*p >= '0') && (*p <= '9'));
}

static void drawBoxRow(int item, const char *text, bool selected)
{
	int16_t y = (int16_t)(MENU_HEADER_HEIGHT + 5 + (cell * BOX_ROW_H));
	char buf[SCREEN_LINE_BUFFER_SIZE];

	snprintf(buf, sizeof(buf), "%.*s", ((boxW - 8) / 6), text);
	if (selected)
	{
		drawBackground((boxX + 1), (y - 1), (boxW - 2), BOX_ROW_H, true);
	}
	drawText((boxX + 4), y, buf, (selected ? FONT_SIZE_1_BOLD : FONT_SIZE_1), valueColour(item, false, text, THEME_ITEM_FG_MENU_ITEM), selected);
	displayThemeResetToDefault();
}

bool menuTilesDrawEntry(int loopOffset, int item, const char *entryText, int32_t optStart)
{
	char value[SCREEN_LINE_BUFFER_SIZE + 1];

	if ((layout == NULL) || isQuickkeyView())
	{
		return false;
	}

	if (counting)
	{
		const char *p = (entryText + ((optStart > 0) ? optStart : 0));

		valueHash = hashOf(p);
		valueLen = (uint8_t)SAFE_MAX(valueLen, strlen(p));
		numbers += (isNumber(p) ? 1 : 0);
		if (cell >= 0)
		{
			drawBoxRow(item, p, (cell == listAt));
		}
		return true;
	}

	if (item == menuDataGlobal.currentItemIndex)
	{
		valueHash = hashOf(entryText + ((optStart > 0) ? optStart : 0));
		snprintf(selectedText, sizeof(selectedText), "%s", entryText);
		selectedHasValue = ((optStart > 0) || isItem(layout->toggles, item));
		selectedValueStart = (int8_t)((optStart > 0) ? optStart : 0);
	}

	if (listView)
	{
		if (isTypingLine())
		{
			drawTypingLine(loopOffset, entryText);
			return true;
		}
	}

	int k = (loopOffset - MENU_START_ITERATION_VALUE);
	const char *name = (listView ? rowName(item, "") : layout->tiles[k].name);
	int16_t x, y;
	bool selected = (item == menuDataGlobal.currentItemIndex);
	char num[2] = { menuTilesKey(k), 0 };

	menuTilesPosition(k, &x, &y);
	if (selected)
	{
		selectedColumn = (tileCells[k] % 4);
	}

	value[0] = 0;
	if (listView || (layout->value == NULL) || (layout->value(k, value, sizeof(value)) == false))
	{
		const char *p = (entryText + ((optStart > 0) ? optStart : 0));

		while (*p == ' ')
		{
			p++;
		}
		if ((optStart <= 0) && (strlen(p) > TILE_CHARS)) // an entry without a value, only its name
		{
			p = "...";
		}
		snprintf(value, sizeof(value), "%s", p);
	}
	value[TILE_CHARS] = 0;

	drawBackground(x, y, TILE_W, TILE_H, selected);
	if (selected == false)
	{
		displayThemeApply(THEME_ITEM_BG_HEADER_TEXT, THEME_ITEM_BG);
		displayFillRect(x, y, TILE_W, TILE_H, false);
	}

	if ((listView == false) && hasMore(k))
	{
		drawText((x + TILE_W - 8), (y + 1), "+", FONT_SIZE_1, (selected ? THEME_ITEM_FG_MENU_ITEM : THEME_ITEM_FG_DECORATION), selected);
	}

	// number green, name light grey, value white or in its colour
	int16_t nameX = (x + ((TILE_W - ((int16_t)strlen(name) * 6)) / 2));

	if (selectionIsInverse())
	{
		themeItem_t colour = (selected ? THEME_ITEM_FG_MENU_ITEM : THEME_ITEM_FG_DECORATION);

		drawText((x + 2), (y + 1), num, FONT_SIZE_1, colour, selected);
		drawText(nameX, (y + 9), name, FONT_SIZE_1, colour, selected);
	}
	else
	{
		uint16_t grey = greyOf(THEME_ITEM_FG_MENU_ITEM, 7);

		drawText((x + 2), (y + 1), num, FONT_SIZE_1, TILE_GOOD, false);
		displaySetForegroundAndBackgroundColours(grey, grey);
		displayPrintCore(nameX, (y + 9), name, FONT_SIZE_1, TEXT_ALIGN_LEFT, false);
	}
	drawText((x + ((TILE_W - ((int16_t)strlen(value) * 6)) / 2)), (y + 18), value, FONT_SIZE_1_BOLD, valueColour(item, (listView == false), value, THEME_ITEM_FG_MENU_ITEM), selected);
	displayThemeResetToDefault();
	return true;
}

static void redraw(uiEvent_t *ev, void (*pageHandler)(uiEvent_t *ev));

static void copyState(uint8_t *buf, bool restore)
{
	const menuTileState_t settings[] = { { &nonVolatileSettings, sizeof(nonVolatileSettings) }, { NULL, 0 } };
	const menuTileState_t *parts[] = { settings, layout->state };

	for (int p = 0; p < 2; p++)
	{
		for (const menuTileState_t *s = parts[p]; (s != NULL) && (s->size != 0); s++)
		{
			memcpy((restore ? s->data : buf), (restore ? buf : s->data), s->size);
			buf += s->size;
		}
	}
}

static void stepValue(char key, void (*pageHandler)(uiEvent_t *ev))
{
	uiEvent_t k = { .events = KEY_EVENT, .hasEvent = true };

	k.keys.key = key;
	k.keys.event = (KEY_MOD_UP | KEY_MOD_PRESS);
	pageHandler(&k);
}

// Turns the knob until the value does not change any more. Returns the number of steps, below 0: too many
static int walk(char key, uint32_t start, void (*pageHandler)(uiEvent_t *ev))
{
	int steps = 0;
	uint16_t before;

	do
	{
		before = valueHash;
		stepValue(key, pageHandler);
		if ((++steps > LIST_MAX) || ((ticksGetMillis() - start) > LIST_MAX_MS))
		{
			return -1;
		}
	}
	while (valueHash != before);
	return (steps - 1);
}

// low, high: MHz at the ends, 0: none
static void drawSlider(int at, int last, int item, int low, int high)
{
	const char *value = &selectedText[selectedValueStart];
	int16_t x = ((high != 0) ? 28 : 4);
	int16_t width = (DISPLAY_SIZE_X - (2 * x));
	int16_t w = (int16_t)(((width - 2) * at) / last);

	displayThemeApply(THEME_ITEM_BG, THEME_ITEM_BG);
	displayFillRect(0, (TILE_INFO_Y - 1), DISPLAY_SIZE_X, (TILE_SOFTKEYS_Y - TILE_INFO_Y + 1), false);
	drawText(4, TILE_INFO_Y, selectedText, FONT_SIZE_1, THEME_ITEM_FG_MENU_NAME, false);
	displayThemeApply(THEME_ITEM_BG, THEME_ITEM_BG);
	displayFillRect((4 + ((selectedValueStart - 1) * 6)), TILE_INFO_Y, (DISPLAY_SIZE_X - 4 - ((selectedValueStart - 1) * 6)), FONT_SIZE_1_HEIGHT, false); // the value goes to the right
	drawText((DISPLAY_SIZE_X - 4 - ((int16_t)strlen(value) * 6)), TILE_INFO_Y, value, FONT_SIZE_1_BOLD, valueColour(item, false, value, THEME_ITEM_FG_MENU_ITEM), false);

	displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
	displayDrawFastHLine(x, (TILE_INFO_Y + 12), width, true);
	if (high != 0)
	{
		char mhz[8];

		snprintf(mhz, sizeof(mhz), "%d", low);
		drawText(4, (TILE_INFO_Y + 9), mhz, FONT_SIZE_1, THEME_ITEM_FG_DECORATION, false);
		snprintf(mhz, sizeof(mhz), "%d", high);
		drawText((DISPLAY_SIZE_X - 22), (TILE_INFO_Y + 9), mhz, FONT_SIZE_1, THEME_ITEM_FG_DECORATION, false);
	}
	displayThemeApply(TILE_GOOD, THEME_ITEM_BG);
	displayFillRect(x, (TILE_INFO_Y + 11), w, 3, false);
	displayThemeApply(THEME_ITEM_FG_MENU_ITEM, THEME_ITEM_BG);
	displayFillRect((x - 2 + w), (TILE_INFO_Y + 9), 5, 7, false);
	displayThemeResetToDefault();
}

// The page only knows how to go to the next value, so this goes to the first one and counts up to the last one. For
// the box it goes there once more to draw them. Then all is put back
static void showValues(void (*pageHandler)(uiEvent_t *ev), bool turned)
{
	uint8_t state[LIST_STATE_SIZE], first[LIST_STATE_SIZE];
	uint32_t start = ticksGetMillis();
	int item = menuDataGlobal.currentItemIndex;
	int at, last;

	copyState(state, false);
	counting = true;
	cell = -1;
	valueLen = 0;
	at = walk(KEY_LEFT, start, pageHandler);
	copyState(first, false);
	numbers = 0;
	last = ((at < 0) ? -1 : walk(KEY_RIGHT, start, pageHandler));
	bool slider = ((last >= (SLIDER_MIN - 1)) && ((numbers * 2) > last));

	if (last < 0)
	{
		noValues = (int8_t)item;
	}
	else if (turned && (last > 1) && (slider == false)) // two values: the tile says it all
	{
		int rows = SAFE_MIN(BOX_ROWS, (last + 1));
		int top = CLAMP((at - (rows / 2)), 0, (last + 1 - rows));
		bool outside = ((selectedColumn == 0) || (selectedColumn == 3));

		boxW = (uint8_t)SAFE_MIN(((valueLen * 6) + 10), (outside ? 117 : 78)); // the selected tile stays visible
		boxX = (uint8_t)((selectedColumn < 2) ? (DISPLAY_SIZE_X - 2 - boxW) : 2);
		displayThemeApply(THEME_ITEM_FG_DECORATION, THEME_ITEM_BG);
		displayFillRect((boxX - 1), (MENU_HEADER_HEIGHT + 2), (boxW + 2), ((rows * BOX_ROW_H) + 4), false);
		displayThemeApply(THEME_ITEM_BG, THEME_ITEM_BG);
		displayFillRect(boxX, (MENU_HEADER_HEIGHT + 3), boxW, ((rows * BOX_ROW_H) + 2), false);

		copyState(first, true);
		listAt = (int16_t)(at - top);
		cell = (int16_t)-top;
		redraw(&(uiEvent_t){ .hasEvent = true }, pageHandler);
		for (cell++; cell < rows; cell++)
		{
			stepValue(KEY_RIGHT, pageHandler);
		}
		listShown = true;
		boxMs = ticksGetMillis();
	}
	copyState(state, true);
	counting = false;
	menuDataGlobal.currentItemIndex = item;
	if (slider)
	{
		drawSlider(at, last, item, 0, 0);
	}
	displayThemeResetToDefault();
}

// Draws the page (or turns the knob on it), then the slider or the box over it
static void showPage(uiEvent_t *ev, void (*pageHandler)(uiEvent_t *ev), bool turned)
{
	int menuNum = menuSystemGetCurrentMenuNumber();

	if (counting)
	{
		pageHandler(ev);
		return;
	}
	hold = true;
	pageHandler(ev);
	int item = menuDataGlobal.currentItemIndex;

	if ((menuSystemGetCurrentMenuNumber() == menuNum) && (isQuickkeyView() == false) && selectedHasValue && (item != noValues) &&
			(listView || (opensAtOnce(tileOf(item)) == false)))
	{
		uint32_t value, low, high;

		if ((layout->range != NULL) && layout->range(item, &value, &low, &high))
		{
			drawSlider((int)((value - low) / 100U), (int)((high - low) / 100U), item, (int)(low / 100000U), (int)(high / 100000U));
		}
		else if (isItem(~(layout->typed | layout->noKnob | layout->actions | layout->toggles), item))
		{
			showValues(pageHandler, turned);
		}
	}
	hold = false;
	displayRender();
}

// Before each event of a menu: the box goes away by itself
void menuTilesTick(uiEvent_t *ev)
{
	if (listShown && (layout != NULL) && (ev->hasEvent == false) && ((ticksGetMillis() - boxMs) >= BOX_MS))
	{
		ev->events = FUNCTION_EVENT;
		ev->function = FUNC_REDRAW;
		ev->hasEvent = true;
	}
}

static void drawHint(int16_t y, const char *text)
{
	drawText(4, y, text, FONT_SIZE_1, THEME_ITEM_FG_DECORATION, false);
	displayThemeResetToDefault();
}

void menuTilesFinish(void)
{
	int item = menuDataGlobal.currentItemIndex;
	int tile = tileOf(item);
	const char *green;
	const char *hint;

	if (counting || isQuickkeyView())
	{
		return;
	}

	green = ((layout->greenKey != NULL) ? layout->greenKey(item) : NULL);
	if (greenOpens(tile) || isItem(layout->actions, item))
	{
		green = "OPEN";
	}
	menuTilesSoftKeys(((green != NULL) ? green : "OK"), (isTypingLine() == false), "BACK");

	hint = ((layout->hint != NULL) ? layout->hint(item) : NULL);
	if (isTypingLine())
	{
		drawHint((TILE_SOFTKEYS_Y - 11), ((hint != NULL) ? hint : "Keys: type"));
		return;
	}

	bool isLong = (strlen(selectedText) > 17); // the whole value: in small letters when it is too wide
	ucFont_t font = (isLong ? FONT_SIZE_1 : FONT_SIZE_3);
	int16_t y = (TILE_INFO_Y + (isLong ? 5 : 0));

	drawText(4, y, selectedText, font, THEME_ITEM_FG_MENU_NAME, false);
	if (selectedValueStart > 0) // again, in its colour
	{
		const char *value = &selectedText[selectedValueStart];

		drawText((4 + (selectedValueStart * (isLong ? 6 : 8))), y, value, font, valueColour(item, false, value, THEME_ITEM_FG_MENU_ITEM), false);
	}
	if (selectedHasValue && (isItem((layout->actions | layout->noKnob), item) == false) && (listView || (opensAtOnce(tile) == false)))
	{
		drawText((DISPLAY_SIZE_X - 14), (TILE_INFO_Y + 5), "<>", FONT_SIZE_1_BOLD, THEME_ITEM_FG_DECORATION, false); // the knob
	}
	displayThemeResetToDefault();

	if (listView)
	{
		if ((hint == NULL) && isItem(layout->typed, item))
		{
			hint = "#: type the value";
		}
		if (hint != NULL)
		{
			drawHint(HINT_Y, hint);
		}
	}
}

static void redraw(uiEvent_t *ev, void (*pageHandler)(uiEvent_t *ev))
{
	uiEvent_t r = *ev;

	r.keys.key = 0;
	r.keys.event = 0;
	r.buttons = 0;
	r.events = FUNCTION_EVENT;
	r.function = FUNC_REDRAW;
	selecting = true;
	menuDataGlobal.newOptionSelected = true;
	showPage(&r, pageHandler, false);
	selecting = false;
}

// The other one of two values: RIGHT, or LEFT when RIGHT changed nothing
static void switchValue(uiEvent_t *ev, void (*pageHandler)(uiEvent_t *ev))
{
	uiEvent_t k = *ev;
	int menuNum = menuSystemGetCurrentMenuNumber();
	uint16_t before;

	redraw(ev, pageHandler);
	before = valueHash;

	k.keys.event = (KEY_MOD_UP | KEY_MOD_PRESS); // the pages take RIGHT / LEFT on the press or on the release
	k.keys.key = KEY_RIGHT;
	pageHandler(&k);
	if ((valueHash == before) && (menuSystemGetCurrentMenuNumber() == menuNum) && isItem(layout->toggles, menuDataGlobal.currentItemIndex))
	{
		k.keys.key = KEY_LEFT;
		pageHandler(&k);
	}
}

static void openTile(uiEvent_t *ev, int tile, void (*pageHandler)(uiEvent_t *ev))
{
	uint8_t rows[MENU_TILE_ROWS_MAX];

	knobUsed = false;
	pressedTile = -1;
	menuDataGlobal.currentItemIndex = firstItem(tile);
	if (getRows(tile, rows) > 0)
	{
		listView = true;
	}
	else
	{
		nextKeyBeepMelody = (int16_t *)MELODY_ERROR_BEEP; // all n/a
	}
	redraw(ev, pageHandler);
}

static void step(uiEvent_t *ev, int n, void (*pageHandler)(uiEvent_t *ev))
{
	int tile = tileOf(menuDataGlobal.currentItemIndex);

	knobUsed = false;
	pressedTile = -1;
	if (listView == false)
	{
		menuDataGlobal.currentItemIndex = firstItem(menuTilesStep(tile, layout->numTiles, n));
	}
	else
	{
		uint8_t rows[MENU_TILE_ROWS_MAX];
		int count = getRows(tile, rows);

		for (int i = 0; i < count; i++)
		{
			if (rows[i] == menuDataGlobal.currentItemIndex)
			{
				menuDataGlobal.currentItemIndex = rows[menuTilesStep(i, count, n)];
				break;
			}
		}
	}
	redraw(ev, pageHandler);
}

static void digit(uiEvent_t *ev, int n, void (*pageHandler)(uiEvent_t *ev))
{
	if (listView == false)
	{
		if ((n < 0) || (n >= layout->numTiles))
		{
			return;
		}
		if (opensAtOnce(n) || ((pressedTile == n) && hasMore(n)))
		{
			openTile(ev, n, pageHandler);
			return;
		}
		if (pressedTile != n)
		{
			knobUsed = false;
		}
		pressedTile = (int8_t)n;
		menuDataGlobal.currentItemIndex = firstItem(n);
		if (isSingle(n) == false)
		{
			redraw(ev, pageHandler); // the knob sets it, also when it has two values
			return;
		}
	}
	else
	{
		uint8_t rows[MENU_TILE_ROWS_MAX];

		if ((n < 0) || (n >= getRows(tileOf(menuDataGlobal.currentItemIndex), rows)))
		{
			return;
		}
		menuDataGlobal.currentItemIndex = rows[n];
	}

	if (isItem(layout->picks, menuDataGlobal.currentItemIndex))
	{
		uiEvent_t k = *ev;

		k.keys.key = KEY_GREEN;
		pageHandler(&k);
	}
	else if (isItem((layout->toggles | layout->actions), menuDataGlobal.currentItemIndex))
	{
		switchValue(ev, pageHandler);
	}
	else
	{
		redraw(ev, pageHandler);
	}
}

void menuTilesHandleEvent(uiEvent_t *ev, void (*pageHandler)(uiEvent_t *ev))
{
	int tile = tileOf(menuDataGlobal.currentItemIndex);
	bool sk2 = (BUTTONCHECK_DOWN(ev, BUTTON_SK2) != 0);

	if (ev->events & FUNCTION_EVENT)
	{
		// A quickkey on an entry opens its tile. Entry 0 without a function is also what the main menu
		// stores for the page as a whole
		if ((QUICKKEY_TYPE(ev->function) == QUICKKEY_MENU) && (ev->function != FUNC_REDRAW) && (QUICKKEY_FUNCTIONID(ev->function) == 0))
		{
			int item = QUICKKEY_ENTRYID(ev->function);
			int t = tileOf(item);

			listView = ((item != 0) && (firstItem(t) != MENU_TILE_END) && (isSingle(t) == false) && applies(item));
		}
		quiet = listShown; // it has been said already
		listShown = false;
		if (ev->function == FUNC_REDRAW)
		{
			showPage(ev, pageHandler, false);
		}
		else
		{
			pageHandler(ev);
		}
		quiet = false;
		return;
	}

	if (((ev->events & KEY_EVENT) == 0) || isQuickkeyView())
	{
		pageHandler(ev);
		return;
	}
	menuDataGlobal.menuOptionsTimeout = 0; // -1: a quickkey has just been set

	if (isTypingLine() && (KEYCHECK_SHORTUP(ev->keys, KEY_RED) == false))
	{
		if ((ev->keys.key != KEY_UP) && (ev->keys.key != KEY_DOWN)) // nothing above or below
		{
			pageHandler(ev);
		}
		return;
	}

	listShown = false;
	bool isDigit = ((ev->keys.key >= KEY_0) && (ev->keys.key <= KEY_9));
	int keyTile = menuTilesFromKey(ev->keys.key);

	// '*' and '#' are tiles too, but not rows of a list: they have other uses there
	if (isDigit || ((listView == false) && (keyTile >= 0) && (keyTile < layout->numTiles)))
	{
		if (EVENTCHECK_SHORTUP(ev->keys) == false)
		{
			return;
		}
		if ((sk2 == false) || (isDigit == false))
		{
			digit(ev, keyTile, pageHandler);
		}
		else if ((listView == false) && (isSingle(tile) == false) && (layout->noQuickkeys == false))
		{
			saveQuickkeyMenuIndex(ev->keys.key, menuSystemGetCurrentMenuNumber(), menuDataGlobal.currentItemIndex, 0); // opens the tile
			menuDataGlobal.menuOptionsTimeout = 0;
		}
		else
		{
			pageHandler(ev);
		}
		return;
	}

	if (KEYCHECK_PRESS(ev->keys, KEY_DOWN))
	{
		step(ev, 1, pageHandler);
		return;
	}
	if (KEYCHECK_PRESS(ev->keys, KEY_UP))
	{
		step(ev, -1, pageHandler);
		return;
	}

	if (listView)
	{
		if (KEYCHECK_SHORTUP(ev->keys, KEY_RED))
		{
			listView = false;
			redraw(ev, pageHandler);
			return;
		}
	}
	else if (isSingle(tile) == false)
	{
		uint8_t rows[MENU_TILE_ROWS_MAX];

		if (KEYCHECK_SHORTUP(ev->keys, KEY_GREEN) && (sk2 == false) && greenOpens(tile))
		{
			openTile(ev, tile, pageHandler);
			return;
		}
		if ((ev->keys.key == KEY_LEFT) || (ev->keys.key == KEY_RIGHT))
		{
			if (opensAtOnce(tile) || (getRows(tile, rows) == 0))
			{
				return; // no value to set on this tile
			}
			knobUsed = true;
		}
	}

	if ((ev->keys.key == KEY_LEFT) || (ev->keys.key == KEY_RIGHT))
	{
		showPage(ev, pageHandler, ((ev->keys.event & (KEY_MOD_UP | KEY_MOD_PRESS)) != 0));
		return;
	}
	pageHandler(ev);
}

#endif
