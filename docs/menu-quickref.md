# RT3S quick reference

The main pages and keys. In detail: [menu guide](menu-guide.md) · all entries as text: [menu tree](menu-tree.md).

## The menu

| `GREEN` Main menu | Settings | `#` Help |
|---|---|---|
| <img src="screens/menu/main.png" alt="GREEN Main menu" width="230"> | <img src="screens/menu/slider.png" alt="Settings" width="230"> | <img src="screens/menu/help.png" alt="# Help" width="230"> |
| key = tile | knob = value, live | explains every tile |

| Key | Does |
|---|---|
| `1`…`9` `0` `*` `#` | menu: open the tile · settings: select it (two values: switch it) |
| same key again | open what is behind the `+` |
| `▲` `▼` | previous / next tile |
| knob | change the value |
| `GREEN` | open, or save and leave |
| `RED` | back, without saving |
| `#` | help. **Hold** it where `#` is a tile, and behind a `+` |
| `SK2`+number | put the selected tile on this quickkey |

| Main menu | then |
|---|---|
| `1` Zone | |
| `2` Contacts | `1` DMR · `2` DTMF · `3` New |
| `3` Channel details | `1` Name · `2` **RxFreq** · `3` **TxFreq** (`3` `3` `2` Shift) · `4` Tones / Call · `5` SQL / ID · `6` BW / Talker alias · `7` Power · `8` Scan · `9` APRS · `0` TX · `*` Mode · `#` More |
| `4` Rx log | `1` Last heard · `2` Radio check · `3` Coverage |
| `5` Options | `1` General · `2` Radio · `3` Display · `4` Sound · `5` Language · `6` Calibration · `7` Theme · `8` APRS · `9` Reset · `0` Quickkeys |
| `6` Data | `1` APRS RX · `2` SMS · `3` SSTV (`*` pictures) · `4` DTMF · `5` CW · `6` STQC |
| `7` Location | `1` GPS · `2` Position · `3` Satellite · `4` Waypoints |
| `8` Emergency | `1` PACE · `2` Net control · `3` Sked |
| `9` Info | `1` Event log · `2` Radio info · `3` Firmware |
| `0` RSSI · `*` Keypad lock · `#` Help | unlock: `SK2`+`*` |

## Channel details

| `3` FM | `3` DMR | `3` `3` `3` Tx and shift |
|---|---|---|
| <img src="screens/menu/channel_fm.png" alt="3 FM" width="230"> | <img src="screens/menu/channel_dmr.png" alt="3 DMR" width="230"> | <img src="screens/menu/ch_shift.png" alt="3 3 3 Tx and shift" width="230"> |
| `2` Rx and `3` Tx are set separately | `4` `5` `6` are different | `2`, then the knob: usual repeater shifts |

> `GREEN` keeps changes only until you leave the channel. **`SK2`+`GREEN` stores them.**

## Important settings

| `5` `2` Radio | `5` `3` Display | `5` `4` Sound |
|---|---|---|
| <img src="screens/menu/radio.png" alt="5 2 Radio" width="230"> | <img src="screens/menu/display.png" alt="5 3 Display" width="230"> | <img src="screens/menu/sound.png" alt="5 4 Sound" width="230"> |
| TXlock, limits, scan, squelch | light, style, clock | beeps, microphone, VOX |

**Often needed**, from the main screen (then the knob, `GREEN` saves):

| | |
|---|---|
| Brightness | `GREEN` `5` `3` |
| Screen style | `GREEN` `5` `3` `4` |
| Beep volume | `GREEN` `5` `4` `2` |
| Never transmit (TXlock) | `GREEN` `5` `2` `1` switches it |

## On the main screen

| Key | Channel | VFO |
|---|---|---|
| `GREEN` | main menu | main menu |
| `SK1`+`GREEN` | quick menu | quick menu |
| `SK2`+`GREEN` | channel details | VFO details |
| `RED` | go to the VFO | go to the channels (hold: VFO A / B) |
| knob | channel | frequency |
| `SK2`+knob | zone | |
| numbers | channel number, then `GREEN` | frequency |
| `▲` `▼` | squelch (FM), talk group (DMR) | the same |
| hold `▲` | start the scan | start the scan |
| `SK2`+`▲` `▼` | power | power |
| `*` | bandwidth (FM), time slot (DMR) | the same |
| `SK2`+`*` | FM / DMR | FM / DMR |
| `#` | type a talk group or ID | the same |
| hold `#` | swap Rx and Tx (reverse) | band scope |
| `SK2`+`#` | contact list | contact list |
| `SK2`+number | your quickkey | your quickkey |
| hold `SK2` | monitor: open the squelch | the same |

| `SK1`+ | |
|---|---|
| `1` / `2` | APRS on, off / send a beacon now |
| `4` | APRS receive in the background |
| `5` | blackout: light off, no beeps, no LEDs. You still hear the channel |
| `9` `9` | **SOS**: transmits APRS emergency beacons! The same again stops it |
| `RED` | day / night colours |

## RSSI

| `0` RSSI graph | `#` Fox hunt |
|---|---|
| <img src="screens/menu/screen_rssi.png" alt="0 RSSI graph" width="230"> | <img src="screens/menu/screen_fox.png" alt="# Fox hunt" width="230"> |
| `1` `3` or knob: 30 s … 1h15 · `0` clear | `0` resets the maximum |

`▲` `▼` squelch · `*` raw values · `9` APRS RX

## Colours

**Green** On, good · **red** Off, fault · **orange** needs attention · **white** plain value · **grey** not available
