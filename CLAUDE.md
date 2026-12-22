# RT3S firmware: working notes

Fork of sptq/opengd77-rt3s-experiments for the Retevis RT3S (build platform `MDUV380`).
This file is for whoever continues the work, human or AI. It lives on `combined` / `combined-dmr` only.

## Branches

| Branch | Content | Upstream PR |
|---|---|---|
| `main` | upstream, no own work | - |
| `pocsag-rx` | POCSAG receive, 512 baud, RIC list | #101 |
| `pocsag-1200` | on top of `pocsag-rx`: 1200 baud (DAPNET) instead of 512 | after an on-air test, into #101 |
| `rssi-history-graph` | signal graph on the RSSI screen | own PR |
| `aprs-repeater` | APRS digipeater | own PR |
| `menu-groups` | main menu in 9 groups, icons, Data quick menu | ask the maintainer first |
| `sfr-timing-test` | DMR repeater step 0, a measurement only | never, fork only |
| `combined` | all of the above except the DMR test | never |
| `combined-dmr` | `combined` + DMR test: **the default build** | never |

Rules:
- Work on the feature branch, then merge it into `combined`, then `combined` into `combined-dmr`.
- Never merge `combined` back into a feature branch.
- `menu-groups` is based on `main` and does not know POCSAG. The POCSAG menu entry and icon are a commit on `combined`.
- No details of the paging networks used for testing (names, frequencies, RICs) in code, comments or docs. DAPNET is fine.
- AI-generated commits say so in the message.

## Menu: `menu-groups` decides

The menu structure is designed on `menu-groups` (in its own chat). `combined` and `combined-dmr` follow it: they take
the structure over by merging and change nothing in it, except for adding the entries of our features.
`menu-groups` itself stays free of these features, but its design has to leave room for them:

| Feature | Where it is in the menu | What it needs |
|---|---|---|
| POCSAG | Data, key 3, tile and icon of its own | a view of the Decoders screen (`MENU_DECODERS`), opened by `menuDecodersSelectView()` |
| APRS digipeater | Options > APRS, six entries at the end: Digi mode, call, alias, max, power, rate | stay at the end of that list, stored quickkeys point to positions in it |
| RSSI graph | Signal > RSSI, no entry of its own | keys `1` / `3` time span, `0` clear on that screen |
| DMR test | none, started by the channel name | nothing |

Keys on the POCSAG screen: `*` RIC list, `3` debug view, `5` page in full, `0` clear, `#` next decoder, up / down scroll.

Reserved for the combined branches, do not use on `menu-groups`: `MENU_STRING_DECODER_POCSAG` (-14) and `UI_ICON_POCSAG`.
New names on `menu-groups` start at -15. The Data group must keep room for one more entry (8 at most without POCSAG),
its names have at most 8 characters so that they fit under the icons.

## Build and test

    make -C MDUV380_firmware/tests/aprs_rx                      # host tests
    make -C MDUV380_firmware clean && make -C MDUV380_firmware  # build/OpenGD77_MDUV380.bin

Needs `arm-none-eabi-gcc` with newlib. Icons: edit `docs/icons/icons.txt`, run `docs/icons/make_icons.py`.

## Memory (arm-none-eabi-gcc 13.2, 2026-12-22)

| | main | combined | combined-dmr |
|---|---|---|---|
| Main RAM free | 6124 | 3108 | 2708 |
| Flash free below the codec | about 16.5 k | 4164 | 1988 |

The AMBE codec sits at a fixed address (`0x807537C`). Flash above it (`.upper_text`) has over 100 kB free;
moving code there is the next step before anything big is added.
APRS, DTMF and CW buffers stay as they are.

SPI flash, field data sector 0: `0xA00` POCSAG RICs, `0xA80` POCSAG filter, `0xE00` digipeater settings
(checked by `_Static_assert` in `fieldData.c`).

## Open points

1. **POCSAG 1200 on the air.** The decoder (variant A) reads clean audio, but none of the simulated pages when the
   audio has the pulse shape measured at 512 baud with the HR-C6000 filter open, which is the default on the POCSAG
   screen. The host tests run a table of 8 variants, the firmware only one. Next: receive DAPNET with the filter open
   and normal (debug view `3`, then `1` on the numbers page), capture raw samples (hex page) and fit the decoder.
2. **DMR test.** After the fast switch the receiver reads about -109 dBm where it should read -58 dBm. Deaf or slow to
   settle? Read `c0` / `c8` / `c16` / `c24` and `RXd` in the event log. Channel `SFRTEST` or `SFRTEST2`, 1 W at most, dummy load.
3. **APRS digipeater**, **RSSI graph** and **menu groups** in this combination: not tested on the radio yet. The graph
   may show false values while the digipeater transmits.
4. Ideas: a quickkey per decoder, translated names for the menu groups.
