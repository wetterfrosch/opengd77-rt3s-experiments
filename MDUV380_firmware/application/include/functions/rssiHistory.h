/*
 * Fork (SP7TQ): signal strength history for the RSSI screen graph.
 *
 * The RSSI screen feeds one dBm sample per update (every RSSI_UPDATE_COUNTER_RELOAD ms).
 * The samples are kept at several time scales at once, each one as a ring of columns
 * (one column = one pixel of the graph) holding the min and max dBm of the samples it covers,
 * so switching the time scale shows the history already recorded at that scale.
 *
 * No hardware dependency: host tested in tests/aprs_rx/test_rssi_history.c
 */
#ifndef _OPENGD77_RSSI_HISTORY_H_
#define _OPENGD77_RSSI_HISTORY_H_

#include <stdbool.h>
#include <stdint.h>

#define RSSI_HISTORY_COLUMNS        160 // max graph width (display width)
#define RSSI_HISTORY_NUM_SCALES       4

typedef enum
{
	RSSI_HISTORY_COLUMN_EMPTY = 0, // nothing recorded (older than the history)
	RSSI_HISTORY_COLUMN_GAP,       // the record was interrupted here (screen left, TX, retune)
	RSSI_HISTORY_COLUMN_DATA
} rssiHistoryColumnType_t;

void rssiHistoryClear(void);
void rssiHistoryAddSample(int dbm);
// Marks a break in the record, e.g. after the RSSI screen was left for a while.
void rssiHistoryAddGap(void);

// Number of samples merged into one column at this scale.
uint16_t rssiHistorySamplesPerColumn(uint8_t scale);

// age 0 is the newest column (the one still filling up, as soon as it holds a sample).
rssiHistoryColumnType_t rssiHistoryGetColumn(uint8_t scale, uint16_t age, int *minDbm, int *maxDbm);

// Columns that hold data or gaps at this scale (the in-progress one included).
uint16_t rssiHistoryColumnCount(uint8_t scale);

// Time span of 'columns' columns at this scale, as a short text: "30s", "2m30", "15m", "1h20".
void rssiHistoryFormatSpan(uint8_t scale, uint16_t columns, uint32_t sampleIntervalMs, char *buf, int bufLen);

#endif
