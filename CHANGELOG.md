# Changelog — SP7TQ fork of OpenGD77 for the RT3S / MDUV380

This is an independent fork maintained by **Marcin SP7TQ**, based on the
[EA4IPW fork](https://github.com/mangelajo/opengd77-rt3s-experiments) of the
upstream [OpenGD77](https://www.opengd77.com/) R20260131 source. Features
marked *(untested)* build and pass host tests but still need on-air checking.

## Unreleased

* **Main menu in groups** *(untested)*: 9 entries instead of 21, one per key `1`…`9`: Zone, Contacts, Channel details, **Signal** (RSSI, Last heard, Radio check, Coverage), Options, **Data** (APRS RX, DMR SMS, POCSAG, SSTV, DTMF, CW, STQC), **Location** (GPS, Position, Satellite), **Emergency** (Plan PACE, Net control), **Info** (Event log, Radio info, Firmware info). The right column of the keypad: `0` RSSI, `*` keypad lock, `#` help. The EMCOM launcher shows the entries as tiles in the geometry of the keypad. The decoders have an entry each and open on their view (`#` still steps through them). SSTV pictures: `*` on the SSTV screen. The Data menu shows icon, name and key of every entry in both screen styles and can be put on a quickkey (*Data menu*): `SK2` + digit, then the key of the entry (`SK2` may stay pressed). Stored quickkeys keep their targets. New icons; the Options, Calibration and Position icons are complete again (make_icons.py dropped rows that start with a pixel).
* **RSSI screen: signal history graph** *(untested on the radio)*: below the S-meter (and below the fox-hunt panel when it is on) a graph shows the dBm over time, newest on the right, with dotted lines at S1 / S5 / S9 / S9+20 / S9+40 and a time line every 30 pixels. Above S9 it is drawn in the S9+ colour, like the bar. `1` / `3` (`LEFT` / `RIGHT` on radios that have them) switch between about 30 s, 2m30, 15 min and 1h15 across the screen; all spans are recorded at the same time, so a longer span already shows what was received before. At the longer spans each pixel shows the lowest to highest level it covers, so short peaks and fades are not lost. The time span in the graph has these keys next to it. `0` clears the graph (with fox hunt off; with fox hunt on `0` still resets the max-hold, which the graph shows as a dashed line). The history is kept when the screen is left and opened again on the same frequency and mode, with a mark on the time axis for the break; on another frequency it starts again. EMCOM style: the graph sits under the meter, and is left out when both the RAW and the fox-hunt lines are shown. About 0.9 kB of RAM.
* **APRS digipeater** *(untested)*: *Options → APRS → Digi mode*: *Off* / *Own call* / *Fill-in* (`WIDE1-1`) / *Wide* (`WIDEn-N`, n up to *Digi max*), new-N paradigm with the digi call inserted, 30 s duplicate filter, adjustable rate limit (default 6 a minute), own TX power (default 1 W), optional alias. Relays on the FM simplex channel it heard the frame on; `DIGI` on the EMCOM screen, `D` in the classic header, marks in the APRS RX frame list, event log entries. See the README.
* **APRS RX: decoded view of a frame** *(untested)*: `*` on a frame shows what is in it instead of the raw text: weather (temperature, humidity, wind, gust, pressure, rain, snow), Mic-E status, radio and altitude, repeater objects with frequency, tone and shift, telemetry, PHG, range, time stamps, messages, status texts and NMEA, with locator and distance. Units are metric. The comment and all data that was not recognised are shown under a line, as received. `UP` / `DOWN`: next frame (first through a long text), `*`: raw text and hex as before, `RED`: back one step. A Mic-E emergency is shown in red.
* **Fix: weather stations looked like moving stations** *(untested)*: the wind direction and speed of a weather report were shown as course and speed in the station list, on the radar and in the voice prompt.
* **Fix: stations relayed by an IGate** *(untested)*: third-party frames were listed under the call of the IGate, without a position; now the station inside is listed.
* **Fix: SSTV pictures were not found on real radio audio** (tested on an RT3S, Robot 36 over the air): the decoder never recognised the VIS code (the picture never started) unless the audio was almost noise free. The filter in front of the frequency detector is now 31 taps instead of 11 (DC offset, mains hum and much more of the noise are removed), noise spikes are clipped, and short glitches inside the VIS tones and the sync pulses no longer reset the detection. In the host test a picture now decodes at about 4 times the noise level that stopped it before.
* **Help** *(run in an emulator, untested on the radio)*: `#` on a page with tiles (hold it where `#` has a tile of its own; `#?` in the title) lists all its positions with an explanation, starting at the selected one. `UP` / `DOWN` or the knob scroll, `RED` or `#` goes back. In English.
* **Values while turning the knob** *(run in an emulator, untested on the radio)*: numbers, tones, power and frequencies have a slider at the bottom of the page, words are listed in a box beside the tile that goes away by itself. Channel details has a tile for the receive and one for the transmit frequency (`2`, `3`); the knob moves only that one, by one step within the band of *Options > Radio > Limits*. *Shift* behind the Tx tile sets the usual repeater shifts. Mode is on `*`, the location under *More*.
* **Menu guide**: [docs/menu-guide.md](docs/menu-guide.md), all menus with screenshots. *Master* (power, squelch) is called *Main* now.
* **Path in the titles** *(run in an emulator, untested on the radio)*: in the EMCOM style the title bar shows where a screen is in the menu, `OPTIONS > APRS`.
* **S units alike** *(untested)*: Radio check and Coverage use the scale of the S-meter now (4 dB per S unit up to S9 = -93 dBm), they showed up to three S units more than the RSSI screen for the same level.
* **Receive screens alike** *(run in an emulator, untested on the radio)*: APRS RX, DTMF, CW, STQC, SSTV, RSSI, Radio check and Coverage have the state on the left and the receive frequency on the right of the line below the title, the title has only the page or position on its right. The keys of the RSSI graph are next to its time span.
* **EMCOM main screen: last reception instead of POS** *(untested)*: without a GPS fix and without a stored position the line shows the strongest level of the last reception on this channel and how long ago it was.
* **Menus follow the keypad** *(run in an emulator, untested on the radio)*: tiles in 3 rows and 4 columns (`1 2 3 *` / `4 5 6 0` / `7 8 9 #`), a tile is where its key is. The line above the keypad has the labels of `GREEN`, up, down and `RED` as soft keys.
* **Colours on the settings pages** *(run in an emulator, untested on the radio)*: the selection is grey, the number of a tile green and its name light grey; the other colours belong to the values. `On` is green and `Off` is red. Orange needs attention: RX only, scan skip, mute, the 10 W mode, a position from a GPS that is off. Red is also an APRS config that is missing. Numbers, frequencies and tones have no colour. N/A is grey, plain values have no colour. The mono and contrast styles do not use colour and keep the inverse selection.
* **Settings pages as tiles** *(run in an emulator, untested on the radio)*: Channel details, General, Radio, Display, Sound and APRS options, the quick menus of channel and VFO, Quickkeys, Contact details, the actions of a contact, Language and Theme show up to 12 tiles with name and value instead of one long list. The key selects a tile, the knob changes the value (`<>`), a setting with two values switches at once with its key. A tile with more settings has a `+`: the knob sets the first one on the tile, the same key again or `GREEN` (*OPEN*) shows the others on a second page. The line at the bottom has the setting with its whole value. Channel details shows only what applies to FM or DMR (keys `4`, `5`, `6`). On the second pages `#` types a frequency, DMR ID or position; the presets of smart beaconing are on `*` (they were on the digits). `RED` goes back one level, `GREEN` as before. Stored quickkeys keep their targets; `SK2` + digit on a tile with a second page stores a key that opens it. Four of these pages moved to the flash after the codec: more flash is free before it than without the new menu.
* **Menu tiles** *(untested)*: a short name under every icon (*Heard*, *Calib.*), the full name of the selected entry stays below the tiles; **Waypoints** are in the Location group and **Sked** in the Emergency group (before, only from the GPS / PACE screens or a quickkey); a quickkey stored on a decoder (`SK2` + digit on its tile or its screen, or *DTMF / CW / STQC decoder* in the Quickkeys menu) opens that decoder, *Decoders* still opens the one used last; the Signal menu is a quick menu like the Data menu (*Signal menu* in the Quickkeys menu): `SK2` + digit, then `1` RSSI or `2` Last heard.
* **Number keys in short lists** *(untested)*: lists with up to 10 entries show the key of each row, and `1`…`9`, `0` opens it without `UP` / `DOWN` and `GREEN`: zones, DMR and DTMF contacts, contact quick list, and the menus in the *Classic* style. Where `GREEN` would save, change or transmit something the key only selects the row: contact quick list on FM (DTMF), Waypoints, Sked. Longer lists are unchanged, `SK2` + digit still stores a quickkey.
* **Fix: SSTV from the satellite screen jumped to another satellite** *(untested)*: after `9` on the satellite screen the SSTV screen switched to the first satellite of the list (name and Doppler retune) within a second or two. Each GPS position update (the fix jitters a little) was stored and cleared the predictions, which also reset the active satellite to the first one; the satellite screen itself was already exempt, the SSTV screen opened from it now is too. Clearing the predictions also keeps the selected satellite now.
* **Squelch on every satellite view and the SSTV screen** *(untested)*: `SK1` + `LEFT` / `RIGHT` (or the rotary) sets the FM squelch on all views of the satellite screen, also the pass prediction where `LEFT` / `RIGHT` alone step the passes, and on the SSTV screen, with the usual squelch bar. `LEFT` / `RIGHT` alone still set it where they did before.
* **SSTV: satellite direction in the status line** *(untested)*: on the SSTV screen opened from the satellite screen (`9`) the status line shows the azimuth and elevation of the satellite (`123° 45°`), updated with the Doppler retune once a second. In the EMCOM style it takes the place of `DOPPLER`. When the line is too short, the direction is shown in place of the tone / VIS, and during a picture in place of the mode name (`SK1` still says the mode).
* **SSTV: picture viewer on the radio** *(untested)*: `*` on the SSTV screen, or main menu → *SSTV pictures* (after *SSTV*, without starting the decoder), shows the pictures saved in the flash, newest first. The bar above the picture shows `3/8`, the UTC time and the satellite (pictures received from the satellite screen, the name is saved with the picture) or else the frequency; `UP` / `DOWN` (also `LEFT` / `RIGHT`, the rotary) step through them, `GREEN` shows the details (picture number, full date and time, frequency, satellite, mode, lines received), `0` then `GREEN` deletes the picture, `RED` (or `*`) goes back. `SK1` says the picture number, mode, time and satellite (or frequency). On the SSTV screen the decoder is stopped while the viewer is open; the Doppler retune keeps running. *SSTV pictures* has no quickkey (menu ID above 31).
* **DMR codec calls in plain C** (PR #67 by desertblade): the firmware now builds with newer ARM toolchains (e.g. on macOS); the codec gets the same arguments as before, DMR RX / TX tested on an MD-UV390.
* **EMCOM palette control** (PR #66 by desertblade) *(untested)*: *Options → Display → Palette*: *Preset* uses the selected EMCOM style palette on every theme-driven screen, *Custom* lets a saved Day / Night theme override it, also on the EMCOM main screen. The choice survives a reboot and does not erase saved themes. In night mode a custom boot image is tinted red, and the band scope waterfall follows a day / night change while it runs.
* **SSTV: own receive frequency** *(untested)*: on the SSTV screen `1`-`9` starts typing a frequency (MHz.kHz, six digits, e.g. `144500`); `GREEN` tunes to it, `LEFT` deletes a digit, `RED` drops the entry. Missing digits count as zeros, a frequency outside the radio's bands gives an error beep. The typed frequency joins the `UP`/`DOWN` presets (marked `SET`) until power off; it is receive only, like the other presets, and the channel itself is not changed.
* **Voice prompts on the fork screens.** With *Options → Sound → Prompt* set to *Voice* / *Voice L2* / *Voice L3*, the fork screens now talk like the stock ones: the screen name and the selected item when the screen opens, the new item on `UP` / `DOWN`, the result of a key, and `SK1` repeats the last prompt (`SK1` while it plays stops it). Whatever the voice pack has no recording for (callsigns, names, message texts, words such as `NO GPS FIX`) is spelled letter by letter. Tested on an MD-UV390 Plus 10 W.
  * **Event log**: time, type and text of the entry; `list empty`; clearing (`0`, then `GREEN`); `#` says whether recording is on or off.
  * **APRS RX**: the view (frames, stations, radar, messages) and the selected item. Station: name, distance, bearing, speed, how long ago. Message: in / out, callsign, state (`WAIT`, `ACK`, `REJ`, `NO ACK`, `NOT SENT`) and text. Also the raw frame (TNC2), the reply menu, the recipient and the text being typed.
  * **DMR SMS**: the list and the whole message, the recipient (ID digit by digit, private / group, name), the text choice, editing and the send result. Nothing is said while the message is being transmitted.
  * **Position**: `UP` / `DOWN` step through the lines MGRS, UTM, degrees, locator with altitude, GPS fix, sun, waypoint; `SK1` reads fresh values; `*` says `WPT SET`.
  * **Radio check**: each new report after an over is said by itself (`5 BY 9 OK`, FM / DMR, length, average and peak level, time); `UP` / `DOWN` reads the older reports.
  * **PACE**: slot, channel name, frequency, mode and `on` for the slot the radio is on (or `EMPTY` / `CHANNEL DELETED`); store, clear, switch errors.
  * **Net control**: stopped / running, time, number of stations checked in, the selected station (call, how long ago, `IN` / `QUIET`); each logged QSO; the quiet limit.
  * **Sked**: the next sked with its countdown (or `NO CLOCK`), each slot (time, on / off, duration, tune), delete confirmation, and the field and its value while editing.
  * **Waypoints**: number, name, `TARGET`, distance and bearing (or `HERE`, `NO GPS FIX`), rename, keypad entry, delete confirmation. The keypad editor on the *GPS* waypoint page says every digit and the field.
  * **Coverage**: state (`REC` / `NO FIX` / `STOP` / `FULL`), level in dBm and S units, number of points, interval, session min / max; `SK1` reads fresh values.
  * **Decoders** and **SSTV**: the decoder (DTMF / CW / STQC with the last text or call, CW speed) or the picture state (mode, rows, saved), only on entry (not when the screen comes back after a transmission), on a key and on `SK1`. A prompt pauses the decoders, so nothing is said while a signal is being decoded; SSTV says when a picture is done.
  * **Notifications**: incoming APRS message (sender and text), ACK / REJ / no ACK, new stations (one a minute at most), DTMF and STQC with background RX, incoming DMR SMS, sked alerts, net control `QUIET`, SOS on / off / paused, `BLACKOUT OFF`, auto lock (at once on a quiet channel, else spelled after the call), APRS RX on / off (`SK1+4`), smart beaconing preset, storage reset. A prompt mutes the receive audio (FM and DMR) and pauses the decoders, so a notification from the background waits: after its beep, after any other prompt, and until nothing has been received or transmitted for 2.5 s. A call or a transmission (`PTT`, the automatic APRS ACK) cuts it short; a message, an ACK or an alert is then said again from the start (3 times at most, for 2 minutes), a station or a selcall is dropped.
* **Voice prompts: accented letters are spelled** as their base letter (`ą` → A, `ł` → L, `ó` → O, also the other letters of the font) instead of being left out. Menu and option names that the installed voice pack has no recording for are spelled too, and long texts (a whole 140 character SMS) are read to the end.

## R20260131-SP7TQ.11 — 2026-12-10

**Flash the new language pack** (`OpenGD77_Languages.zip`, version 10) together with this firmware; the radio does not load older packs.

* **Zone change with the rotary knob** (PR #69 by desertblade): in channel mode `SK2` + the rotary knob changes the zone, with a short popup of the zone name.
* **Global squelch.** *Options → Radio → Global SQL* gives FM reception and DMR carrier detection one squelch level that survives channel changes and power off. Turning it on copies the current FM level or the band default in DMR. Adjusting the global level in FM also overwrites the saved band defaults. With *Global SQL* off, FM uses the channel or VFO setting and DMR uses the saved band default. After upgrading, reassign saved Radio options quickkeys from the VHF squelch entry onward. *(Untested on the radio.)*
* Global SQL is left out on the MD-9600 and RD-5R, whose settings use that byte for the channel index (PR #78 by Flight3R).
* **Fix: long APRS messages cut after 67 characters.** Received messages and bulletins (weather warnings are often longer than the 67 characters of APRS 1.0.1) are now kept up to 127 characters, and the message view wraps all of it.
* **APRS: why an automatic beacon does not go out.** In Auto / Smart mode the APRS screen shows a `BCN …` chip instead of the frame counts while a beacon is held: `SCAN` (scan or dual watch with a channel profile: use the Global profile to beacon while scanning), `BUSY` (squelch open or DMR traffic), `NO POS` (GPS without a fix, no saved location), `NO CFG` (no usable APRS profile), `NO TX` (TX inhibit, RX only, out of band) or `PAUSED`. A beacon held for longer than one interval is written to the event log once. *(Untested on the radio.)*
* **Fix: beacons stuck on a "busy" channel that is silent.** When the squelch was left open with nothing audible (seen on the MD-9600 with CTCSS: the noise stays between the open and close thresholds), automatic beacons waited until a menu reloaded the channel. After 30 s of waiting on a busy FM channel with the speaker muted the squelch state is checked again. *(Untested on the radio.)*
* **Fix: masked APRS positions land in the middle of the masking cell.** With *Position Masking* in the codeplug the position was cut down to the cell corner, so a 0.5° mask placed the station up to ~50 km south-west; it is now the centre of the cell.
* **Fix: DMR SMS stuck on CHANNEL BUSY until a power cycle** (issue #79): a data call that ended without a valid terminator (weak signal, a lost burst, a reply that never completed) left a half received message behind, and every send was then refused as *CHANNEL BUSY*, also after switching to FM and back. A half received message with no block for 2 s is now closed as at the end of a call (still kept for a merge with its repeat). *(Untested on the radio.)*

## R20260131-SP7TQ.10 — 2026-12-08

**Flash the new language pack** (`OpenGD77_Languages.zip`, version 9) together with this firmware; the radio does not load older packs.

* **Global APRS profile** (PR #52 by Flight3R, issue #31): *Options → APRS → Global* picks a codeplug APRS profile (it needs a TX frequency) that beacons from any channel or VFO, also those without an APRS profile; `Off` keeps the per-channel profiles. Messages and ACKs use the channel profile and fall back to the global one. PTT mode cannot be used with it (no APRS tails on voice channels); CTCSS / DCS and VOX locks still follow the channel's own profile. Automatic beacons that QSY wait while the current channel is busy and retry every second; a paused scan keeps its countdown. New language string: language pack version 9.
* **Fix: radio froze while an APRS message was retried** (issue #64): with ECO power saving on (the default) the HR-C6000 is powered down between short receive windows when nothing is heard, which stops the I2S clock of the APRS receiver. Stopping that receiver before a transmission (a message retry 30 s later when no ACK came, an ACK, a beep) then hung in the ST HAL `HAL_I2S_DMAStop()`, whose timeouts never leave the wait loop: keys, volume knob and power off were dead until the battery was removed. The waits now give up after the timeout.
* **Fix: APRS messages sent and then left behind** (issue #58): since SP7TQ.8 leaving the APRS RX screen switched the receiver off (issue #36), and with it the retries, the ACK and the reply of a message just sent, unless background RX was on. A sent message now keeps the APRS receiver on, on any screen, until it is acked or given up and for 5 minutes after it was sent, so replies from WXBOT and other services arrive (notification, messages list) and show up in the frames. Background RX (`SK1` + `4` on the VFO / channel screen) still receives all the time.
* **DMR SMS: send a sent message again** (issue #70): `GREEN` on a message you sent opens it to the same recipient with its text as the typed text, so `GREEN` sends it again and `RIGHT` edits it first (a failed `!` one too).
* **EMCOM status bar easier to read** (issues #59, #62): lit volume bars are 2 px wide at full height and unlit ones only a short floor, so the level reads at a glance; on the green RX / red TX bar the `GPS` and `a` indicators without a fix / beacon are drawn in the bar text colour in the thin font instead of a dim grey that disappeared on green.

## R20260131-SP7TQ.9 — 2026-12-03

* **APRS messages: edit a canned text before sending** (issue #44), as in DMR SMS: on the text list `GREEN` sends the canned text as it is, `►` opens it in the text editor first. After sending, the screen goes back to the messages with a `Sending to …` notification (the new message on top).
* **APRS RX shows the frequency it listens on** (issue #45): right in the status strip (`144.800`), in place of the dBm reading. The unread `MSG n` field moved up to the title bar (in place of the view number while there are unread messages), and so did the frame position of the raw view.
* **ISS SSTV 437.550 MHz** (issue #46): on the satellite screen `4` picks it for the ISS (Doppler corrected, RX only; `9` then opens SSTV on it), and it is the fourth `UP` / `DOWN` preset of the SSTV screen.
* **Volume lock with the keypad lock** (issue #53), as in the Radiofoundry firmware: while the keypad is locked the volume knob is ignored and turning it shows `Volume locked` (at most every 3 s); unlocking hands the volume back to the knob. On by default, *Options → General → Vol lock* turns it off *(untested on the radio)*.
* **Quieter FM receive at low volume settings** (PR #29 by desertblade) adds AT1846S audio attenuation over the lower half of the RT3S / MDUV380 volume range, stacked with the existing C6000 gain. DMR volume is unchanged; the AT1846S remains at its stock gain while APRS RX, the tone decoders or SSTV capture audio for the HR-C6000 I2S input.
* **Fix: GPS could stay without a fix or a position until a restart** (issue #50): the NMEA line queue could get out of step after a long search (every sentence was then dropped), and a fix regained where the last position was stored did not count as a GPS position (APRS, position screen). Overlong noise lines no longer write past the line buffer.

## R20260131-SP7TQ.8 — 2026-11-27

* **Event log recording can be paused** (issue #32): `#` on the Event log screen switches recording off and on (kept in the settings, the title shows `OFF`). The switch is logged as `log off` / `log on`.
* **Fix: APRS messages from internet services** (issue #34): replies and acks from WXBOT, WTSAPP and other APRS-IS services come to RF through an IGate as third-party frames. They are now unwrapped, so the reply lands in the messages and the ack marks the sent message.
* **Fix: APRS frame detail jumped to another frame** (issue #35) when new frames pushed it out of the 8-frame history. The detail view keeps its own copy now (`old` in the header).
* **Fix: APRS RX kept listening after leaving its screen with a long RED** (issue #36), also the Decoders screen. Frames no longer arrive with background RX off.
* **DMR SMS: `1` starts a new message**, the same key as on the APRS RX screen (issue #40). `#` still works.
* **EMCOM status bar always shows the battery.** With *Options → Display → Time* on, the clock used to replace the battery readout, although the footer already shows the time; that option now only applies to the classic screen. Unlit volume bars are drawn dim at full height instead of as dots, so a low volume no longer looks like missing data.
* **Squelch notification in exact 5 % steps** (issue #28, PR #30 by desertblade).

## R20260131-SP7TQ.7 — 2026-11-25

* **Fix: the radio froze with voice prompts on** (issue #21). With *Options → Sound → Prompt* set to *Voice* / *Voice L2* / *Voice L3*, highlighting a fork menu entry (PACE, Position, Coverage, Radio check, APRS RX, Event log, SSTV, and *Reset* / *Quickkeys* at the end of *Options*) froze the radio until the battery was pulled. These names have no recording in the voice pack; the firmware read past the voice pack table of contents. They are now spelled letter by letter, and playback refuses prompt numbers outside the table. Radios with *Beep* or *Silent* were not affected.

## R20260131-SP7TQ.6 — 2026-11-25

* **DMR SMS** (new main menu tile *DMR SMS*, envelope icon): cleartext text messages over DMR, receive and send. Send and receive work through a BrandMeister hotspot (service numbers 262993 / 262994 answer); radio to radio with a stock TYT is not tested yet *(untested)*. The data path is ported from [dondch/OpenGD77-AES256](https://github.com/dondch/OpenGD77-AES256), without any encryption (encrypted traffic is not allowed on the amateur bands; encrypted messages are ignored).
  * **Receive**: stock TYT / Motorola IP format (UDP 4007, TMS, UTF-16), the TYT "DMR format" text and Defined / Raw Short Data from the network (BrandMeister sends its replies as confirmed rate 3/4 short data). Polish and other accented letters are shown without diacritics. A confirmed private message is acknowledged on a simplex (DMO) channel; through a hotspot BrandMeister repeats its reply 3 times and the copies are dropped.
  * **Inbox** in the SPI flash (kept over a power cycle, the newest 16..32 messages): list newest first, `GREEN` reads, `0` deletes, long `0` then `GREEN` deletes all. New message: card, beep, `MSG IN` event log entry and `SMS n` (or `MSG a+b` with APRS) on the EMCOM main screen.
  * **Send**: `#` new message, `GREEN` on a message replies. Recipient: DMR ID on the keypad, `*` private / group, `#` the channel contact. Text: quick texts `WX` / `RPT` / `INBOX` (BrandMeister services), the APRS canned replies or typed text (no diacritics yet). Sent as an unconfirmed data call (IP / UDP / TMS, rate 1/2); refused like PTT on FM, RX only, TX inhibit or out of band channels. Sent messages show `>` in the list (`!` if not sent) and go to the event log as `MSG OUT`.
  * `*` on the list: receive diagnostics (data bursts, blocks, completed packets, drops), for reports.
* **Decoders** (new main menu tile): the DTMF and CW decoders moved out of APRS RX to their own screen, with a third view:
  * **STQC selcall** (issue #18) *(untested on a real signal)*: receive only decoder for the Digitex / Platan five-tone selcall (fire brigade sirens, SW-xx CB selcall): address and command as numbers and the tones as sent, 5 last calls, event log entry and a background notification like DTMF. Tested on synthetic calls (5 dB SNR, +-2 % tone error, 70..130 ms tones). No encoder or transmit path.
* **Clock**: *Options → Display → Clock* Zulu / Local / Loc+Zulu (the EMCOM footer shows `14:05Z`, `15:05` or `15:05/14:05Z`); *Set time* opens *Radio infos → Time*, where the EMCOM style now shows how to type the time (`HHMMSS`) and date (`YYYYMMDD`).
* **RSSI screen**: `UP` / `DOWN` set the FM squelch (same card as on the channel screen); the EMCOM strip shows `SQL n`.
* **DMR RX AGC and minimum volume** (PR #23, desertblade, issue #22): the hardware volume no longer changes with the AGC; AGC levels -9..+12 dB with learned gain per station and smooth changes. Users who had AGC on hear a different level (new curve).
* **EMCOM screens** (PR #25, desertblade, issue #24): optional distance to the repeater / channel (*Options → Display → Show dist*), expanded DMR caller, standby and TX layouts, local / Zulu clock and battery voltage options in the status bar.
* **Fixes**:
  * Keypad / PTT lock hung the radio with the EMCOM style (issue #14).
  * VFO step of millions of kHz after *Channel → VFO* with a codeplug written by a CPS (issue #20).
  * EMCOM header: the volume indicator was hidden since PR #25 (it followed the volume pop-up option).
  * EMCOM footer: the battery time left now also shows next to `RX` / `SCAN` / locks when it fits.
  * APRS RX: key hints in the bottom bar of every view.
* CI: the build target can be chosen for manual runs (PR #17, desertblade).
* Memory: the FreeRTOS heap went from 20 KB to 16 KB (5.5 KB were never used), the free main RAM is used by DMR SMS; the SMS and Decoders screens are linked after the codec. 8 KB at the end of the GPS log area of the SPI flash now hold the SMS inbox.

## R20260131-SP7TQ.5 — 2026-11-22

* **VFO power in the channel details**: the Power row showed `N/A` in the VFO; it now shows the master power (e.g. `Master 1W`) and `LEFT` / `RIGHT` change it at once, like `SK2` + `UP` / `DOWN` on the VFO screen.
* **Saved waypoints** *(untested)*: 8 named waypoints kept in the flash (survive a power cycle). GPS waypoint page `*` or the new *Waypoints* quickkey action opens the list: name, distance, compass point and an arrow (north up) from the GPS fix, `--` without a fix, `>` on the current target. `GREEN` navigates (sets the waypoint and opens the waypoint page), `*` saves the current position (`WP1`..`WP8`), `#` types lat / lon (the keypad entry of the waypoint page), `RIGHT` renames (A-Z, 0-9, `-`), `0` then `GREEN` deletes. APRS RX: long `*` on a station also saves it under its callsign. `tools/opengd77_coverage.py --waypoints wpts.gpx` exports them.
* **Comms schedule (sked) reminders** *(untested)*: up to 4 skeds — every 15 / 20 / 30 min, 1..12 h or daily, from a UTC time, 1..60 min long, optionally with a PACE slot or the current channel. 1 min before: `SKED in 1 min` card and a beep; at the start: `SKED n NOW <channel>` card, a beep and `SYS SKED n` in the event log; on the channel / VFO screen `GREEN` on that card tunes to the sked channel (never by itself). Silent in a blackout; needs the UTC clock (GPS or CPS). *Sked* screen from PACE `#` or the *Sked* quickkey action: `GREEN` edit (`UP` / `DOWN` field, `LEFT` / `RIGHT` value, `GREEN` save, `RED` cancel), `0` then `GREEN` delete. The PACE strip (classic: key bar) counts down to the next sked; PACE key bar `1-4 GO * STO 0 CLR # SKED`.
* **Blackout fixes**: voice prompts are no longer queued while the blackout is on (a low battery warning could still speak) and the queue is cleared when it is turned off; the settings are written to the flash from a copy with your backlight values (the live values used to switch to full brightness for a moment); a backlight value set in *Options → Display* during the blackout is kept even when it equals a blackout value (5 %, *Buttons*), and a settings reset during the blackout keeps the defaults.
* Firmware layout: the field tool screens are linked after the AMBE codec (the code area before it was full).
* **Blackout / silent mode** *(untested)*: `SK1 + 5` on the channel / VFO screen (or the new *Blackout* quickkey action) toggles it, with a `BLACKOUT ON` / `OFF` card. While on: the backlight stays off until a key press, then lights at 5 % for the normal timeout (10 s if the timeout is *never*); no key beeps, alert / RX / TX beeps or voice prompts; RX / TX LEDs off. TX (incl. the 1750 Hz burst and DTMF), receive audio, SOS beacons and visual alerts work as before. The EMCOM footer shows a solid `BLK` chip. Not kept over a power cycle: the user backlight values are what is written to the flash, and a backlight setting changed during the blackout is kept.
* **Battery time left** *(untested)*: `~3h20` style estimate from the voltage trend of the last 30 minutes (rest voltage per 2.5 min, TX samples left out, smoothed and counting down; `--` for the first 15 min, while charging or after a charger step). On the *Radio infos* battery page (under the voltage) and on the right of the EMCOM footer when no SOS / SCAN / TX OFF / lock / TX item is shown. Classic main screen: not shown (no room in the header).
* **Net control + QSO log** *(untested)*: new main menu tile *Net control*. `GREEN` starts a net; every station heard on DMR (callsign, else the DMR ID) or APRS checks in by itself. Rows: station, check-in time (UTC), time since last heard, `IN` (solid chip) / `QUIET` (outlined: not heard for the quiet limit; logged once with a warning card and a beep, re-armed when heard again). `*` adds an FM check-in `FM#n`, `GREEN` on it marks it heard now; `GREEN` on another row logs a QSO (report 59); `#` quiet limit 10 / 15 / 30 / 5 min; `0` then `GREEN` ends the net; `RED` leaves, the net keeps running in the background. 18 stations in RAM.
  * **Last heard**: `*` logs a QSO with the selected station (report 59), *QSO logged* card; EMCOM key bar (`GRN CALL  * QSO  RED EXIT`, one row less).
  * **Quickkeys**: Position, Coverage, Radio check and Net control now work as quickkeys (their menu numbers did not fit the quickkey field and opened another screen); they are stored as quickkey actions, also when set with `SK2` + digit on the screen or its tile.
  * **APRS objects / items** are no longer checked in to a net (only stations heard themselves).
  * **Event log**: two new record types, `QSO` (`SP7ABC 59`, `2601234 59`, `FM#3 59`) and `NET` (`START <channel>`, `IN <station>`, `QUIET <station>`, `END <n>`), also in `opengd77_event_log.py`.
* **UI refresh, stage 2 (EMCOM styles)** *(untested)*: the field tool screens get the title bar with a counter, a status strip, state chips (a word and a shape as well as a colour) and a key bar with the real keys; classic style unchanged, keys unchanged.
  * **PACE**: the slot the radio is on in the strip (`ON P`, `OFF PLAN`, `VFO`), rows with name, frequency, role and `ON` / `EMPTY` / `DELETED`.
  * **Radio check**: live `RX` / `IDLE`, S units and over length in the strip; the last report big with `OK` / `WEAK` / `POOR`; older reports with the same chips.
  * **Event log**: date and type of the selected entry in the strip, the whole text above the key bar (8x16 in *EMCOM contr*).
  * **Coverage**: `REC` / `NO FIX` / `STOP` / `FULL`, interval and memory in the strip, points in the title, level word `GOOD` / `WEAK` / `GAP`; in mono / contr weak samples are striped and gaps a tick on the graph.
  * **Position**: source, fix, satellites and HDOP in the strip, UTC in the title; in *EMCOM contr* the MGRS easting and northing in 16x32 (to be read out over the radio).
  * **SSTV**: idle screen in the same layout (pictures saved in the title, `DOPPLER` chip); over a picture only the 8 px bar above it: state, mode, frequency or `DOPPLER`, `row/120` on a block filling up with the progress, then `SAVED n/8`.
  * Clear confirmations (`0`, then `GREEN`) show `CLEAR ...?  GRN YES  ANY NO` in the key bar.
* **UI refresh, stage 1 (EMCOM styles)** *(untested)*: classic style unchanged.
  * **TX view**: elapsed time in 16x32 and the power level in 8x16; with a TOT a bar of the remaining time, the last 10 s hatched with the countdown in an inverse chip (mono / contr); TX tone / bandwidth or TG / CC / TS and contact; the keys usable while transmitting. The `APRS Tx` banner of a beacon now sits on the panel instead of across the channel name.
  * **TX stopped** (time-out) and **TX blocked** (RX only / out of band) as full screen cards.
  * **APRS messages**: two-line rows with `IN` / `OUT` / `BLN`, callsign, distance, UTC time and the ACK state as symbol + word (`ACK`, `WAIT n`, `NO ACK`, `REJ`, `NOT SENT`); `*` opens a message on its own screen (whole text wrapped, `UP` / `DOWN` next message, `GREEN` reply, `RED` / `*` back).
  * **Message boxes and notifications**: one card look, the kind as a word and a glyph shape (info disc, warning triangle, error square, question diamond), long lines wrapped (e.g. an incoming APRS message); squelch, volume and power as a value card.
* **Accessibility display styles** *(untested)*: *Options → Display → Screen* now steps through Classic / EMCOM / **EMCOM mono** / **EMCOM contr**. Existing settings keep their style (two formerly unused option bits, no settings reset).
  * **EMCOM mono** (colour-blind safe): grey shades (night: reds); state by word and shape — outlined idle chip, solid `RX` / `SCAN` chip, inverse status bar on TX, hollow S-meter segments above S9 (main and RSSI screens), `!` + inverse chip for a low battery, thin `GPS` without a fix, inverse `SOS` / `TX OFF` / `TX` in the footer; grey menu preset with a white selection block; band scope waterfall as a brightness ramp.
  * **EMCOM contr** (low vision): white / yellow on black (night: amber / red-orange), bold small text, the channel frequency in 8x16, a thicker S-meter, the selected row as a yellow block, same shape cues.
  * Cancelling *Options → Display* now also re-applies a screen style that was changed and then reverted.
* **SSTV++** (GitHub issue #13) *(untested)*:
  * `UP` / `DOWN` on the SSTV screen: channel / VFO, ISS 145.800, 437.800 (RX only presets; leaving restores the channel).
  * Satellite screen, selected satellite, `9`: SSTV with the Doppler retune of that satellite kept running.
  * Every picture (30 lines or more) is saved to the flash with UTC time, mode and frequency, 8 newest kept; *SSTV* tab on sp7tq.pl/rt3s/narzedzia and `tools/opengd77_sstv.py` export PNG. The GPS NMEA log is 320 KB shorter.
  * APRS beacons and message replies wait while the SSTV screen is open.
* Python tools find the radio by its real USB IDs (1FC9:0094).
* **Scan on a busy channel** (report: scan held on a DMR repeater with a continuous net could not be left) *(untested)*: `▲` / knob clockwise now skip on also while the signal is still being checked (they did nothing then), `▼` held on a signal stops the scan instead of silently reversing it, and a scan that had just skipped a nuisance-deleted channel no longer stalls on the old channel. RED, GREEN, digits, `#` and PTT stopped the scan before and still do.
* GPS screen in the EMCOM style: the page number was drawn twice (top right).
* **GPS screen in the EMCOM style, new pages** *(untested)*: classic style unchanged (5 pages).
  * New first page **status**: big fix state, UTC time or the search time since the GPS was turned on / lost its fix (time to first fix, `TTFF` shown after the fix), lat / lon, locator, altitude, HDOP with GOOD / FAIR / POOR, speed, course, date; GPS off: `SK2`+`GREEN` turns it on.
  * **Signal** page replaces the bar graph: one bar per satellite, strongest first, PRN under each bar, dB-Hz scale; GPS solid, BeiDou hatched, no signal = hollow stub; *No satellites yet* instead of empty bars. Strip: heard / in view per constellation.
  * **Sky plot** as large as fits: N/E/S/W, 30 / 60° rings, GPS discs and BeiDou squares, filled with a signal, hollow without, PRN numbers where free, legend.
  * Quickkeys saved on a GPS page (`SK2`+digit) before this version open one page earlier in the EMCOM style (the status page was added first).
* **Satellite screen in the EMCOM style** *(untested)*: all four views (list, selected satellite, sky plot, pass details) with title bar + view number, status strip and key bar; classic style unchanged.
  * The list shows where the observer position comes from (`GPS` fix / `MANUAL`) and the short lat / lon; `*` opens Radio infos → Location to change it, `RED` comes back and the passes are predicted again for the new position (the screen now re-reads the position every time it opens). `#` was not free on the list (it jumps to the next satellite in view).
  * Selected satellite: AZ / EL, Doppler corrected RX / TX, `AOS in` / `LOS in` countdown, keys `1-3 QRG  9 SSTV` in the key bar.
  * Radio infos → Location (EMCOM style): key bar with the entry keys (13 digits, `▲▼` N/S, `SK2` E/W, `GREEN` save, `RED` clear, `SK2`+`GREEN` GPS on); the title shows the right page number.
* **SOS beacons on more screens** *(untested)*: they went out only on the channel / VFO screen and stopped silently elsewhere. Now also on Position, PACE, Coverage, Radio check, GPS, APRS RX (not while a message is typed), Event log, Last heard and the lock screen. Still held back on the TX, satellite and SSTV screens, CPS / hotspot, calibration, menus and while editing; then `SOS PAUSED` shows once per held back beacon and the beacon goes out as soon as an allowed screen is open.
* 1.4 KB more free RAM: the SEGGER RTT debug output (buffers) is left out of release builds, the battery graph copy uses 16-bit values.
* **Clearing asks first** *(untested)*: PACE slot (`0`, only a stored slot), Radio check reports (`0`, only when there are reports) and Last heard (long `#`) now ask in the key bar; `GREEN` clears, any other key (`RED` too) cancels and stays on the screen.
  * Event log and Coverage: the confirmation could never be accepted — pressing `GREEN` cancelled it on the key press, and its release then left the Event log / started a Coverage recording. The answer is now taken on the key release.

## R20260131-SP7TQ.4 — 2026-11-20

`.gla` language packs changed (new strings `.aprs_comment`, `.aprs_replies`, language version 8: older packs are not loaded): flash the ones built from this version.

* **APRS texts on the radio** *(untested)*:
  * **Options → APRS → Comment**: the beacon comment (23 chars) of the APRS configuration of the current channel / VFO, edited on the radio and written to the codeplug (the CPS reads the same text).
  * **Options → APRS → Replies**: the 12 canned message texts are editable (up to 67 chars), `0` restores the default; kept in the SPI flash (field data sector 0, offset 0x400).
  * **APRS RX → compose**: the reply list starts with *Type a message...* (free text typed on the keypad), `*` there edits the recipient, `1` in any view starts a new message to a typed callsign. Sent with the existing retries / ack handling.
  * Full screen text editor on the usual multi-tap keypad entry (insert mode, `#` or `SK2`+`◄` deletes, `SK2`+`►` space); `|`, `~` and `{` are skipped.

## R20260131-SP7TQ.3 — 2026-11-20

`.gla` language packs changed (new field tool strings): flash the ones from this release.

* **Field tools** (new main-menu tiles, also quickkey targets; data in the last 64 KB of the SPI flash, the GPS NMEA log is 64 KB shorter):
  * **PACE plan**: Primary / Alternate / Contingency / Emergency channels; `1`–`4` or GREEN switch the radio to that channel, `*` stores the current channel in the selected slot, `0` clears it.
  * **Position**: own position in MGRS (big) and UTM, decimal degrees, locator, altitude, GPS fix / satellites / HDOP, sunrise and sunset, distance and bearing to the waypoint; `*` marks the current position as the waypoint. MGRS checked against a reference library on 29 000 points.
  * **Coverage survey**: signal level with GPS position every 1–30 s (3840 points), live graph, session min/max; `tools/opengd77_coverage.py` makes a coloured KML map, GPX or CSV.
  * **Radio check**: each received over is measured (length, average and peak level) and rated readability / strength ("5 by 9"), with the last reports.
* After updating, the radio starts once in VFO mode (the screen numbers changed): switch back to the channel mode.

## R20260131-SP7TQ.2 — 2026-11-19

`.gla` language packs changed (new "Event log" string): flash the ones from this release.

* **Zones**: a zone shortened in the CPS no longer hangs the radio when selected (stale last-used channel position).
* **Launcher menus**: main menu, Options and Contacts as 4x3 icon tiles (26 icons, `docs/icons/`), key numbers open a tile directly, name bar; option lists with right-aligned values.
* **SP7TEAM look for the whole UI**: EMCOM colours as the default theme, flat boxes without shadows, menu title bars and full-width selection, soft key bars (GREEN / RED fields), restyled APRS RX (status strip, chips, radar panel), SSTV and boot screen (SP7TEAM emblem).
* **Event log** (main menu → Event log): TX, FM RX, DMR calls, APRS stations and messages, DTMF, SOS, SSTV, power-on with UTC time, 2048 entries in flash; `tools/opengd77_event_log.py` exports CSV. The GPS NMEA log starts 64 KB later.
* **TX OFF** in the EMCOM footer when TX inhibit is on.
* **EMCOM main screen** (default, Options → Display → Screen): status bar with state field, segmented S-meter, big channel number, parameter panel, live RX level, DMR caller, TX timer, APRS / messages / locator / position rows, UTC footer; red-only night palette.
* **EMCOM colours for the menus**: `*` in the theme editor loads them (dark day / red night theme).
* **SOS**: `SK1+9` twice or a quickkey: APRS emergency position beacons and a flashing banner.
* **Screenshots** over USB (`tools/opengd77_screenshot.py`); README pictures rendered from the firmware layout (`docs/screens/`).
* **Volume indicator in the header** (VFO / channel screens): 4 bars left of the GPS label following the volume knob, `x` when muted. The pop-up bar on knob turns is still *Options → Display → Visual volume*.

## R20260131-SP7TQ.1 — 2026-11-19

First release under the SP7TQ tag. `.gla` language packs changed (new menu strings): flash the ones from this release.

* **Main menu: APRS RX and SSTV entries** (also quickkey targets); the APRS monitor moved out of the RSSI screen, `9` there still opens it.
* **DTMF decoder**: shows received digits on the RSSI monitor.
* **CW (Morse) decoder**: decodes repeater IDs and CW tones on FM, with WPM and tone shown.
* **SSTV receive** (main menu → SSTV, also a quickkey): Robot 36/72, Martin M1/M2, Scottie S1/S2, PD 90/120/180 (ISS: PD 120), VIS auto-detect, picture 160x120 on screen, line by line. Host tests with an encoder.
* **APRS messages**: messages addressed to you are shown and acknowledged automatically (rate limited: 6 acks / 10 min, alphanumeric ids only), and you can reply with canned texts.
* **APRS background RX** setting is kept after power off; DTMF sequences are notified in the background.
* **Station → GPS waypoint** (`*` in the stations / radar view), waypoint drawn on the radar.
* **GPS log → GPX**: `tools/opengd77_gps_log_to_gpx.py` downloads the upstream NMEA log (GPS mode On+Log) over USB.
* `make build-all` no longer deletes the bins of the variants it has already built.
* DM-1701 / RT-84 (120-line screen): the SSTV status line covers the top of the picture.
* README and changelog: the fork is now developed independently, maintained by SP7TQ.

## R20260131-EA4IPW.3 — 2026-11-19

The first release from SP7TQ.

* **APRS receive (AFSK 1200)**, on the RSSI screen with key `9`:
  * own decoder on the HR-C6000 I2S RX audio: 4 slicers for FM twist, DPLL, HDLC, CRC;
  * views: frames, raw view (TNC2 text + hex dump), stations (distance, bearing, age) and radar (north up);
  * positions: uncompressed, compressed, Mic-E, objects and items;
  * background RX on `SK1+4` or a quickkey, with notifications.
  * Frame decoding is confirmed on air. The stations, radar and background RX *(untested)*.
* **Radiosonde hunting**: 401/403/405 MHz band-scope presets, waypoint entry from the keypad, and fox-hunt.
* **VFO sweep**:
  * `SK1+3` band presets;
  * fix: `SK1+0` was swallowed by the "any key stops the scan" check.
* **GPS**:
  * waypoint page (arrow, distance, bearing back);
  * trip computer (distance, moving time, average and maximum speed, altitude gain and loss).
* **RSSI screen**: fox-hunt mode with a pitch beep that follows the signal, max-hold and the GPS bearing to the maximum.
* **Quickkeys menu** and new quickkey actions; waterfall peak hold, strongest-signal marker and tune to peak.
* Polish how-to (`PLANS/rt3s_instrukcja_pl.md`), credits in the firmware info screen.

## R20260131-EA4IPW.1 / .2 — by EA4IPW

* VFO band scope and scrolling waterfall (toggled with `*`).
* Custom-data area auto-recovery and reset tool.
* Command-line Makefile and containerised build.
* GitHub Actions build matrix and releases.
* Release bins named after the hardware (RT3S, RT3S 10W, RT-84/DM-1701).
