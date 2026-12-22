# Menu tree

The whole menu as text. The character in front is the key. `+` = settings behind the tile: press its key twice.
What each entry does: [menu guide](menu-guide.md). At a glance: [quick reference](menu-quickref.md).

## Main menu (GREEN)

```text
MENU
├── 1 Zone
│   └── list of your zones
├── 2 Contacts
│   ├── 1 DMR contacts
│   │   └── a contact
│   │       ├── 1 TX
│   │       ├── 2 Edit
│   │       └── 3 Delete
│   ├── 2 FM DTMF contacts
│   └── 3 New contact
├── 3 Channel details
│   ├── on FM and DMR
│   │   ├── 1 Name
│   │   ├── 2 RxFreq + Step
│   │   ├── 3 TxFreq + Shift
│   │   ├── 7 Power
│   │   ├── 8 Scan + A.skip
│   │   ├── 9 APRS
│   │   ├── 0 TX + TOT, VOX
│   │   ├── * Mode
│   │   └── # More + Eco, Locat., Lat, Lon
│   ├── only on FM
│   │   ├── 4 Tones + Rx
│   │   ├── 5 SQL
│   │   └── 6 BW
│   └── only on DMR
│       ├── 4 Call + TS, TGlist, Contct
│       ├── 5 ID + DMO
│       └── 6 TA + TS2
├── 4 Rx log
│   ├── 1 Last heard
│   ├── 2 Radio check
│   └── 3 Coverage
├── 5 Options
│   ├── 1 General options
│   │   ├── 1 Keys + Repeat
│   │   ├── 2 Lock
│   │   ├── 3 VolLck
│   │   ├── 4 ChLock
│   │   ├── 5 Hotsp.
│   │   ├── 6 Eco
│   │   ├── 7 SafeOn
│   │   ├── 8 AutOff + WithRF
│   │   ├── 9 Sat
│   │   ├── 0 GPS
│   │   ├── * Temp
│   │   └── # Batt
│   ├── 2 Radio options
│   │   ├── 1 TXlock
│   │   ├── 2 Limits
│   │   ├── 3 PTT
│   │   ├── 4 Power + Mode
│   │   ├── 5 Scan + Delay, Dwell, Boot
│   │   ├── 6 SQL + VHF, 220, UHF
│   │   ├── 7 DMRflt
│   │   ├── 8 DMRcrc
│   │   └── 9 PrivC.
│   ├── 3 Display options
│   │   ├── 1 Light + Night, Min, Mode, Time
│   │   ├── 2 Night
│   │   ├── 3 Invert
│   │   ├── 4 Style
│   │   ├── 5 Palet.
│   │   ├── 6 Text
│   │   ├── 7 Header + Time, Batt
│   │   ├── 8 Clock + Zone, Set
│   │   ├── 9 Caller + Lines, Talker
│   │   ├── 0 Dist.
│   │   ├── * Volume
│   │   └── # LEDs
│   ├── 4 Sound options
│   │   ├── 1 Prompt
│   │   ├── 2 Beep
│   │   ├── 3 TOTbp
│   │   ├── 4 DMRbp
│   │   ├── 5 RXbp
│   │   ├── 6 Talker
│   │   ├── 7 MicDMR
│   │   ├── 8 MicFM
│   │   ├── 9 RX AGC
│   │   ├── 0 VOXtl
│   │   └── * VOX
│   ├── 5 Language
│   │   └── 1 Fixed
│   ├── 6 Calibration
│   ├── 7 Theme options
│   │   ├── 1 Day
│   │   └── 2 Night
│   ├── 8 APRS options
│   │   ├── 1 Mode
│   │   ├── 2 Power
│   │   ├── 3 Pos.
│   │   ├── 4 Interv
│   │   ├── 5 Decay
│   │   ├── 6 Compr.
│   │   ├── 7 Speed + Fast, LowSpd, HiSpd
│   │   ├── 8 Turn + Slope, Time
│   │   ├── 9 Global
│   │   ├── 0 Reply
│   │   └── * Text
│   ├── 9 Reset config
│   └── 0 Quickkeys
│       └── 0..9: what SK2 + number opens
├── 6 Data
│   ├── 1 APRS RX
│   │   └── # next view: frames, stations, radar, messages
│   ├── 2 DMR SMS
│   ├── 3 SSTV
│   │   └── * saved pictures
│   ├── 4 DTMF
│   ├── 5 CW
│   └── 6 STQC
├── 7 Location
│   ├── 1 GPS
│   │   └── 6 pages: status, signal, sky, position, waypoint, trip
│   ├── 2 Position
│   ├── 3 Satellite
│   └── 4 Waypoints
├── 8 Emergency
│   ├── 1 Plan PACE
│   ├── 2 Net control
│   └── 3 Sked
├── 9 Info
│   ├── 1 Event log
│   ├── 2 Radio info
│   │   └── 6 pages: battery, time, date, position, temperature, graph
│   └── 3 Firmware info
├── 0 RSSI
├── * Keypad lock
└── # Help
```

## Quick menus (SK1 + GREEN)

```text
On a channel
├── 1 Ch>VFO
├── 2 VFO>Ch
├── 3 FMflt
├── 4 DMRflt
├── 5 CCscan
├── 6 TSflt
├── 7 Direct
├── 8 Roam
└── 9 Mute
```

```text
In the VFO
├── 1 VFO
├── 2 Swap
├── 3 Rx>Tx
├── 4 Tx>Rx
├── 5 NewCh
├── 6 Dual
├── 7 ToneSc
├── 8 FMflt
├── 9 DMRflt
├── 0 Bind
├── * CC/TS + TSflt
└── # Mute
```
