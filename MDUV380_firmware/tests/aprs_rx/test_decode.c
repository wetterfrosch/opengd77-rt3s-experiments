// Host test for aprsRxDecode.c: decoded view of a frame
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include "functions/aprsRxDecode.h"

static int fails;

static void addr(uint8_t *p, const char *call, int ssid, int last)
{
	int i = 0;
	for (; i < 6 && call[i]; i++) p[i] = (uint8_t)(call[i] << 1);
	for (; i < 6; i++) p[i] = ' ' << 1;
	p[6] = (uint8_t)(0x60 | (ssid << 1) | last);
}

static void mkFrame(aprsRxFrame_t *f, const char *dst, const char *info, uint32_t len)
{
	memset(f, 0, sizeof(*f));
	addr(f->data, dst, 0, 0);
	addr(&f->data[7], "DL1ABC", 9, 1);
	f->data[14] = 0x03; f->data[15] = 0xF0;
	f->truncated = (len > (APRS_RX_STORED_LEN - 16));
	if (f->truncated) len = (APRS_RX_STORED_LEN - 16);
	memcpy(&f->data[16], info, len);
	f->len = (uint16_t)(16 + len);
}

// 'fields': "LABEL=value;..." in order
static void check(const char *dst, const char *info, const char *type, const char *name, const char *fields, const char *rest)
{
	aprsRxFrame_t f; aprsRxDecoded_t d; char text[APRS_DECODE_TEXT_LEN], got[APRS_DECODE_TEXT_LEN];

	mkFrame(&f, dst, info, strlen(info));
	aprsRxDecode(&f, &d, text, sizeof(text));
	strcpy(got, d.fields);
	for (char *c = got; *c; c++) *c = ((*c == '\t') ? '=' : ((*c == '\n') ? ';' : *c));
	int fit = 1;
	for (const char *c = d.fields; *c; c = strchr(c, '\n') + 1) fit &= ((strchr(c, '\t') - c) <= 4);
	int good = fit && !strcmp(d.type, type) && !strcmp(d.name, name) && !strcmp(got, fields) && !strcmp(d.rest, rest);
	printf("%-4s %-10s %-9s %s | %s\n", good ? "OK" : "FAIL", d.type, d.name, got, d.rest);
	if (!good) { printf("     want %s %s %s | %s\n", type, name, fields, rest); fails++; }
}
#define ME "DL1ABC-9"

int main(void)
{
	// Weather
	check("APRS", "!5231.20N/01324.60E_270/010g015t041r000p002h87b10132Station Berlin", "WEATHER", ME,
		"TEMP=5C;HUM=87%;WIND=270 16km/h;GUST=24km/h;RAIN=0.0mm/h;/24h=0.5mm;PRES=1013.2hPa;", "Station Berlin");
	check("APRS", "@221630z5231.20N/01324.60E_.../...g...t-05P123h00b.....L456s004wRSW", "WEATHER", ME,
		"TEMP=-21C;HUM=100%;DAY=31.2mm;SNOW=10cm;SUN=456W/m2;TIME=22. 16:30 UTC;", "wRSW");
	check("APRS", "!5231.20N/01324.60E_000/000g000t032X9.5V", "WEATHER", ME, "TEMP=0C;WIND=0km/h;GUST=0km/h;", "X9.5V");
	check("APRS", "=/5L!!<*e7_7P[g015t041", "WEATHER", ME, "TEMP=5C;WIND=088 58km/h;GUST=24km/h;", "");
	check("APRS", "_12221630c220s004g005t077r000p000P000h50b09900#123wRSW", "WEATHER", ME,
		"TIME=22.12. 16:30;TEMP=25C;HUM=50%;WIND=220 6km/h;GUST=8km/h;RAIN=0.0mm/h;/24h=0.0mm;DAY=0.0mm;PRES=990.0hPa;", "#123wRSW");

	// Positions
	check("APRS", "!5231.20N/01324.60E>084/028/A=000200QRV 145.500", "POSITION", ME, "SPD=52km/h;CRS=084;ALT=61m;", "QRV 145.500");
	check("APRS", "!5231.20N/01324.60E>/A=-00100", "POSITION", ME, "ALT=-30m;", "");
	check("APRS", "!5231.20N/01324.60E#PHG5132 digi", "POSITION", ME, "PWR=25W;GAIN=3dB;HGT=6m;DIR=090;", "digi");
	check("APRS", "!5231.20N/01324.60E#PHG7300W2,DEn-N", "POSITION", ME, "PWR=49W;GAIN=0dB;HGT=24m;DIR=omni;", "W2,DEn-N");
	check("APRS", "/163045h5231.20N/01324.60E-RNG0050 hi", "POSITION", ME, "RNG=80km;TIME=16:30:45 UTC;", "hi");
	check("APRS", "/12:45xx5231.20N/01324.60E-", "POSITION", ME, "TIME=12:45xx;", "");
	check("APRS", "=/5L!!<*e7>7P[ Hi", "POSITION", ME, "SPD=67km/h;CRS=088;", "Hi");
	check("APRS", "=/5L!!<*e7OS]Q", "POSITION", ME, "ALT=3049m;", ""); // spec: 10004 ft
	check("APRS", "=/5L!!<*e7>{?!", "POSITION", ME, "RNG=32km;", ""); // spec: 20 miles
	check("APRS", "!5231.20N/01324.60E>|ss11223344|!Hey! /BRG", "POSITION", ME, "SEQ=7544;A1=1472;A2=1564;A3=1656;A4=1748;", "!Hey! /BRG");
	check("APRS", "!5231.20N/01324.60E&DFS2360 left alone", "POSITION", ME, "", "DFS2360 left alone");

	// Objects / items
	check("APRS", ";DB0XYZ   *111111z5231.20N/01324.60Er145.650MHz T088 -060 Repeater Berlin", "OBJECT", "DB0XYZ",
		"FREQ=145.650MHz;TONE=88.5;SHFT=-0.6MHz;FROM=DL1ABC-9;", "Repeater Berlin");
	check("APRS", ";DB0ABC   *221630z5231.20N/01324.60Er439.27 MHz 1750 -760 R25k xyz", "OBJECT", "DB0ABC",
		"FREQ=439.27MHz;TONE=1750;SHFT=-7.6MHz;RNG=25km;FROM=DL1ABC-9;TIME=22. 16:30 UTC;", "xyz");
	check("APRS", ")AID #2_5231.20N/01324.60EA gone", "ITEM", "AID #2", "STAT=deleted;FROM=DL1ABC-9;", "gone");

	// Mic-E: 52 31.20N 013 24.60E, 28 kn, 84 deg. Status bits = first 3 characters
	check("URSQ20", "`)4X\x1E" "l" "p>/`\"4T}QRV 145.500_%", "MIC-E", ME, "STAT=Off duty;ALT=61m;SPD=52km/h;CRS=084;RIG=Yaesu FTM-400DR;", "QRV 145.500");

	// Messages
	check("APRS", ":DL0XYZ-7 :Hallo{12", "MESSAGE", ME, "TO=DL0XYZ-7;NR=12;", "Hallo");
	check("APRS", ":DL0XYZ-7 :reply{MM}AA", "MESSAGE", ME, "TO=DL0XYZ-7;NR=MM}AA;", "reply");
	check("APRS", ":DL0XYZ-7 :ack12", "ACK", ME, "TO=DL0XYZ-7;NR=12;", "");
	check("APRS", ":BLN1     :Net 20:00", "BULLETIN", ME, "TO=BLN1;", "Net 20:00");

	// Others
	check("APRS", ">Net tonight", "STATUS", ME, "", "Net tonight");
	check("APRS", ">221630zNet tonight\r\n", "STATUS", ME, "TIME=22. 16:30 UTC;", "Net tonight");
	check("APRS", "T#005,199,000,255,073,123,01101001 box", "TELEMETRY", ME, "SEQ=005;A1=199;A2=000;A3=255;A4=073;A5=123;BITS=01101001;", "box");
	check("APRS", "T#MIC,1.5,22", "TELEMETRY", ME, "SEQ=MIC;A1=1.5;A2=22;", "");
	check("APRS", "}DL2XYZ-5>APRS,TCPIP,DL1ABC-9*:!5231.20N/01324.60E>Test", "POSITION", "DL2XYZ-5", "VIA=DL1ABC-9;", "Test");
	check("APRS", "}NOHEADER", "THIRD PARTY", ME, "", "}NOHEADER");
	check("APRS", "$GPRMC,163045,A,5231.200,N,01324.600,E,28.0,084.4,221226,,*1B hi", "GPS", ME, "TIME=16:30:45 UTC;SPD=52km/h;CRS=084;", "hi");
	check("APRS", "$GPGGA,163045,5231.200,N,01324.600,E,1,08,0.9,61.4,M,,,,*47", "GPS", ME, "TIME=16:30:45 UTC;ALT=61m;", "");
	check("APRS", "$ULTW0031003702CE", "UNKNOWN", ME, "", "$ULTW0031003702CE");
	check("APRS", "?APRS?", "QUERY", ME, "", "?APRS?");
	check("APRS", "{Q1qwerty", "USER DATA", ME, "", "{Q1qwerty");
	check("APRS", "just text", "UNKNOWN", ME, "", "just text");
	check("APRS", "", "UNKNOWN", ME, "", "");

	aprsRxFrame_t f; aprsRxDecoded_t d; char text[APRS_DECODE_TEXT_LEN];

	// !DAO! adds to the position, away from the equator / Greenwich
	const char *dao = "!5231.20S/01324.60W>x!W59!y";
	mkFrame(&f, "APRS", dao, strlen(dao)); aprsRxDecode(&f, &d, text, sizeof(text));
	int good = (fabs(d.lat + (52.0 + (31.205 / 60.0))) < 1e-6) && (fabs(d.lon + (13.0 + (24.609 / 60.0))) < 1e-6) && !strcmp(d.rest, "xy");
	printf("%-4s DAO %.6f %.6f\n", good ? "OK" : "FAIL", d.lat, d.lon); fails += !good;

	// Mic-E emergency, position
	const char *em = "`)4X\x1E" "l" "p>/";
	mkFrame(&f, "523Q20", em, 9); aprsRxDecode(&f, &d, text, sizeof(text));
	good = d.emergency && !strncmp(d.fields, "STAT\tEMERGENCY\n", 15) && (fabs(d.lat - 52.52) < 1e-4) && (fabs(d.lon - 13.41) < 1e-4);
	printf("%-4s Mic-E emergency %s\n", good ? "OK" : "FAIL", d.type); fails += !good;

	// Longest frame, cut off by the receiver: nothing lost before the mark
	char big[260]; memset(big, 'x', sizeof(big)); big[0] = '>';
	mkFrame(&f, "APRS", big, 250); aprsRxDecode(&f, &d, text, sizeof(text));
	good = (strlen(d.rest) == (APRS_RX_STORED_LEN - 16 - 1 + 3)) && !strcmp(&d.rest[strlen(d.rest) - 3], "...");
	printf("%-4s truncated frame, rest %u chars\n", good ? "OK" : "FAIL", (unsigned)strlen(d.rest)); fails += !good;

	// Damaged / random payloads: no overrun (run with -fsanitize=address too), only printable text
	static const char *seeds[] = { "!5231.20N/01324.60E_270/010g015t041r000p002h87b10132|ss112233445566|/A=000200", "`)4X\x1E" "lp>/`\"4T}QRV_%",
		";DB0XYZ   *111111z5231.20N/01324.60Er145.650MHz T088 -060 R25k", "T#005,199,000,255,073,123,01101001", "$GPRMC,163045,A,5231.200,N,01324.600,E,28.0,084.4,221226,,*1B",
		":DL0XYZ-7 :reply{MM}AA", "}DL2XYZ-5>APRS,TCPIP*:=/5L!!<*e7>7P[", "_12221630c220s004g005t077", ">221630zNet", ")AID #2!5231.20N/01324.60EA" };
	srand(1); good = 1;
	for (uint32_t k = 0; (k < 2000000) && good; k++)
	{
		char b[200]; const char *s = seeds[k % 10]; uint32_t n = strlen(s);
		memcpy(b, s, n);
		if (rand() % 3 == 0) n = rand() % (n + 1);
		for (int m = rand() % 5; (m > 0) && n; m--) b[rand() % n] = (char)((rand() % 4) ? (32 + rand() % 95) : rand());
		if (rand() % 4 == 0) while (n < 184) b[n++] = (char)(32 + rand() % 95);
		mkFrame(&f, ((k & 1) ? "URSQ20" : "523Q20"), b, n);
		char guard[APRS_DECODE_TEXT_LEN + 8]; memset(guard, 0x55, sizeof(guard));
		aprsRxDecode(&f, &d, guard, APRS_DECODE_TEXT_LEN);
		for (int i = 0; i < 8; i++) good &= (guard[APRS_DECODE_TEXT_LEN + i] == 0x55);
		for (const char *c = d.rest; *c; c++) good &= ((*c >= 0x20) && (*c <= 0x7E));
		uint32_t fl = strlen(d.fields); good &= (fl == 0) || (d.fields[fl - 1] == '\n');
		if (!good) printf("broken by: %.*s\n", (int)n, b);
	}
	printf("%-4s random payloads\n", good ? "OK" : "FAIL"); fails += !good;

	printf(fails ? "FAILED: %d\n" : "ALL PASSED\n", fails);
	return fails;
}
