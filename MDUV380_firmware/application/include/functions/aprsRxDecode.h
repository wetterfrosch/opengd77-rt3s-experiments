/*
 * Fork: APRS receive - decoded view of a frame: the payload as "label value"
 * lines in metric units, and whatever was not recognised as it was received.
 *
 * Use of this source code or binary releases for commercial purposes is
 * strictly forbidden (see license.txt).
 */
#ifndef _OPENGD77_APRS_RX_DECODE_H_
#define _OPENGD77_APRS_RX_DECODE_H_

#include "functions/aprsRx.h"

#define APRS_DECODE_TEXT_LEN   460U // fields (< 270) + rest (<= APRS_RX_STORED_LEN - 16 + "...") + NULs
#define APRS_DECODE_FIELD_SEP  '\t' // between label and value; every field ends with '\n'. Labels: 4 characters at most

typedef struct
{
	char        name[APRS_RX_CALL_LEN]; // station, or object / item name
	const char *type;                   // "WEATHER", "MIC-E", ...
	bool        emergency;              // Mic-E emergency
	bool        hasPos;
	double      lat;
	double      lon;
	const char *fields;                 // in the text buffer: "LABEL\tvalue\n" ...
	const char *rest;                   // in the text buffer: comment and everything not decoded, printable
} aprsRxDecoded_t;

// 'text' (APRS_DECODE_TEXT_LEN) holds the strings the result points to.
// Always gives a result: an unknown or damaged payload is all in 'rest'.
void aprsRxDecode(const aprsRxFrame_t *frame, aprsRxDecoded_t *d, char *text, uint32_t textSize);

#endif
