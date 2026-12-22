/*
 * Fork (SP7TQ): signal strength history for the RSSI screen graph. See rssiHistory.h
 */
#include <stdio.h>
#include "functions/rssiHistory.h"

// One column is stored in 12 bits: the highest and the lowest level in steps of 2 dB from RSSI_HISTORY_MIN_DBM.
// A pixel of the graph is 2 to 4 dB. S9 (-93 dBm) is on the edge of a step
#define RSSI_HISTORY_MIN_DBM   (-143)
#define RSSI_HISTORY_STEP        2
#define RSSI_HISTORY_LEVEL_MAX  62
#define COLUMN_GAP           0xFFF

typedef struct
{
	uint8_t columns[(RSSI_HISTORY_COLUMNS * 3) / 2];
	uint16_t head;   // where the next completed column goes
	uint16_t count;  // completed columns stored
	uint8_t accMin;  // column being filled
	uint8_t accMax;
	uint16_t accSamples;
} rssiHistoryScale_t;

// With the 200 ms RSSI update: 0.2 s, 1 s, 6 s and 30 s per column,
// so ~30 s, 2.5 min, 15 min and 75 min over a 150 pixel graph.
static const uint16_t SAMPLES_PER_COLUMN[RSSI_HISTORY_NUM_SCALES] = { 1, 5, 30, 150 };

static rssiHistoryScale_t scales[RSSI_HISTORY_NUM_SCALES];

static uint8_t encode(int dbm)
{
	int v = ((dbm - RSSI_HISTORY_MIN_DBM) / RSSI_HISTORY_STEP);

	return (uint8_t)((v < 0) ? 0 : ((v > RSSI_HISTORY_LEVEL_MAX) ? RSSI_HISTORY_LEVEL_MAX : v));
}

static int decode(uint32_t v)
{
	return (((int)v * RSSI_HISTORY_STEP) + RSSI_HISTORY_MIN_DBM + (RSSI_HISTORY_STEP / 2));
}

static uint32_t getColumn(const rssiHistoryScale_t *s, uint32_t n)
{
	const uint8_t *p = &s->columns[(n * 3U) / 2U];

	return ((n & 1U) ? ((uint32_t)(p[0] >> 4) | ((uint32_t)p[1] << 4)) : ((uint32_t)p[0] | ((uint32_t)(p[1] & 0x0F) << 8)));
}

static void pushColumn(rssiHistoryScale_t *s, uint32_t column)
{
	uint8_t *p = &s->columns[(s->head * 3U) / 2U];

	if (s->head & 1U)
	{
		p[0] = (uint8_t)((p[0] & 0x0F) | (column << 4));
		p[1] = (uint8_t)(column >> 4);
	}
	else
	{
		p[0] = (uint8_t)column;
		p[1] = (uint8_t)((p[1] & 0xF0) | (column >> 8));
	}
	s->head = (uint16_t)((s->head + 1) % RSSI_HISTORY_COLUMNS);
	if (s->count < RSSI_HISTORY_COLUMNS)
	{
		s->count++;
	}
}

// The column being filled is complete
static void closeColumn(rssiHistoryScale_t *s)
{
	pushColumn(s, (((uint32_t)s->accMax << 6) | s->accMin));
	s->accSamples = 0;
}

void rssiHistoryClear(void)
{
	for (uint8_t i = 0; i < RSSI_HISTORY_NUM_SCALES; i++)
	{
		scales[i].head = 0;
		scales[i].count = 0;
		scales[i].accSamples = 0;
	}
}

void rssiHistoryAddSample(int dbm)
{
	uint8_t v = encode(dbm);

	for (uint8_t i = 0; i < RSSI_HISTORY_NUM_SCALES; i++)
	{
		rssiHistoryScale_t *s = &scales[i];

		if (s->accSamples == 0)
		{
			s->accMin = s->accMax = v;
		}
		else
		{
			if (v < s->accMin)
			{
				s->accMin = v;
			}
			if (v > s->accMax)
			{
				s->accMax = v;
			}
		}

		s->accSamples++;
		if (s->accSamples >= SAMPLES_PER_COLUMN[i])
		{
			closeColumn(s);
		}
	}
}

void rssiHistoryAddGap(void)
{
	for (uint8_t i = 0; i < RSSI_HISTORY_NUM_SCALES; i++)
	{
		rssiHistoryScale_t *s = &scales[i];

		// Close the column being filled: it holds fewer samples, but they belong before the gap.
		if (s->accSamples > 0)
		{
			closeColumn(s);
		}

		// Nothing recorded yet, or already a gap: one gap marker is enough.
		if (s->count == 0)
		{
			continue;
		}
		if (getColumn(s, ((s->head + RSSI_HISTORY_COLUMNS - 1U) % RSSI_HISTORY_COLUMNS)) == COLUMN_GAP)
		{
			continue;
		}
		pushColumn(s, COLUMN_GAP);
	}
}

uint16_t rssiHistorySamplesPerColumn(uint8_t scale)
{
	return ((scale < RSSI_HISTORY_NUM_SCALES) ? SAMPLES_PER_COLUMN[scale] : 1);
}

uint16_t rssiHistoryColumnCount(uint8_t scale)
{
	if (scale >= RSSI_HISTORY_NUM_SCALES)
	{
		return 0;
	}

	const rssiHistoryScale_t *s = &scales[scale];
	uint16_t n = s->count + ((s->accSamples > 0) ? 1 : 0);

	return ((n > RSSI_HISTORY_COLUMNS) ? RSSI_HISTORY_COLUMNS : n);
}

rssiHistoryColumnType_t rssiHistoryGetColumn(uint8_t scale, uint16_t age, int *minDbm, int *maxDbm)
{
	if (scale >= RSSI_HISTORY_NUM_SCALES)
	{
		return RSSI_HISTORY_COLUMN_EMPTY;
	}

	const rssiHistoryScale_t *s = &scales[scale];

	if (s->accSamples > 0)
	{
		if (age == 0)
		{
			*minDbm = decode(s->accMin);
			*maxDbm = decode(s->accMax);
			return RSSI_HISTORY_COLUMN_DATA;
		}
		age--; // the in-progress column takes the newest place
	}

	if ((age >= s->count) || (age >= RSSI_HISTORY_COLUMNS))
	{
		return RSSI_HISTORY_COLUMN_EMPTY;
	}

	uint32_t c = getColumn(s, ((s->head + (2U * RSSI_HISTORY_COLUMNS) - 1U - age) % RSSI_HISTORY_COLUMNS));

	if (c == COLUMN_GAP)
	{
		return RSSI_HISTORY_COLUMN_GAP;
	}

	*minDbm = decode(c & 0x3F);
	*maxDbm = decode(c >> 6);
	return RSSI_HISTORY_COLUMN_DATA;
}

void rssiHistoryFormatSpan(uint8_t scale, uint16_t columns, uint32_t sampleIntervalMs, char *buf, int bufLen)
{
	uint32_t secs = (((uint32_t)columns * rssiHistorySamplesPerColumn(scale) * sampleIntervalMs) + 500U) / 1000U;

	if (secs < 120)
	{
		snprintf(buf, bufLen, "%us", (unsigned)secs);
	}
	else if (secs < 3600)
	{
		uint32_t m = secs / 60;
		uint32_t s = secs % 60;

		// rounded to 10 s, "2m30"; whole minutes "15m"
		s = ((s + 5) / 10) * 10;
		if (s == 60)
		{
			m++;
			s = 0;
		}
		if (s == 0)
		{
			snprintf(buf, bufLen, "%um", (unsigned)m);
		}
		else
		{
			snprintf(buf, bufLen, "%um%02u", (unsigned)m, (unsigned)s);
		}
	}
	else
	{
		uint32_t m = (secs + 30) / 60;

		if ((m % 60) == 0)
		{
			snprintf(buf, bufLen, "%uh", (unsigned)(m / 60));
		}
		else
		{
			snprintf(buf, bufLen, "%uh%02u", (unsigned)(m / 60), (unsigned)(m % 60));
		}
	}
}
