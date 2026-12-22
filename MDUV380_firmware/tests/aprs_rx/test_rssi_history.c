#include <assert.h>
#include <stdlib.h>
#define NEAR(a, b) (abs((a) - (b)) <= 1) // stored in steps of 2 dB
#include <stdio.h>
#include <string.h>

#include "functions/rssiHistory.h"

static void checkSpan(uint8_t scale, uint16_t cols, const char *expected)
{
	char buf[16];

	rssiHistoryFormatSpan(scale, cols, 200, buf, sizeof(buf));
	if (strcmp(buf, expected) != 0)
	{
		printf("span scale %u cols %u: got '%s' expected '%s'\n", scale, cols, buf, expected);
		assert(0);
	}
}

int main(void)
{
	int mn, mx;

	// empty
	rssiHistoryClear();
	for (uint8_t s = 0; s < RSSI_HISTORY_NUM_SCALES; s++)
	{
		assert(rssiHistoryColumnCount(s) == 0);
		assert(rssiHistoryGetColumn(s, 0, &mn, &mx) == RSSI_HISTORY_COLUMN_EMPTY);
	}
	rssiHistoryAddGap(); // a gap with nothing before it is not stored
	assert(rssiHistoryColumnCount(0) == 0);

	// scale 0: one sample per column, newest first
	rssiHistoryAddSample(-120);
	rssiHistoryAddSample(-100);
	rssiHistoryAddSample(-80);
	assert(rssiHistoryColumnCount(0) == 3);
	assert(rssiHistoryGetColumn(0, 0, &mn, &mx) == RSSI_HISTORY_COLUMN_DATA && NEAR(mn, -80) && NEAR(mx, -80));
	assert(rssiHistoryGetColumn(0, 2, &mn, &mx) == RSSI_HISTORY_COLUMN_DATA && NEAR(mn, -120) && NEAR(mx, -120));
	assert(rssiHistoryGetColumn(0, 3, &mn, &mx) == RSSI_HISTORY_COLUMN_EMPTY);

	// scale 1 (5 samples / column): the column in progress is shown as the newest one
	assert(rssiHistorySamplesPerColumn(1) == 5);
	assert(rssiHistoryColumnCount(1) == 1);
	assert(rssiHistoryGetColumn(1, 0, &mn, &mx) == RSSI_HISTORY_COLUMN_DATA && NEAR(mn, -120) && NEAR(mx, -80));
	rssiHistoryAddSample(-130);
	rssiHistoryAddSample(-90); // column complete: min -130, max -80
	assert(rssiHistoryColumnCount(1) == 1);
	assert(rssiHistoryGetColumn(1, 0, &mn, &mx) == RSSI_HISTORY_COLUMN_DATA && NEAR(mn, -130) && NEAR(mx, -80));
	rssiHistoryAddSample(-60);
	assert(rssiHistoryColumnCount(1) == 2);
	assert(rssiHistoryGetColumn(1, 0, &mn, &mx) == RSSI_HISTORY_COLUMN_DATA && NEAR(mn, -60) && NEAR(mx, -60));
	assert(rssiHistoryGetColumn(1, 1, &mn, &mx) == RSSI_HISTORY_COLUMN_DATA && NEAR(mn, -130) && NEAR(mx, -80));

	// gap: the partial column is closed first, then one gap marker, not two
	rssiHistoryAddGap();
	rssiHistoryAddGap();
	assert(rssiHistoryColumnCount(1) == 3);
	assert(rssiHistoryGetColumn(1, 0, &mn, &mx) == RSSI_HISTORY_COLUMN_GAP);
	assert(rssiHistoryGetColumn(1, 1, &mn, &mx) == RSSI_HISTORY_COLUMN_DATA && NEAR(mn, -60) && NEAR(mx, -60));
	assert(rssiHistoryGetColumn(0, 0, &mn, &mx) == RSSI_HISTORY_COLUMN_GAP);
	assert(rssiHistoryGetColumn(0, 1, &mn, &mx) == RSSI_HISTORY_COLUMN_DATA && NEAR(mn, -60));
	rssiHistoryAddSample(-110);
	assert(rssiHistoryGetColumn(0, 0, &mn, &mx) == RSSI_HISTORY_COLUMN_DATA && NEAR(mn, -110));
	assert(rssiHistoryGetColumn(0, 1, &mn, &mx) == RSSI_HISTORY_COLUMN_GAP);

	// clamping of out of range values
	rssiHistoryAddSample(-500);
	assert(rssiHistoryGetColumn(0, 0, &mn, &mx) == RSSI_HISTORY_COLUMN_DATA && NEAR(mn, -142));
	rssiHistoryAddSample(400);
	assert(rssiHistoryGetColumn(0, 0, &mn, &mx) == RSSI_HISTORY_COLUMN_DATA && NEAR(mx, -18));

	// ring wrap: only the newest RSSI_HISTORY_COLUMNS columns are kept, in order
	rssiHistoryClear();
	for (int i = 0; i < (RSSI_HISTORY_COLUMNS * 3 + 7); i++)
	{
		rssiHistoryAddSample(-140 + (i % 100));
	}
	assert(rssiHistoryColumnCount(0) == RSSI_HISTORY_COLUMNS);
	for (int age = 0; age < RSSI_HISTORY_COLUMNS; age++)
	{
		int i = (RSSI_HISTORY_COLUMNS * 3 + 7) - 1 - age;

		assert(rssiHistoryGetColumn(0, age, &mn, &mx) == RSSI_HISTORY_COLUMN_DATA);
		assert(NEAR(mn, (-140 + (i % 100))) && mx == mn);
	}
	assert(rssiHistoryGetColumn(0, RSSI_HISTORY_COLUMNS, &mn, &mx) == RSSI_HISTORY_COLUMN_EMPTY);
	// with an in-progress column the count is still capped at the ring size
	assert(rssiHistoryColumnCount(3) == ((RSSI_HISTORY_COLUMNS * 3 + 7) / 150) + 1);

	// coarse scale min / max over a whole column
	rssiHistoryClear();
	for (int i = 0; i < 150; i++)
	{
		rssiHistoryAddSample((i == 77) ? -50 : -120);
	}
	assert(rssiHistoryColumnCount(3) == 1);
	assert(rssiHistoryGetColumn(3, 0, &mn, &mx) == RSSI_HISTORY_COLUMN_DATA && NEAR(mn, -120) && NEAR(mx, -50));

	// span labels (200 ms samples)
	checkSpan(0, 150, "30s");
	checkSpan(1, 150, "2m30");
	checkSpan(2, 150, "15m");
	checkSpan(3, 150, "1h15");
	checkSpan(3, 120, "1h");
	checkSpan(0, 30, "6s");
	checkSpan(2, 30, "3m");

	puts("rssi history: all passed");
	return 0;
}
