/*
 * Fork: single frequency repeater (SFR), step 0: RX/TX switching timing test.
 * See include/functions/sfrTest.h for what it does and how to start it.
 *
 * Event log lines after a test transmission (all times in microseconds,
 * avg/max or min-max):
 *   "SFR L n=<bursts> m=<missed>"  L late / E early, missed: early mode bursts
 *                                  that found no timeslot interrupt to prepare in
 *   "RXsw <avg>/<max>us"           burst end: full switch TX -> RX
 *   "TXsw <avg>/<max>us"           late:  full switch RX -> TX in the TX interrupt
 *   "prep <avg>/<max>us"           early: full TX setup, PA off, in the timeslot interrupt
 *   "key <avg>/<max>us"            early: keying the PA in the TX interrupt
 *   "on <min>-<max>us"             PA keyed -> burst end (how long we really transmit)
 *   "lead <min>-<max>us"           last timeslot interrupt in RX -> TX interrupt
 *                                  (the time a repeater has for its RX -> TX switch)
 *   "rxwin <min>-<max>us"          receiver ready -> next TX interrupt
 *   "rssi <avg>/<min>-<max>"       AT1846S reg 0x1B high byte at the end of the RX window
 *   "RXd n=<ints> ok=<crc ok> cc<n>"  HR-C6000 received-data interrupts in the idle slot,
 *                                  of them with a good CRC, last colour code seen
 *   "cls h v d r"                  by sync class: header/EMB, voice, data, RC
 *   "syn ms bs t1 t2"              by sync type: MS, BS, DMO TS1, DMO TS2
 *   "rxt <min>-<max>us"            received-data interrupt, time after the RX switch
 *   "c0 a b c d" ... "c24 a"       the same RSSI, sampled from the main loop during the RX window,
 *                                  averaged in 2 ms bins after the RX switch (0 = no reading in that bin).
 *                                  On UHF dBm = -151 + value. Rising: the receiver needs time to settle.
 *
 * Use of this source code or binary releases for commercial purposes is
 * strictly forbidden (see license.txt).
 */
#include <string.h>

#include "main.h"
#include "functions/sfrTest.h"

#if defined(HAS_SFR_TEST)

#include <FreeRTOS.h>
#include <task.h>
#include "functions/trx.h"
#include "functions/settings.h"
#include "hardware/AT1846S.h"

#define SFR_SAME_ISR_GUARD_US   10000U   // a timeslot interrupt this soon after the RX switch is the one that did it
#define SFR_CURVE_BIN_US        2000U    // RSSI curve: 2 ms bins ...
#define SFR_CURVE_BINS          13       // ... from 0 to 26 ms after the RX switch (the TX interrupt comes at ~28 ms)

typedef enum
{
	SFR_TEST_OFF = 0,
	SFR_TEST_LATE,
	SFR_TEST_EARLY
} sfrTestMode_t;

typedef enum
{
	SESSION_IDLE = 0,
	SESSION_ACTIVE
} sfrSession_t;

typedef enum
{
	PHASE_TX = 0,     // PA keyed, burst going out
	PHASE_RX,         // full receive
	PHASE_PREPARED    // early mode: everything set up for TX, PA off
} sfrPhase_t;

typedef struct
{
	uint32_t n;
	uint64_t sum;
	uint32_t min;
	uint32_t max;
} sfrStat_t;

typedef struct
{
	sfrStat_t rxSwitch;
	sfrStat_t txSwitch;
	sfrStat_t prep;
	sfrStat_t key;
	sfrStat_t on;
	sfrStat_t lead;
	sfrStat_t rxWindow;
	sfrStat_t rssi;
	uint32_t  curveSum[SFR_CURVE_BINS]; // RSSI vs time after the RX switch, sampled from the main loop
	uint32_t  curveN[SFR_CURVE_BINS];
	uint32_t  bursts;
	uint32_t  missedPrep;
	// HR-C6000 receive in the idle slot
	uint32_t  rxInts;          // received-data interrupts
	uint32_t  rxCrcOk;
	uint32_t  rxSyncClass[4];  // 0 header/EMB, 1 voice, 2 data, 3 RC
	uint32_t  rxSyncType[4];   // MS, BS, TDMA1 (DMO TS1), TDMA2 (DMO TS2)
	uint32_t  rxLastCC;
	sfrStat_t rxTime;          // received-data interrupt, time after the last RX switch
} sfrStats_t;

static volatile sfrSession_t session = SESSION_IDLE;
static volatile sfrTestMode_t mode = SFR_TEST_OFF;
static volatile sfrPhase_t phase = PHASE_TX;
static volatile bool refusedPower = false;
static uint32_t paOnAt;     // cycles
static uint32_t rxReadyAt;  // cycles, 0: none
static uint32_t tsInRxAt;   // cycles, 0: none
static uint32_t lastRxSwitchAt; // cycles, not cleared at the next burst (for the received-data timing)
static sfrStats_t stats;

static inline uint32_t cycles(void)
{
	return DWT->CYCCNT;
}

static inline uint32_t cyclesPerUs(void)
{
	return (SystemCoreClock / 1000000U);
}

static void cycleCounterEnable(void)
{
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

static void statAdd(sfrStat_t *s, uint32_t v)
{
	if (s->n == 0)
	{
		s->min = v;
		s->max = v;
	}
	else
	{
		if (v < s->min)
		{
			s->min = v;
		}
		if (v > s->max)
		{
			s->max = v;
		}
	}
	s->sum += v;
	s->n++;
}

static void statAddCycles(sfrStat_t *s, uint32_t from, uint32_t to)
{
	statAdd(s, (to - from) / cyclesPerUs()); // unsigned difference survives the counter wrap
}

static sfrTestMode_t modeFromChannel(void)
{
	if ((settingsUsbMode == USB_MODE_HOTSPOT) || (currentChannelData == NULL) ||
			(trxGetMode() != RADIO_MODE_DIGITAL) || (strncmp(currentChannelData->name, "SFRTEST", 7) != 0))
	{
		return SFR_TEST_OFF;
	}

	return ((currentChannelData->name[7] == '2') ? SFR_TEST_EARLY : SFR_TEST_LATE);
}

static void readRssi(void)
{
	uint8_t val1, val2;

	if (radioReadReg2byte(0x1b, &val1, &val2))
	{
		statAdd(&stats.rssi, val1);
	}
}

bool sfrTestBurstStart(void)
{
	if (trxIsTransmittingDMR == false) // first burst of a transmission
	{
		sfrTestMode_t m = ((session == SESSION_IDLE) ? modeFromChannel() : SFR_TEST_OFF);

		if (m == SFR_TEST_OFF)
		{
			return false;
		}

		if (currentRadioDevice->txPowerLevel > SFR_TEST_MAX_POWER_LEVEL)
		{
			refusedPower = true;
			return false;
		}

		cycleCounterEnable();
		memset(&stats, 0, sizeof(stats));
		lastRxSwitchAt = 0;
		mode = m;
		rxReadyAt = 0;
		tsInRxAt = 0;

		trxActivateDMRTx();               // the first burst is set up as always
		paOnAt = cycles();
		phase = PHASE_TX;
		stats.bursts = 1;
		session = SESSION_ACTIVE;
		return true;
	}

	if (session != SESSION_ACTIVE)
	{
		return false;
	}

	uint32_t isrAt = cycles();
	uint32_t t0, t1;

	if (phase == PHASE_PREPARED)
	{
		t0 = cycles();
		trxFastDMRTx(true);
		t1 = cycles();
		statAddCycles(&stats.key, t0, t1);
	}
	else
	{
		if (phase == PHASE_RX)
		{
			readRssi();
		}

		if (mode == SFR_TEST_EARLY)
		{
			stats.missedPrep++;
		}

		t0 = cycles();
		trxActivateTx(false);              // full RX -> TX, PA keyed at the end
		t1 = cycles();
		statAddCycles(&stats.txSwitch, t0, t1);
	}

	if (rxReadyAt != 0)
	{
		statAddCycles(&stats.rxWindow, rxReadyAt, isrAt);
		rxReadyAt = 0;
	}

	if (tsInRxAt != 0)
	{
		statAddCycles(&stats.lead, tsInRxAt, isrAt);
		tsInRxAt = 0;
	}

	paOnAt = t1;
	phase = PHASE_TX;
	stats.bursts++;
	return true;
}

bool sfrTestBurstEnd(void)
{
	if (session != SESSION_ACTIVE)
	{
		return false;
	}

	uint32_t t0 = cycles();

	statAddCycles(&stats.on, paOnAt, t0);
	trxSfrTestFullRx();

	uint32_t t1 = cycles();

	statAddCycles(&stats.rxSwitch, t0, t1);
	rxReadyAt = t1;
	lastRxSwitchAt = t1;
	tsInRxAt = 0;
	phase = PHASE_RX;
	return true;
}

bool sfrTestRxSlotActive(void)
{
	return ((session == SESSION_ACTIVE) && trxIsTransmittingDMR);
}

void sfrTestNoteReceived(uint8_t reg51, uint8_t reg5F, uint8_t colourCode)
{
	if (lastRxSwitchAt != 0)
	{
		statAddCycles(&stats.rxTime, lastRxSwitchAt, cycles());
	}

	stats.rxInts++;
	if (((reg51 >> 2) & 0x01) == 0)
	{
		stats.rxCrcOk++;
	}
	stats.rxSyncClass[reg51 & 0x03]++;
	stats.rxSyncType[reg5F & 0x03]++;
	stats.rxLastCC = colourCode;
}

void sfrTestTimeslotIsr(void)
{
	if ((session != SESSION_ACTIVE) || (trxIsTransmittingDMR == false) || (phase != PHASE_RX))
	{
		return;
	}

	uint32_t now = cycles();

	if ((now - rxReadyAt) < (SFR_SAME_ISR_GUARD_US * cyclesPerUs()))
	{
		return;
	}

	tsInRxAt = now;

	if (mode == SFR_TEST_EARLY)
	{
		readRssi();

		uint32_t t0 = cycles();
		trxSfrTestPrepareTx();
		uint32_t t1 = cycles();

		statAddCycles(&stats.prep, t0, t1);
		phase = PHASE_PREPARED;
	}
}

static uint32_t usAvg(const sfrStat_t *s)
{
	uint32_t v = ((s->n > 0) ? (uint32_t)(s->sum / s->n) : 0);
	return ((v > 99999U) ? 99999U : v);
}

static uint32_t usCap(uint32_t v)
{
	return ((v > 99999U) ? 99999U : v);
}

static void logAvgMax(const char *label, const sfrStat_t *s)
{
	if (s->n > 0)
	{
		eventLogAdd(EVENT_LOG_SYS, "%s %lu/%luus", label, usAvg(s), usCap(s->max));
	}
}

static void logMinMax(const char *label, const sfrStat_t *s)
{
	if (s->n > 0)
	{
		eventLogAdd(EVENT_LOG_SYS, "%s %lu-%luus", label, usCap(s->min), usCap(s->max));
	}
}

// Main loop, during a test transmission: one RSSI reading per call while the receiver is on,
// sorted into 2 ms bins by the time since the RX switch. The critical section keeps the
// HR-C6000 interrupts (priority 5) off the I2C bus meanwhile, as radioReadRSSIAndNoiseForBand()
// does. No reading in the last ~2 ms before the TX interrupt, so the switch is not delayed.
static void sampleRssiCurve(void)
{
	uint8_t val1, val2;

	taskENTER_CRITICAL();
	if ((phase == PHASE_RX) && (rxReadyAt != 0))
	{
		uint32_t us = (cycles() - rxReadyAt) / cyclesPerUs();
		uint32_t bin = us / SFR_CURVE_BIN_US;

		if ((bin < SFR_CURVE_BINS) && radioReadReg2byte(0x1b, &val1, &val2))
		{
			stats.curveSum[bin] += val1;
			stats.curveN[bin]++;
		}
	}
	taskEXIT_CRITICAL();
}

static uint32_t curveAvg(const sfrStats_t *s, int bin)
{
	return ((bin < SFR_CURVE_BINS) && (s->curveN[bin] > 0)) ? (s->curveSum[bin] / s->curveN[bin]) : 0;
}

void sfrTestTick(void)
{
	if (refusedPower)
	{
		refusedPower = false;
		eventLogAdd(EVENT_LOG_SYS, "SFR power>1W");
	}

	if (session != SESSION_ACTIVE)
	{
		return;
	}

	if (trxIsTransmittingDMR)
	{
		sampleRssiCurve();
		return;
	}

	// The transmission is over (trxIsTransmittingDMR is only cleared at its very end): copy and report.
	sfrStats_t s;
	sfrTestMode_t m;

	taskENTER_CRITICAL();
	memcpy(&s, &stats, sizeof(s));
	m = mode;
	session = SESSION_IDLE;
	taskEXIT_CRITICAL();

	eventLogAdd(EVENT_LOG_SYS, "SFR %c n=%lu m=%lu", ((m == SFR_TEST_EARLY) ? 'E' : 'L'), s.bursts, s.missedPrep);
	logAvgMax("RXsw", &s.rxSwitch);
	logAvgMax("TXsw", &s.txSwitch);
	logAvgMax("prep", &s.prep);
	logAvgMax("key", &s.key);
	logMinMax("on", &s.on);
	logMinMax("lead", &s.lead);
	logMinMax("rxwin", &s.rxWindow);

	if (s.rssi.n > 0)
	{
		eventLogAdd(EVENT_LOG_SYS, "rssi %lu/%lu-%lu", usAvg(&s.rssi), s.rssi.min, s.rssi.max);
	}

	// HR-C6000 receive in the idle slot
	eventLogAdd(EVENT_LOG_SYS, "RXd n=%lu ok=%lu cc%lu", s.rxInts, s.rxCrcOk, s.rxLastCC);
	if (s.rxInts > 0)
	{
		eventLogAdd(EVENT_LOG_SYS, "cls %lu %lu %lu %lu", s.rxSyncClass[0], s.rxSyncClass[1], s.rxSyncClass[2], s.rxSyncClass[3]);
		eventLogAdd(EVENT_LOG_SYS, "syn %lu %lu %lu %lu", s.rxSyncType[0], s.rxSyncType[1], s.rxSyncType[2], s.rxSyncType[3]);
		logMinMax("rxt", &s.rxTime);
	}

	// RSSI curve, 4 bins (8 ms) per line: "c0 a b c d" = average at 0-2, 2-4, 4-6, 6-8 ms after the RX switch, etc.
	for (int first = 0; first < SFR_CURVE_BINS; first += 4)
	{
		eventLogAdd(EVENT_LOG_SYS, "c%d %lu %lu %lu %lu", (first * (SFR_CURVE_BIN_US / 1000U)),
				curveAvg(&s, first), curveAvg(&s, first + 1), curveAvg(&s, first + 2), curveAvg(&s, first + 3));
	}
}

#endif
