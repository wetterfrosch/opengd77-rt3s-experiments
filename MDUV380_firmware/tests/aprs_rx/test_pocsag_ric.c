/*
 * Host test for the POCSAG RIC list and filter logic (pocsagRic.c).
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "functions/pocsagRic.h"

static int failures = 0;
static int checks = 0;

#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("  FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void)
{
	pocsagRicRecord_t list[POCSAG_RIC_SLOTS];
	pocsagRicRecord_t r;
	char name[POCSAG_RIC_NAME_LEN + 1];

	printf("erased flash is an empty list (default: all pages)\n");
	memset(list, 0xFF, sizeof(list));
	CHECK(pocsagRicCount(list) == 0, "count %d", pocsagRicCount(list));
	CHECK(pocsagRicMatch(list, 0x1FFFFFUL) == -1, "match in erased flash");
	CHECK(pocsagRicFindFree(list) == 0, "first free slot");
	memset(list, 0, sizeof(list));
	CHECK(pocsagRicCount(list) == 0, "zeroed flash is empty too");

	printf("records\n");
	pocsagRicRecordMake(&r, 1234567U, "Feuer");
	CHECK(pocsagRicRecordValid(&r), "valid");
	pocsagRicName(&r, name);
	CHECK(strcmp(name, "Feuer") == 0, "name '%s'", name);
	pocsagRicRecordMake(&r, 5U, "ABCDEFGHIJ");
	pocsagRicName(&r, name);
	CHECK(strcmp(name, "ABCDEFG") == 0, "name cut to 7 chars: '%s'", name);
	pocsagRicRecordMake(&r, 9999999U, "x");
	CHECK(r.ric == POCSAG_RIC_MAX, "ric clamped to 21 bit");
	pocsagRicRecordMake(&r, 7U, "a\tb");
	pocsagRicName(&r, name);
	CHECK(strcmp(name, "a.b") == 0, "control char replaced: '%s'", name);

	pocsagRicRecordMake(&r, 10U, "ok");
	r.magic = 0U;
	CHECK(!pocsagRicRecordValid(&r), "no magic");
	pocsagRicRecordMake(&r, 10U, "ok");
	r.ric = POCSAG_RIC_MAX + 1U;
	CHECK(!pocsagRicRecordValid(&r), "ric out of range");
	pocsagRicRecordMake(&r, 10U, "ok");
	r.name[3] = 0x07;
	CHECK(!pocsagRicRecordValid(&r), "unprintable name");

	printf("list\n");
	memset(list, 0xFF, sizeof(list));
	pocsagRicRecordMake(&list[1], 1000001U, "Alpha");
	pocsagRicRecordMake(&list[4], 2000000U, "Beta");
	CHECK(pocsagRicCount(list) == 2, "count %d", pocsagRicCount(list));
	CHECK(pocsagRicMatch(list, 1000001U) == 1, "match slot 1");
	CHECK(pocsagRicMatch(list, 2000000U) == 4, "match slot 4");
	CHECK(pocsagRicMatch(list, 1000002U) == -1, "no match");
	CHECK(pocsagRicFindFree(list) == 0, "free slot %d", pocsagRicFindFree(list));
	for (int i = 0; i < POCSAG_RIC_SLOTS; i++)
	{
		pocsagRicRecordMake(&list[i], (uint32_t)(100 + i), "x");
	}
	CHECK(pocsagRicFindFree(list) == -1, "list full");
	CHECK(pocsagRicCount(list) == POCSAG_RIC_SLOTS, "count full");

	printf("filter\n");
	CHECK(pocsagFilterShows(POCSAG_FILTER_ALL, -1), "all shows foreign pages");
	CHECK(pocsagFilterShows(POCSAG_FILTER_ALL, 3), "all shows own pages");
	CHECK(!pocsagFilterShows(POCSAG_FILTER_MINE, -1), "mine hides foreign pages");
	CHECK(pocsagFilterShows(POCSAG_FILTER_MINE, 0), "mine shows own pages");
	CHECK((int)POCSAG_FILTER_ALL == 0, "all is the zero / default value");
	CHECK(pocsagFilterLogs(0, -1), "no saved RICs: log everything");
	CHECK(!pocsagFilterLogs(2, -1), "saved RICs: foreign pages are not logged");
	CHECK(pocsagFilterLogs(2, 1), "own pages are logged");

	printf("digit entry\n");
	{
		char buf[16] = "";
		uint32_t v = 0;

		CHECK(!pocsagRicEntryValue(buf, &v), "empty");
		CHECK(pocsagRicEntryAppend(buf, sizeof(buf), '1') && pocsagRicEntryAppend(buf, sizeof(buf), '2'), "append");
		CHECK(pocsagRicEntryValue(buf, &v) && (v == 12U), "value 12");
		CHECK(!pocsagRicEntryAppend(buf, sizeof(buf), 'x'), "letter rejected");
		strcpy(buf, "209715");
		CHECK(pocsagRicEntryAppend(buf, sizeof(buf), '1') && pocsagRicEntryValue(buf, &v) && (v == 2097151U), "2097151 accepted");
		strcpy(buf, "209715");
		CHECK(!pocsagRicEntryAppend(buf, sizeof(buf), '2') && (strcmp(buf, "209715") == 0), "2097152 rejected, buffer unchanged");
		strcpy(buf, "999999");
		CHECK(!pocsagRicEntryAppend(buf, sizeof(buf), '9') && (strcmp(buf, "999999") == 0), "9999999 rejected");
		strcpy(buf, "1234567");
		CHECK(!pocsagRicEntryAppend(buf, sizeof(buf), '8'), "more than 7 digits rejected");
		strcpy(buf, "0000012");
		CHECK(pocsagRicEntryValue(buf, &v) && (v == 12U), "leading zeros");
		CHECK(!pocsagRicEntryValue("2097152", &v), "out of range");
		CHECK(!pocsagRicEntryValue("12a", &v), "not a number");
	}

	printf("\n%d checks, %d failures\n", checks, failures);
	return (failures == 0) ? 0 : 1;
}
