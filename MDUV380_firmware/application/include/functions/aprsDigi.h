/*
 * Fork: APRS digipeater (new-N paradigm), hardware independent core.
 *
 * Modes build on each other:
 *   OFF       nothing is relayed
 *   OWN_CALL  frames addressed to the digi call (call + digi SSID) or to the alias
 *   FILL_IN   as above + WIDE1-1
 *   WIDE      as above + WIDEn-N (n <= maxN), decremented, own call inserted
 *
 * A relayed frame always carries the digi call with the H bit set (traceable,
 * identifies the station). Frames from the own callsign (any SSID), frames
 * that already went through this digi, truncated / non UI frames and frames
 * asking for more hops than allowed are never relayed.
 *
 * The rewrite, the duplicate filter and the rate limit are plain C (host
 * tests in tests/aprs_rx/test_digi.c). aprsRx.c feeds received frames in and
 * aprs.c transmits the result (aprsSendRawFrame()).
 *
 * Use of this source code or binary releases for commercial purposes is
 * strictly forbidden (see license.txt).
 */
#ifndef _OPENGD77_APRS_DIGI_H_
#define _OPENGD77_APRS_DIGI_H_

#include <stdint.h>
#include <stdbool.h>

typedef enum
{
	APRS_DIGI_MODE_OFF = 0,
	APRS_DIGI_MODE_OWN_CALL,
	APRS_DIGI_MODE_FILL_IN,
	APRS_DIGI_MODE_WIDE,
	APRS_DIGI_MODE_MAX = APRS_DIGI_MODE_WIDE
} aprsDigiMode_t;

#define APRS_DIGI_CALL_LEN          6U   // AX.25 callsign, without SSID
#define APRS_DIGI_ALIAS_LEN         6U
#define APRS_DIGI_MAX_PATH          8U   // AX.25 allows 8 digipeater fields
// Largest frame (without FCS) handed to the transmitter: 16 + 3 flags and a
// worst case bit stuffing (6/5) of frame + FCS must fit the 256 byte encoder buffer.
#define APRS_DIGI_MAX_FRAME_LEN     195U
#define APRS_DIGI_DUPE_MS           30000U
#define APRS_DIGI_DUPE_SLOTS        16U
#define APRS_DIGI_RATE_WINDOW_MS    60000U

#define APRS_DIGI_SSID_DEFAULT      1U
#define APRS_DIGI_MAX_N_MIN         1U
#define APRS_DIGI_MAX_N_DEFAULT     2U
#define APRS_DIGI_MAX_N_MAX         2U   // more than WIDE2-2 is not wanted in Europe
#define APRS_DIGI_RATE_MIN          1U   // relayed frames a minute
#define APRS_DIGI_RATE_DEFAULT      6U
#define APRS_DIGI_RATE_MAX          30U
#define APRS_DIGI_POWER_DEFAULT     5U   // 0: channel power, else level + 1 (5: 1W on the RT3S)

typedef struct
{
	uint8_t mode;        // aprsDigiMode_t
	uint8_t ssid;        // 0..15, SSID of the digi call
	uint8_t maxN;        // APRS_DIGI_MAX_N_MIN..APRS_DIGI_MAX_N_MAX (WIDE mode)
	uint8_t power;       // 0: channel power, else power level + 1
	uint8_t ratePerMin;  // APRS_DIGI_RATE_MIN..APRS_DIGI_RATE_MAX
	char    alias[APRS_DIGI_ALIAS_LEN + 1]; // "" or A-Z / 0-9, NUL terminated
} aprsDigiSettings_t;

typedef enum
{
	APRS_DIGI_NOT_FOR_US = 0,  // no unused hop for this digi (or digi off)
	APRS_DIGI_RELAY_OWN_CALL,  // addressed to the digi call
	APRS_DIGI_RELAY_ALIAS,     // addressed to the alias
	APRS_DIGI_RELAY_WIDE1,     // WIDE1-1 (fill-in)
	APRS_DIGI_RELAY_WIDEN,     // WIDEn-N
	APRS_DIGI_DROP_INVALID,    // not a complete AX.25 UI frame
	APRS_DIGI_DROP_OWN,        // sent by the own callsign
	APRS_DIGI_DROP_LOOP,       // already relayed by this digi
	APRS_DIGI_DROP_HOPS,       // WIDEn-N above the allowed n, or a bogus N
	APRS_DIGI_DROP_FULL,       // no room for the digi call (8 hops), or too long to send
} aprsDigiResult_t;

static inline bool aprsDigiResultIsRelay(aprsDigiResult_t r)
{
	return ((r >= APRS_DIGI_RELAY_OWN_CALL) && (r <= APRS_DIGI_RELAY_WIDEN));
}

void aprsDigiSettingsDefault(aprsDigiSettings_t *s);
void aprsDigiSettingsSanitise(aprsDigiSettings_t *s); // out of range values -> defaults, alias upper case

// Callsign / alias text: 1..6 of A-Z, 0-9 (lower case accepted). Empty is valid for an alias.
bool aprsDigiCallIsValid(const char *call, bool allowEmpty);

// Builds the relayed frame. 'myCall': the station callsign without SSID (e.g. the radio name).
// 'in' / 'inLen': received frame without FCS. On a relay result 'out' holds the new frame
// (at most inLen + 7 bytes, <= APRS_DIGI_MAX_FRAME_LEN) and '*outLen' its length.
aprsDigiResult_t aprsDigiRewrite(const aprsDigiSettings_t *s, const char *myCall,
		const uint8_t *in, uint16_t inLen, uint8_t *out, uint16_t *outLen);

// Duplicate filter over source, destination and information field (the path is ignored),
// APRS_DIGI_DUPE_MS long. aprsDigiDupeCheckAndRemember() returns true for a duplicate,
// else remembers the frame.
bool aprsDigiDupeCheckAndRemember(const uint8_t *frame, uint16_t len, uint32_t nowMs);
void aprsDigiDupeClear(void);

// At most 'perMin' relays in any APRS_DIGI_RATE_WINDOW_MS window. Takes a slot when it allows.
bool aprsDigiRateAllows(uint32_t nowMs, uint8_t perMin);
void aprsDigiRateClear(void);

const char *aprsDigiModeName(uint8_t mode);    // "Off", "Own call", "Fill-in", "Wide"
const char *aprsDigiResultName(aprsDigiResult_t r);

#endif
