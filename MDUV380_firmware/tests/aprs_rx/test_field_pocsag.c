/*
 * Host test for the POCSAG RIC / filter records in the SPI flash (fieldData.c).
 * The flash is RAM here; SPI_Flash_write() behaves like the real one: it can only clear bits
 * (NOR flash) and the sector is read-modify-write, so records outside the written range survive.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include "functions/fieldData.h"

#define FLASH_SIZE (16U * 1024U * 1024U)
static uint8_t *flash;

bool SPI_Flash_read(uint32_t addr, uint8_t *buf, int size)
{
	memcpy(buf, &flash[addr], (size_t)size);
	return true;
}

bool SPI_Flash_write(uint32_t addr, uint8_t *data, int size)
{
	uint32_t sector = (addr & ~0xFFFU);
	uint8_t *copy = malloc(4096);

	// read-modify-write of the sector, then "erase + program": a new byte value replaces the old one
	memcpy(copy, &flash[sector], 4096);
	memcpy(&copy[addr - sector], data, (size_t)size);
	memcpy(&flash[sector], copy, 4096);
	free(copy);
	return true;
}

// only used by the coverage survey, which is not tested here
bool SPI_Flash_writePage(uint32_t address, uint8_t *dataBuf)
{
	memcpy(&flash[address], dataBuf, 256);
	return true;
}

bool SPI_Flash_eraseSector(uint32_t address)
{
	memset(&flash[address & ~0xFFFU], 0xFF, 4096);
	return true;
}

static int failures = 0, checks = 0;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("  FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void)
{
	pocsagRicRecord_t list[POCSAG_RIC_SLOTS], rec;
	fieldWaypoint_t wp;
	paceSlot_t pace = { 3, 17 };
	int existing = -1;
	char name[POCSAG_RIC_NAME_LEN + 1];

	flash = malloc(FLASH_SIZE);

	printf("erased flash: default is ALL, no RICs\n");
	memset(flash, 0xFF, FLASH_SIZE);
	CHECK(fieldPocsagFilterGet() == POCSAG_FILTER_ALL, "default filter");
	fieldPocsagRicLoad(list);
	CHECK(pocsagRicCount(list) == 0, "no RICs");

	printf("old GPS log bytes in the sector (not erased by this firmware) are not RICs\n");
	for (uint32_t i = 0; i < 4096; i++)
	{
		flash[FIELD_DATA_FLASH_ADDRESS + i] = (uint8_t)(i * 7U + 3U);
	}
	fieldPocsagRicLoad(list);
	CHECK(pocsagRicCount(list) == 0, "garbage count %d", pocsagRicCount(list));
	CHECK(fieldPocsagFilterGet() == POCSAG_FILTER_ALL, "garbage: default filter");
	memset(flash, 0xFF, FLASH_SIZE);

	printf("neighbours in sector 0 survive\n");
	fieldPaceSet(1, &pace);
	CHECK(fieldWaypointAdd(52.5, 13.4, "BERLIN", FIELD_WAYPOINT_FLAG_KEYPAD) == 0, "waypoint add");

	CHECK(fieldPocsagRicAdd(1234567, "Feuer", &existing) == 0, "first RIC in slot 0");
	CHECK(fieldPocsagRicAdd(2097151, NULL, &existing) == 1, "second RIC in slot 1");
	CHECK(fieldPocsagRicAdd(1234567, "Doppelt", &existing) == -2 && existing == 0, "duplicate rejected, slot %d", existing);
	fieldPocsagRicLoad(list);
	CHECK(pocsagRicCount(list) == 2, "count");
	CHECK(pocsagRicMatch(list, 1234567) == 0 && pocsagRicMatch(list, 2097151) == 1, "match");
	pocsagRicName(&list[0], name);
	CHECK(strcmp(name, "Feuer") == 0, "name '%s'", name);

	CHECK(fieldPaceGet(1, &pace) && pace.zoneNumber == 3 && pace.channelNumber == 17, "PACE slot kept");
	CHECK(fieldWaypointGet(0, &wp), "waypoint kept");
	CHECK(fieldSkedGet(0, &(fieldSked_t){0}) == false, "no sked appeared");

	printf("filter mode\n");
	fieldPocsagFilterSet(POCSAG_FILTER_MINE);
	CHECK(fieldPocsagFilterGet() == POCSAG_FILTER_MINE, "mine");
	CHECK(fieldPocsagRicGet(0, &rec), "RIC kept after the filter write");
	CHECK(fieldPaceGet(1, &pace) && fieldWaypointGet(0, &wp), "neighbours kept after the filter write");
	fieldPocsagFilterSet(POCSAG_FILTER_ALL);
	CHECK(fieldPocsagFilterGet() == POCSAG_FILTER_ALL, "back to all");

	printf("rename, delete, full list\n");
	pocsagRicRecordMake(&rec, 1234567, "WEHR");
	fieldPocsagRicSet(0, &rec);
	fieldPocsagRicGet(0, &rec);
	pocsagRicName(&rec, name);
	CHECK(strcmp(name, "WEHR") == 0 && rec.ric == 1234567, "renamed '%s'", name);
	fieldPocsagRicSet(1, NULL);
	CHECK(!fieldPocsagRicGet(1, &rec), "deleted");
	CHECK(fieldPocsagRicAdd(42, "X", &existing) == 1, "freed slot is reused");
	for (int i = 0; i < POCSAG_RIC_SLOTS; i++)
	{
		fieldPocsagRicAdd((uint32_t)(5000 + i), NULL, &existing);
	}
	CHECK(fieldPocsagRicAdd(9999, NULL, &existing) == -1, "list full");
	CHECK(fieldPocsagRicGet(-1, &rec) == false && fieldPocsagRicGet(POCSAG_RIC_SLOTS, &rec) == false, "slot range");

	printf("\n%d checks, %d failures\n", checks, failures);
	free(flash);
	return failures ? 1 : 0;
}
