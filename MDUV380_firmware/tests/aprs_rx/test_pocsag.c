/*
 * Host test for the POCSAG receive decoder (pocsagRx.c).
 *
 * Builds POCSAG transmissions (preamble, sync, batches, BCH / parity, numeric and alphanumeric
 * pages), turns them into 8 kHz audio with optional noise, DC offset, AC coupling, inverted
 * polarity and clock error, and checks what the decoder delivers.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include "functions/pocsagRx.h"

#define SYNC 0x7CD215D8UL
#define IDLE 0x7A89C197UL
#define FS   8000.0

static int failures = 0;
static int checks = 0;

#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("  FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// ---------------------------------------------------------------- received pages

#define MAX_RX 32
static pocsagRxMessage_t rx[MAX_RX];
static int rxCount;

static void onMessage(const pocsagRxMessage_t *m)
{
	if (rxCount < MAX_RX)
	{
		rx[rxCount++] = *m;
	}
}

// ---------------------------------------------------------------- random

static uint32_t rngState = 12345U;

static double frand(void)
{
	rngState = rngState * 1664525U + 1013904223U;
	return ((double)(rngState >> 8) / 16777216.0);
}

static double gauss(void)
{
	double s = 0.0;

	for (int i = 0; i < 12; i++)
	{
		s += frand();
	}
	return (s - 6.0);
}

// ---------------------------------------------------------------- transmitter

typedef struct
{
	uint32_t ric;
	uint8_t function;
	bool numeric;
	const char *text;
} page_t;

#define MAX_BITS 400000
static uint8_t txBits[MAX_BITS];
static int txBitCount;

static void putBit(int b)
{
	txBits[txBitCount++] = (uint8_t)b;
}

static void putWord(uint32_t w)
{
	for (int i = 31; i >= 0; i--)
	{
		putBit((w >> i) & 1U);
	}
}

static int numericIndex(char c)
{
	static const char tab[] = "0123456789*U -][";

	for (int i = 0; i < 16; i++)
	{
		if (tab[i] == c)
		{
			return i;
		}
	}
	return 12;
}

// text -> sequence of 20 bit data words
static int textToWords(const page_t *p, uint32_t *words)
{
	uint8_t bits[2048];
	int n = 0;

	if (p->numeric)
	{
		for (const char *s = p->text; *s; s++)
		{
			int d = numericIndex(*s);
			for (int b = 0; b < 4; b++)
			{
				bits[n++] = (uint8_t)((d >> b) & 1);
			}
		}
		while (n % 20)
		{
			int d = 12; // space
			for (int b = 0; b < 4; b++)
			{
				bits[n++] = (uint8_t)((d >> b) & 1);
			}
		}
	}
	else
	{
		for (const char *s = p->text; *s; s++)
		{
			for (int b = 0; b < 7; b++)
			{
				bits[n++] = (uint8_t)((*s >> b) & 1);
			}
		}
		for (int b = 0; b < 7; b++) // EOT
		{
			bits[n++] = (uint8_t)((0x04 >> b) & 1);
		}
		while (n % 20)
		{
			bits[n++] = 0;
		}
	}

	int count = n / 20;
	for (int i = 0; i < count; i++)
	{
		uint32_t v = 0;
		for (int b = 0; b < 20; b++)
		{
			v = (v << 1) | bits[i * 20 + b];
		}
		words[i] = v;
	}
	return count;
}

// slot list of codewords (without the sync words), then bits with a sync before every 16
#define MAX_SLOTS 4096
static uint32_t slots[MAX_SLOTS];
static int slotCount;

static void buildTransmission(const page_t *pages, int pageCount, int errorSlotA, int errorSlotB)
{
	int cursor = 0;

	txBitCount = 0;
	slotCount = 0;
	for (int i = 0; i < MAX_SLOTS; i++)
	{
		slots[i] = (uint32_t)IDLE;
	}

	for (int p = 0; p < pageCount; p++)
	{
		uint32_t words[128];
		int n = textToWords(&pages[p], words);
		int frame = (int)(pages[p].ric & 7U);

		while ((cursor % 16) != (2 * frame))
		{
			cursor++;
		}
		uint32_t addr = ((pages[p].ric >> 3) & 0x3FFFFU) << 2 | (pages[p].function & 3U);
		slots[cursor++] = pocsagEncodeCodeword(addr); // flag 0
		for (int i = 0; i < n; i++)
		{
			slots[cursor++] = pocsagEncodeCodeword((1UL << 20) | words[i]);
		}
		// the end of this page: at least one idle slot before the next address
		cursor++;
	}

	slotCount = ((cursor + 15) / 16) * 16;
	if (slotCount == 0)
	{
		slotCount = 16;
	}

	// bit errors: flip 1 bit in slot A, 2 bits in slot B
	if (errorSlotA >= 0)
	{
		slots[errorSlotA] ^= (1UL << 20);
	}
	if (errorSlotB >= 0)
	{
		slots[errorSlotB] ^= (1UL << 5) | (1UL << 27);
	}

	for (int i = 0; i < 576; i++) // preamble
	{
		putBit(i & 1 ? 0 : 1);
	}
	for (int s = 0; s < slotCount; s++)
	{
		if ((s % 16) == 0)
		{
			putWord((uint32_t)SYNC);
		}
		putWord(slots[s]);
	}
}

typedef struct
{
	double baud;
	double amplitude;
	double noise;        // sigma, same unit as amplitude
	double dcOffset;
	double hpfHz;        // 0: DC coupled
	double ringGain;     // > 0: a 768 Hz resonance rings after every edge (the radio's voice path)
	double edgeShape;    // > 0: the audio is the measured pulse of the RT3S (filter open) at every bit edge, this is the peak
	double spikeGain;    // with edgeShape: narrow spikes in the middle of a bit after a falling edge (seen on the radio)
	double clockError;   // 0.003: transmitter 0.3 % fast
	bool   invert;
	double leadSec;
	double tailSec;
} channel_t;

static int16_t *audio;
static int audioCount;

static void modulate(const channel_t *ch)
{
	double spb = FS / (ch->baud * (1.0 + ch->clockError));
	int lead = (int)(ch->leadSec * FS);
	int tail = (int)(ch->tailSec * FS);
	int body = (int)(txBitCount * spb);
	double hpAlpha = 0.0;
	double lpState = 0.0;
	double hpIn = 0.0;
	double hpOut = 0.0;
	double r1 = 0.0, r2 = 0.0;
	static const double shape[17] = { 0.224, 0.194, 0.101, 0.020, -0.073, -0.119, -0.101, -0.313, -0.414, 0.145, 0.546, 0.346, 0.164, 0.026, -0.155, -0.237, -0.237 };
	double edgeHist[17] = { 0.0 };
	double prevV = 0.0;
	int spikeIn = -1;

	audioCount = lead + body + tail;
	audio = realloc(audio, sizeof(int16_t) * (size_t)audioCount);

	if (ch->hpfHz > 0.0)
	{
		double rc = 1.0 / (2.0 * M_PI * ch->hpfHz);
		hpAlpha = rc / (rc + 1.0 / FS);
	}

	for (int i = 0; i < audioCount; i++)
	{
		double v = 0.0;

		if ((i >= lead) && (i < (lead + body)))
		{
			int bit = txBits[(int)((i - lead) / spb)];
			v = (bit ? 1.0 : -1.0) * ch->amplitude;
			if (ch->invert)
			{
				v = -v;
			}
		}
		double y;

		if (ch->edgeShape > 0.0)
		{
			// the edge pulse of the measured radio: y = sum of (level step) * shape
			double d = (v - prevV) / (ch->amplitude > 0.0 ? ch->amplitude : 1.0);

			prevV = v;
			y = 0.0;
			for (int k = 0; k < 16; k++)
			{
				edgeHist[k] = edgeHist[k + 1];
			}
			edgeHist[16] = d;
			for (int k = 0; k < 17; k++)
			{
				y += edgeHist[k] * shape[16 - k];
			}
			y *= ch->edgeShape * 0.5;
			if ((ch->spikeGain > 0.0) && (d < -0.5))
			{
				spikeIn = (int)(0.5 * (FS / ch->baud)); // half a bit later
			}
			if (spikeIn >= 0)
			{
				if (spikeIn == 0)
				{
					y += ch->spikeGain;
				}
				spikeIn--;
			}
			y += ch->dcOffset;
		}
		else
		{
			// roughly the radio: band limited
			lpState += 0.55 * (v - lpState);
			y = lpState + ch->dcOffset;
		}

		if (ch->hpfHz > 0.0)
		{
			hpOut = hpAlpha * (hpOut + y - hpIn);
			hpIn = y;
			y = hpOut;
		}
		if (ch->ringGain > 0.0)
		{
			// resonator at 768 Hz, decay about 10 samples, driven by the (high passed) signal
			const double R = 0.905;
			double r0 = (2.0 * R * cos(2.0 * M_PI * 768.0 / FS) * r1) - (R * R * r2) + y;
			r2 = r1;
			r1 = r0;
			y += ch->ringGain * (1.0 - R) * r0 * 2.0;
		}
		y += ch->noise * gauss();
		if (y > 32767.0) y = 32767.0;
		if (y < -32768.0) y = -32768.0;
		audio[i] = (int16_t)lrint(y);
	}
}

static void runDecoder(uint32_t stride)
{
	rxCount = 0;
	pocsagRxInit(onMessage);

	if (stride == 1U)
	{
		for (int i = 0; i < audioCount; i += 256)
		{
			int n = (audioCount - i) < 256 ? (audioCount - i) : 256;
			pocsagRxProcess(&audio[i], (uint32_t)n, 1U);
		}
	}
	else
	{
		int16_t *wide = malloc(sizeof(int16_t) * (size_t)audioCount * stride);
		for (int i = 0; i < audioCount; i++)
		{
			wide[i * (int)stride] = audio[i];
			wide[i * (int)stride + 1] = 0;
		}
		for (int i = 0; i < audioCount; i += 256)
		{
			int n = (audioCount - i) < 256 ? (audioCount - i) : 256;
			pocsagRxProcess(&wide[i * (int)stride], (uint32_t)n, stride);
		}
		free(wide);
	}
}

static channel_t cleanChannel(double baud)
{
	channel_t c;

	memset(&c, 0, sizeof(c));
	c.baud = baud;
	c.amplitude = 6000.0;
	c.leadSec = 0.3;
	c.tailSec = 0.5;
	return c;
}

// ---------------------------------------------------------------- tests

static void testBch(void)
{
	printf("BCH / parity\n");
	int fixed1 = 0, fixed2 = 0, total1 = 0, total2 = 0;
	uint32_t msg = 0x1ABCDE;
	uint32_t cw = pocsagEncodeCodeword(msg);
	uint8_t e = 9;
	uint32_t t = cw;

	CHECK(pocsagCorrectCodeword(&t, 2, &e) && (e == 0) && (t == cw), "clean word");
	CHECK(pocsagEncodeCodeword(0) == 0U, "empty codeword is zero");
	CHECK(pocsagEncodeCodeword(0x1F0000 >> 0) != 0U, "non empty");

	for (int a = 0; a < 32; a++)
	{
		t = cw ^ (1UL << a);
		total1++;
		if (pocsagCorrectCodeword(&t, 2, &e) && (t == cw) && (e == 1))
		{
			fixed1++;
		}
		for (int b = a + 1; b < 32; b++)
		{
			t = cw ^ (1UL << a) ^ (1UL << b);
			total2++;
			if (pocsagCorrectCodeword(&t, 2, &e) && (t == cw) && (e == 2))
			{
				fixed2++;
			}
		}
	}
	CHECK(fixed1 == total1, "single errors fixed %d / %d", fixed1, total1);
	CHECK(fixed2 == total2, "double errors fixed %d / %d", fixed2, total2);

	t = cw ^ (1UL << 7);
	CHECK(!pocsagCorrectCodeword(&t, 0, &e), "no correction allowed");
	t = cw ^ (1UL << 7) ^ (1UL << 9);
	CHECK(!pocsagCorrectCodeword(&t, 1, &e), "two errors with max 1");

	// the idle codeword is a valid codeword
	t = (uint32_t)IDLE;
	CHECK(pocsagCorrectCodeword(&t, 0, &e) && (e == 0), "idle codeword valid");
}

static void testSimple(double baud, bool numeric, bool invert, int stride)
{
	static const page_t numPage = { 1234567U, 0, true, "0815 12-34 U" };
	static const page_t alphaPage = { 1999999U, 3, false, "Test 123: Hallo Welt!" };
	const page_t *p = numeric ? &numPage : &alphaPage;
	channel_t ch = cleanChannel(baud);

	printf("%s %.0f baud%s%s\n", numeric ? "numeric" : "alpha", baud, invert ? ", inverted" : "", stride == 2 ? ", stereo stride" : "");
	ch.invert = invert;
	buildTransmission(p, 1, -1, -1);
	modulate(&ch);
	runDecoder((uint32_t)stride);

	CHECK(rxCount == 1, "got %d pages", rxCount);
	if (rxCount >= 1)
	{
		CHECK(rx[0].ric == p->ric, "ric %u", (unsigned)rx[0].ric);
		CHECK(rx[0].function == p->function, "function %u", rx[0].function);
		CHECK(rx[0].baud == (uint16_t)baud, "baud %u", rx[0].baud);
		CHECK(rx[0].numeric == numeric, "numeric flag");
		CHECK(rx[0].inverted == invert, "inverted flag");
		if (numeric)
		{
			// the page is padded with spaces to a multiple of 20 bits
			CHECK(strncmp(rx[0].text, p->text, strlen(p->text)) == 0, "text '%s'", rx[0].text);
		}
		else
		{
			CHECK(strcmp(rx[0].text, p->text) == 0, "text '%s'", rx[0].text);
		}
		CHECK(rx[0].damaged == 0 && rx[0].corrected == 0, "damaged %u corrected %u", rx[0].damaged, rx[0].corrected);
	}
}

static void testLongMultiBatch(void)
{
	static const page_t p = { 7777U, 3, false,
		"A long page, many batches, 0123" };
	channel_t ch = cleanChannel(1200.0);

	printf("long page over several batches\n");
	buildTransmission(&p, 1, -1, -1);
	modulate(&ch);
	runDecoder(1U);
	CHECK(rxCount == 1, "got %d pages", rxCount);
	if (rxCount >= 1)
	{
		CHECK(strcmp(rx[0].text, p.text) == 0, "text '%s'", rx[0].text);
		CHECK(rx[0].ric == 7777U, "ric %u", (unsigned)rx[0].ric);
	}
}

static void testTruncation(void)
{
	char longText[300];
	page_t p = { 4242U, 3, false, longText };
	channel_t ch = cleanChannel(1200.0);

	printf("page longer than the buffer\n");
	for (int i = 0; i < 200; i++)
	{
		longText[i] = (char)('a' + (i % 26));
	}
	longText[200] = '\0';
	buildTransmission(&p, 1, -1, -1);
	modulate(&ch);
	runDecoder(1U);
	CHECK(rxCount == 1, "got %d pages", rxCount);
	if (rxCount >= 1)
	{
		CHECK(rx[0].truncated, "truncated flag");
		CHECK(strlen(rx[0].text) == (POCSAG_RX_TEXT_LEN - 1U), "length %zu", strlen(rx[0].text));
		CHECK(strncmp(rx[0].text, longText, POCSAG_RX_TEXT_LEN - 1U) == 0, "text start");
	}
}

static void testTwoPages(void)
{
	static const page_t pages[2] =
	{
		{ 1000001U, 3, false, "first page" },
		{ 1000006U, 0, true,  "112233" }
	};
	channel_t ch = cleanChannel(1200.0);

	printf("two pages in one transmission\n");
	buildTransmission(pages, 2, -1, -1);
	modulate(&ch);
	runDecoder(1U);
	CHECK(rxCount == 2, "got %d pages", rxCount);
	if (rxCount >= 2)
	{
		CHECK(rx[0].ric == 1000001U && strcmp(rx[0].text, "first page") == 0, "page 1 '%s' ric %u", rx[0].text, (unsigned)rx[0].ric);
		CHECK(rx[1].ric == 1000006U && strncmp(rx[1].text, "112233", 6) == 0, "page 2 '%s' ric %u", rx[1].text, (unsigned)rx[1].ric);
	}
}

static void testToneOnly(void)
{
	static const page_t p = { 555U, 1, false, "" };
	channel_t ch = cleanChannel(512.0);

	printf("tone only page\n");
	buildTransmission(&p, 1, -1, -1);
	// textToWords produced only an EOT word for the empty text; make it a real tone-only page
	slots[(555 & 7) * 2 + 1] = (uint32_t)IDLE;
	txBitCount = 0;
	for (int i = 0; i < 576; i++) putBit(i & 1 ? 0 : 1);
	for (int s = 0; s < slotCount; s++)
	{
		if ((s % 16) == 0) { for (int b = 31; b >= 0; b--) putBit(((uint32_t)SYNC >> b) & 1U); }
		for (int b = 31; b >= 0; b--) putBit((slots[s] >> b) & 1U);
	}
	modulate(&ch);
	runDecoder(1U);
	CHECK(rxCount == 1, "got %d pages", rxCount);
	if (rxCount >= 1)
	{
		CHECK(rx[0].ric == 555U && rx[0].text[0] == '\0', "ric %u text '%s'", (unsigned)rx[0].ric, rx[0].text);
	}
}

static void testBitErrors(void)
{
	static const page_t p = { 3141592U, 3, false, "Bit errors get corrected by BCH" };
	channel_t ch = cleanChannel(1200.0);
	int addrSlot = (int)(p.ric & 7U) * 2;

	printf("bit errors in codewords\n");
	buildTransmission(&p, 1, addrSlot + 2, addrSlot + 3);
	modulate(&ch);
	runDecoder(1U);
	CHECK(rxCount == 1, "got %d pages", rxCount);
	if (rxCount >= 1)
	{
		CHECK(strcmp(rx[0].text, p.text) == 0, "text '%s'", rx[0].text);
		CHECK(rx[0].corrected >= 2, "corrected %u", rx[0].corrected);
		CHECK(rx[0].damaged == 0, "damaged %u", rx[0].damaged);
	}
}

static void testUnreadableWord(void)
{
	static const page_t p = { 31415U, 3, false, "ABCDEFGHIJKLMNOPQRSTUVWXYZ" };
	channel_t ch = cleanChannel(1200.0);
	int addrSlot = (int)(p.ric & 7U) * 2;

	printf("unreadable codeword gives '?'\n");
	buildTransmission(&p, 1, -1, -1);
	slots[addrSlot + 2] ^= (1UL << 3) | (1UL << 9) | (1UL << 15) | (1UL << 21) | (1UL << 28); // 5 errors
	txBitCount = 0;
	for (int i = 0; i < 576; i++) putBit(i & 1 ? 0 : 1);
	for (int s = 0; s < slotCount; s++)
	{
		if ((s % 16) == 0) { for (int b = 31; b >= 0; b--) putBit(((uint32_t)SYNC >> b) & 1U); }
		for (int b = 31; b >= 0; b--) putBit((slots[s] >> b) & 1U);
	}
	modulate(&ch);
	runDecoder(1U);
	CHECK(rxCount == 1, "got %d pages", rxCount);
	if (rxCount >= 1)
	{
		CHECK(rx[0].damaged >= 1, "damaged %u", rx[0].damaged);
		CHECK(strchr(rx[0].text, '?') != NULL, "text '%s'", rx[0].text);
		// the text after the lost word is still aligned
		CHECK(strstr(rx[0].text, "UVWXYZ") != NULL, "tail '%s'", rx[0].text);
	}
}

static void testHostileChannel(double baud, double hpf, double noise, double dc, double clockErr, bool invert)
{
	static const page_t p = { 1048575U, 3, false, "Noise, DC offset, clock error" };
	channel_t ch = cleanChannel(baud);
	int ok = 0;
	const int runs = 6;

	printf("%.0f baud: noise %.0f, DC %.0f, HPF %.0f Hz, clock %+.2f %%%s\n", baud, noise, dc, hpf, clockErr * 100.0, invert ? ", inverted" : "");
	ch.noise = noise;
	ch.dcOffset = dc;
	ch.hpfHz = hpf;
	ch.clockError = clockErr;
	ch.invert = invert;
	buildTransmission(&p, 1, -1, -1);
	for (int r = 0; r < runs; r++)
	{
		rngState = 1000U + (uint32_t)r * 7919U;
		modulate(&ch);
		runDecoder(1U);
		if ((rxCount == 1) && (strcmp(rx[0].text, p.text) == 0))
		{
			ok++;
		}
	}
	CHECK(ok >= runs - 1, "decoded %d of %d runs", ok, runs);
}

// Pulses at the bit edges: the radio's voice path with the HR-C6000 filter open (high pass of a few kHz)
static void testPulseChannel(double hpf)
{
	static const page_t p = { 1048575U, 3, false, "Pulses at the bit edges" };
	channel_t ch = cleanChannel(512.0);
	int ok = 0;

	printf("512 baud pulses: HPF %.0f Hz\n", hpf);
	ch.noise = 300.0;
	ch.hpfHz = hpf;
	ch.clockError = 0.002;
	buildTransmission(&p, 1, -1, -1);
	for (int r = 0; r < 6; r++)
	{
		rngState = 4000U + (uint32_t)r * 7919U;
		modulate(&ch);
		runDecoder(1U);
		if ((rxCount == 1) && (strcmp(rx[0].text, p.text) == 0))
		{
			ok++;
		}
	}
	CHECK(ok >= 5, "decoded %d of 6 runs", ok);
}


// the measured edge pulse of the RT3S (filter open), noise like on the radio, and spikes in the middle of a bit
static void testEdgeShape(double noise, double spike)
{
	static const page_t p = { 1048575U, 3, false, "Edge pulses of the RT3S" };
	channel_t ch = cleanChannel(512.0);
	int jgood = 0;

	// variant J is looked at through the debug counters: the other variants may deliver (damaged) pages of their own first
	printf("512 baud edge shape: noise %.0f, spikes %.0f\n", noise, spike);
	ch.edgeShape = 16000.0;
	ch.noise = noise;
	ch.spikeGain = spike;
	ch.clockError = 0.002;
	buildTransmission(&p, 1, -1, -1);
	for (int r = 0; r < 6; r++)
	{
		pocsagRxDebug_t d;

		rngState = 6000U + (uint32_t)r * 7919U;
		modulate(&ch);
		runDecoder(1U);
		pocsagRxGetDebug(&d);
		for (uint32_t k = 0U; k < POCSAG_RX_CHANNELS; k++)
		{
			if ((d.ch[k].variant == 'J') && (d.ch[k].batches >= 2U) && (d.ch[k].badCodewords <= 4U))
			{
				jgood++;
			}
		}
	}
	CHECK(jgood >= 5, "variant J read the batches cleanly in %d of 6 runs", jgood);
}

// the bit history: a clean 512 baud preamble must read as alternating bits on the plain channel
static void testBitHistory(void)
{
	static const page_t p = { 1048575U, 3, false, "Bit history" };
	channel_t ch = cleanChannel(512.0);
	uint32_t lo = 0U, hi = 0U;

	buildTransmission(&p, 1, -1, -1);
	ch.tailSec = 0.0;
	modulate(&ch);
	audioCount = (int)(0.3 * FS) + (int)(0.25 * FS); // stop inside the preamble
	runDecoder(1U);
	pocsagRxBits(0U, &lo, &hi);
	printf("bit history lo %08X hi %08X\n", (unsigned)lo, (unsigned)hi);
	CHECK((hi == 0xAAAAAAAAU) || (hi == 0x55555555U) || (hi == 0xD5555555U) || (hi == 0x6AAAAAAAU) || (hi == 0xAAAAAAABU) || (hi == 0x55555554U), "alternating bits, got hi %08X", (unsigned)hi);
	pocsagRxBits(99U, &lo, &hi);
	CHECK((lo == 0U) && (hi == 0U), "unknown channel reads 0");
}

// the bits after the end of the preamble: the sync word must be readable in the kept window
static void testPreambleSnapshot(void)
{
	static const page_t p = { 1048575U, 3, false, "Sync snapshot" };
	channel_t ch = cleanChannel(512.0);
	uint32_t lo = 0U, hi = 0U;
	uint8_t n;

	buildTransmission(&p, 1, -1, -1);
	modulate(&ch);
	runDecoder(1U);
	n = pocsagRxPreambleSnapshot(0U, &lo, &hi);
	uint64_t v = ((uint64_t)hi << 32) | lo;
	printf("preamble snapshots %u, window %016llX\n", (unsigned)n, (unsigned long long)v);
	CHECK(n >= 1U, "a snapshot was taken");
	CHECK((uint32_t)((v >> 9) & 0xFFFFFFFFULL) == 0x7CD215D8U, "sync word found in the snapshot: %08X", (unsigned)((v >> 9) & 0xFFFFFFFFULL));
}

// the scope freezes by itself at the start of the sync word
static void testScopeAutoPreamble(void)
{
	static const page_t p = { 1048575U, 3, false, "Scope at the sync word" };
	channel_t ch = cleanChannel(512.0);

	buildTransmission(&p, 1, -1, -1);
	modulate(&ch);
	pocsagRxInit(onMessage);
	pocsagRxScopeAutoPreamble(true);
	rxCount = 0;
	for (int i = 0; i < audioCount; i += 256)
	{
		int n = (audioCount - i) < 256 ? (audioCount - i) : 256;
		pocsagRxProcess(&audio[i], (uint32_t)n, 1U);
	}
	CHECK(pocsagRxScopeState() == POCSAG_SCOPE_FROZEN, "the scope froze at the end of the preamble");
	pocsagRxScopeAutoPreamble(false);
	pocsagRxScopeFreeze(false);
}

// 1200 baud (DAPNET): the end of the preamble is found by the 1200 baud channel itself, not only by the first channel
static void testPreambleAt1200(void)
{
	static const page_t p = { 1048575U, 3, false, "Sync at 1200" };
	channel_t ch = cleanChannel(1200.0);
	uint32_t lo = 0U, hi = 0U;

	buildTransmission(&p, 1, -1, -1);
	modulate(&ch);
	pocsagRxInit(onMessage);
	pocsagRxScopeAutoPreamble(true);
	rxCount = 0;
	for (int i = 0; i < audioCount; i += 256)
	{
		int n = (audioCount - i) < 256 ? (audioCount - i) : 256;
		pocsagRxProcess(&audio[i], (uint32_t)n, 1U);
	}
	CHECK(pocsagRxScopeState() == POCSAG_SCOPE_FROZEN, "1200 baud: the scope froze at the end of the preamble");
	pocsagRxScopeAutoPreamble(false);
	pocsagRxScopeFreeze(false);
	uint8_t n = pocsagRxPreambleSnapshot(4U, &lo, &hi);
	uint64_t v = ((uint64_t)hi << 32) | lo;
	CHECK(n >= 1U, "1200 baud: a snapshot was taken");
	CHECK((uint32_t)((v >> 9) & 0xFFFFFFFFULL) == 0x7CD215D8U, "1200 baud: sync word found in the snapshot: %08X", (unsigned)((v >> 9) & 0xFFFFFFFFULL));
}

// the end of the preamble is also found from the audio alone (zero crossings), at a rate no decoder is built for
static void testToneEnd(void)
{
	static const page_t p = { 1048575U, 3, false, "Tone end" };
	channel_t ch = cleanChannel(1000.0);

	buildTransmission(&p, 1, -1, -1);
	modulate(&ch);
	pocsagRxInit(onMessage);
	pocsagRxScopeAutoPreamble(true);
	for (int i = 0; i < audioCount; i += 256)
	{
		int n = (audioCount - i) < 256 ? (audioCount - i) : 256;
		pocsagRxProcess(&audio[i], (uint32_t)n, 1U);
	}
	CHECK(pocsagRxScopeState() == POCSAG_SCOPE_FROZEN, "1000 baud: the scope froze at the end of the preamble");
	// the frozen window: the last preamble bits, then the long run of the sync word (0 11111 00): a half wave of 5 bits
	int longest = 0, run = 0, edgesBefore = 0;
	int prev = 0;
	for (uint32_t i = 0U; i < POCSAG_RX_SCOPE_LEN; i++)
	{
		int s = (pocsagRxScopeSample(i) > 0) ? 1 : -1;
		if ((i > 0U) && (s == prev))
		{
			run++;
		}
		else
		{
			if (run > longest)
			{
				longest = run;
			}
			if ((i > 0U) && (longest < 10))
			{
				edgesBefore++;
			}
			run = 1;
		}
		prev = s;
	}
	if (run > longest)
	{
		longest = run;
	}
	printf("scope window: longest run %d samples, %d edges before it\n", longest, edgesBefore);
	CHECK((longest >= 36) && (longest <= 48), "a 5 bit run (40 samples at 1000 baud) is in the window: %d", longest);
	CHECK(edgesBefore >= 4, "preamble edges before it: %d", edgesBefore);
	pocsagRxScopeAutoPreamble(false);
	pocsagRxScopeFreeze(false);

	// a fade in the middle of the preamble (missed zero crossings) must not be taken for the end of it
	int first = 0;
	while ((first < audioCount) && (audio[first] > -1000) && (audio[first] < 1000))
	{
		first++;
	}
	printf("signal starts at sample %d of %d\n", first, audioCount);
	for (int i = first + 1500; i < first + 1512; i++) // 190 bits into the preamble
	{
		audio[i] = 0;
	}
	pocsagRxInit(onMessage);
	pocsagRxScopeAutoPreamble(true);
	for (int i = 0; i < audioCount; i += 256)
	{
		int n = (audioCount - i) < 256 ? (audioCount - i) : 256;
		pocsagRxProcess(&audio[i], (uint32_t)n, 1U);
	}
	run = 0;
	longest = 0;
	for (uint32_t i = 0U; i < POCSAG_RX_SCOPE_LEN; i++)
	{
		int s = (pocsagRxScopeSample(i) > 0) ? 1 : -1;
		if ((i > 0U) && (s == prev))
		{
			run++;
		}
		else
		{
			if (run > longest)
			{
				longest = run;
			}
			run = 1;
		}
		prev = s;
	}
	if (run > longest)
	{
		longest = run;
	}
	CHECK(pocsagRxScopeState() == POCSAG_SCOPE_FROZEN, "with a fade: the scope froze");
	CHECK((longest >= 36) && (longest <= 48), "with a fade: the window is at the sync word, longest run %d", longest);
	pocsagRxScopeAutoPreamble(false);
	pocsagRxScopeFreeze(false);

	// 1200 baud as the radio delivers it: voice filter (high-pass), noise, a clock error and a loud signal
	static const double hp[3] = { 0.0, 300.0, 300.0 };
	static const double noise[3] = { 300.0, 1000.0, 2000.0 };
	for (int k = 0; k < 3; k++)
	{
		channel_t rc = cleanChannel(1200.0);

		rc.amplitude = 12000.0;
		rc.hpfHz = hp[k];
		rc.noise = noise[k];
		rc.clockError = 0.003;
		buildTransmission(&p, 1, -1, -1);
		modulate(&rc);
		pocsagRxInit(onMessage);
		pocsagRxScopeAutoPreamble(true);
		for (int i = 0; i < audioCount; i += 256)
		{
			int n = (audioCount - i) < 256 ? (audioCount - i) : 256;
			pocsagRxProcess(&audio[i], (uint32_t)n, 1U);
		}
		CHECK(pocsagRxScopeState() == POCSAG_SCOPE_FROZEN, "1200 baud, high-pass %.0f Hz, noise %.0f: the scope froze", hp[k], noise[k]);
		pocsagRxScopeAutoPreamble(false);
		pocsagRxScopeFreeze(false);
	}
}

// the bit log under the scope: a clean 512 baud transmission read at 15.6 samples per bit, newest first
static void testBitLog(void)
{
	static const page_t p = { 1048575U, 3, false, "Bit log" };
	channel_t ch = cleanChannel(512.0);
	uint8_t age = 0U, prevAge = 0U;
	bool bit = false;
	int n = 0;
	bool spacingOk = true;

	buildTransmission(&p, 1, -1, -1);
	ch.tailSec = 0.0;
	modulate(&ch);
	audioCount = (int)(0.3 * FS) + (int)(0.25 * FS); // still in the preamble
	runDecoder(1U);
	for (uint32_t k = 0U; pocsagRxBitLog(0U, k, &age, &bit); k++)
	{
		if (k > 0U)
		{
			int d = (int)age - (int)prevAge;
			if ((d < 15) || (d > 17))
			{
				spacingOk = false;
			}
		}
		prevAge = age;
		n++;
	}
	CHECK(n == 12, "twelve bits kept, got %d", n);
	CHECK(spacingOk, "the bits are 15.6 samples apart");
	CHECK(!pocsagRxBitLog(99U, 0U, &age, &bit), "unknown channel has no log");
}

static void testFlexSync(void)
{
	static const uint16_t codes[2] = { 0x870C, 0xB068 };

	for (int pass = 0; pass < 4; pass++)
	{
		bool inverted = (pass & 1);
		uint16_t a = codes[pass >> 1];
		channel_t ch = cleanChannel(1600.0);
		pocsagRxDebug_t d;
		uint64_t word = ((uint64_t)a << 48) | (0xA6C6AAAAULL << 16) | (uint64_t)(uint16_t)~a;

		printf("FLEX sync %04X%s\n", a, inverted ? ", inverted" : "");
		txBitCount = 0;
		for (int i = 0; i < 80; i++)
		{
			txBits[txBitCount++] = (uint8_t)(i & 1); // bit sync 1010...
		}
		for (int rep = 0; rep < 2; rep++)
		{
			for (int b = 63; b >= 0; b--)
			{
				txBits[txBitCount++] = (uint8_t)((word >> b) & 1);
			}
			for (int i = 0; i < 160; i++)
			{
				txBits[txBitCount++] = (uint8_t)((i * 7 + rep) & 1 ? 1 : 0);
			}
		}
		ch.invert = inverted;
		ch.noise = 300.0;
		rngState = 42U + (uint32_t)pass;
		modulate(&ch);
		pocsagRxInit(NULL);
		pocsagRxProcess(audio, (uint32_t)audioCount, 1U);
		// the debug window is published every 0.5 s: run some silence behind it
		{
			int16_t silence[4000] = { 0 };
			pocsagRxProcess(silence, 4000, 1U);
		}
		pocsagRxGetDebug(&d);
		CHECK(d.flexHits >= 2U, "found %u sync patterns", (unsigned)d.flexHits);
		CHECK(d.flexCode == a, "mode code %04X", (unsigned)d.flexCode);
	}
	printf("FLEX: no sync in POCSAG\n");
	{
		static const page_t p = { 1999999U, 3, false, "no flex here" };
		channel_t ch = cleanChannel(1200.0);
		pocsagRxDebug_t d;

		buildTransmission(&p, 1, -1, -1);
		modulate(&ch);
		pocsagRxInit(NULL);
		pocsagRxProcess(audio, (uint32_t)audioCount, 1U);
		{
			int16_t silence[4000] = { 0 };
			pocsagRxProcess(silence, 4000, 1U);
		}
		pocsagRxGetDebug(&d);
		CHECK(d.flexHits == 0U, "false FLEX sync %u", (unsigned)d.flexHits);
	}
}

static void testScopeTrigger(void)
{
	int16_t quiet[400];
	int16_t loud[400];

	printf("scope trigger\n");
	for (int i = 0; i < 400; i++)
	{
		quiet[i] = (int16_t)((i & 1) ? 20 : -20);
		loud[i] = (int16_t)((i & 1) ? 6000 : -6000);
	}
	pocsagRxInit(NULL);
	pocsagRxScopeArm();
	pocsagRxProcess(quiet, 400, 1U);
	CHECK(pocsagRxScopeState() == POCSAG_SCOPE_ARMED, "stays armed in silence, state %u", (unsigned)pocsagRxScopeState());
	pocsagRxProcess(loud, 400, 1U);
	CHECK(pocsagRxScopeState() == POCSAG_SCOPE_FROZEN, "frozen after the loud signal, state %u", (unsigned)pocsagRxScopeState());
	CHECK(pocsagRxScopeSample(POCSAG_RX_SCOPE_LEN - 1U) != 0, "scope holds the loud samples");
	pocsagRxScopeFreeze(false);
	CHECK(pocsagRxScopeState() == POCSAG_SCOPE_LIVE, "released");
}

static void testNoiseOnly(void)
{
	printf("noise only: no pages\n");
	audioCount = (int)(120.0 * FS);
	audio = realloc(audio, sizeof(int16_t) * (size_t)audioCount);
	rngState = 99U;
	for (int i = 0; i < audioCount; i++)
	{
		audio[i] = (int16_t)lrint(2500.0 * gauss());
	}
	runDecoder(1U);
	CHECK(rxCount == 0, "got %d pages from noise", rxCount);
	pocsagRxStats_t st;
	pocsagRxGetStats(&st);
	printf("  (batches locked on noise: %u, bad codewords: %u)\n", (unsigned)st.batches, (unsigned)st.codewordsBad);
	CHECK(st.batches <= 8U, "too many noise batches: %u", (unsigned)st.batches);
}

static void testSilence(void)
{
	printf("silence: no pages\n");
	audioCount = (int)(10.0 * FS);
	audio = realloc(audio, sizeof(int16_t) * (size_t)audioCount);
	memset(audio, 0, sizeof(int16_t) * (size_t)audioCount);
	runDecoder(1U);
	CHECK(rxCount == 0, "got %d pages", rxCount);
}

int main(void)
{
	testBch();
	testSimple(512.0, true, false, 1);
	testSimple(512.0, false, false, 1);
	testSimple(1200.0, true, false, 1);
	testSimple(1200.0, false, false, 1);
	testSimple(1200.0, false, true, 1);
	testSimple(1200.0, false, false, 2);
#ifdef POCSAG_TEST_2400
	testSimple(2400.0, true, false, 1);
	testSimple(2400.0, false, true, 1);
#endif
	testLongMultiBatch();
	testTruncation();
	testTwoPages();
	testToneOnly();
	testBitErrors();
	testUnreadableWord();
	testHostileChannel(1200.0, 0.0, 800.0, 0.0, 0.0, false);
	testHostileChannel(1200.0, 0.0, 400.0, 1500.0, 0.003, true);
	testHostileChannel(1200.0, 80.0, 500.0, 800.0, -0.003, false);
	testHostileChannel(512.0, 80.0, 500.0, 0.0, 0.002, false);
	testHostileChannel(512.0, 0.0, 1000.0, 0.0, -0.002, true);
	testHostileChannel(512.0, 300.0, 500.0, 0.0, 0.002, false);
	testHostileChannel(512.0, 500.0, 500.0, 300.0, -0.002, true);
	testHostileChannel(1200.0, 300.0, 500.0, 0.0, 0.002, false);
	testPulseChannel(2500.0);
	testEdgeShape(800.0, 0.0);
	testEdgeShape(1500.0, 9000.0);
	testScopeAutoPreamble();
	testPreambleAt1200();
	testToneEnd();
	testBitLog();
	testBitHistory();
	testPreambleSnapshot();
	testFlexSync();
	testScopeTrigger();
	testNoiseOnly();
	testSilence();

	free(audio);
	printf("\n%d checks, %d failures\n", checks, failures);
	return (failures == 0) ? 0 : 1;
}
