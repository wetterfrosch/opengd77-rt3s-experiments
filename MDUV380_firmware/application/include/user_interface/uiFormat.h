/*
 * Fork: texts that several screens show, so that they look the same everywhere
 */
#ifndef _OPENGD77_UIFORMAT_H_
#define _OPENGD77_UIFORMAT_H_

#include <stdint.h>
#include <stddef.h>

void uiFormatAge(char *buf, size_t size, uint32_t secs);           // "45s", "3m", "2h", "4d"
void uiFormatDuration(char *buf, size_t size, uint32_t secs);      // "45s", "3:12", "1:02:03"
void uiFormatFrequency(char *buf, size_t size, uint32_t freq);     // 10 Hz units: "145.600", "145.6125"
int  uiSUnits(int dBm);                                            // 0 .. 9, the scale of the S-meter
void uiFormatSUnits(char *buf, size_t size, int dBm);              // "S7", "S9+20"

#endif
