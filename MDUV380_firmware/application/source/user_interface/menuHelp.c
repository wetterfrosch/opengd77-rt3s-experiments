/*
 * Fork: see menuHelp.h. The texts of all pages are here, this file is in the flash after the codec (linker script)
 */
#include <stdio.h>
#include <string.h>
#include "user_interface/menuHelp.h"
#include "user_interface/menuTiles.h"
#include "functions/aprs.h"
#include "functions/aprsRx.h"
#include "functions/fieldData.h"
#include "user_interface/uiGlobals.h"
#include "user_interface/uiUtilities.h"
#include "utils.h"

#if defined(HAS_MENU_TILES)

// One text per entry, in the order of the enum of the page
static const char *const general[] =
{
	"How long to press a key for its second function.",
	"How fast a held key repeats.",
	"Locks the keypad by itself after this time.",
	"How the radio works as a hotspot with a PC or Raspberry Pi: MMDVM or BlueDV.",
	"Corrects the temperature shown.",
	"Corrects the battery voltage shown.",
	"Saves battery: the receiver sleeps in between. Higher saves more, but the start of a call can be cut.",
	"On: hold SK1 to switch the radio on. No accidents in a bag.",
	"Switches the radio off after this time without a key.",
	"Yes: a received signal also keeps the radio on.",
	"Satellite screen: change the frequency by hand or automatically (Doppler).",
	"GPS receiver, if your radio has one.",
	"On: channels can not be changed on the radio.",
	"On: the keypad lock also locks the volume knob.",
};

static const char *const radio[] =
{
	"Where you may transmit. On: US amateur bands. CPS: the limits of your codeplug. Off: no limit.",
	"On: the radio never transmits.",
	"DMR: how long to stay with a call after its signal is gone.",
	"How long the scan waits on a signal before it goes on.",
	"How long the scan listens on each channel. Longer finds more, shorter is faster.",
	"What the scan does on a signal. Hold: stays while it lasts. Pause: goes on after the delay. Stop: ends.",
	"Starts to scan when the radio is switched on.",
	"On: one squelch for all bands.",
	"Squelch on VHF. Higher: only strong signals open it.",
#if ! (defined(PLATFORM_MD9600) || defined(PLATFORM_MD380))
	"Squelch on 220 MHz.",
#endif
	"Squelch on UHF.",
	"On: press PTT once to talk, again to stop. Goes on without your finger!",
	"What to do with private DMR calls. PTT: accept with PTT.",
	"Power for the level +W-. A raw value for the output stage, not watts.",
	"DMR check sums. Off also plays damaged or odd signals.",
	"10W: only for radios with a 10 W output stage.",
};

static const char *const sound[] =
{
	"Beeps before the time-out ends your transmission.",
	"Loudness of the key beeps.",
	"Beep at the start or the end of your DMR transmission.",
	"Beep when a signal or a DMR call begins or ends.",
	"Beep when another DMR station starts to talk.",
	"Microphone level on DMR.",
	"Microphone level on FM.",
	"Level of your voice that starts a transmission with VOX.",
	"How long VOX goes on transmitting after you stop talking.",
	"Silent, beeps, or a voice that reads the menus.",
	"DMR: makes quiet and loud stations equally loud.",
};

static const char *const display[] =
{
	"Letter style of the screen.",
	"Brightness by day.",
	"Brightness at night.",
	"Brightness when the light is off.",
	"When the light goes on. Auto: keys and calls.",
	"How long the light stays on.",
	"Swaps light and dark.",
	"Night colours by themselves when it gets dark.",
	"Whose name comes first for a DMR caller: contact (Ct), ID database (DB) or talker alias (TA).",
	"Caller on one or two lines.",
	"Shows the time in the top line.",
	"Battery in the top line in percent or volts.",
	"Shows time slot (TS) or power in the top line.",
	"Shows a bar when you change the volume.",
	"Off: the LEDs stay dark.",
	"Your time zone, for the local time.",
	"Zulu (UTC), local time, or both.",
	"Opens the screen to set the time.",
	"Distance to the repeater, if both positions are known.",
	"Keeps the last DMR caller on the screen.",
	"Look of the screens: classic, EMCOM, black and white, or high contrast.",
	"Preset: colours of the style. Custom: colours of your own theme.",
};

static const char *const aprs[] =
{
	"When to send your position. Manual: with a key. PTT: with each transmission. Auto: at intervals. Smart: by speed and turns.",
	"Power for the beacons. Main: as set for the radio.",
	"Position from the channel, the radio or the GPS.",
	"First interval of the automatic beacons.",
	"On: the interval gets longer while you do not move.",
	"On: short format, less air time.",
#if defined(RATE_MESSAGE_FEATURE)
	"Comment only in every n-th beacon.",
#endif
	"Smart: interval when you are slow.",
	"Smart: interval when you are fast.",
	"Smart: below this speed the slow interval is used.",
	"Smart: above this speed the fast interval is used.",
	"Smart: a turn of this angle sends a beacon.",
	"Smart: the slower you are, the more you must turn. Higher: more.",
	"Smart: least time between two turn beacons.",
#if defined(HAS_FIELD_TOOLS)
	"Text that goes with your position.",
	"Your own short texts for APRS messages.",
#endif
	"One APRS config of the codeplug for all channels.",
#if defined(HAS_APRS_DIGI)
	"Repeats APRS packets of others. Own: only by your call. Fill: also WIDE1-1. Wide: all, for a high antenna. Transmits by itself!",
	"Number after your callsign for the repeater. The callsign is the radio name.",
	"Second name the repeater listens to. Empty: none.",
	"Longest path that is repeated: WIDE1 or WIDE2.",
	"Power of the repeated packets.",
	"Most packets it repeats in one minute.",
#endif
};

static const char *const channel[] =
{
	"Name of the channel, up to 16 letters.",
	"Receive frequency. The knob changes only Rx, by one step. Second page, #: type it.",
	"Transmit frequency. The knob changes only Tx, by one step. Second page, #: type it.",
	"FM or DMR.",
	"If the channel has a position, for the distance.",
	"Latitude of the station.",
	"Longitude of the station.",
	"Your DMR ID on this channel. None: that of the radio.",
	"Colour code, the same as the repeater.",
	"Time slot of the repeater, 1 or 2.",
	"List of the groups you hear.",
	"Who you call: group or person.",
	"Tone (CTCSS or DCS) a station must send, or you hear nothing. None: hear all.",
	"Tone (CTCSS or DCS) that opens the repeater.",
	"25 kHz: normal FM. 12.5 kHz: narrow FM, for a tight channel grid.",
	"Step of the knob for the frequency.",
	"Time-out: ends a transmission after this time.",
	"Rx only. Yes: this channel never transmits.",
	"Zone skip. Yes: left out when you scan the zone.",
	"All skip. Yes: left out when you scan all channels.",
	"Transmits when you talk, without PTT.",
	"Power on this channel. Main: as set for the radio.",
	"Squelch on this channel. Main: as set for the radio.",
	"Beeps on this channel.",
	"Battery saving on this channel.",
	"Talker alias: sends your call or position on time slot 1.",
	"Talker alias: sends your call or position on time slot 2.",
	"APRS config of the codeplug for this channel.",
	"DMR direct, without a repeater, also with two frequencies.",
	"Sets Tx to a usual repeater shift from Rx. 0: the same frequency.",
};

static const char *const channelQuick[] =
{
	"Copies the channel to the VFO.",
	"Overwrites the channel with the VFO. Asks first.",
	"FM: listen only to stations with the right tone.",
	"DMR: which calls you hear. None: all.",
	"DMR: finds the colour code by itself.",
	"DMR: listen only to your time slot.",
	"Transmits on the receive frequency, to talk without the repeater.",
	"Chooses the nearest repeater of the zone.",
	"Silences the speaker.",
};

static const char *const vfoQuick[] =
{
	"Changes between VFO A and B.",
	"Swaps receive and transmit frequency.",
	"Transmit frequency becomes the receive frequency.",
	"Receive frequency becomes the transmit frequency.",
	"FM: listen only to stations with the right tone.",
	"DMR: which calls you hear. None: all.",
	"DMR: finds the colour code by itself.",
	"DMR: listen only to your time slot.",
	"Saves the VFO as a new channel.",
	"Finds the tone of the signal you receive.",
	"Listens on VFO A and B in turn.",
	"Locked: the knob changes only Rx, Tx stays.",
	"Silences the speaker.",
};

static const char *const contact[] =
{
	"Name of the contact.",
	"Talk group or DMR ID.",
	"Group, private call, or all.",
	"Time slot for this contact. None: that of the channel.",
};

static const char *const contactActions[] =
{
	"Uses this contact for your next transmission.",
	"Changes name, number and type.",
	"Deletes the contact. Asks first.",
};

static const char *const theme[] =
{
	"Colours by day.",
	"Colours at night.",
};

static const char *const language[] =
{
	"The language in the firmware.",
	"The language loaded with the CPS.",
};

static const char *const quickkeys[] =
{
	"",
	"What SK2 and a number open on the main screen. The knob chooses, GREEN saves all.",
};

static const struct
{
	int                menu;
	const char *const *texts;
	int                count;
} pages[] =
{
#define PAGE(menu, texts) { menu, texts, (sizeof(texts) / sizeof(texts[0])) }
	PAGE(MENU_GENERAL, general),
	PAGE(MENU_RADIO, radio),
	PAGE(MENU_SOUND, sound),
	PAGE(MENU_DISPLAY, display),
	PAGE(MENU_APRS, aprs),
	PAGE(MENU_CHANNEL_DETAILS, channel),
	PAGE(UI_CHANNEL_QUICK_MENU, channelQuick),
	PAGE(UI_VFO_QUICK_MENU, vfoQuick),
	PAGE(MENU_CONTACT_DETAILS, contact),
	PAGE(MENU_CONTACT_LIST_SUBMENU, contactActions),
	PAGE(MENU_THEME, theme),
	PAGE(MENU_LANGUAGE, language),
	PAGE(MENU_QUICKKEYS, quickkeys),
};

// The menus: menu number. The locks and the decoders: string number
static const struct
{
	int         item;
	const char *text;
} menus[] =
{
	{ MENU_ZONE_LIST, "Chooses the zone, a group of channels." },
	{ MENU_CONTACTS_MENU, "DMR and DTMF contacts." },
	{ MENU_CHANNEL_DETAILS, "All settings of this channel or VFO." },
	{ MENU_GROUP_SIGNAL, "What you received: stations heard, signal reports, coverage." },
	{ MENU_OPTIONS, "Settings of the radio." },
	{ MENU_GROUP_DATA, "Receive APRS, messages, pictures, tones and Morse." },
	{ MENU_GROUP_LOCATION, "Where you are, waypoints, satellites." },
	{ MENU_GROUP_EMERGENCY, "Tools for emergency radio." },
	{ MENU_GROUP_INFO, "Event log and state of the radio." },
	{ MENU_STRING_KEYPAD_LOCK, "Locks the keys. Unlock: SK2 and *." },
	{ MENU_STRING_HELP, "This list. In the other menus: hold #, or press it where # has no tile." },
	{ MENU_CONTACT_LIST, "Your DMR contacts: call, change, delete." },
	{ MENU_DTMF_CONTACT_LIST, "Your DTMF contacts: sends their tones." },
	{ MENU_CONTACT_NEW, "Makes a new DMR contact." },
	{ MENU_GENERAL, "Keys, lock, battery, GPS." },
	{ MENU_RADIO, "Transmit, power, scan, squelch." },
	{ MENU_DISPLAY, "Light, style, clock." },
	{ MENU_SOUND, "Beeps, microphone, VOX, voice." },
	{ MENU_LANGUAGE, "Language of the menus." },
	{ MENU_CALIBRATION, "Adjusts the transmitter and receiver. For experts!" },
	{ MENU_THEME, "Your own colours." },
	{ MENU_APRS, "Sends your position." },
	{ MENU_RESET_CUSTOM_DATA, "Deletes themes, boot picture and other extras." },
	{ MENU_QUICKKEYS, "What SK2 and a number open." },
	{ MENU_RSSI_SCREEN, "Signal meter with a graph." },
	{ MENU_LAST_HEARD, "Who you heard last on DMR." },
	{ MENU_RADIO_CHECK, "Rates each signal you receive, for a report." },
	{ MENU_COVERAGE, "Records signal and position on your way." },
	{ MENU_APRS_RX, "Receives APRS: stations, radar, messages." },
	{ MENU_DMR_SMS, "Short messages on DMR." },
	{ MENU_SSTV, "Receives pictures." },
	{ MENU_SSTV_PICTURES, "The pictures you saved." },
	{ MENU_STRING_DECODER_DTMF, "Shows the DTMF tones you receive." },
	{ MENU_STRING_DECODER_CW, "Shows Morse as text." },
	{ MENU_STRING_DECODER_STQC, "Shows STQC selective calls." },
	{ MENU_STRING_DECODER_POCSAG, "Shows pager messages (DAPNET), all or only for your own numbers." },
	{ MENU_GPS, "Satellites, position, waypoints." },
	{ MENU_POSITION, "Your position as MGRS, UTM, degrees and locator." },
	{ MENU_WAYPOINTS, "Places you saved, with distance." },
	{ MENU_SATELLITE, "Passes of satellites, with Doppler." },
	{ MENU_PACE, "Four channels for an emergency: primary to last resort." },
	{ MENU_NET_CONTROL, "For the leader of a net: who is there." },
	{ MENU_SKED, "Reminds you to listen at a time." },
	{ MENU_EVENT_LOG, "What happened, with time." },
	{ MENU_RADIO_INFOS, "Battery, temperature, time." },
	{ MENU_FIRMWARE_INFO, "Version and authors." },
};

#define ROWS        11
#define ROW_CHARS   24
#define TEXT_X      14

static int16_t top = -1;       // first line on the screen, below 0: closed
static int16_t openMenu;

static const char *findText(int menu, int item)
{
	for (size_t p = 0; p < (sizeof(pages) / sizeof(pages[0])); p++)
	{
		if (pages[p].menu == menu)
		{
			return ((item < pages[p].count) ? pages[p].texts[item] : "");
		}
	}
	for (size_t i = 0; i < (sizeof(menus) / sizeof(menus[0])); i++)
	{
		if (menus[i].item == item)
		{
			return menus[i].text;
		}
	}
	return "";
}

static bool getItem(int n, menuHelpItem_t *help)
{
	return (menuTilesHelpItem(n, help) || menuDisplayListHelpItem(n, help));
}

// Length of the first line of the text
static int lineLength(const char *text)
{
	int n = (int)strlen(text);

	if (n > ROW_CHARS)
	{
		for (n = ROW_CHARS; (n > 0) && (text[n] != ' '); n--)
		{
		}
	}
	return n;
}

static void drawLine(int line, int x, const char *text, int length, ucFont_t font, themeItem_t colour)
{
	char buf[ROW_CHARS + 1];

	if ((line >= top) && (line < (top + ROWS)))
	{
		snprintf(buf, sizeof(buf), "%.*s", length, text);
		emcomUiText(x, (MENU_HEADER_HEIGHT + 3 + ((line - top) * 9)), buf, font, colour, false);
	}
}

// Draws the lines that are on the screen. Returns the number of lines, or the line of the selected entry
static int drawLines(bool findSelected)
{
	menuHelpItem_t help;
	int line = 0;

	for (int n = 0; getItem(n, &help); n++)
	{
		if (findSelected && help.selected)
		{
			return line;
		}
		drawLine(line, 4, &help.key, 1, FONT_SIZE_1, TILE_GOOD);
		drawLine(line++, TEXT_X, help.name, ROW_CHARS, FONT_SIZE_1_BOLD, THEME_ITEM_FG_MENU_ITEM);

		for (const char *text = findText(openMenu, help.item); *text; line++)
		{
			int length = lineLength(text);

			drawLine(line, TEXT_X, text, length, FONT_SIZE_1, THEME_ITEM_FG_DECORATION);
			text += length;
			text += ((*text == ' ') ? 1 : 0);
		}
	}
	return (findSelected ? 0 : line);
}

static void draw(void)
{
	const char *title = menuTitleOf(openMenu);
	char counter[16];

	displayClearBuf();

	int pages = SAFE_MAX(((drawLines(false) + ROWS - 1) / ROWS), 1);

	snprintf(counter, sizeof(counter), "%d/%d", SAFE_MIN(((top + ROWS - 1) / ROWS) + 1, pages), pages);
	menuDisplayTitleCounter(((title != NULL) ? title : "Help"), counter);
	emcomUiKeyBar("HELP  UP / DOWN  RED BACK");
	displayRender();
}

void menuHelpOpen(void)
{
	openMenu = (int16_t)menuSystemGetCurrentMenuNumber();
	top = 0;
	top = (int16_t)drawLines(true);
	draw();
}

// '#' opens the help. On a page where it has a tile, or another use, it has to be held
static bool isHelpKey(uiEvent_t *ev)
{
	menuHelpItem_t help;

	if (((ev->events & KEY_EVENT) == 0) || BUTTONCHECK_DOWN(ev, (BUTTON_SK1 | BUTTON_SK2)) || (getItem(0, &help) == false))
	{
		return false;
	}
	return (KEYCHECK_LONGDOWN(ev->keys, KEY_HASH) || (KEYCHECK_SHORTUP(ev->keys, KEY_HASH) && (menuTilesUseHash() == false)));
}

bool menuHelpHandlesEvent(uiEvent_t *ev)
{
	int menu = menuSystemGetCurrentMenuNumber();

	if ((top >= 0) && (menu != openMenu))
	{
		top = -1; // something else came up
	}
	if (top < 0)
	{
		if (isHelpKey(ev) == false)
		{
			return false;
		}
		menuHelpOpen();
		return true;
	}

	if (ev->events & KEY_EVENT)
	{
		int step = 0;

		if (KEYCHECK_SHORTUP(ev->keys, KEY_RED) || KEYCHECK_SHORTUP(ev->keys, KEY_GREEN) || KEYCHECK_SHORTUP(ev->keys, KEY_HASH))
		{
			top = -1;
			ev->events = FUNCTION_EVENT; // the page draws itself again
			ev->function = FUNC_REDRAW;
			return false;
		}
		if (KEYCHECK_PRESS(ev->keys, KEY_DOWN) || KEYCHECK_PRESS(ev->keys, KEY_UP))
		{
			step = ((ev->keys.key == KEY_DOWN) ? (ROWS - 2) : -(ROWS - 2));
		}
		else if (KEYCHECK_PRESS(ev->keys, KEY_RIGHT) || KEYCHECK_PRESS(ev->keys, KEY_LEFT))
		{
			step = ((ev->keys.key == KEY_RIGHT) ? 1 : -1);
		}
		if (step != 0)
		{
			int last = SAFE_MAX((drawLines(false) - ROWS), 0);

			top = (int16_t)CLAMP((top + step), 0, last);
			draw();
		}
	}
	else if (ev->events & FUNCTION_EVENT)
	{
		draw();
	}
	return true;
}

#endif
