/*
 * Fork: POCSAG (paging) receive decoder core. See pocsagRx.h.
 *
 * Per baud rate (512 / 1200 / 2400):
 *   one pole low pass -> adaptive Schmitt trigger (hi / lo trackers, so audio with a DC offset
 *   and AC coupled audio, where long runs of equal bits decay towards the middle, both work)
 *   -> DPLL on the Schmitt edges, bit sampled in the middle of the bit period
 *   -> sync word search (both polarities) -> batches of 16 codewords -> BCH / parity
 *   -> address / message assembly.
 *
 * Use of this source code or binary releases for commercial purposes is
 * strictly forbidden (see license.txt).
 */
#include <string.h>
#include "functions/pocsagRx.h"

#define POCSAG_SYNC          0x7CD215D8UL
#define POCSAG_IDLE          0x7A89C197UL
#define POCSAG_BCH_POLY      0x769UL   // x^10 + x^9 + x^8 + x^6 + x^5 + x^3 + 1
#define POCSAG_BATCH_WORDS   16U

#define POCSAG_SYNC_ACQUIRE_ERRORS   1U   // bit errors allowed in the sync word that starts a lock
#define POCSAG_SYNC_KEEP_ERRORS      4U   // ... in the sync words of the following batches
#define POCSAG_SYNC_ACQUIRE_EDGE     5U   // edge channels (G, H, I): their pulses are misread now and then (field test: 4 errors in 32 bits)
#define POCSAG_SYNC_KEEP_EDGE        7U
#define POCSAG_EDGE_MIN_CLEAN        5U   // clean code words (at most 1 corrected bit) of 16 that make a first batch real
#define POCSAG_MAX_BAD_PER_BATCH     8U   // more unreadable codewords than this: noise, drop the lock

#define POCSAG_CHANNELS      POCSAG_RX_CHANNELS
#define POCSAG_MIN_AMPLITUDE 30.0f        // half the swing below this: no signal, no edges
#define POCSAG_DEBUG_WINDOW  4000U        // samples per debug window (0.5 s)
#define POCSAG_DUP_WINDOW    12000U       // a page decoded again within 1.5 s by another variant is the same page
#define POCSAG_DUP_ENTRIES   2U
#define POCSAG_RESTORE_FC    300.0f       // variant B: corner frequency of the high pass that is undone
#define POCSAG_RESTORE_FC_D  600.0f       // variant D: a steeper high pass (the first field tests showed a pulse-like signal), no de-emphasis
#define POCSAG_RESTORE_FC_E  1000.0f      // variant E: pulse-like signal, 1 kHz high pass undone, no de-emphasis
#define POCSAG_RESTORE_FC_F  2000.0f      // variant F: 2 kHz
#define POCSAG_RESTORE_LEAK  0.9995f      // ... leaky, so noise and DC offsets cannot run away
#define POCSAG_SCHMITT_B     0.15f        // variants B / C: a lower Schmitt threshold (restored signal, short bits)
#define POCSAG_EMPH_FC_B     500.0f       // variant B: de-emphasis corner that is undone
#define POCSAG_EMPH_FC_C     260.0f       // variant C
#define POCSAG_EDGE_FRACTION 0.60f        // variant G: a pulse is a sample above this fraction of the recent peak
#define POCSAG_EDGE_FRACTION_H 0.72f      // variant H: stricter (ringing after a pulse can fake an edge)
#define POCSAG_EDGE_FRACTION_I 0.84f      // variant I: stricter still
#define POCSAG_EDGE_HOLD     6U           // ... and the following samples are ignored (ringing)
#define POCSAG_EDGE_ENV_TC_S 0.2f         // decay of the peak tracker
#define POCSAG_EDGE_MIN      150.0f       // below this peak there is no signal
// variant J: the audio is compared with the shape of one bit edge measured on the radio (a down-up pulse, 17 samples, ringing included).
// The sign of the match is the direction of the edge; the narrow spikes in the middle of a bit match badly and are ignored
// once the clock is locked.
#define POCSAG_CORR_LEN      17U
#define POCSAG_CORR_FRACTION 0.60f
#define POCSAG_CORR_HOLD     8U           // samples after an edge that are ignored (the sidelobes of the match)
#define POCSAG_CORR_MIN      3000.0f      // below this peak of the match there is no signal
#define POCSAG_CORR_GATE     0.35f        // locked: an edge must come within this part of a bit around the bit boundary
#define POCSAG_SCHMITT       0.30f        // fraction of the amplitude around the middle where the Schmitt trigger flips
#define POCSAG_SCHMITT_2400  0.10f        // 2400 baud: a single bit is 3.3 samples wide and only reaches a fraction of the swing
#define POCSAG_TRACK_TC_S    0.25f        // hi / lo tracker decay
#define POCSAG_PLL_GAIN      0.12f

typedef enum
{
	CH_SEARCH = 0,
	CH_BATCH,
	CH_SYNC
} chState_t;

typedef struct
{
	uint16_t baud;
	float    lpAlpha;
	float    phaseInc;
	float    lp;
	float    hi;
	float    lo;
	float    phase;
	bool     sampled;
	bool     level;       // Schmitt trigger output
	float    schmitt;
	char     variantChar;
	bool     restore;     // variants B / C: undo the high pass
	bool     edgeMode;    // variant G: the signal is pulses at the bit edges, the sign of the last pulse is the level
	bool     corrMode;    // variant J: ... found by matching the shape of an edge
	float    emphK;       // variants B / C: undo the de-emphasis (0: off)
	float    emphPrev;
	float    restoreGain; // 1 + 2 pi fc / fs
	float    restoreX;    // restored sample
	float    restoreY;    // previous input sample

	// debug counters
	uint16_t dbgEdges;
	uint8_t  dbgSyncDist;
	uint16_t dbgAmp;
	uint32_t batchTotal;
	uint32_t badTotal;

	// page acceptance
	uint8_t  syncErrors;  // bits that differed in the sync word that started the lock
	uint8_t  goodBatches; // batches since the sync with few unreadable codewords
	uint8_t  msgWords;    // readable data codewords of the page

	uint32_t shift;       // last 32 bits (raw polarity)
	uint32_t shiftHi;     // the 32 bits before (FLEX channels look at 64)
	uint32_t histLo;      // debug: the last 64 sliced bits, never cleared by the state machine
	uint32_t histHi;
	chState_t state;
	bool     inverted;
	uint8_t  bitCount;
	uint8_t  wordIndex;   // 0..15 inside the batch
	uint8_t  badInBatch;
	uint8_t  cleanInBatch; // code words with at most one corrected bit (a random word is clean in 3 % of the cases)
	bool     verified;     // edge channels: the first batch after the sync was clean enough to be no noise

	// message assembly
	bool     msgActive;
	bool     msgEnded;    // EOT seen, ignore the rest until the next address
	uint8_t  textLen;
	uint32_t accBits;
	uint32_t accBad;
	uint8_t  accLen;
	pocsagRxMessage_t msg;
} pocsagChannel_t;

static pocsagChannel_t channels[POCSAG_CHANNELS];

// Debug: the end of a preamble. When channel 0 has sliced at least 32 alternating bits and then two equal ones in a
// row, the bits that follow are the sync word. 40 bits later every channel's last 64 bits are kept.
#define POCSAG_PRE_MIN_ALT   32U
#define POCSAG_PRE_AFTER     40U
static uint8_t preAlt[POCSAG_CHANNELS];
static uint8_t preCount[POCSAG_CHANNELS]; // bits since the end of the preamble (0: not counting); every channel looks for it in its own bits
static uint8_t preSnapshots;
static volatile uint8_t scopeFreezeAt = 11U; // bits after the end of the preamble (11, 21, 31, 41)
static volatile bool scopeAutoPre;   // freeze the scope 10 bits after the end of a preamble (scope page)
static uint32_t preSnap[POCSAG_CHANNELS][2];
static bool prePrev[POCSAG_CHANNELS];
static pocsagRxCallback_t callback;
static pocsagRxStats_t stats;
static pocsagRxDebug_t debugPublished;
static uint32_t sampleClock;
static int8_t scopeRing[POCSAG_RX_SCOPE_LEN]; // raw / 192, clamped to +-24384: RAM is tight
static uint32_t scopeHead;
#define POCSAG_BITLOG_LEN 12U
// Debug: end of the preamble from the audio itself (independent of a decoder that may not read the bits yet):
// the alternating bits are a regular tone, zero crossings one bit apart; the sync word starts with a longer half wave.
#define POCSAG_TONE_HYST  300    // smallest |sample| the audio has to pass before a zero crossing counts (else a quarter of the tone level)
#define POCSAG_TONE_MIN   48U    // regular zero crossings (bits) before the end of the tone counts
static float    toneT;           // bit length in samples (average of the crossing intervals)
static uint16_t toneSince;       // samples since the last zero crossing
static uint8_t  toneCount;       // regular crossings in a row
static int8_t   toneSign;
static uint8_t  toneMax;         // debug: highest toneCount since the last publish
static uint8_t  toneEnds;        // debug: tone ends found
static float    toneEnv;         // tone level (peak, slowly falling)
static uint16_t toneFreezeIn;    // samples until the scope freezes (0: not waiting)

static uint8_t scopeSamples;                      // running sample counter (only while the scope is not frozen), modulo 256
static uint8_t bitLogPos[POCSAG_CHANNELS][POCSAG_BITLOG_LEN]; // scopeSamples when a bit was decided (mid bit)
static uint16_t bitLogVal[POCSAG_CHANNELS];
static uint8_t bitLogHead[POCSAG_CHANNELS];
static uint8_t bitLogCount[POCSAG_CHANNELS];
static volatile uint8_t scopeMode;   // POCSAG_SCOPE_LIVE / ARMED / CAPTURING / FROZEN
static uint32_t scopeFill;
#define POCSAG_SCOPE_TRIGGER  300U    // default |sample| that starts a triggered capture (UP / DOWN in the debug view)
#define POCSAG_SCOPE_AFTER    140U    // samples kept after the trigger (20 before it)
static uint16_t scopeTrigger = POCSAG_SCOPE_TRIGGER;
static uint32_t dbgWindowCount;
static uint16_t dbgPeak;
static int32_t dbgSum;
static uint32_t dbgAbsSum;
static struct { bool used; uint8_t channel; uint32_t ric; uint32_t hash; uint32_t clock; } dupList[POCSAG_DUP_ENTRIES];
static uint16_t flexHits;
static uint16_t flexCode;
static uint32_t dupNext;
static uint32_t dupCount;
static uint32_t rejectCount;
static uint16_t syndromeOfBit[32]; // index 1..31: syndrome of an error in codeword bit 'k'
static bool tablesReady = false;

static const char numericChars[16] = { '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', '*', 'U', ' ', '-', ']', '[' };

static uint32_t popcount32(uint32_t v)
{
	v = v - ((v >> 1) & 0x55555555UL);
	v = (v & 0x33333333UL) + ((v >> 2) & 0x33333333UL);
	v = (v + (v >> 4)) & 0x0F0F0F0FUL;
	return (uint32_t)(((v * 0x01010101UL) >> 24) & 0xFFU); // 'UL' is 64 bit on the host: mask
}

// 10 bit remainder of a 31 bit value (21 message bits + 10 check bits) modulo the generator
static uint32_t bchRemainder(uint32_t v31)
{
	for (int i = 30; i >= 10; i--)
	{
		if (v31 & (1UL << i))
		{
			v31 ^= (POCSAG_BCH_POLY << (i - 10));
		}
	}
	return (v31 & 0x3FFUL);
}

static void initTables(void)
{
	for (uint32_t k = 1U; k <= 31U; k++)
	{
		syndromeOfBit[k] = (uint16_t)bchRemainder(1UL << (k - 1U));
	}
	tablesReady = true;
}

uint32_t pocsagEncodeCodeword(uint32_t message21)
{
	uint32_t check = bchRemainder((message21 & 0x1FFFFFUL) << 10);
	uint32_t word = ((message21 & 0x1FFFFFUL) << 11) | (check << 1);

	if (popcount32(word) & 1U)
	{
		word |= 1UL;
	}
	return word;
}

bool pocsagCorrectCodeword(uint32_t *codeword, uint8_t maxErrors, uint8_t *errors)
{
	uint32_t w = *codeword;
	uint32_t s;

	if (!tablesReady)
	{
		initTables();
	}

	s = bchRemainder(w >> 1);

	if (s == 0U)
	{
		if ((popcount32(w) & 1U) == 0U)
		{
			*errors = 0U;
			return true;
		}
		if (maxErrors >= 1U) // only the parity bit is wrong
		{
			*codeword = w ^ 1UL;
			*errors = 1U;
			return true;
		}
		return false;
	}

	if (maxErrors == 0U)
	{
		return false;
	}

	// one error in bits 1..31
	for (uint32_t k = 1U; k <= 31U; k++)
	{
		if (syndromeOfBit[k] == s)
		{
			uint32_t c = w ^ (1UL << k);
			uint8_t n = 1U;

			if (popcount32(c) & 1U) // the parity bit was wrong as well
			{
				c ^= 1UL;
				n = 2U;
			}
			if (n <= maxErrors)
			{
				*codeword = c;
				*errors = n;
				return true;
			}
			return false;
		}
	}

	if (maxErrors < 2U)
	{
		return false;
	}

	// two errors in bits 1..31, the parity over the whole word must be even again afterwards
	for (uint32_t a = 1U; a <= 30U; a++)
	{
		for (uint32_t b = a + 1U; b <= 31U; b++)
		{
			if ((syndromeOfBit[a] ^ syndromeOfBit[b]) == s)
			{
				uint32_t c = w ^ (1UL << a) ^ (1UL << b);

				if ((popcount32(c) & 1U) == 0U)
				{
					*codeword = c;
					*errors = 2U;
					return true;
				}
				return false;
			}
		}
	}
	return false;
}

static uint8_t reverseBits(uint8_t v, uint8_t width)
{
	uint8_t r = 0U;

	for (uint8_t i = 0U; i < width; i++)
	{
		r = (uint8_t)((r << 1) | ((v >> i) & 1U));
	}
	return r;
}

static void msgFinish(pocsagChannel_t *c)
{
	if (!c->msgActive)
	{
		return;
	}
	c->msgActive = false;

	// Phantom pages: several decoders with different compensation run in parallel and noise now and then
	// looks like a valid address (about 1 in 60 random codewords) or a valid message word (1 in 4, mostly
	// "corrected" with 2 errors). So a page needs few unreadable and few corrected words for its length, and
	// a page without text (a tone only page) needs a clean sync word and a clean batch.
	{
		bool textOk = ((c->msg.damaged <= (1U + (c->msgWords / 4U))) && (c->msg.corrected <= (1U + (c->msgWords / 3U))));
		bool toneOk = ((c->msgWords > 0U) || ((c->syncErrors == 0U) && (c->badInBatch <= 2U)));

		if ((toneOk == false) || (textOk == false))
		{
			rejectCount++;
			return;
		}
	}

	c->msg.text[c->textLen] = '\0';
	c->msg.baud = c->baud;
	c->msg.variant = c->variantChar;
	c->msg.inverted = c->inverted;

	// The same page decoded by several variants (or baud rates) at once is delivered once: same RIC and function,
	// seen by another channel within the window. The text is not compared, the variants differ in how many characters survive.
	{
		uint32_t key = (c->msg.function & 3U);
		uint32_t chIndex = (uint32_t)(c - channels);

		for (uint32_t i = 0U; i < POCSAG_DUP_ENTRIES; i++)
		{
			if (dupList[i].used && (dupList[i].ric == c->msg.ric) && (dupList[i].hash == key) &&
					(dupList[i].channel != chIndex) && ((sampleClock - dupList[i].clock) < POCSAG_DUP_WINDOW))
			{
				dupCount++;
				return;
			}
		}
		dupList[dupNext].ric = c->msg.ric;
		dupList[dupNext].hash = key;
		dupList[dupNext].channel = (uint8_t)chIndex;
		dupList[dupNext].clock = sampleClock;
		dupList[dupNext].used = true;
		dupNext = ((dupNext + 1U) % POCSAG_DUP_ENTRIES);
	}

	stats.pages++;
	if (callback != NULL)
	{
		callback(&c->msg);
	}
}

static void msgStart(pocsagChannel_t *c, uint32_t word, uint8_t errors)
{
	msgFinish(c);

	memset(&c->msg, 0, sizeof(c->msg));
	c->msg.ric = (((word >> 13) & 0x3FFFFUL) << 3) | (uint32_t)(c->wordIndex >> 1);
	c->msg.function = (uint8_t)((word >> 11) & 3U);
	c->msg.numeric = (c->msg.function == 0U);
	c->msg.corrected = errors ? 1U : 0U;
	c->msgActive = true;
	c->msgEnded = false;
	c->textLen = 0U;
	c->accBits = 0U;
	c->accBad = 0U;
	c->accLen = 0U;
	c->msgWords = 0U;
}

static void msgAppendChar(pocsagChannel_t *c, char ch)
{
	if (c->textLen >= (POCSAG_RX_TEXT_LEN - 1U))
	{
		c->msg.truncated = true;
		return;
	}
	c->msg.text[c->textLen++] = ch;
}

static void msgAddData(pocsagChannel_t *c, uint32_t data20, bool bad, uint8_t errors)
{
	uint8_t unit = c->msg.numeric ? 4U : 7U;

	if (!c->msgActive || c->msgEnded)
	{
		return;
	}

	if (bad)
	{
		if (c->msg.damaged < 255U)
		{
			c->msg.damaged++;
		}
	}
	else
	{
		if (c->msgWords < 255U)
		{
			c->msgWords++;
		}
		if (errors && (c->msg.corrected < 255U))
		{
			c->msg.corrected++;
		}
	}

	c->accBits = (c->accBits << 20) | (bad ? 0UL : (data20 & 0xFFFFFUL));
	c->accBad  = (c->accBad << 20) | (bad ? 0xFFFFFUL : 0UL);
	c->accLen += 20U;

	while (c->accLen >= unit)
	{
		uint32_t mask = (1UL << unit) - 1U;
		uint8_t shiftBy = (uint8_t)(c->accLen - unit);
		uint8_t val = (uint8_t)((c->accBits >> shiftBy) & mask);
		bool unknown = (((c->accBad >> shiftBy) & mask) != 0U);

		c->accLen = shiftBy;
		c->accBits &= ((1UL << c->accLen) - 1U);
		c->accBad  &= ((1UL << c->accLen) - 1U);

		if (c->msg.numeric)
		{
			msgAppendChar(c, unknown ? '?' : numericChars[reverseBits(val, 4U)]);
		}
		else
		{
			uint8_t ch = reverseBits(val, 7U);

			if (unknown)
			{
				msgAppendChar(c, '?');
			}
			else if (ch == 0x04U) // EOT
			{
				c->msgEnded = true;
				return;
			}
			else if (ch == 0U)
			{
				// padding
			}
			else if ((ch >= 0x20U) && (ch < 0x7FU))
			{
				msgAppendChar(c, (char)ch);
			}
			else if ((ch == '\r') || (ch == '\n') || (ch == '\t'))
			{
				msgAppendChar(c, ' ');
			}
			else
			{
				msgAppendChar(c, '.');
			}
		}
	}
}

static void channelLoseLock(pocsagChannel_t *c)
{
	msgFinish(c);
	c->state = CH_SEARCH;
	c->bitCount = 0U;
	stats.lockedBaud = 0U;
	for (uint32_t i = 0U; i < POCSAG_CHANNELS; i++)
	{
		if (channels[i].state != CH_SEARCH)
		{
			stats.lockedBaud = channels[i].baud;
		}
	}
}

static void channelCodeword(pocsagChannel_t *c, uint32_t raw)
{
	uint32_t w = c->inverted ? ~raw : raw;
	uint8_t errors = 0U;
	bool ok;

	// Address codewords are only trusted with 1 error, message codewords with 2:
	// a random word is "correctable" with 2 errors about every second time.
	ok = pocsagCorrectCodeword(&w, 2U, &errors);

	if (ok && (w == POCSAG_IDLE))
	{
		msgFinish(c);
	}
	else if (ok && ((w & 0x80000000UL) == 0U)) // address
	{
		if (errors <= 1U)
		{
			msgStart(c, w, errors);
		}
		else
		{
			ok = false;
		}
	}
	else if (ok) // message
	{
		msgAddData(c, (w >> 11) & 0xFFFFFUL, false, errors);
	}

	if (ok && (errors <= 1U))
	{
		c->cleanInBatch++;
	}
	if (!ok)
	{
		c->badInBatch++;
		c->badTotal++;
		stats.codewordsBad++;
		msgAddData(c, 0U, true, 0U); // keeps the character alignment, '?' in the text
	}
}

// FLEX sync 1 (always 1600 baud, 2 levels): 'A' (16 bit mode code), 0xA6C6AAAA, '~A' (the complement of A).
// Only recognised here, FLEX is not decoded: the point is to find out what a network sends.
#define FLEX_MARKER  0xA6C6AAAAUL

static void flexBit(pocsagChannel_t *c, bool bit)
{
	uint32_t marker, a, cc, d0, dm;

	c->shiftHi = (c->shiftHi << 1) | (c->shift >> 31);
	c->shift = (c->shift << 1) | (bit ? 1UL : 0UL);
	marker = ((c->shiftHi & 0xFFFFUL) << 16) | (c->shift >> 16);
	a = (c->shiftHi >> 16) & 0xFFFFUL;
	cc = c->shift & 0xFFFFUL;

	d0 = popcount32(marker ^ FLEX_MARKER);
	dm = (d0 < (32U - d0)) ? d0 : (32U - d0); // either polarity
	if (dm < c->dbgSyncDist)
	{
		c->dbgSyncDist = (uint8_t)dm;
	}
	if (c->bitCount > 0U)
	{
		c->bitCount--; // hold off: one hit per sync pattern
		return;
	}
	if ((dm <= 3U) && (popcount32((a ^ cc) ^ 0xFFFFUL) <= 3U))
	{
		c->inverted = (d0 > 16U);
		flexCode = (uint16_t)(c->inverted ? (~a & 0xFFFFUL) : a);
		if (flexHits < 65535U)
		{
			flexHits++;
		}
		c->goodBatches = 1U; // shown as 'locked' for the debug window
		c->bitCount = 64U;
	}
}

static void channelBit(pocsagChannel_t *c, bool bit)
{
	c->histHi = (c->histHi << 1) | (c->histLo >> 31);
	c->histLo = (c->histLo << 1) | (bit ? 1UL : 0UL);
	if (scopeMode != POCSAG_SCOPE_FROZEN)
	{
		// where (in scope samples) and how this bit was read, for the scope page
		uint32_t n = (uint32_t)(c - channels);
		uint8_t h = bitLogHead[n];

		bitLogPos[n][h] = scopeSamples;
		bitLogVal[n] = (uint16_t)((bitLogVal[n] & ~(1U << h)) | (bit ? (1U << h) : 0U));
		bitLogHead[n] = (uint8_t)((h + 1U) % POCSAG_BITLOG_LEN);
		if (bitLogCount[n] < POCSAG_BITLOG_LEN)
		{
			bitLogCount[n]++;
		}
	}
	{
		const uint32_t pn = (uint32_t)(c - channels);
		if (preCount[pn] != 0U)
		{
			if (preCount[pn] == 6U)
			{
				// a real preamble end is followed by the sync word 0 11111 00..: bits 1..5 are equal; a single misread edge in the preamble is not
				uint32_t ones = popcount32((uint32_t)((c->histLo >> 1) & 0x1FU));
				if ((ones > 1U) && (ones < 4U))
				{
					preCount[pn] = 0U;
					preAlt[pn] = 0U;
					prePrev[pn] = bit;
					goto preDone;
				}
			}
			if ((++preCount[pn] == scopeFreezeAt) && scopeAutoPre && (scopeMode == POCSAG_SCOPE_LIVE))
			{
				scopeMode = POCSAG_SCOPE_FROZEN; // the window shows the first 10 bits of the sync word
			}
			if (preCount[pn] > POCSAG_PRE_AFTER)
			{
				for (uint32_t i = 0U; i < POCSAG_CHANNELS; i++)
				{
					preSnap[i][0] = channels[i].histLo;
					preSnap[i][1] = channels[i].histHi;
				}
				preSnapshots++;
				preCount[pn] = 0U;
			}
		}
		else if (bit != prePrev[pn])
		{
			if (preAlt[pn] < 255U)
			{
				preAlt[pn]++;
			}
		}
		else
		{
			if (preAlt[pn] >= POCSAG_PRE_MIN_ALT)
			{
				preCount[pn] = 1U;
			}
			preAlt[pn] = 0U;
		}
		prePrev[pn] = bit;
	}
preDone:
	if (c->baud == 1600U)
	{
		flexBit(c, bit);
		return;
	}
	c->shift = (c->shift << 1) | (bit ? 1UL : 0UL);

	switch (c->state)
	{
		case CH_SEARCH:
		{
			uint32_t d0 = popcount32(c->shift ^ POCSAG_SYNC);
			uint32_t d1 = (32U - d0); // the inverted sync word

			if (((d0 < d1) ? d0 : d1) < c->dbgSyncDist)
			{
				c->dbgSyncDist = (uint8_t)((d0 < d1) ? d0 : d1);
			}
			uint32_t tol = c->edgeMode ? POCSAG_SYNC_ACQUIRE_EDGE : POCSAG_SYNC_ACQUIRE_ERRORS;

			if (popcount32(c->shift ^ POCSAG_SYNC) <= tol)
			{
				c->inverted = false;
			}
			else if (popcount32(c->shift ^ ~POCSAG_SYNC) <= tol)
			{
				c->inverted = true;
			}
			else
			{
				break;
			}
			c->state = CH_BATCH;
			c->bitCount = 0U;
			c->wordIndex = 0U;
			c->badInBatch = 0U;
			c->cleanInBatch = 0U;
			c->verified = !c->edgeMode;
			c->syncErrors = (uint8_t)(c->inverted ? popcount32(c->shift ^ ~POCSAG_SYNC) : popcount32(c->shift ^ POCSAG_SYNC));
			c->goodBatches = 0U;
			stats.lockedBaud = c->baud;
			break;
		}

		case CH_BATCH:
		{
			if (++c->bitCount >= 32U)
			{
				c->bitCount = 0U;
				channelCodeword(c, c->shift);
				if (++c->wordIndex >= POCSAG_BATCH_WORDS)
				{
					if (!c->verified)
					{
						// a sync word with up to 5 wrong bits is found in noise now and then: the first batch must
						// hold clearly more clean code words than random bits would
						if (c->cleanInBatch >= POCSAG_EDGE_MIN_CLEAN)
						{
							c->verified = true;
						}
						else
						{
							c->msgActive = false; // nothing of a noise batch is delivered
							c->badTotal -= c->badInBatch;
							stats.codewordsBad -= c->badInBatch;
							channelLoseLock(c);
							break;
						}
					}
					stats.batches++;
					c->batchTotal++;
					if ((c->badInBatch <= 4U) && (c->goodBatches < 255U))
					{
						c->goodBatches++;
					}
					if (c->badInBatch > POCSAG_MAX_BAD_PER_BATCH)
					{
						channelLoseLock(c);
					}
					else
					{
						c->state = CH_SYNC;
					}
				}
			}
			break;
		}

		case CH_SYNC:
		{
			if (++c->bitCount >= 32U)
			{
				uint32_t ref = c->inverted ? ~POCSAG_SYNC : POCSAG_SYNC;

				c->bitCount = 0U;
				if (popcount32(c->shift ^ ref) <= (c->edgeMode ? POCSAG_SYNC_KEEP_EDGE : POCSAG_SYNC_KEEP_ERRORS))
				{
					c->state = CH_BATCH;
					c->wordIndex = 0U;
					c->badInBatch = 0U;
					c->cleanInBatch = 0U;
				}
				else
				{
					channelLoseLock(c);
				}
			}
			break;
		}
	}
}

static void channelInit(pocsagChannel_t *c, uint16_t baud, uint32_t variant)
{
	float fc = 0.7f * (float)baud;

	memset(c, 0, sizeof(*c));
	c->baud = baud;
	c->variantChar = (variant == 8U) ? 'J' : (char)('A' + variant);
	c->dbgSyncDist = 32U;
	c->phaseInc = (float)baud / (float)POCSAG_RX_SAMPLE_RATE;
	// one pole low pass, a = 1 - exp(-2 pi fc / fs), exp() avoided: 1 - e^-x ~ x / (1 + x) is close enough here
	{
		float x = 6.2831853f * fc / (float)POCSAG_RX_SAMPLE_RATE;
		c->lpAlpha = x / (1.0f + x);
	}
	c->schmitt = (baud >= 1600U) ? POCSAG_SCHMITT_2400 : POCSAG_SCHMITT;
	if (variant >= 1U)
	{
		// B / C: undo a high pass and a de-emphasis with inverse filters, slice with a lower threshold
		float emphFc = (variant == 1U) ? POCSAG_EMPH_FC_B : POCSAG_EMPH_FC_C;
		float hpFc = (variant == 3U) ? POCSAG_RESTORE_FC_D : POCSAG_RESTORE_FC;

		if (variant == 4U)
		{
			hpFc = POCSAG_RESTORE_FC_E;
		}
		else if (variant == 5U)
		{
			hpFc = POCSAG_RESTORE_FC_F;
		}

		c->restore = true;
		c->emphK = (variant >= 3U) ? 0.0f : ((float)POCSAG_RX_SAMPLE_RATE / (6.2831853f * emphFc));
		c->restoreGain = 1.0f + (6.2831853f * hpFc / (float)POCSAG_RX_SAMPLE_RATE);
		c->schmitt = (baud >= 1600U) ? POCSAG_SCHMITT_2400 : POCSAG_SCHMITT_B;
	}
	if (variant >= 6U)
	{
		c->edgeMode = true;
		c->restoreX = -1.0f;
		c->corrMode = (variant == 8U);
		c->restoreGain = (variant == 8U) ? POCSAG_CORR_FRACTION : ((variant == 7U) ? POCSAG_EDGE_FRACTION_H : POCSAG_EDGE_FRACTION);
	}
	c->state = CH_SEARCH;
}

// Variant 'J' (edge template): 512 baud with the HR-C6000 filter open.
static const float corrTemplate[POCSAG_CORR_LEN] =
{
	0.224f, 0.194f, 0.101f, 0.020f, -0.073f, -0.119f, -0.101f, -0.313f, -0.414f, 0.145f, 0.546f, 0.346f, 0.164f, 0.026f, -0.155f, -0.237f, -0.237f
};
static int16_t corrHist[POCSAG_CORR_LEN]; // the last samples, oldest first
static float   corrValue;                 // match of the newest samples with the template (about 8 samples late)

static void toneTrack(int16_t raw)
{
	float a = (float)((raw < 0) ? -(int32_t)raw : (int32_t)raw);
	float hyst;
	int8_t sign;

	toneEnv = (a > toneEnv) ? a : (toneEnv - (toneEnv * (1.0f / 512.0f)));
	hyst = toneEnv * 0.25f;
	if (hyst < (float)POCSAG_TONE_HYST)
	{
		hyst = (float)POCSAG_TONE_HYST;
	}
	sign = ((float)raw > hyst) ? 1 : (((float)raw < -hyst) ? -1 : 0);

	if (toneFreezeIn != 0U)
	{
		if ((--toneFreezeIn == 0U) && scopeAutoPre && (scopeMode == POCSAG_SCOPE_LIVE))
		{
			scopeMode = POCSAG_SCOPE_FROZEN; // the window shows the sync word
		}
		if (toneFreezeIn == 0U)
		{
			toneSince = 0U;
		}
		return;
	}
	if (toneSince < 60000U)
	{
		toneSince++;
	}
	if ((sign != 0) && (sign != toneSign))
	{
		if (toneSign != 0)
		{
			float iv = (float)toneSince;

			if ((toneCount != 0U) && (iv > 0.7f * toneT) && (iv < 1.3f * toneT))
			{
				toneT += 0.15f * (iv - toneT);
				if (toneCount < 255U)
				{
					toneCount++;
				}
				if (toneCount > toneMax)
				{
					toneMax = (uint8_t)toneCount;
				}
			}
			else if ((toneCount >= POCSAG_TONE_MIN) && (iv >= 1.6f * toneT) && (iv <= 2.6f * toneT))
			{
				// a missed crossing (fade) or the 2 bit run at the start of the sync word: keep counting
			}
			else if (toneCount >= POCSAG_TONE_MIN)
			{
				toneCount -= 8U; // a glitch (noise): weaken the tone, keep its period
			}
			else
			{
				toneT = iv;
				toneCount = ((iv >= 3.0f) && (iv <= 20.0f)) ? 1U : 0U;
			}
		}
		toneSign = sign;
		toneSince = 0U;
	}
	else if ((toneCount >= POCSAG_TONE_MIN) && ((float)toneSince > 3.5f * toneT))
	{
		// a half wave of 4 bits or more after a regular tone: the 5 bit run of the sync word (0 11111 00), which starts
		// 2 bits after the end of the preamble. A single fade (missed crossing) is only 2 bits long.
		float wait = (float)(scopeFreezeAt - 2U) * toneT - (float)toneSince;

		toneFreezeIn = (wait < 1.0f) ? 1U : (uint16_t)wait;
		toneEnds++;
		toneCount = 0U;
	}
}

static void corrPush(int16_t raw)
{
	float sum = 0.0f;

	for (uint32_t i = 0U; (i + 1U) < POCSAG_CORR_LEN; i++)
	{
		corrHist[i] = corrHist[i + 1U];
	}
	corrHist[POCSAG_CORR_LEN - 1U] = raw;
	for (uint32_t i = 0U; i < POCSAG_CORR_LEN; i++)
	{
		sum += corrTemplate[i] * (float)corrHist[i];
	}
	corrValue = sum;
}

static void channelSample(pocsagChannel_t *c, float x)
{
	const float trackK = 1.0f / (POCSAG_TRACK_TC_S * (float)POCSAG_RX_SAMPLE_RATE);
	float mid, amp;
	bool flipped = false;

	if (c->edgeMode)
	{
		// restoreY: peak of |x|, emphPrev: samples left to ignore, restoreX: held level (+-1)
		float a;
		float thr;
		float minPeak = POCSAG_EDGE_MIN;
		bool  allowed = true;

		if (c->corrMode)
		{
			x = corrValue;
			minPeak = POCSAG_CORR_MIN;
			if (c->state != CH_SEARCH)
			{
				// locked: edges only near the bit boundary (phase 0), not the spikes in the middle of a bit
				allowed = ((c->phase < POCSAG_CORR_GATE) || (c->phase > (1.0f - POCSAG_CORR_GATE)));
			}
		}
		a = (x < 0.0f) ? -x : x;
		if (a > c->restoreY)
		{
			c->restoreY = a;
		}
		else
		{
			c->restoreY -= c->restoreY / (POCSAG_EDGE_ENV_TC_S * (float)POCSAG_RX_SAMPLE_RATE);
		}
		thr = c->restoreGain * c->restoreY;
		if (c->emphPrev > 0.5f)
		{
			c->emphPrev -= 1.0f;
		}
		else if ((c->restoreY >= minPeak) && allowed)
		{
			if ((x > thr) && (c->restoreX < 0.0f))
			{
				c->restoreX = 1.0f;
				c->emphPrev = (float)(c->corrMode ? POCSAG_CORR_HOLD : POCSAG_EDGE_HOLD);
			}
			else if ((x < -thr) && (c->restoreX > 0.0f))
			{
				c->restoreX = -1.0f;
				c->emphPrev = (float)(c->corrMode ? POCSAG_CORR_HOLD : POCSAG_EDGE_HOLD);
			}
		}
		x = (c->restoreY >= minPeak) ? (1000.0f * c->restoreX) : 0.0f;
	}
	else if (c->restore)
	{
		// y[n] = a (y[n-1] + x[n] - x[n-1])  ->  x[n] = x[n-1] + y[n] / a - y[n-1], with a leak
		float restored = (POCSAG_RESTORE_LEAK * c->restoreX) + (c->restoreGain * x) - c->restoreY;

		c->restoreY = x;
		c->restoreX = restored;
		x = restored;

		// de-emphasis H = 1 / (1 + s tau): the inverse 1 + s tau is a differentiator added to the signal
		float emphasised = x + (c->emphK * (x - c->emphPrev));

		c->emphPrev = x;
		x = emphasised;
	}

	c->lp += c->lpAlpha * (x - c->lp);

	if (c->lp > c->hi)
	{
		c->hi = c->lp;
	}
	else
	{
		c->hi += (c->lp - c->hi) * trackK;
	}
	if (c->lp < c->lo)
	{
		c->lo = c->lp;
	}
	else
	{
		c->lo += (c->lp - c->lo) * trackK;
	}

	mid = 0.5f * (c->hi + c->lo);
	amp = 0.5f * (c->hi - c->lo);
	if (amp > (float)c->dbgAmp)
	{
		c->dbgAmp = (uint16_t)((amp > 65000.0f) ? 65000.0f : amp);
	}

	if (amp >= POCSAG_MIN_AMPLITUDE)
	{
		if (!c->level && (c->lp > (mid + c->schmitt * amp)))
		{
			c->level = true;
			flipped = true;
		}
		else if (c->level && (c->lp < (mid - c->schmitt * amp)))
		{
			c->level = false;
			flipped = true;
		}
	}

	c->phase += c->phaseInc;

	if (flipped)
	{
		c->dbgEdges++;
		// a bit edge should come at phase 0: if it comes late the clock is early, hold it back
		float e = (c->phase > 0.5f) ? (c->phase - 1.0f) : c->phase;

		c->phase -= POCSAG_PLL_GAIN * e;
		if (c->phase < 0.0f)
		{
			c->phase = 0.0f;
		}
	}

	if (c->phase >= 1.0f)
	{
		c->phase -= 1.0f;
		c->sampled = false;
	}

	if (!c->sampled && (c->phase >= 0.5f))
	{
		c->sampled = true;
		channelBit(c, c->level);
	}
}

void pocsagRxInit(pocsagRxCallback_t cb)
{
	// The wildcard table: baud rate and audio path compensation.
	//   0 'A' plain   1 'B' high pass + de-emphasis 500 Hz undone   2 'C' high pass + de-emphasis 260 Hz undone
	//   3 'D' high pass 600 Hz undone   4 'E' high pass 1 kHz undone   5 'F' 2 kHz (no de-emphasis)   6 'G' / 7 'H' pulse at every edge (two thresholds)   8 'J' match with the shape of an edge
	// 512 baud survives the voice path well (long bits), the faster ones need the compensation.
	// One channel only in the firmware: every channel costs about 200 bytes of the scarce RAM. The others stay in the code for experiments.
	memset(corrHist, 0, sizeof(corrHist));
	corrValue = 0.0f;
	static const struct { uint16_t baud; uint8_t variant; } table[POCSAG_CHANNELS] =
	{
#ifdef POCSAG_RX_TEST_TABLE
		{ 512U, 0U }, { 512U, 2U }, { 512U, 6U }, { 512U, 8U },
		{ 1200U, 0U }, { 1200U, 1U },
		{ 1600U, 0U }, { 1600U, 2U } // FLEX: only the sync pattern is looked for
#else
		// Both rates are tried at the same time. 512 baud: edge matching 'J' (it reads the audio of the RT3S with the
		// HR-C6000 filter open, see POCSAG_CORR_*, and is cut for 15.6 samples per bit). 1200 baud (DAPNET): the plain
		// slicer 'A'. FLEX (1600 baud, sync only) is left out: RAM.
		{ 512U, 8U }, { 1200U, 0U }
#endif
	};

	if (!tablesReady)
	{
		initTables();
	}
	callback = cb;
	memset(&stats, 0, sizeof(stats));
	memset(preAlt, 0, sizeof(preAlt));
	memset(preCount, 0, sizeof(preCount));
	memset(prePrev, 0, sizeof(prePrev));
	scopeSamples = 0U;
	toneT = 0.0f;
	toneSince = 0U;
	toneCount = 0U;
	toneSign = 0;
	toneFreezeIn = 0U;
	toneEnv = 0.0f;
	toneMax = 0U;
	toneEnds = 0U;
	memset(bitLogPos, 0, sizeof(bitLogPos));
	memset(bitLogVal, 0, sizeof(bitLogVal));
	memset(bitLogHead, 0, sizeof(bitLogHead));
	memset(bitLogCount, 0, sizeof(bitLogCount));
	preSnapshots = 0U;
	memset(preSnap, 0, sizeof(preSnap));
	memset(&debugPublished, 0, sizeof(debugPublished));
	memset(scopeRing, 0, sizeof(scopeRing));
	memset(dupList, 0, sizeof(dupList));
	sampleClock = 0U;
	scopeHead = 0U;
	scopeMode = POCSAG_SCOPE_LIVE;
	scopeTrigger = POCSAG_SCOPE_TRIGGER;
	flexHits = 0U;
	flexCode = 0U;
	dbgWindowCount = 0U;
	dbgPeak = 0U;
	dbgSum = 0;
	dbgAbsSum = 0U;
	dupNext = 0U;
	dupCount = 0U;
	rejectCount = 0U;
	for (uint32_t i = 0U; i < POCSAG_CHANNELS; i++)
	{
		channelInit(&channels[i], table[i].baud, table[i].variant);
	}
}

static void debugPublish(void)
{
	for (uint32_t i = 0U; i < POCSAG_CHANNELS; i++)
	{
		pocsagChannel_t *c = &channels[i];
		pocsagRxChannelDebug_t *d = &debugPublished.ch[i];

		d->baud = c->baud;
		d->variant = c->variantChar;
		d->amp = c->dbgAmp;
		d->edges = c->dbgEdges;
		d->syncDist = c->dbgSyncDist;
		d->locked = (c->baud == 1600U) ? (c->goodBatches > 0U) : (c->state != CH_SEARCH);
		d->batches = c->batchTotal;
		d->badCodewords = c->badTotal;
		c->dbgAmp = 0U;
		c->dbgEdges = 0U;
		c->dbgSyncDist = 32U;
		if (c->baud == 1600U)
		{
			c->goodBatches = 0U;
		}
	}
	debugPublished.toneMax = toneMax;
	debugPublished.toneEnds = toneEnds;
	toneMax = 0U;
	debugPublished.flexHits = flexHits;
	debugPublished.flexCode = flexCode;
	debugPublished.peak = dbgPeak;
	debugPublished.mean = (int16_t)(dbgSum / (int32_t)POCSAG_DEBUG_WINDOW);
	debugPublished.avg = (uint16_t)(dbgAbsSum / POCSAG_DEBUG_WINDOW);
	debugPublished.duplicates = dupCount;
	debugPublished.rejected = rejectCount;
	dbgPeak = 0U;
	dbgSum = 0;
	dbgAbsSum = 0U;
	dbgWindowCount = 0U;
}

void pocsagRxProcess(const int16_t *samples, uint32_t count, uint32_t stride)
{
	for (uint32_t i = 0U; i < count; i++)
	{
		int16_t raw = samples[i * stride];
		float x = (float)raw;
		uint16_t a = (uint16_t)((raw < 0) ? -(int32_t)raw : raw);

		sampleClock++;
		debugPublished.samples++;
		if (scopeMode != POCSAG_SCOPE_FROZEN)
		{
			scopeRing[scopeHead] = (int8_t)((raw > 24383) ? 127 : ((raw < -24384) ? -127 : (raw / 192)));
			scopeHead = ((scopeHead + 1U) % POCSAG_RX_SCOPE_LEN);
			scopeSamples++;
			if ((scopeMode == POCSAG_SCOPE_ARMED) && (a > scopeTrigger))
			{
				scopeMode = POCSAG_SCOPE_CAPTURING;
				scopeFill = 0U;
			}
			else if ((scopeMode == POCSAG_SCOPE_CAPTURING) && (++scopeFill >= POCSAG_SCOPE_AFTER))
			{
				scopeMode = POCSAG_SCOPE_FROZEN;
			}
		}
		if (a > dbgPeak)
		{
			dbgPeak = a;
		}
		dbgSum += raw;
		dbgAbsSum += a;

		toneTrack(raw);
		corrPush(raw);
		for (uint32_t ch = 0U; ch < POCSAG_CHANNELS; ch++)
		{
			channelSample(&channels[ch], x);
		}

		if (++dbgWindowCount >= POCSAG_DEBUG_WINDOW)
		{
			debugPublish();
		}
	}
}

void pocsagRxGetDebug(pocsagRxDebug_t *out)
{
	*out = debugPublished;
}

int8_t pocsagRxScopeSample(uint32_t index)
{
	return scopeRing[(scopeHead + index) % POCSAG_RX_SCOPE_LEN]; // index 0: the oldest
}

void pocsagRxScopeFreeze(bool freeze)
{
	scopeMode = freeze ? POCSAG_SCOPE_FROZEN : POCSAG_SCOPE_LIVE;
}

void pocsagRxScopeArm(void)
{
	scopeMode = POCSAG_SCOPE_ARMED;
}

uint16_t pocsagRxScopeTriggerLevel(int32_t step)
{
	// step > 0: twice as high, step < 0: half, 0: just read; 50 .. 12800
	if ((step > 0) && (scopeTrigger < 12800U))
	{
		scopeTrigger = (uint16_t)(scopeTrigger * 2U);
	}
	else if ((step < 0) && (scopeTrigger > 50U))
	{
		scopeTrigger = (uint16_t)(scopeTrigger / 2U);
	}
	return scopeTrigger;
}

uint8_t pocsagRxScopeState(void)
{
	return scopeMode;
}

void pocsagRxGetStats(pocsagRxStats_t *out)
{
	*out = stats;
}

// the last 64 bits a channel sliced (bit 0 of lo is the newest)
void pocsagRxBits(uint32_t channel, uint32_t *lo, uint32_t *hi)
{
	if (channel < POCSAG_CHANNELS)
	{
		*lo = channels[channel].histLo;
		*hi = channels[channel].histHi;
	}
	else
	{
		*lo = 0U;
		*hi = 0U;
	}
}

// the bits (last 64 of a channel) 40 bits after the end of the latest preamble, and how many were taken
uint8_t pocsagRxPreambleSnapshot(uint32_t channel, uint32_t *lo, uint32_t *hi)
{
	if (channel < POCSAG_CHANNELS)
	{
		*lo = preSnap[channel][0];
		*hi = preSnap[channel][1];
	}
	else
	{
		*lo = 0U;
		*hi = 0U;
	}
	return preSnapshots;
}

// scope page: freeze the window ten bits after the end of a preamble (the start of the sync word)
void pocsagRxScopeAutoPreamble(bool on)
{
	scopeAutoPre = on;
}

// scope page: the k-th newest bit a channel decided (0: newest). age: scope samples before the newest sample, 0..255.
bool pocsagRxBitLog(uint32_t channel, uint32_t k, uint8_t *age, bool *bit)
{
	if ((channel >= POCSAG_CHANNELS) || (k >= bitLogCount[channel]))
	{
		return false;
	}
	uint32_t idx = (bitLogHead[channel] + POCSAG_BITLOG_LEN - 1U - k) % POCSAG_BITLOG_LEN;

	*age = (uint8_t)(scopeSamples - bitLogPos[channel][idx]);
	*bit = ((bitLogVal[channel] >> idx) & 1U) != 0U;
	return true;
}

// where the scope freezes: 'bits' after the end of a preamble (11 = the first ten sync bits, 21, 31, 41 the next ones)
void pocsagRxScopeFreezeAfter(uint8_t bits)
{
	scopeFreezeAt = (bits < 2U) ? 2U : ((bits > POCSAG_PRE_AFTER) ? POCSAG_PRE_AFTER : bits);
}
