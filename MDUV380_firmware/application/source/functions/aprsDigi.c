/*
 * Fork: APRS digipeater core (see aprsDigi.h). No hardware access here.
 *
 * Use of this source code or binary releases for commercial purposes is
 * strictly forbidden (see license.txt).
 */
#include <string.h>
#include "functions/aprsDigi.h"

#define ADDR_LEN        7U
#define SSID_H_BIT      0x80U   // has-been-repeated (digipeater fields)
#define SSID_RESERVED   0x60U
#define SSID_EXT_BIT    0x01U   // last address field
#define AX25_UI         0x03U
#define AX25_PID_NOL3   0xF0U

typedef struct
{
	char    call[APRS_DIGI_CALL_LEN + 1];
	uint8_t ssid;
	bool    h;
} ax25Addr_t;

static void addrDecode(const uint8_t *a, ax25Addr_t *out)
{
	uint8_t n = 0U;

	for (uint8_t i = 0U; i < APRS_DIGI_CALL_LEN; i++)
	{
		char c = (char)(a[i] >> 1);
		if (c == ' ')
		{
			break;
		}
		out->call[n++] = c;
	}
	out->call[n] = 0;
	out->ssid = ((a[6] >> 1) & 0x0FU);
	out->h = ((a[6] & SSID_H_BIT) != 0U);
}

static void addrEncode(uint8_t *a, const char *call, uint8_t ssid, bool h, bool last)
{
	uint8_t i = 0U;

	for (; (i < APRS_DIGI_CALL_LEN) && call[i]; i++)
	{
		char c = call[i];
		if ((c >= 'a') && (c <= 'z'))
		{
			c -= ('a' - 'A');
		}
		a[i] = (uint8_t)(c << 1);
	}
	for (; i < APRS_DIGI_CALL_LEN; i++)
	{
		a[i] = (uint8_t)(' ' << 1);
	}
	a[6] = (uint8_t)(SSID_RESERVED | ((ssid & 0x0FU) << 1) | (h ? SSID_H_BIT : 0U) | (last ? SSID_EXT_BIT : 0U));
}

static bool callEquals(const char *a, const char *b)
{
	for (uint8_t i = 0U; i <= APRS_DIGI_CALL_LEN; i++)
	{
		char ca = a[i];
		char cb = b[i];

		if ((ca >= 'a') && (ca <= 'z'))
		{
			ca -= ('a' - 'A');
		}
		if ((cb >= 'a') && (cb <= 'z'))
		{
			cb -= ('a' - 'A');
		}
		if (ca != cb)
		{
			return false;
		}
		if (ca == 0)
		{
			return true;
		}
	}
	return true;
}

// "WIDEn" with n 1..7, returns n (0: not a WIDEn alias)
static uint8_t wideN(const char *call)
{
	if ((strncmp(call, "WIDE", 4) == 0) && (call[4] >= '1') && (call[4] <= '7') && (call[5] == 0))
	{
		return (uint8_t)(call[4] - '0');
	}
	return 0U;
}

bool aprsDigiCallIsValid(const char *call, bool allowEmpty)
{
	size_t n = 0U;

	for (; call[n]; n++)
	{
		char c = call[n];
		if (((c >= 'A') && (c <= 'Z')) || ((c >= 'a') && (c <= 'z')) || ((c >= '0') && (c <= '9')))
		{
			continue;
		}
		return false;
	}
	return ((n <= APRS_DIGI_CALL_LEN) && ((n > 0U) || allowEmpty));
}

void aprsDigiSettingsDefault(aprsDigiSettings_t *s)
{
	memset(s, 0, sizeof(*s));
	s->mode = APRS_DIGI_MODE_OFF;
	s->ssid = APRS_DIGI_SSID_DEFAULT;
	s->maxN = APRS_DIGI_MAX_N_DEFAULT;
	s->power = APRS_DIGI_POWER_DEFAULT;
	s->ratePerMin = APRS_DIGI_RATE_DEFAULT;
}

void aprsDigiSettingsSanitise(aprsDigiSettings_t *s)
{
	aprsDigiSettings_t d;

	aprsDigiSettingsDefault(&d);
	if (s->mode > APRS_DIGI_MODE_MAX)
	{
		s->mode = d.mode;
	}
	if (s->ssid > 15U)
	{
		s->ssid = d.ssid;
	}
	if ((s->maxN < APRS_DIGI_MAX_N_MIN) || (s->maxN > APRS_DIGI_MAX_N_MAX))
	{
		s->maxN = d.maxN;
	}
	if (s->power > 10U) // MAX_POWER_SETTING_NUM + 1
	{
		s->power = d.power;
	}
	if ((s->ratePerMin < APRS_DIGI_RATE_MIN) || (s->ratePerMin > APRS_DIGI_RATE_MAX))
	{
		s->ratePerMin = d.ratePerMin;
	}
	s->alias[APRS_DIGI_ALIAS_LEN] = 0;
	if (aprsDigiCallIsValid(s->alias, true) == false)
	{
		s->alias[0] = 0;
	}
	for (char *c = s->alias; *c; c++)
	{
		if ((*c >= 'a') && (*c <= 'z'))
		{
			*c -= ('a' - 'A');
		}
	}
}

aprsDigiResult_t aprsDigiRewrite(const aprsDigiSettings_t *s, const char *myCall,
		const uint8_t *in, uint16_t inLen, uint8_t *out, uint16_t *outLen)
{
	ax25Addr_t a;
	uint32_t nAddr = 0U;
	uint32_t hopIdx = 0U;   // index of the first unused digipeater field (address index, >= 2)
	bool found = false;

	if ((s == NULL) || (s->mode == APRS_DIGI_MODE_OFF) || (aprsDigiCallIsValid(myCall, false) == false))
	{
		return APRS_DIGI_NOT_FOR_US;
	}

	// Address fields: destination, source, 0..8 digipeaters; the last one has the extension bit
	while (true)
	{
		uint32_t off = (nAddr * ADDR_LEN);

		if ((off + ADDR_LEN) > inLen)
		{
			return APRS_DIGI_DROP_INVALID;
		}
		nAddr++;
		if (in[off + 6U] & SSID_EXT_BIT)
		{
			break;
		}
		if (nAddr >= (2U + APRS_DIGI_MAX_PATH))
		{
			return APRS_DIGI_DROP_INVALID;
		}
	}

	uint32_t hdrLen = (nAddr * ADDR_LEN);
	if ((nAddr < 2U) || ((hdrLen + 2U) > inLen) || (in[hdrLen] != AX25_UI) || (in[hdrLen + 1U] != AX25_PID_NOL3))
	{
		return APRS_DIGI_DROP_INVALID;
	}

	// Never relay the own station (beacons coming back, any SSID)
	addrDecode(&in[ADDR_LEN], &a);
	if (callEquals(a.call, myCall))
	{
		return APRS_DIGI_DROP_OWN;
	}

	// First digipeater field without the H bit; a used field with the digi call means a loop
	for (uint32_t i = 2U; i < nAddr; i++)
	{
		addrDecode(&in[i * ADDR_LEN], &a);
		if (a.h)
		{
			if (callEquals(a.call, myCall) && (a.ssid == s->ssid))
			{
				return APRS_DIGI_DROP_LOOP;
			}
			continue;
		}
		hopIdx = i;
		found = true;
		break;
	}

	if (found == false)
	{
		return APRS_DIGI_NOT_FOR_US;
	}

	// Later fields with the digi call: the frame is meant to pass here later, or is a loop
	// trap. Only the first unused hop is looked at, as every digipeater does.
	addrDecode(&in[hopIdx * ADDR_LEN], &a);

	aprsDigiResult_t result = APRS_DIGI_NOT_FOR_US;
	bool insert = false;
	uint8_t newSsid = 0U;
	bool newH = false;
	uint8_t n = wideN(a.call);

	if (callEquals(a.call, myCall) && (a.ssid == s->ssid))
	{
		result = APRS_DIGI_RELAY_OWN_CALL;
	}
	else if ((s->alias[0] != 0) && callEquals(a.call, s->alias) && (a.ssid == 0U))
	{
		result = APRS_DIGI_RELAY_ALIAS;
	}
	else if ((n == 1U) && (a.ssid == 1U) && (s->mode >= APRS_DIGI_MODE_FILL_IN))
	{
		result = APRS_DIGI_RELAY_WIDE1;
	}
	else if ((n != 0U) && (s->mode >= APRS_DIGI_MODE_WIDE))
	{
		if ((n > s->maxN) || (a.ssid == 0U) || (a.ssid > n))
		{
			return APRS_DIGI_DROP_HOPS;
		}
		result = APRS_DIGI_RELAY_WIDEN;
		insert = true;
		newSsid = (uint8_t)(a.ssid - 1U);
		newH = (newSsid == 0U);
	}
	else
	{
		return APRS_DIGI_NOT_FOR_US;
	}

	uint16_t newLen = (uint16_t)(inLen + (insert ? ADDR_LEN : 0U));
	if ((insert && ((nAddr - 2U) >= APRS_DIGI_MAX_PATH)) || (newLen > APRS_DIGI_MAX_FRAME_LEN))
	{
		return APRS_DIGI_DROP_FULL;
	}

	uint32_t hopOff = (hopIdx * ADDR_LEN);
	bool hopIsLast = ((in[hopOff + 6U] & SSID_EXT_BIT) != 0U);

	memcpy(out, in, hopOff);
	if (insert)
	{
		// MYCALL*,WIDEn-(N-1)  or  MYCALL*,WIDEn*  when N reached 0
		addrEncode(&out[hopOff], myCall, s->ssid, true, false);
		memcpy(&out[hopOff + ADDR_LEN], &in[hopOff], ADDR_LEN);
		out[hopOff + ADDR_LEN + 6U] = (uint8_t)((in[hopOff + 6U] & (uint8_t)~(SSID_H_BIT | 0x1EU)) | ((newSsid & 0x0FU) << 1) | (newH ? SSID_H_BIT : 0U));
		memcpy(&out[hopOff + (2U * ADDR_LEN)], &in[hopOff + ADDR_LEN], (inLen - hopOff - ADDR_LEN));
	}
	else
	{
		// Own call / alias / WIDE1-1 -> MYCALL*
		addrEncode(&out[hopOff], myCall, s->ssid, true, hopIsLast);
		memcpy(&out[hopOff + ADDR_LEN], &in[hopOff + ADDR_LEN], (inLen - hopOff - ADDR_LEN));
	}

	*outLen = newLen;
	return result;
}

// --- duplicate filter -----------------------------------------------------------------------

typedef struct
{
	uint32_t hash;
	uint32_t timeMs;
} dupeEntry_t;

static dupeEntry_t dupes[APRS_DIGI_DUPE_SLOTS];
static uint8_t dupeNext;

static uint32_t fnv1a(uint32_t h, const uint8_t *p, uint32_t len, uint8_t mask6)
{
	for (uint32_t i = 0U; i < len; i++)
	{
		uint8_t b = p[i];

		if ((mask6 != 0U) && ((i % ADDR_LEN) == 6U))
		{
			b &= mask6; // SSID only: no H / C / reserved / extension bits
		}
		h ^= b;
		h *= 16777619UL;
	}
	return h;
}

static bool frameHash(const uint8_t *frame, uint16_t len, uint32_t *hash)
{
	uint32_t nAddr = 0U;

	while (true)
	{
		uint32_t off = (nAddr * ADDR_LEN);

		if ((off + ADDR_LEN) > len)
		{
			return false;
		}
		nAddr++;
		if ((frame[off + 6U] & SSID_EXT_BIT) || (nAddr >= (2U + APRS_DIGI_MAX_PATH)))
		{
			break;
		}
	}

	uint32_t hdrLen = (nAddr * ADDR_LEN);
	if (nAddr < 2U || ((hdrLen + 2U) > len))
	{
		return false;
	}

	uint32_t h = 2166136261UL;
	h = fnv1a(h, frame, (2U * ADDR_LEN), 0x1EU);                    // destination + source
	h = fnv1a(h, &frame[hdrLen + 2U], (len - hdrLen - 2U), 0U);     // information field
	if (h == 0U)
	{
		h = 1U; // 0 marks a free slot
	}
	*hash = h;
	return true;
}

bool aprsDigiDupeCheckAndRemember(const uint8_t *frame, uint16_t len, uint32_t nowMs)
{
	uint32_t h;

	if (frameHash(frame, len, &h) == false)
	{
		return true; // not hashable: treat as a duplicate (never relayed)
	}

	for (uint32_t i = 0U; i < APRS_DIGI_DUPE_SLOTS; i++)
	{
		if ((dupes[i].hash == h) && ((uint32_t)(nowMs - dupes[i].timeMs) < APRS_DIGI_DUPE_MS))
		{
			return true;
		}
	}

	dupes[dupeNext].hash = h;
	dupes[dupeNext].timeMs = nowMs;
	dupeNext = (uint8_t)((dupeNext + 1U) % APRS_DIGI_DUPE_SLOTS);
	return false;
}

void aprsDigiDupeClear(void)
{
	memset(dupes, 0, sizeof(dupes));
	dupeNext = 0U;
}

// --- rate limit -----------------------------------------------------------------------------

static uint32_t rateTimes[APRS_DIGI_RATE_MAX];
static uint8_t rateCount;
static uint8_t rateOldest;

bool aprsDigiRateAllows(uint32_t nowMs, uint8_t perMin)
{
	if (perMin > APRS_DIGI_RATE_MAX)
	{
		perMin = APRS_DIGI_RATE_MAX;
	}

	// Forget the relays that left the window (oldest first)
	while ((rateCount > 0U) && ((uint32_t)(nowMs - rateTimes[rateOldest]) >= APRS_DIGI_RATE_WINDOW_MS))
	{
		rateOldest = (uint8_t)((rateOldest + 1U) % APRS_DIGI_RATE_MAX);
		rateCount--;
	}

	if (rateCount >= perMin)
	{
		return false;
	}

	rateTimes[(rateOldest + rateCount) % APRS_DIGI_RATE_MAX] = nowMs;
	rateCount++;
	return true;
}

void aprsDigiRateClear(void)
{
	rateCount = 0U;
	rateOldest = 0U;
}

const char *aprsDigiModeName(uint8_t mode)
{
	static const char *names[] = { "Off", "Own call", "Fill-in", "Wide" };

	return ((mode <= APRS_DIGI_MODE_MAX) ? names[mode] : "?");
}

const char *aprsDigiResultName(aprsDigiResult_t r)
{
	switch (r)
	{
		case APRS_DIGI_RELAY_OWN_CALL: return "CALL";
		case APRS_DIGI_RELAY_ALIAS:    return "ALIAS";
		case APRS_DIGI_RELAY_WIDE1:    return "WIDE1";
		case APRS_DIGI_RELAY_WIDEN:    return "WIDEN";
		case APRS_DIGI_DROP_INVALID:   return "INVALID";
		case APRS_DIGI_DROP_OWN:       return "OWN";
		case APRS_DIGI_DROP_LOOP:      return "LOOP";
		case APRS_DIGI_DROP_HOPS:      return "HOPS";
		case APRS_DIGI_DROP_FULL:      return "FULL";
		default:                       return "-";
	}
}
