# Menu guide

How to use the menu of the RT3S, in the order of the main menu. For the radio's features in depth see the
[README](../README.md#fork-features-rt3s--mduv380); for the people who change the code, [menu-notes.md](menu-notes.md).

Everything here is for the EMCOM screen style, the default. The *Classic* style shows the same entries as lists.
New entries and functions are marked 🆕.

> The pictures are real screens of this firmware, run in an emulator with example values. The few marked *(drawing)* show a
> screen with example data and can differ a little, for example in the title.

**Contents:** [What is new](#what-is-new) · [Basics](#basics) · [Main menu](#main-menu) · [1 Zone](#1-zone) ·
[2 Contacts](#2-contacts) · [3 Channel details](#3-channel-details) · [4 Signal](#4-signal) · [5 Options](#5-options) ·
[6 Data](#6-data) · [7 Location](#7-location) · [8 Emergency](#8-emergency) · [9 Info](#9-info) ·
[0 RSSI, * Lock, # Help](#0-rssi--lock--help) · [Quick menus](#quick-menus) · [Quickkeys](#quickkeys) ·
[Where did it go?](#where-did-it-go)

## What is new

| 🆕 **Menu like the keypad** | 🆕 **`#` is help** | 🆕 **Signal graph** |
|---|---|---|
| <img src="screens/menu/main.png" alt="🆕 Menu like the keypad" width="240"> | <img src="screens/menu/help.png" alt="🆕 # is help" width="240"> | <img src="screens/menu/screen_rssi.png" alt="🆕 Signal graph" width="240"> |

* **The menu looks like the keypad.** A tile is where its key is, so one key press opens it. 9 groups instead of 21 entries.
* **All settings are tiles too**, with their value: no more long lists.
* **Help on every settings page and in every menu**: `#` explains each position in a sentence or two.
* **The knob changes the value on the spot.** You stay on the page, and see what comes next:

| Numbers: a slider | Words: a box beside the tile | Frequencies: a slider within the band |
|---|---|---|
| <img src="screens/menu/slider.png" alt="Numbers: a slider" width="240"> | <img src="screens/menu/box.png" alt="Words: a box beside the tile" width="240"> | <img src="screens/menu/channel_freq.png" alt="Frequencies: a slider within the band" width="240"> |

* **Rx and Tx frequency each have a tile** and are set separately.
* **RSSI screen with a graph** of the last 30 seconds up to 1h15.
* **Title with the path**, for example `OPTIONS > SOUND`, so you know where you are.
* **Colours have a meaning**: On is green, Off is red, orange needs attention. Plain values are white.
* **Short lists have numbers**: in zones and contacts with up to 10 entries, a number key opens the entry.
* **A decoder for each tile**: DTMF, CW and STQC open directly, and each can be put on a quickkey.
* **Receive screens alike**: state on the left, frequency on the right, always at the same place.
* **Last reception on the main screen**: without a position the *POS* line shows how strong and how long ago the last signal was.

## Basics

Open the menu with `GREEN` on the main screen.

| Key | In the menu | On a settings page |
|---|---|---|
| `1` … `9`, `0`, `*`, `#` | opens the tile | selects the tile. A setting with only two values switches at once |
| the same key again | | opens the second page of a tile with a `+` |
| `▲` `▼` | next / previous tile | next / previous tile |
| knob | | changes the value |
| `GREEN` | opens the tile | *OPEN*: second page. *OK*: **saves** and goes to the main screen |
| `RED` | back | back **without saving** (from a second page: back to the first) |
| `#` | help | help. Hold it on pages where `#` is a tile, and on second pages |

The last line of the screen says what `GREEN` and `RED` do right now.

| A `+` means: more settings behind it | `5` `5` opens them | Hold `#`: help for this page |
|---|---|---|
| <img src="screens/menu/radio.png" alt="A + means: more settings behind it" width="240"> | <img src="screens/menu/scan_page.png" alt="5 5 opens them" width="240"> | <img src="screens/menu/help_page.png" alt="Hold #: help for this page" width="240"> |

**Example:** set the brightness to 50 %: `GREEN`, `5` (Options), `3` (Display). *Light* is already selected, so turn the knob
and press `GREEN`.

**Colours of the values:** green = On or good, red = Off or a fault, orange = needs attention (for example *RxOnly*),
grey `N/A` = not available on this radio or in this mode.

## Main menu

![Main menu](screens/menu/main.png)

| Key | Tile | What it does |
|---|---|---|
| `1` | [Zone](#1-zone) | Chooses the zone, a group of channels. |
| `2` | [Contacts](#2-contacts) | DMR and DTMF contacts. |
| `3` | [Channel details](#3-channel-details) | All settings of this channel or VFO. |
| `4` | [Signal](#4-signal) | Signal strength, last stations heard, reports. |
| `5` | [Options](#5-options) | Settings of the radio. |
| `6` | [Data](#6-data) | Receive APRS, messages, pictures, tones and Morse. |
| `7` | [Location](#7-location) | Where you are, waypoints, satellites. |
| `8` | [Emergency](#8-emergency) | Tools for emergency radio. |
| `9` | [Info](#9-info) | Event log and state of the radio. |
| `0` | [RSSI](#0-rssi--lock--help) | Signal meter with a graph. |
| `*` | [Keypad lock](#0-rssi--lock--help) | Locks the keys. Unlock: SK2 and *. |
| `#` | [Help](#0-rssi--lock--help) | 🆕 Explains the tiles of this menu. |

## 1 Zone

![Zones](screens/menu/screen_zone.png)

Chooses the zone, a group of channels. `▲` `▼` and `GREEN`, or 🆕 the number of the zone if there are no more than 10.

## 2 Contacts

| Contacts | DMR contacts | What to do with it |
|---|---|---|
| <img src="screens/menu/contacts.png" alt="Contacts" width="240"> | <img src="screens/menu/screen_contacts.png" alt="DMR contacts" width="240"> | <img src="screens/menu/screen_contactsub.png" alt="What to do with it" width="240"> |

| Key | Tile | What it does |
|---|---|---|
| `1` | DMR contacts | Your DMR contacts: call, change, delete. |
| `2` | FM DTMF contacts | Your DTMF contacts: sends their tones. |
| `3` | New contact | Makes a new DMR contact. |

In the DMR contacts `#` changes between group calls, private calls and all call. `GREEN` or 🆕 the number opens a contact:

* **TX** uses it for your next transmission,
* **Edit** changes name, number, type and time slot,
* **Delete** removes it, and asks first.

## 3 Channel details

All settings of the current channel, or of the VFO. The page shows only what applies to the mode. Shortcut from the main
screen: `SK2`+`GREEN`.

> **Saving:** `GREEN` uses the changes until you leave the channel. To store them in the channel for good, press
> **`SK2`+`GREEN`**.

### On an FM channel

![Channel details, FM](screens/menu/channel_fm.png)

| Key | Tile | What it does |
|---|---|---|
| `1` | Name | Name of the channel, up to 16 letters. |
| `2` | RxFreq | Receive frequency. The knob changes only Rx, by one step. Second page, #: type it. |
| `2` `2` `2` | ↳ Step | Step of the knob for the frequency. |
| `3` | TxFreq | Transmit frequency. The knob changes only Tx, by one step. Second page, #: type it. |
| `3` `3` `2` | ↳ Shift | Sets Tx to a usual repeater shift from Rx. 0: the same frequency. |
| `4` | Tones | Tone (CTCSS or DCS) that opens the repeater. |
| `4` `4` `2` | ↳ Rx | Tone (CTCSS or DCS) a station must send, or you hear nothing. None: hear all. |
| `5` | SQL | Squelch on this channel. Main: as set for the radio. |
| `6` | BW | 25 kHz: normal FM. 12.5 kHz: narrow FM, for a tight channel grid. |
| `7` | Power | Power on this channel. Main: as set for the radio. |
| `8` | Scan | Zone skip. Yes: left out when you scan the zone. |
| `8` `8` `2` | ↳ A.skip | All skip. Yes: left out when you scan all channels. |
| `9` | APRS | APRS config of the codeplug for this channel. |
| `0` | TX | Rx only. Yes: this channel never transmits. |
| `0` `0` `2` | ↳ TOT | Time-out: ends a transmission after this time. |
| `0` `0` `3` | ↳ VOX | Transmits when you talk, without PTT. |
| `*` | Mode | FM or DMR. |
| `#` | More | Beeps on this channel. |
| `#` `#` `2` | ↳ Eco | Battery saving on this channel. |
| `#` `#` `3` | ↳ Locat. | If the channel has a position, for the distance. |
| `#` `#` `4` | ↳ Lat | Latitude of the station. |
| `#` `#` `5` | ↳ Lon | Longitude of the station. |

| `2` RxFreq | `3` `3` TxFreq with Shift | `0` `0` TX | `8` `8` Scan |
|---|---|---|---|
| <img src="screens/menu/channel_freq.png" alt="2 RxFreq" width="240"> | <img src="screens/menu/ch_shift.png" alt="3 3 TxFreq with Shift" width="240"> | <img src="screens/menu/ch_tx.png" alt="0 0 TX" width="240"> | <img src="screens/menu/ch_scan.png" alt="8 8 Scan" width="240"> |

* **RxFreq and TxFreq** 🆕: the knob moves only this frequency, by one step and within the band limits. On the second page `#`
  types a frequency. **Check TxFreq after you change RxFreq**: *Shift* behind it sets Tx to a usual repeater shift from Rx,
  `0` is the same frequency.
* **TX**: the tile says `On`, or `RxOnly` in orange when this channel never transmits.
* **Scan**: the tile says `On` when the channel is scanned. `Z.skip` leaves it out of the zone scan, `A.skip` out of the scan of
  all channels.

### On a DMR channel

![Channel details, DMR](screens/menu/channel_dmr.png)

The other tiles are the same as on FM.

| Key | Tile | What it does |
|---|---|---|
| `4` | Call | Colour code, the same as the repeater. |
| `4` `4` `2` | ↳ TS | Time slot of the repeater, 1 or 2. |
| `4` `4` `3` | ↳ TGlist | List of the groups you hear. |
| `4` `4` `4` | ↳ Contct | Who you call: group or person. |
| `5` | ID | Your DMR ID on this channel. None: that of the radio. |
| `5` `5` `2` | ↳ DMO | DMR direct, without a repeater, also with two frequencies. |
| `6` | TA | Talker alias: sends your call or position on time slot 1. |
| `6` `6` `2` | ↳ TS2 | Talker alias: sends your call or position on time slot 2. |

## 4 Signal

![Signal](screens/menu/signal.png)

| Key | Tile | What it does |
|---|---|---|
| `1` | RSSI | Signal meter with a graph. |
| `2` | Last heard | Who you heard last on DMR. |
| `3` | Radio check | Rates each signal you receive, for a report. |
| `4` | Coverage | Records signal and position on your way. |

### RSSI

| 🆕 The graph | Fox hunt |
|---|---|
| <img src="screens/menu/screen_rssi.png" alt="🆕 The graph" width="240"> | <img src="screens/menu/screen_fox.png" alt="Fox hunt" width="240"> |

Shows the signal in dBm and S units. 🆕 Below it, a graph of the past: newest on the right, above S9 in orange.

| Key | |
|---|---|
| `1` `3` or the knob | 🆕 time span of the graph: 30 s, 2m30, 15 min, 1h15. All are recorded at the same time |
| `0` | 🆕 clears the graph (fox hunt: resets the maximum) |
| `▲` `▼` | squelch |
| `#` | fox hunt on / off: a tone that rises with the signal, and the maximum |
| `*` | raw values |
| `9` | APRS RX |

### Last heard, Radio check, Coverage

| Last heard *(drawing, in Polish)* | Radio check | Coverage |
|---|---|---|
| <img src="screens/lastheard.png" alt="Last heard (drawing, in Polish)" width="240"> | <img src="screens/menu/screen_check.png" alt="Radio check" width="240"> | <img src="screens/menu/screen_cover.png" alt="Coverage" width="240"> |

* **Last heard**: `GREEN` answers in the group of the selected station (`SK2`+`GREEN`: a private call to it), `*` logs a QSO,
  hold `#` to clear the list.
* **Radio check** rates every signal you receive, like "5 by 9". `▲` `▼` older reports, `0` clears.
* **Coverage** records level and position on your way. Needs a GPS position. `GREEN` starts and stops, `#` sets the interval.

## 5 Options

![Options](screens/menu/options.png)

| Key | Tile | What it does |
|---|---|---|
| `1` | General options | Keys, lock, battery, GPS. |
| `2` | Radio options | Transmit, power, scan, squelch. |
| `3` | Display options | Light, style, clock. |
| `4` | Sound options | Beeps, microphone, VOX, voice. |
| `5` | Language | Language of the menus. |
| `6` | Calibration | Adjusts the transmitter and receiver. For experts! |
| `7` | Theme options | Your own colours. |
| `8` | APRS options | Sends your position. |
| `9` | Reset config | Deletes themes, boot picture and other extras. |
| `0` | Quickkeys | What SK2 and a number open. |

### 1 General

![General](screens/menu/general.png)

| Key | Tile | What it does |
|---|---|---|
| `1` | Keys | How long to press a key for its second function. |
| `1` `1` `2` | ↳ Repeat | How fast a held key repeats. |
| `2` | Lock | Locks the keypad by itself after this time. |
| `3` | VolLck | On: the keypad lock also locks the volume knob. |
| `4` | ChLock | On: channels can not be changed on the radio. |
| `5` | Hotsp. | How the radio works as a hotspot with a PC or Raspberry Pi: MMDVM or BlueDV. |
| `6` | Eco | Saves battery: the receiver sleeps in between. Higher saves more, but the start of a call can be cut. |
| `7` | SafeOn | On: hold SK1 to switch the radio on. No accidents in a bag. |
| `8` | AutOff | Switches the radio off after this time without a key. |
| `8` `8` `2` | ↳ WithRF | Yes: a received signal also keeps the radio on. |
| `9` | Sat | Satellite screen: change the frequency by hand or automatically (Doppler). |
| `0` | GPS | GPS receiver, if your radio has one. |
| `*` | Temp | Corrects the temperature shown. |
| `#` | Batt | Corrects the battery voltage shown. |

### 2 Radio

![Radio](screens/menu/radio.png)

| Key | Tile | What it does |
|---|---|---|
| `1` | TXlock | On: the radio never transmits. |
| `2` | Limits | Where you may transmit. On: US amateur bands. CPS: the limits of your codeplug. Off: no limit. |
| `3` | PTT | On: press PTT once to talk, again to stop. Goes on without your finger! |
| `4` | Power | Power for the level +W-. A raw value for the output stage, not watts. |
| `4` `4` `2` | ↳ Mode | 10W: only for radios with a 10 W output stage. |
| `5` | Scan | What the scan does on a signal. Hold: stays while it lasts. Pause: goes on after the delay. Stop: ends. |
| `5` `5` `2` | ↳ Delay | How long the scan waits on a signal before it goes on. |
| `5` `5` `3` | ↳ Dwell | How long the scan listens on each channel. Longer finds more, shorter is faster. |
| `5` `5` `4` | ↳ Boot | Starts to scan when the radio is switched on. |
| `6` | SQL | On: one squelch for all bands. |
| `6` `6` `2` | ↳ VHF | Squelch on VHF. Higher: only strong signals open it. |
| `6` `6` `3` | ↳ 220 | Squelch on 220 MHz. |
| `6` `6` `4` | ↳ UHF | Squelch on UHF. |
| `7` | DMRflt | DMR: how long to stay with a call after its signal is gone. |
| `8` | DMRcrc | DMR check sums. Off also plays damaged or odd signals. |
| `9` | PrivC. | What to do with private DMR calls. PTT: accept with PTT. |

*Limits* also sets the range of the frequency slider in the channel details. *TXlock* is the way to make sure that the radio does not transmit.

### 3 Display

![Display](screens/menu/display.png)

| Key | Tile | What it does |
|---|---|---|
| `1` | Light | Brightness by day. |
| `1` `1` `2` | ↳ Night | Brightness at night. |
| `1` `1` `3` | ↳ Min | Brightness when the light is off. |
| `1` `1` `4` | ↳ Mode | When the light goes on. Auto: keys and calls. |
| `1` `1` `5` | ↳ Time | How long the light stays on. |
| `2` | Night | Night colours by themselves when it gets dark. |
| `3` | Invert | Swaps light and dark. |
| `4` | Style | Look of the screens: classic, EMCOM, black and white, or high contrast. |
| `5` | Palet. | Preset: colours of the style. Custom: colours of your own theme. |
| `6` | Text | Letter style of the screen. |
| `7` | Header | Shows time slot (TS) or power in the top line. |
| `7` `7` `2` | ↳ Time | Shows the time in the top line. |
| `7` `7` `3` | ↳ Batt | Battery in the top line in percent or volts. |
| `8` | Clock | Zulu (UTC), local time, or both. |
| `8` `8` `2` | ↳ Zone | Your time zone, for the local time. |
| `8` `8` `3` | ↳ Set | Opens the screen to set the time. |
| `9` | Caller | Whose name comes first for a DMR caller: contact (Ct), ID database (DB) or talker alias (TA). |
| `9` `9` `2` | ↳ Lines | Caller on one or two lines. |
| `9` `9` `3` | ↳ Talker | Keeps the last DMR caller on the screen. |
| `0` | Dist. | Distance to the repeater, if both positions are known. |
| `*` | Volume | Shows a bar when you change the volume. |
| `#` | LEDs | Off: the LEDs stay dark. |

`4` *Style* changes between Classic, EMCOM, EMCOM mono (black and white) and EMCOM contrast.

### 4 Sound

![Sound](screens/menu/sound.png)

| Key | Tile | What it does |
|---|---|---|
| `1` | Prompt | Silent, beeps, or a voice that reads the menus. |
| `2` | Beep | Loudness of the key beeps. |
| `3` | TOTbp | Beeps before the time-out ends your transmission. |
| `4` | DMRbp | Beep at the start or the end of your DMR transmission. |
| `5` | RXbp | Beep when a signal or a DMR call begins or ends. |
| `6` | Talker | Beep when another DMR station starts to talk. |
| `7` | MicDMR | Microphone level on DMR. |
| `8` | MicFM | Microphone level on FM. |
| `9` | RX AGC | DMR: makes quiet and loud stations equally loud. |
| `0` | VOXtl | How long VOX goes on transmitting after you stop talking. |
| `*` | VOX | Level of your voice that starts a transmission with VOX. |

### 5 Language, 7 Theme

| Language | Theme |
|---|---|
| <img src="screens/menu/language.png" alt="Language" width="240"> | <img src="screens/menu/theme.png" alt="Theme" width="240"> |

* **Language**: English is in the firmware; a second language is loaded with the CPS or the firmware loader.
* **Theme**: your own colours by day and at night. They are used when *Display > Palette* is *Custom*.

### 6 Calibration, 9 Reset

| Calibration | Reset |
|---|---|
| <img src="screens/menu/screen_calib.png" alt="Calibration" width="240"> | <img src="screens/menu/screen_reset.png" alt="Reset" width="240"> |

* **Calibration** changes the transmitter and the receiver. **Leave it alone unless you have the measuring equipment.**
* **Reset** deletes themes, boot picture, beep and satellite data. Needs `SK2`+`GREEN`. `RED` leaves without any change.

### 8 APRS

![APRS options](screens/menu/aprs.png)

| Key | Tile | What it does |
|---|---|---|
| `1` | Mode | When to send your position. Manual: with a key. PTT: with each transmission. Auto: at intervals. Smart: by speed and turns. |
| `2` | Power | Power for the beacons. Main: as set for the radio. |
| `3` | Pos. | Position from the channel, the radio or the GPS. |
| `4` | Interv | First interval of the automatic beacons. |
| `5` | Decay | On: the interval gets longer while you do not move. |
| `6` | Compr. | On: short format, less air time. |
| `7` | Speed | Smart: interval when you are slow. |
| `7` `7` `2` | ↳ Fast | Smart: interval when you are fast. |
| `7` `7` `3` | ↳ LowSpd | Smart: below this speed the slow interval is used. |
| `7` `7` `4` | ↳ HiSpd | Smart: above this speed the fast interval is used. |
| `8` | Turn | Smart: a turn of this angle sends a beacon. |
| `8` `8` `2` | ↳ Slope | Smart: the slower you are, the more you must turn. Higher: more. |
| `8` `8` `3` | ↳ Time | Smart: least time between two turn beacons. |
| `9` | Global | One APRS config of the codeplug for all channels. |
| `0` | Reply | Your own short texts for APRS messages. |
| `*` | Text | Text that goes with your position. |

These settings are for **sending** your position. Receiving is under [6 Data](#6-data).

### 0 Quickkeys

See [Quickkeys](#quickkeys).

## 6 Data

![Data](screens/menu/data.png)

| Key | Tile | What it does |
|---|---|---|
| `1` | APRS RX | Receives APRS: stations, radar, messages. |
| `2` | DMR SMS | Short messages on DMR. |
| `3` | SSTV | Receives pictures. |
| `4` | DTMF | Shows the DTMF tones you receive. |
| `5` | CW | Shows Morse as text. |
| `6` | STQC | Shows STQC selective calls. |

All of them listen to the current channel. APRS, SSTV, DTMF, CW and STQC need an **FM** channel, SMS a **DMR** channel.

### APRS RX

| Waiting | Radar *(drawing)* | Messages *(drawing)* |
|---|---|---|
| <img src="screens/menu/screen_aprs.png" alt="Waiting" width="240"> | <img src="screens/aprs_radar.png" alt="Radar (drawing)" width="240"> | <img src="screens/aprs_messages.png" alt="Messages (drawing)" width="240"> |

Four views, `#` goes to the next: frames, stations, radar, messages. `GREEN` answers a message or writes to the selected
station, `1` writes a new message, `0` clears. In the frames `*` shows the raw frame, in stations and radar it makes the station
your waypoint. More: [README, APRS receive](../README.md#fork-features-rt3s--mduv380).

### SMS and SSTV

| DMR SMS | SSTV, waiting | SSTV picture *(drawing)* |
|---|---|---|
| <img src="screens/menu/screen_sms.png" alt="DMR SMS" width="240"> | <img src="screens/menu/screen_sstv.png" alt="SSTV, waiting" width="240"> | <img src="screens/sstv_pd120.png" alt="SSTV picture (drawing)" width="240"> |

* **SMS**: `GREEN` reads, `1` writes, `0` deletes. While reading, `GREEN` answers.
* **SSTV**: starts by itself with the picture. `▲` `▼` change to the ISS frequencies, `1`…`9` type a frequency (receive only),
  `0` clears, and `*` shows the saved pictures. The 8 newest are kept.

### DTMF, CW, STQC 🆕

| `4` DTMF | `5` CW | `6` STQC |
|---|---|---|
| <img src="screens/menu/screen_dtmf.png" alt="4 DTMF" width="240"> | <img src="screens/menu/screen_cw.png" alt="5 CW" width="240"> | <img src="screens/menu/screen_stqc.png" alt="6 STQC" width="240"> |

Each decoder has its own tile now. `#` still goes to the next one, `0` clears.

## 7 Location

![Location](screens/menu/location.png)

| Key | Tile | What it does |
|---|---|---|
| `1` | GPS | Satellites, position, waypoints. |
| `2` | Position | Your position as MGRS, UTM, degrees and locator. |
| `3` | Satellite | Passes of satellites, with Doppler. |
| `4` | Waypoints | Places you saved, with distance. |

Not every RT3S has a GPS receiver. Without one, set your position by hand in [9 Info > Radio info](#9-info), page 4.

### GPS

| Without a receiver | Status *(drawing)* | Sky *(drawing)* |
|---|---|---|
| <img src="screens/menu/screen_gps.png" alt="Without a receiver" width="240"> | <img src="screens/gps_status.png" alt="Status (drawing)" width="240"> | <img src="screens/gps_sky.png" alt="Sky (drawing)" width="240"> |

Six pages with `▲` `▼`: status, signal, sky, position, waypoint, trip. `SK2`+`GREEN` turns the GPS on, `SK2`+`RED` off.

### Position, Satellite, Waypoints

| Position *(drawing)* | Satellites *(drawing)* | 🆕 Waypoints |
|---|---|---|
| <img src="screens/field_position.png" alt="Position (drawing)" width="240"> | <img src="screens/sat_list.png" alt="Satellites (drawing)" width="240"> | <img src="screens/menu/screen_wp.png" alt="🆕 Waypoints" width="240"> |

* **Position**: MGRS, UTM, degrees and locator. `*` marks it as the waypoint.
* **Satellite**: the next passes. `GREEN` opens one, with the frequencies corrected for Doppler; `*` sets your position; on an
  opened satellite `9` starts SSTV.
* **Waypoints** 🆕 in the menu: 8 places. `GREEN` goes there, `*` saves where you are, `#` types a position, `0` deletes.

## 8 Emergency

![Emergency](screens/menu/emergency.png)

| Key | Tile | What it does |
|---|---|---|
| `1` | Plan PACE | Four channels for an emergency: primary to last resort. |
| `2` | Net control | For the leader of a net: who is there. |
| `3` | Sked | Reminds you to listen at a time. |

| PACE | Net control | 🆕 Sked |
|---|---|---|
| <img src="screens/menu/screen_pace.png" alt="PACE" width="240"> | <img src="screens/menu/screen_net.png" alt="Net control" width="240"> | <img src="screens/menu/screen_sked.png" alt="🆕 Sked" width="240"> |

* **PACE**: four channels, from **P**rimary to **E**mergency. `*` stores the current channel in the selected slot, `1`…`4`
  switch to a slot, `0` clears it, `#` opens the skeds.
* **Net control**: `GREEN` starts a net. Stations heard on DMR or APRS check in by themselves, `*` adds an FM station, `#` sets
  after how many minutes a station counts as quiet, `0` ends the net. `RED` leaves, the net goes on.
* **Sked** 🆕 in the menu: reminds you to listen at a set time. `GREEN` edits, `0` deletes. Needs the clock to be set.

## 9 Info

![Info](screens/menu/info.png)

| Key | Tile | What it does |
|---|---|---|
| `1` | Event log | What happened, with time. |
| `2` | Radio info | Battery, temperature, time. |
| `3` | Firmware info | Version and authors. |

| Event log *(drawing, in Polish)* | Radio info: battery | Radio info: position |
|---|---|---|
| <img src="screens/eventlog.png" alt="Event log (drawing, in Polish)" width="240"> | <img src="screens/menu/screen_radioinfo.png" alt="Radio info: battery" width="240"> | <img src="screens/menu/screen_sat.png" alt="Radio info: position" width="240"> |

* **Event log**: what the radio sent, heard and received, with time. `#` stops and starts recording, `0` clears.
* **Radio info**: six pages with `▲` `▼`: battery, time, date, position, temperature, battery graph.
* **Firmware info**: version and authors.

## 0 RSSI, * Lock, # Help

| `0` RSSI | `*` Keypad lock | `#` Help |
|---|---|---|
| <img src="screens/menu/screen_rssi.png" alt="0 RSSI" width="240"> | <img src="screens/menu/screen_lock.png" alt=" Keypad lock" width="240"> | <img src="screens/menu/help.png" alt="# Help" width="240"> |

* **`0` RSSI**: the same as `4` `1`, but one key less.
* **`*` Lock**: locks the keys, and the volume knob if *Options > General > VolLck* is on. **Unlock with `SK2`+`*`.**
* **`#` Help** 🆕: `▲` `▼` or the knob scroll, `#` or `RED` closes it. It starts at the tile you had selected.

The PTT lock that was here is gone. To prevent transmitting: *Options > Radio > TXlock*.

## Quick menus

`SK1`+`GREEN` on the main screen. What you see depends on the mode:

| On a channel | In the VFO |
|---|---|
| <img src="screens/menu/quick_channel.png" alt="On a channel" width="240"> | <img src="screens/menu/quick_vfo.png" alt="In the VFO" width="240"> |

**On a channel**

| Key | Tile | What it does |
|---|---|---|
| `1` | Ch>VFO | Copies the channel to the VFO. |
| `2` | VFO>Ch | Overwrites the channel with the VFO. Asks first. |
| `3` | FMflt | FM: listen only to stations with the right tone. |
| `4` | DMRflt | DMR: which calls you hear. None: all. |
| `5` | CCscan | DMR: finds the colour code by itself. |
| `6` | TSflt | DMR: listen only to your time slot. |
| `7` | Direct | Transmits on the receive frequency, to talk without the repeater. |
| `8` | Roam | Chooses the nearest repeater of the zone. |
| `9` | Mute | Silences the speaker. |

**In the VFO**

| Key | Tile | What it does |
|---|---|---|
| `1` | VFO | Changes between VFO A and B. |
| `2` | Swap | Swaps receive and transmit frequency. |
| `3` | Rx>Tx | Transmit frequency becomes the receive frequency. |
| `4` | Tx>Rx | Receive frequency becomes the transmit frequency. |
| `5` | NewCh | Saves the VFO as a new channel. |
| `6` | Dual | Listens on VFO A and B in turn. |
| `7` | ToneSc | Finds the tone of the signal you receive. |
| `8` | FMflt | FM: listen only to stations with the right tone. |
| `9` | DMRflt | DMR: which calls you hear. None: all. |
| `0` | Bind | Locked: the knob changes only Rx, Tx stays. |
| `*` | CC/TS | DMR: finds the colour code by itself. |
| `*` `*` `2` | ↳ TSflt | DMR: listen only to your time slot. |
| `#` | Mute | Silences the speaker. |

## Quickkeys

![Quickkeys](screens/menu/quickkeys.png)

`SK2` and a number on the main screen open what you put there. Two ways to set one:

* **On the spot**: select a menu tile and press `SK2` and the number. It also works for settings: select the tile, then `SK2` and
  the number.
* **In the list**: *Options > Quickkeys*, a number selects the slot, the knob chooses, `GREEN` saves all.

To clear one: `SK2` and hold the number on the main screen, or choose *None* in the list.

🆕 **Data menu** and **Signal menu** can be on a quickkey: with *Data menu* on `6`, hold `SK2` and press `6` `1` for APRS RX.
🆕 DTMF, CW and STQC can each have their own. Quickkeys you stored before still work.

## Where did it go?

| Before, in the main menu | Now |
|---|---|
| RSSI | `0`, or `4` `1` |
| Last heard | `4` `2` |
| Radio check, Coverage | `4` `3`, `4` `4` |
| APRS RX, DMR SMS, SSTV | `6` `1`, `6` `2`, `6` `3` |
| SSTV pictures | `6` `3`, then `*` |
| Decoders | `6` `4` DTMF, `6` `5` CW, `6` `6` STQC |
| GPS, Position, Satellite | `7` `1`, `7` `2`, `7` `3` |
| PACE, Net control | `8` `1`, `8` `2` |
| Event log, Radio info, Firmware info | `9` `1`, `9` `2`, `9` `3` |
| PTT lock | removed, see *Options > Radio > TXlock* |
| Master (power, squelch) | is now called **Main** |
