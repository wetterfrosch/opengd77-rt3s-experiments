/*
 * Fork: POCSAG (paging) receive decoder core.
 *
 * Hardware independent: feed it 8 kHz signed 16-bit FM discriminator audio, it calls
 * the message callback for every page (address + optional numeric / alphanumeric text).
 * The same source is compiled on the host for the offline test harness.
 *
 * Decoders run in parallel (512, 1200, 2400 baud, in up to 3 variants each), so the baud rate and the
 * audio path are "wildcards": the one that finds the sync word wins. Variant A is the plain slicer.
 * B and C undo what a voice audio path does to baseband data: a high pass of about 300 Hz (low
 * frequencies missing) and a de-emphasis (corner 500 or 260 Hz). A page decoded by several of
 * them is delivered once. Polarity (inverted audio) is detected as well.
 * 2400 baud has only 3.3 samples per bit at 8 kHz and is best effort.
 *
 * Codewords are BCH(31,21) + parity checked. Up to 2 bit errors are corrected in message
 * codewords, address codewords and sync words accept 1 error, so noise does not create
 * pages out of nothing.
 *
 * Use of this source code or binary releases for commercial purposes is
 * strictly forbidden (see license.txt).
 */
#ifndef _OPENGD77_POCSAG_RX_H_
#define _OPENGD77_POCSAG_RX_H_

#include <stdint.h>
#include <stdbool.h>

#define POCSAG_RX_SAMPLE_RATE  8000U
#define POCSAG_RX_TEXT_LEN     64U   // characters kept per page + NUL, longer pages are truncated
#ifdef POCSAG_RX_TEST_TABLE
#define POCSAG_RX_CHANNELS     8U    // host tests: all variants
#else
#define POCSAG_RX_CHANNELS     1U    // decoders in parallel, see the table in pocsagRx.c (every one keeps a page buffer: RAM)
#endif
#define POCSAG_RX_IV_BINS      48U   // histogram of zero crossing distances, 0 .. 47 samples
#define POCSAG_RX_SCOPE_LEN    160U  // raw samples kept for the debug view (20 ms)

typedef struct
{
	uint32_t ric;        // 21 bit address: 18 bit address codeword part << 3 | frame (0..7)
	uint8_t  function;   // 0..3, the 2 function bits of the address codeword
	uint16_t baud;       // 512, 1200 or 2400
	char     variant;    // decoder variant that delivered the page: 'A' plain, 'B' / 'C' with audio path compensation
	bool     numeric;    // text read as 4 bit numeric characters (function 0), else 7 bit ASCII
	bool     inverted;   // the audio polarity was inverted
	bool     truncated;  // more text than POCSAG_RX_TEXT_LEN - 1
	uint8_t  corrected;  // message / address codewords with bit errors that were corrected
	uint8_t  damaged;    // message codewords that could not be corrected ('?' in the text)
	char     text[POCSAG_RX_TEXT_LEN]; // empty: tone only page
} pocsagRxMessage_t;

typedef struct
{
	uint32_t batches;      // batches (16 codewords) received after a sync word
	uint32_t pages;        // delivered pages
	uint32_t codewordsBad; // codewords that could not be corrected
	uint16_t lockedBaud;   // 0: no sync at the moment
} pocsagRxStats_t;

// Debug view: what the decoders see. Counters are cumulative, the rest covers the last window (~0.5 s).
typedef struct
{
	uint16_t baud;
	char     variant;
	uint16_t amp;        // half the swing of the filtered signal, in sample units (0: no signal)
	uint16_t edges;      // signal edges in the window (a 1200 baud signal: up to about 600)
	uint8_t  syncDist;   // fewest bits that differ from the sync word in the window, 0 .. 16 (32: no data)
	bool     locked;
	uint32_t batches;
	uint32_t badCodewords;
} pocsagRxChannelDebug_t;

typedef struct
{
	uint32_t samples;    // samples seen since init (the view derives the real sample rate from it)
	uint16_t peak;       // largest |sample| in the window
	int16_t  mean;       // DC offset of the input in the window
	uint16_t avg;        // mean |sample| in the window: much lower than peak means rare spikes on a quiet signal
	uint32_t duplicates; // pages decoded more than once (by several variants) and delivered once
	uint32_t rejected;   // pages thrown away because the signal around them was too bad (noise)
	uint16_t flexHits;   // FLEX sync 1 patterns seen (1600 baud channels). Not decoded, only recognised.
	uint16_t flexCode;   // the 16 bit mode code 'A' of the last one (0x870C: 1600 baud, 2 levels)
	pocsagRxChannelDebug_t ch[POCSAG_RX_CHANNELS];
} pocsagRxDebug_t;

void pocsagRxGetDebug(pocsagRxDebug_t *debug);
int8_t pocsagRxScopeSample(uint32_t index); // scope sample 0 .. POCSAG_RX_SCOPE_LEN-1 (raw / 192, clamped to +-127 = +-24384), 0 is the oldest
#define POCSAG_SCOPE_LIVE       0U
#define POCSAG_SCOPE_ARMED      1U   // live, freezes itself when the first loud signal comes
#define POCSAG_SCOPE_CAPTURING  2U
#define POCSAG_SCOPE_FROZEN     3U
void pocsagRxScopeFreeze(bool freeze);      // freeze / resume the scope
void pocsagRxBits(uint32_t channel, uint32_t *lo, uint32_t *hi); // debug: last 64 sliced bits of a channel
uint8_t pocsagRxPreambleSnapshot(uint32_t channel, uint32_t *lo, uint32_t *hi); // debug: bits after the end of the last preamble, count taken
void pocsagRxScopeFreezeAfter(uint8_t bits);  // 11, 21, 31, 41: where the auto freeze happens
void pocsagRxScopeAutoPreamble(bool on);   // freeze the scope at the start of the sync word
bool pocsagRxBitLog(uint32_t channel, uint32_t k, uint8_t *age, bool *bit); // how a channel read the bits under the scope window
void pocsagRxScopeArm(void);                // arm the trigger
uint8_t pocsagRxScopeState(void);
uint8_t pocsagRxIntervalBin(uint32_t bin);  // how often a zero crossing distance of 'bin' samples was seen
void pocsagRxIntervalReset(void);
void pocsagRxIntervalGate(bool on);         // count only while true (the view opens it while a carrier is there)
uint16_t pocsagRxIntervalEstimate(void);    // baud rate that fits the first clear peak, 0: none
uint16_t pocsagRxScopeTriggerLevel(int32_t step); // raw level that starts a capture: step > 0 doubles, < 0 halves, 0 reads

// Called from the audio interrupt on the radio. The message is only valid during the call.
typedef void (*pocsagRxCallback_t)(const pocsagRxMessage_t *message);

void pocsagRxInit(pocsagRxCallback_t callback);
void pocsagRxProcess(const int16_t *samples, uint32_t count, uint32_t stride);
void pocsagRxGetStats(pocsagRxStats_t *stats);

// Exposed for the host tests
uint32_t pocsagEncodeCodeword(uint32_t message21);   // 21 bit message part -> 32 bit codeword with BCH and parity
bool pocsagCorrectCodeword(uint32_t *codeword, uint8_t maxErrors, uint8_t *errors);

#endif
