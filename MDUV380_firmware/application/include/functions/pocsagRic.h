/*
 * Fork: POCSAG RIC list (own pager addresses) and filter mode.
 *
 * Hardware independent (also compiled on the host for the offline tests). The records
 * are kept in the SPI flash by functions/fieldData.c. The default is "all": every page
 * that is received is shown. "Mine only" shows pages for the saved RICs only.
 *
 * Use of this source code or binary releases for commercial purposes is
 * strictly forbidden (see license.txt).
 */
#ifndef _OPENGD77_POCSAG_RIC_H_
#define _OPENGD77_POCSAG_RIC_H_

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define POCSAG_RIC_SLOTS      8
#define POCSAG_RIC_NAME_LEN   7
#define POCSAG_RIC_MAX        2097151UL   // 21 bit address
#define POCSAG_RIC_MAGIC      0x31434952UL // "RIC1"
#define POCSAG_RIC_DIGITS     7U          // 2097151 has 7 digits

typedef enum
{
	POCSAG_FILTER_ALL = 0,   // default: show every page
	POCSAG_FILTER_MINE       // show only pages for the saved RICs
} pocsagFilterMode_t;

typedef struct
{
	uint32_t magic;
	uint32_t ric;
	char     name[POCSAG_RIC_NAME_LEN]; // NUL padded, not terminated when 7 chars long
	uint8_t  flags;
} pocsagRicRecord_t;

// A flash slot is only used with the magic, an address in range and a printable name
bool pocsagRicRecordValid(const pocsagRicRecord_t *record);
void pocsagRicRecordMake(pocsagRicRecord_t *record, uint32_t ric, const char *name);
// buf: POCSAG_RIC_NAME_LEN + 1
void pocsagRicName(const pocsagRicRecord_t *record, char *buf);

// Slot of 'ric' in 'list' (POCSAG_RIC_SLOTS records), -1: not in the list
int pocsagRicMatch(const pocsagRicRecord_t *list, uint32_t ric);
int pocsagRicCount(const pocsagRicRecord_t *list);
// First free slot, -1: all used
int pocsagRicFindFree(const pocsagRicRecord_t *list);

// Pages shown in the list / written to the event log
bool pocsagFilterShows(pocsagFilterMode_t mode, int matchSlot);
bool pocsagFilterLogs(int savedCount, int matchSlot);

// Digit entry: appends a digit while the value stays in range (false: rejected)
bool pocsagRicEntryAppend(char *buf, size_t size, char digit);
// false: empty or out of range
bool pocsagRicEntryValue(const char *buf, uint32_t *ric);

#endif
