/*
 * Fork: see uiFormat.h
 */
#include <stdio.h>
#include "user_interface/uiFormat.h"
#include "user_interface/uiGlobals.h"
#include "utils.h"

#define AFTER_CODEC __attribute__((section(".upper_text"))) // where flash is free, see the linker script

AFTER_CODEC void uiFormatAge(char *buf, size_t size, uint32_t secs)
{
	bool m = (secs >= 60U), h = (secs >= 3600U), d = (secs >= 86400U);

	snprintf(buf, size, "%u%c", (unsigned)(secs / (d ? 86400U : (h ? 3600U : (m ? 60U : 1U)))), (d ? 'd' : (h ? 'h' : (m ? 'm' : 's'))));
}

AFTER_CODEC void uiFormatDuration(char *buf, size_t size, uint32_t secs)
{
	unsigned h = (unsigned)SAFE_MIN((secs / 3600U), 99U), m = (unsigned)((secs / 60U) % 60U), s = (unsigned)(secs % 60U);

	if (secs >= 3600U)
	{
		snprintf(buf, size, "%u:%02u:%02u", h, m, s);
	}
	else if (secs >= 60U)
	{
		snprintf(buf, size, "%u:%02u", m, s);
	}
	else
	{
		snprintf(buf, size, "%us", s);
	}
}

AFTER_CODEC void uiFormatFrequency(char *buf, size_t size, uint32_t freq)
{
	uint32_t f = (freq / 10U); // 100 Hz
	bool fine = ((f % 10U) != 0U);

	snprintf(buf, size, "%u.%0*u", (unsigned)(f / 10000U), (fine ? 4 : 3), (unsigned)((f % 10000U) / (fine ? 1U : 10U)));
}

AFTER_CODEC int uiSUnits(int dBm)
{
	return CLAMP(((dBm - SMETER_S0) / 4), 0, 9);
}

AFTER_CODEC void uiFormatSUnits(char *buf, size_t size, int dBm)
{
	int over = (((dBm - SMETER_S9) / 10) * 10);

	snprintf(buf, size, ((over > 0) ? "S%d+%d" : "S%d"), uiSUnits(dBm), over);
}
