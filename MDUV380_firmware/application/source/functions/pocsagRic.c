/*
 * Fork: POCSAG RIC list, see functions/pocsagRic.h.
 *
 * Use of this source code or binary releases for commercial purposes is
 * strictly forbidden (see license.txt).
 */
#include <string.h>
#include "functions/pocsagRic.h"

bool pocsagRicRecordValid(const pocsagRicRecord_t *record)
{
	if ((record->magic != POCSAG_RIC_MAGIC) || (record->ric > POCSAG_RIC_MAX))
	{
		return false;
	}

	for (int i = 0; i < POCSAG_RIC_NAME_LEN; i++)
	{
		char c = record->name[i];

		if ((c != 0) && ((c < ' ') || (c > '~')))
		{
			return false;
		}
	}
	return true;
}

void pocsagRicRecordMake(pocsagRicRecord_t *record, uint32_t ric, const char *name)
{
	memset(record, 0, sizeof(*record));
	record->magic = POCSAG_RIC_MAGIC;
	record->ric = (ric > POCSAG_RIC_MAX) ? POCSAG_RIC_MAX : ric;
	if (name != NULL)
	{
		for (int i = 0; (i < POCSAG_RIC_NAME_LEN) && (name[i] != 0); i++)
		{
			char c = name[i];

			record->name[i] = ((c >= ' ') && (c <= '~')) ? c : '.';
		}
	}
}

void pocsagRicName(const pocsagRicRecord_t *record, char *buf)
{
	memcpy(buf, record->name, POCSAG_RIC_NAME_LEN);
	buf[POCSAG_RIC_NAME_LEN] = 0;
}

int pocsagRicMatch(const pocsagRicRecord_t *list, uint32_t ric)
{
	for (int i = 0; i < POCSAG_RIC_SLOTS; i++)
	{
		if (pocsagRicRecordValid(&list[i]) && (list[i].ric == ric))
		{
			return i;
		}
	}
	return -1;
}

int pocsagRicCount(const pocsagRicRecord_t *list)
{
	int n = 0;

	for (int i = 0; i < POCSAG_RIC_SLOTS; i++)
	{
		if (pocsagRicRecordValid(&list[i]))
		{
			n++;
		}
	}
	return n;
}

int pocsagRicFindFree(const pocsagRicRecord_t *list)
{
	for (int i = 0; i < POCSAG_RIC_SLOTS; i++)
	{
		if (pocsagRicRecordValid(&list[i]) == false)
		{
			return i;
		}
	}
	return -1;
}

bool pocsagFilterShows(pocsagFilterMode_t mode, int matchSlot)
{
	return ((mode != POCSAG_FILTER_MINE) || (matchSlot >= 0));
}

// Own pages are always logged. Without saved RICs nothing is "own", so everything shown is logged
// (as before the filter existed); with saved RICs the event log is not flooded by other pagers.
bool pocsagFilterLogs(int savedCount, int matchSlot)
{
	return ((matchSlot >= 0) || (savedCount == 0));
}

bool pocsagRicEntryValue(const char *buf, uint32_t *ric)
{
	uint32_t v = 0U;

	if (buf[0] == 0)
	{
		return false;
	}
	for (const char *p = buf; *p; p++)
	{
		if ((*p < '0') || (*p > '9'))
		{
			return false;
		}
		v = (v * 10U) + (uint32_t)(*p - '0');
		if (v > POCSAG_RIC_MAX)
		{
			return false;
		}
	}
	*ric = v;
	return true;
}

bool pocsagRicEntryAppend(char *buf, size_t size, char digit)
{
	size_t len = strlen(buf);
	uint32_t v;

	if ((digit < '0') || (digit > '9') || ((len + 1U) >= size) || (len >= POCSAG_RIC_DIGITS))
	{
		return false;
	}
	buf[len] = digit;
	buf[len + 1U] = 0;
	if (pocsagRicEntryValue(buf, &v) == false)
	{
		buf[len] = 0; // above 2097151
		return false;
	}
	return true;
}
