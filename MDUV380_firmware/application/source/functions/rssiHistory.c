/*
 * Fork (SP7TQ): signal strength history for the RSSI screen graph. See rssiHistory.h
 */
#include <stdio.h>
#include "functions/rssiHistory.h"

// One column is stored as two bytes: dBm + RSSI_HISTORY_OFFSET, clamped to 2..255,
// so -198..+55 dBm. A stored 0 is an empty column, 1 is a gap.
#define RSSI_HISTORY_OFFSET      200
#define RSSI_HISTORY_RAW_EMPTY     0
#define RSSI_HISTORY_RAW_GAP       1
#define RSSI_HISTORY_RAW_MIN       2
#define RSSI_HISTORY_RAW_MAX     255

typedef struct
{
	uint8_t min;
	uint8_t max;
} rssiHistoryColumn_t;

typedef struct
{
	rssiHistoryColumn_t columns[RSSI_HISTORY_COLUMNS];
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
	int v = dbm + RSSI_HISTORY_OFFSET;

	if (v < RSSI_HISTORY_RAW_MIN)
	{
		v = RSSI_HISTORY_RAW_MIN;
	}
	else if (v > RSSI_HISTORY_RAW_MAX)
	{
		v = RSSI_HISTORY_RAW_MAX;
	}
	return (uint8_t)v;
}

static int decode(uint8_t v)
{
	return ((int)v - RSSI_HISTORY_OFFSET);
}

static void pushColumn(rssiHistoryScale_t *s, uint8_t min, uint8_t max)
{
	s->columns[s->head].min = min;
	s->columns[s->head].max = max;
	s->head = (uint16_t)((s->head + 1) % RSSI_HISTORY_COLUMNS);
	if (s->count < RSSI_HISTORY_COLUMNS)
	{
		s->count++;
	}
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
			pushColumn(s, s->accMin, s->accMax);
			s->accSamples = 0;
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
			pushColumn(s, s->accMin, s->accMax);
			s->accSamples = 0;
		}

		// Nothing recorded yet, or already a gap: one gap marker is enough.
		if (s->count == 0)
		{
			continue;
		}
		if (s->columns[(s->head + RSSI_HISTORY_COLUMNS - 1) % RSSI_HISTORY_COLUMNS].min == RSSI_HISTORY_RAW_GAP)
		{
			continue;
		}
		pushColumn(s, RSSI_HISTORY_RAW_GAP, RSSI_HISTORY_RAW_GAP);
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
	uint8_t min, max;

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

	const rssiHistoryColumn_t *c = &s->columns[(s->head + (2 * RSSI_HISTORY_COLUMNS) - 1 - age) % RSSI_HISTORY_COLUMNS];

	min = c->min;
	max = c->max;
	if (min == RSSI_HISTORY_RAW_GAP)
	{
		return RSSI_HISTORY_COLUMN_GAP;
	}

	*minDbm = decode(min);
	*maxDbm = decode(max);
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
