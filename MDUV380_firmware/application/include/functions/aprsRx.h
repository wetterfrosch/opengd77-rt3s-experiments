/*
 * Fork: APRS receive (AFSK 1200) - capture control, frame history, station
 * list and AX.25 / APRS parsing. The demodulator itself is in aprsRxDecoder.c,
 * the parsing (hardware independent) in aprsRxParse.c.
 *
 * Use of this source code or binary releases for commercial purposes is
 * strictly forbidden (see license.txt).
 */
#ifndef _OPENGD77_APRS_RX_H_
#define _OPENGD77_APRS_RX_H_

#include <stdint.h>
#include <stdbool.h>
#include "functions/aprsRxDecoder.h"
#include "functions/sstvRx.h"
#include "functions/pocsagRx.h"
#include "functions/pocsagRic.h"
#include "functions/fieldData.h"
#include "functions/aprsDigi.h"

#if defined(HAS_FIELD_TOOLS)
#define HAS_APRS_DIGI   // Fork: digipeater (its settings live in the field data flash)
#endif

#define APRS_RX_HISTORY_SIZE   8U
#define APRS_RX_STORED_LEN     200U // longer frames are kept truncated (typical APRS frames are < 150 bytes)
#define APRS_RX_CALL_LEN       10U  // "SP5ABC-15" / 9 chars object name + NUL
#define APRS_RX_MAX_PATH        8U
#define APRS_RX_MAX_STATIONS   16U
#define APRS_RX_MSG_TEXT_LEN   128U // 67 chars in APRS 1.0.1, but warnings and bulletins are often longer (+ NUL)
#define APRS_RX_MSG_ID_LEN     6U   // 5 chars max + NUL
#define APRS_RX_MAX_MESSAGES   5U
#define APRS_RX_TONE_TEXT_LEN  64U  // DTMF / CW decoded text kept for display

typedef enum
{
	APRS_RX_STATE_OFF = 0,
	APRS_RX_STATE_LISTENING,
	APRS_RX_STATE_PAUSED,    // not FM, transmitting, or a sound is playing
	APRS_RX_STATE_NO_CLOCK   // the HR-C6000 does not clock the I2S
} aprsRxState_t;

typedef struct
{
	uint32_t timeMs;
	uint16_t len;            // without FCS, <= APRS_RX_STORED_LEN
	bool     truncated;
	uint8_t  digi;           // aprsRxDigiMark_t
	uint8_t  data[APRS_RX_STORED_LEN];
} aprsRxFrame_t;

typedef enum
{
	APRS_RX_DIGI_NONE = 0,   // not for this digipeater (or a duplicate)
	APRS_RX_DIGI_QUEUED,     // waiting for the channel
	APRS_RX_DIGI_SENT,       // relayed
	APRS_RX_DIGI_DROPPED     // for us, but not relayed (rate limit, hops, channel stayed busy ...)
} aprsRxDigiMark_t;

typedef struct
{
	char           src[APRS_RX_CALL_LEN];
	char           dst[APRS_RX_CALL_LEN];
	char           dstRaw[7];   // 6 raw destination characters (Mic-E)
	char           path[APRS_RX_MAX_PATH][APRS_RX_CALL_LEN + 1]; // + '*' when repeated
	uint8_t        pathCount;
	const uint8_t *info;
	uint16_t       infoLen;
} aprsRxParsed_t;

typedef struct
{
	char    name[APRS_RX_CALL_LEN]; // source callsign, or object / item name
	double  lat;
	double  lon;
	char    symTable;
	char    symCode;
	int16_t courseDeg;  // -1: unknown
	int16_t speedKmh;   // -1: unknown
	bool    killed;     // object / item deleted
	bool    compressed;  // compressed position
	uint16_t commentPos; // info[] index after the position (data extension, comment), 0: no position
} aprsRxPosition_t;

typedef struct
{
	char     name[APRS_RX_CALL_LEN];
	uint32_t lastMs;
	float    lat;
	float    lon;
	bool     hasPos;
	char     symTable;
	char     symCode;
	bool     isObject;   // object / item (named by another station), not a station heard itself
	int16_t  courseDeg;
	int16_t  speedKmh;
	uint16_t count;      // frames heard
} aprsRxStation_t;

typedef struct
{
	char addressee[APRS_RX_CALL_LEN];
	char text[APRS_RX_MSG_TEXT_LEN];
	char msgId[APRS_RX_MSG_ID_LEN];  // empty: no acknowledgement wanted
	bool isAck;                      // text empty, msgId = acknowledged message
	bool isRej;
} aprsRxMessage_t;

typedef enum
{
	APRS_MSG_IN = 0,       // addressed to me
	APRS_MSG_IN_BULLETIN,  // BLNx / ALL / CQ
	APRS_MSG_OUT_PENDING,  // sent by me, waiting for the ack
	APRS_MSG_OUT_ACKED,
	APRS_MSG_OUT_REJECTED,
	APRS_MSG_OUT_FAILED,   // no ack after the retries
	APRS_MSG_OUT_NOT_SENT  // no APRS config / TX not allowed
} aprsRxMsgKind_t;

typedef struct
{
	char     peer[APRS_RX_CALL_LEN]; // from (in) / to (out)
	char     text[APRS_RX_MSG_TEXT_LEN];
	char     msgId[APRS_RX_MSG_ID_LEN];
	uint32_t timeMs;
	uint8_t  kind;                   // aprsRxMsgKind_t
	uint8_t  tries;
	bool     unread;
} aprsRxMsgEntry_t;

typedef struct
{
	aprsRxState_t state;
	uint8_t       levelPercent;  // audio peak over the last second, 0..100
	uint32_t      framesOk;
	uint32_t      crcErrors;
} aprsRxStatus_t;

// Capture runs while the monitor screen or the background mode wants it.
void aprsRxSetMonitor(bool on);
void aprsRxSetBackground(bool on);
bool aprsRxGetBackground(void);
void aprsRxToggleBackground(void); // with a notification
// Main loop. Moves decoded frames to the history / station list.
void aprsRxTick(void);
uint32_t aprsRxGetGeneration(void); // incremented on every new frame
void aprsRxGetStatus(aprsRxStatus_t *status);

uint32_t aprsRxHistoryCount(void);
const aprsRxFrame_t *aprsRxHistoryGet(uint32_t index); // 0 = newest
void aprsRxHistoryClear(void);

uint32_t aprsRxStationCount(void);
const aprsRxStation_t *aprsRxStationGet(uint32_t index); // 0 = last heard
bool aprsRxOwnPosition(double *lat, double *lon);       // GPS fix, else the fixed location from the settings

// Messages (newest first). Incoming ones addressed to me are acknowledged automatically.
uint32_t aprsRxMessageCount(void);
const aprsRxMsgEntry_t *aprsRxMessageGet(uint32_t index);
uint32_t aprsRxMessageUnreadCount(void);
void aprsRxMessagesMarkRead(void);
void aprsRxMessagesClear(void);
void aprsRxSendMessage(const char *to, const char *text); // queued, sent from aprsRxTick(), up to 3 tries
bool aprsRxGetOwnCall(char *buf, uint32_t size);         // false: no APRS config, no TX possible

// DTMF / CW decoded text (oldest .. newest), returns the length; 'serial' changes on new chars
uint32_t aprsRxToneText(bool cw, char *out, uint32_t size, uint32_t *serial);
void aprsRxToneTextClear(void);

// STQC selcalls (receive only): newest first. addrLen / cmdLen 0: that part was not received
#define APRS_RX_STQC_CALLS  5U
typedef struct
{
	uint32_t ms;       // ticksGetMillis() when received
	uint16_t addr;
	uint16_t cmd;
	uint8_t  addrLen;
	uint8_t  cmdLen;
} aprsRxStqcCall_t;
uint32_t aprsRxStqcCount(void);
const aprsRxStqcCall_t *aprsRxStqcGet(uint32_t index);
uint32_t aprsRxStqcSerial(void);   // changes when a call is added or the list cleared
void aprsRxStqcClear(void);
// "A1231 C4567", "A1231", "C4567"
void aprsRxStqcFormat(const aprsRxStqcCall_t *call, char *buf, uint32_t size);

// POCSAG pages (receive only), newest first. Decoded from the same FM RX audio as APRS / DTMF / CW.
#define APRS_RX_POCSAG_PAGES  2U
typedef struct
{
	uint32_t          ms;    // ticksGetMillis() when received
	pocsagRxMessage_t page;
	int8_t            ownSlot; // slot of the RIC in the saved list (functions/pocsagRic.h), -1: not in the list
	char              ownName[POCSAG_RIC_NAME_LEN + 1];
} aprsRxPocsag_t;
uint32_t aprsRxPocsagCount(void);
const aprsRxPocsag_t *aprsRxPocsagGet(uint32_t index);
uint32_t aprsRxPocsagSerial(void);   // changes when a page is added or the list cleared
void aprsRxPocsagClear(void);
uint16_t aprsRxPocsagLockedBaud(void); // 0: no POCSAG sync at the moment

#if defined(HAS_APRS_DIGI)
// Digipeater (see aprsDigi.h). While its mode is not Off the receiver runs, as in the background mode.
typedef struct
{
	uint32_t relayed;
	uint32_t dropped;
	uint32_t lastMs;                   // ticksGetMillis() of the last relay, 0: none yet
	char     last[APRS_RX_CALL_LEN];   // source of the last relayed frame
} aprsRxDigiStats_t;

void aprsRxDigiGetSettings(aprsDigiSettings_t *s);
void aprsRxDigiSetSettings(const aprsDigiSettings_t *s); // saved to the flash, applied at once
bool aprsRxDigiIsActive(void);                           // mode not Off
void aprsRxDigiGetStats(aprsRxDigiStats_t *st);
#endif

// SSTV: while on, the RX audio goes to the SSTV decoder only (it borrows the APRS decoder memory)
void aprsRxSetSstv(bool on, sstvRxPixelCallback_t pixelCallback);
bool aprsRxGetSstv(void);

// Parsing (aprsRxParse.c)
bool aprsRxParse(const aprsRxFrame_t *frame, aprsRxParsed_t *parsed);
// Full TNC2 monitor line: SRC>DST,PATH*:info (non printable chars as '.')
uint32_t aprsRxFormatTnc2(const aprsRxFrame_t *frame, char *out, uint32_t outSize);
bool aprsRxParsePosition(const aprsRxParsed_t *parsed, aprsRxPosition_t *pos);
bool aprsRxParseMessage(const aprsRxParsed_t *parsed, aprsRxMessage_t *msg);
// Third-party frame ("}SRC>DST,PATH:info", sent by IGates): src / dst / info become the inner ones.
// false: a third-party frame with a broken header. Other frames are left as they are (true).
bool aprsRxUnwrapThirdParty(aprsRxParsed_t *parsed);
double aprsRxDistanceKm(double lat1, double lon1, double lat2, double lon2);
double aprsRxBearingDeg(double lat1, double lon1, double lat2, double lon2);
void aprsRxFormatDistance(double km, char *buf, uint32_t size); // "850m", "12.3km", "123km"

#endif
