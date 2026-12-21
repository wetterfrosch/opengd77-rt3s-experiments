// Host tests for the APRS digipeater core (aprsDigi.c): path rewrite, duplicate filter, rate limit.
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include "functions/aprsDigi.h"

static int fails;
static int checks;

#define CHECK(cond, ...) do { checks++; if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// --- TNC2 text <-> AX.25 -----------------------------------------------------------------

static void addr(uint8_t *p, const char *call, int ssid, bool h, bool last)
{
	int i = 0;
	for (; i < 6 && call[i]; i++) p[i] = (uint8_t)(call[i] << 1);
	for (; i < 6; i++) p[i] = (uint8_t)(' ' << 1);
	p[6] = (uint8_t)(0x60 | ((ssid & 15) << 1) | (h ? 0x80 : 0) | (last ? 1 : 0));
}

// "SRC-1>DST,HOP1,HOP2*:info"
static uint16_t fromText(const char *text, uint8_t *f)
{
	char buf[512];
	char *fields[12];
	int n = 0;
	uint16_t len = 0;

	snprintf(buf, sizeof(buf), "%s", text);
	char *colon = strchr(buf, ':');
	*colon = 0;
	const char *info = colon + 1;

	char *gt = strchr(buf, '>');
	*gt = 0;
	fields[n++] = gt + 1;  // destination first in AX.25 order, handled below
	char *src = buf;

	char *p = strtok(gt + 1, ",");
	n = 0;
	while (p) { fields[n++] = p; p = strtok(NULL, ","); }

	// order: dst, src, path...
	const char *order[12];
	int no = 0;
	order[no++] = fields[0];
	order[no++] = src;
	for (int i = 1; i < n; i++) order[no++] = fields[i];

	for (int i = 0; i < no; i++)
	{
		char call[16];
		int ssid = 0;
		bool h = false;

		snprintf(call, sizeof(call), "%s", order[i]);
		size_t l = strlen(call);
		if (l && call[l - 1] == '*') { h = true; call[--l] = 0; }
		char *dash = strchr(call, '-');
		if (dash) { ssid = atoi(dash + 1); *dash = 0; }
		addr(&f[len], call, ssid, h, (i == no - 1));
		len += 7;
	}
	f[len++] = 0x03;
	f[len++] = 0xF0;
	memcpy(&f[len], info, strlen(info));
	len += (uint16_t)strlen(info);
	return len;
}

static void addrText(const uint8_t *a, bool showH, char *out)
{
	int n = 0;
	for (int i = 0; i < 6; i++) { char c = (char)(a[i] >> 1); if (c == ' ') break; out[n++] = c; }
	out[n] = 0;
	int ssid = (a[6] >> 1) & 15;
	if (ssid) n += sprintf(out + n, "-%d", ssid);
	if (showH && (a[6] & 0x80)) { out[n++] = '*'; out[n] = 0; }
}

static void toText(const uint8_t *f, uint16_t len, char *out)
{
	char a[16];
	int nAddr = 0;
	while (1) { nAddr++; if (f[(nAddr - 1) * 7 + 6] & 1) break; if (nAddr > 10) { strcpy(out, "BADADDR"); return; } }
	addrText(&f[7], false, a);
	strcpy(out, a);
	strcat(out, ">");
	addrText(&f[0], false, a);
	strcat(out, a);
	for (int i = 2; i < nAddr; i++)
	{
		addrText(&f[i * 7], true, a);
		strcat(out, ",");
		strcat(out, a);
	}
	strcat(out, ":");
	size_t o = strlen(out);
	int hdr = nAddr * 7;
	if (f[hdr] != 0x03 || f[hdr + 1] != 0xF0) { strcpy(out, "BADCTRL"); return; }
	memcpy(out + o, &f[hdr + 2], len - hdr - 2);
	out[o + len - hdr - 2] = 0;
}

static aprsDigiSettings_t cfg(uint8_t mode)
{
	aprsDigiSettings_t s;
	aprsDigiSettingsDefault(&s);
	s.mode = mode;
	return s;
}

static void expect(const aprsDigiSettings_t *s, const char *in, aprsDigiResult_t wantRes, const char *wantOut, int line)
{
	uint8_t f[300], o[300];
	uint16_t len = fromText(in, f), olen = 0;
	char txt[600];

	memset(o, 0xAA, sizeof(o));
	aprsDigiResult_t r = aprsDigiRewrite(s, "DL1XYZ", f, len, o, &olen);
	checks++;
	if (r != wantRes)
	{
		fails++;
		printf("FAIL line %d: %s -> %s, want %s\n", line, in, aprsDigiResultName(r), aprsDigiResultName(wantRes));
		return;
	}
	if (wantOut)
	{
		toText(o, olen, txt);
		CHECK(strcmp(txt, wantOut) == 0, "line %d: %s -> '%s', want '%s'", line, in, txt, wantOut);
		// reserved bits of every address field set, exactly one extension bit
		int nAddr = 0, ext = 0;
		for (int i = 0; i < 10; i++) { nAddr++; CHECK((o[i * 7 + 6] & 0x60) == 0x60, "line %d: reserved bits field %d", line, i); if (o[i * 7 + 6] & 1) { ext++; break; } }
		CHECK(ext == 1, "line %d: extension bit", line);
	}
}
#define EXPECT(s, in, res, out) expect(&(s), in, res, out, __LINE__)

static void testRewrite(void)
{
	aprsDigiSettings_t off = cfg(APRS_DIGI_MODE_OFF);
	aprsDigiSettings_t own = cfg(APRS_DIGI_MODE_OWN_CALL);
	aprsDigiSettings_t fill = cfg(APRS_DIGI_MODE_FILL_IN);
	aprsDigiSettings_t wide = cfg(APRS_DIGI_MODE_WIDE);

	// Off
	EXPECT(off, "SP5ABC-9>APRS,WIDE1-1,WIDE2-1:hi", APRS_DIGI_NOT_FOR_US, NULL);
	EXPECT(off, "SP5ABC-9>APRS,DL1XYZ-1,WIDE2-1:hi", APRS_DIGI_NOT_FOR_US, NULL);

	// Own call only
	EXPECT(own, "SP5ABC-9>APRS,DL1XYZ-1,WIDE2-1:hi", APRS_DIGI_RELAY_OWN_CALL, "SP5ABC-9>APRS,DL1XYZ-1*,WIDE2-1:hi");
	EXPECT(own, "SP5ABC-9>APRS,DL1XYZ-1:hi", APRS_DIGI_RELAY_OWN_CALL, "SP5ABC-9>APRS,DL1XYZ-1*:hi");
	EXPECT(own, "SP5ABC-9>APRS,DB0AA*,DL1XYZ-1:hi", APRS_DIGI_RELAY_OWN_CALL, "SP5ABC-9>APRS,DB0AA*,DL1XYZ-1*:hi");
	EXPECT(own, "SP5ABC-9>APRS,DL1XYZ-2,WIDE2-1:hi", APRS_DIGI_NOT_FOR_US, NULL);   // other SSID
	EXPECT(own, "SP5ABC-9>APRS,DL1XYZ,WIDE2-1:hi", APRS_DIGI_NOT_FOR_US, NULL);     // SSID 0
	EXPECT(own, "SP5ABC-9>APRS,WIDE1-1,WIDE2-1:hi", APRS_DIGI_NOT_FOR_US, NULL);
	EXPECT(own, "SP5ABC-9>APRS,WIDE2-2:hi", APRS_DIGI_NOT_FOR_US, NULL);
	EXPECT(own, "SP5ABC-9>APRS,DB0AA,DL1XYZ-1:hi", APRS_DIGI_NOT_FOR_US, NULL);    // not our turn yet

	// Alias
	aprsDigiSettings_t al = own;
	strcpy(al.alias, "EMCOM");
	EXPECT(al, "SP5ABC-9>APRS,EMCOM,WIDE2-1:hi", APRS_DIGI_RELAY_ALIAS, "SP5ABC-9>APRS,DL1XYZ-1*,WIDE2-1:hi");
	EXPECT(al, "SP5ABC-9>APRS,EMCOM-3:hi", APRS_DIGI_NOT_FOR_US, NULL);
	EXPECT(own, "SP5ABC-9>APRS,EMCOM,WIDE2-1:hi", APRS_DIGI_NOT_FOR_US, NULL);    // no alias set

	// Fill-in
	EXPECT(fill, "SP5ABC-9>APRS,WIDE1-1,WIDE2-1:hi", APRS_DIGI_RELAY_WIDE1, "SP5ABC-9>APRS,DL1XYZ-1*,WIDE2-1:hi");
	EXPECT(fill, "SP5ABC-9>APRS,WIDE1-1:hi", APRS_DIGI_RELAY_WIDE1, "SP5ABC-9>APRS,DL1XYZ-1*:hi");
	EXPECT(fill, "SP5ABC-9>APRS,DL1XYZ-1,WIDE2-1:hi", APRS_DIGI_RELAY_OWN_CALL, "SP5ABC-9>APRS,DL1XYZ-1*,WIDE2-1:hi");
	EXPECT(fill, "SP5ABC-9>APRS,WIDE2-2:hi", APRS_DIGI_NOT_FOR_US, NULL);
	EXPECT(fill, "SP5ABC-9>APRS,WIDE2-1:hi", APRS_DIGI_NOT_FOR_US, NULL);
	EXPECT(fill, "SP5ABC-9>APRS,DB0AA*,WIDE2-1:hi", APRS_DIGI_NOT_FOR_US, NULL);
	EXPECT(fill, "SP5ABC-9>APRS,WIDE1-2:hi", APRS_DIGI_NOT_FOR_US, NULL);
	EXPECT(fill, "SP5ABC-9>APRS:hi", APRS_DIGI_NOT_FOR_US, NULL);                 // no path
	EXPECT(fill, "SP5ABC-9>APRS,DB0AA*,WIDE1*:hi", APRS_DIGI_NOT_FOR_US, NULL);  // all used

	// Wide
	EXPECT(wide, "SP5ABC-9>APRS,WIDE1-1,WIDE2-1:hi", APRS_DIGI_RELAY_WIDE1, "SP5ABC-9>APRS,DL1XYZ-1*,WIDE2-1:hi");
	EXPECT(wide, "SP5ABC-9>APRS,WIDE2-2:hi", APRS_DIGI_RELAY_WIDEN, "SP5ABC-9>APRS,DL1XYZ-1*,WIDE2-1:hi");
	EXPECT(wide, "SP5ABC-9>APRS,WIDE2-1:hi", APRS_DIGI_RELAY_WIDEN, "SP5ABC-9>APRS,DL1XYZ-1*,WIDE2*:hi");
	EXPECT(wide, "SP5ABC-9>APRS,DB0AA*,WIDE2-1:hi", APRS_DIGI_RELAY_WIDEN, "SP5ABC-9>APRS,DB0AA*,DL1XYZ-1*,WIDE2*:hi");
	EXPECT(wide, "SP5ABC-9>APRS,DB0AA*,WIDE1*,WIDE2-1:hi", APRS_DIGI_RELAY_WIDEN, "SP5ABC-9>APRS,DB0AA*,WIDE1*,DL1XYZ-1*,WIDE2*:hi");
	EXPECT(wide, "SP5ABC-9>APRS,WIDE2-2,TCPIP:hi", APRS_DIGI_RELAY_WIDEN, "SP5ABC-9>APRS,DL1XYZ-1*,WIDE2-1,TCPIP:hi");
	EXPECT(wide, "SP5ABC-9>APRS,WIDE3-3:hi", APRS_DIGI_DROP_HOPS, NULL);
	EXPECT(wide, "SP5ABC-9>APRS,WIDE7-7:hi", APRS_DIGI_DROP_HOPS, NULL);
	EXPECT(wide, "SP5ABC-9>APRS,WIDE2-3:hi", APRS_DIGI_DROP_HOPS, NULL);        // bogus N
	EXPECT(wide, "SP5ABC-9>APRS,WIDE2:hi", APRS_DIGI_DROP_HOPS, NULL);          // N = 0, not marked used
	EXPECT(wide, "SP5ABC-9>APRS,WIDE1-2:hi", APRS_DIGI_DROP_HOPS, NULL);
	EXPECT(wide, "SP5ABC-9>APRS,TRACE2-2:hi", APRS_DIGI_NOT_FOR_US, NULL);
	EXPECT(wide, "SP5ABC-9>APRS,WIDE22-2:hi", APRS_DIGI_NOT_FOR_US, NULL);

	aprsDigiSettings_t wide1 = wide;
	wide1.maxN = 1;
	EXPECT(wide1, "SP5ABC-9>APRS,WIDE2-2:hi", APRS_DIGI_DROP_HOPS, NULL);
	EXPECT(wide1, "SP5ABC-9>APRS,WIDE1-1,WIDE2-2:hi", APRS_DIGI_RELAY_WIDE1, "SP5ABC-9>APRS,DL1XYZ-1*,WIDE2-2:hi");

	// SSID 0 for the digi call
	aprsDigiSettings_t w0 = wide;
	w0.ssid = 0;
	EXPECT(w0, "SP5ABC-9>APRS,WIDE2-1:hi", APRS_DIGI_RELAY_WIDEN, "SP5ABC-9>APRS,DL1XYZ*,WIDE2*:hi");

	// Own station, loops
	EXPECT(wide, "DL1XYZ-7>APRS,WIDE1-1,WIDE2-1:hi", APRS_DIGI_DROP_OWN, NULL);
	EXPECT(wide, "DL1XYZ>APRS,WIDE1-1:hi", APRS_DIGI_DROP_OWN, NULL);
	EXPECT(wide, "SP5ABC-9>APRS,DL1XYZ-1*,WIDE2-1:hi", APRS_DIGI_DROP_LOOP, NULL);
	EXPECT(wide, "SP5ABC-9>APRS,DL1XYZ-1*,WIDE2*:hi", APRS_DIGI_DROP_LOOP, NULL);
	EXPECT(wide, "SP5ABC-9>APRS,DL1XYZ-4*,WIDE2-1:hi", APRS_DIGI_RELAY_WIDEN, "SP5ABC-9>APRS,DL1XYZ-4*,DL1XYZ-1*,WIDE2*:hi"); // another digi of the same call

	// 8 hops: no room to insert, a replacement still works
	EXPECT(wide, "SP5ABC-9>APRS,A1*,A2*,A3*,A4*,A5*,A6*,A7*,WIDE2-1:hi", APRS_DIGI_DROP_FULL, NULL);
	EXPECT(wide, "SP5ABC-9>APRS,A1*,A2*,A3*,A4*,A5*,A6*,A7*,WIDE1-1:hi", APRS_DIGI_RELAY_WIDE1, "SP5ABC-9>APRS,A1*,A2*,A3*,A4*,A5*,A6*,A7*,DL1XYZ-1*:hi");
	EXPECT(wide, "SP5ABC-9>APRS,A1*,A2*,A3*,A4*,A5*,A6*,WIDE2-1:hi", APRS_DIGI_RELAY_WIDEN, "SP5ABC-9>APRS,A1*,A2*,A3*,A4*,A5*,A6*,DL1XYZ-1*,WIDE2*:hi");

	// Too long to send
	{
		char big[400];
		int n = sprintf(big, "SP5ABC-9>APRS,WIDE2-1:");
		for (int i = 0; i < 151; i++) big[n++] = 'x'; // 3 * 7 + 2 + 151 = 174 bytes, + 7 = 181: fits
		big[n] = 0;
		uint8_t f[300], o[300]; uint16_t ol;
		uint16_t l = fromText(big, f);
		CHECK(aprsDigiRewrite(&wide, "DL1XYZ", f, l, o, &ol) == APRS_DIGI_RELAY_WIDEN && ol == (l + 7) && ol <= APRS_DIGI_MAX_FRAME_LEN, "long frame fits (%u)", ol);
		for (int i = 0; i < 20; i++) big[n++] = 'x'; // 194 + 7 > APRS_DIGI_MAX_FRAME_LEN
		big[n] = 0;
		l = fromText(big, f);
		CHECK(aprsDigiRewrite(&wide, "DL1XYZ", f, l, o, &ol) == APRS_DIGI_DROP_FULL, "too long frame dropped");
	}

	// Invalid frames
	{
		uint8_t f[300], o[300]; uint16_t ol;
		uint16_t l = fromText("SP5ABC-9>APRS,WIDE1-1:hi", f);

		CHECK(aprsDigiRewrite(&fill, "DL1XYZ", f, 20, o, &ol) == APRS_DIGI_DROP_INVALID, "truncated header");
		CHECK(aprsDigiRewrite(&fill, "DL1XYZ", f, 21, o, &ol) == APRS_DIGI_DROP_INVALID, "no control field");
		f[21] = 0x13;
		CHECK(aprsDigiRewrite(&fill, "DL1XYZ", f, l, o, &ol) == APRS_DIGI_DROP_INVALID, "not a UI frame");
		l = fromText("SP5ABC-9>APRS,WIDE1-1:hi", f);
		f[22] = 0xCF;
		CHECK(aprsDigiRewrite(&fill, "DL1XYZ", f, l, o, &ol) == APRS_DIGI_DROP_INVALID, "other PID");
		// no extension bit anywhere
		memset(f, 0x40, sizeof(f));
		CHECK(aprsDigiRewrite(&fill, "DL1XYZ", f, 120, o, &ol) == APRS_DIGI_DROP_INVALID, "no end of address");
		// no callsign
		l = fromText("SP5ABC-9>APRS,WIDE1-1:hi", f);
		CHECK(aprsDigiRewrite(&fill, "", f, l, o, &ol) == APRS_DIGI_NOT_FOR_US, "no own call");
		CHECK(aprsDigiRewrite(&fill, "DL 1", f, l, o, &ol) == APRS_DIGI_NOT_FOR_US, "bad own call");
		// lower case radio name
		CHECK(aprsDigiRewrite(&fill, "dl1xyz", f, l, o, &ol) == APRS_DIGI_RELAY_WIDE1, "lower case call");
		char txt[200];
		toText(o, ol, txt);
		CHECK(strcmp(txt, "SP5ABC-9>APRS,DL1XYZ-1*:hi") == 0, "lower case call -> %s", txt);
	}
}

static void testDupes(void)
{
	uint8_t f1[300], f2[300], f3[300];
	uint16_t l1 = fromText("SP5ABC-9>APRS,WIDE1-1,WIDE2-1:hello", f1);
	uint16_t l2 = fromText("SP5ABC-9>APRS,DB0AA*,WIDE2-1:hello", f2);   // same packet, other path
	uint16_t l3 = fromText("SP5ABC-9>APRS,WIDE1-1,WIDE2-1:hello!", f3);

	aprsDigiDupeClear();
	CHECK(aprsDigiDupeCheckAndRemember(f1, l1, 1000) == false, "first is not a dupe");
	CHECK(aprsDigiDupeCheckAndRemember(f1, l1, 2000) == true, "same frame is a dupe");
	CHECK(aprsDigiDupeCheckAndRemember(f2, l2, 5000) == true, "other path is a dupe");
	CHECK(aprsDigiDupeCheckAndRemember(f3, l3, 5000) == false, "other info is not a dupe");
	CHECK(aprsDigiDupeCheckAndRemember(f1, l1, 1000 + APRS_DIGI_DUPE_MS - 1) == true, "dupe until the window ends");
	CHECK(aprsDigiDupeCheckAndRemember(f1, l1, 1000 + APRS_DIGI_DUPE_MS) == false, "not a dupe after the window");

	// other source SSID is another station
	uint8_t f4[300];
	uint16_t l4 = fromText("SP5ABC-7>APRS,WIDE1-1,WIDE2-1:hello", f4);
	CHECK(aprsDigiDupeCheckAndRemember(f4, l4, 40000) == false, "other SSID is not a dupe");

	// ring overflow: the oldest entry is forgotten
	aprsDigiDupeClear();
	CHECK(aprsDigiDupeCheckAndRemember(f1, l1, 100) == false, "ring start");
	for (int i = 0; i < (int)APRS_DIGI_DUPE_SLOTS; i++)
	{
		char t[64];
		uint8_t f[300];
		snprintf(t, sizeof(t), "SP5ABC-9>APRS,WIDE1-1:msg%d", i);
		uint16_t l = fromText(t, f);
		CHECK(aprsDigiDupeCheckAndRemember(f, l, 200 + i) == false, "ring fill %d", i);
	}
	CHECK(aprsDigiDupeCheckAndRemember(f1, l1, 500) == false, "pushed out of the ring");

	// millisecond counter wrap
	aprsDigiDupeClear();
	CHECK(aprsDigiDupeCheckAndRemember(f1, l1, 0xFFFFF000UL) == false, "before wrap");
	CHECK(aprsDigiDupeCheckAndRemember(f1, l1, 0x00001000UL) == true, "after wrap, still in window");

	CHECK(aprsDigiDupeCheckAndRemember(f1, 10, 0) == true, "unparsable frame never relayed");
}

static void testRate(void)
{
	aprsDigiRateClear();
	for (int i = 0; i < 6; i++)
	{
		CHECK(aprsDigiRateAllows(1000 + i * 1000, 6) == true, "rate slot %d", i);
	}
	CHECK(aprsDigiRateAllows(7000, 6) == false, "7th in the minute refused");
	CHECK(aprsDigiRateAllows(60999, 6) == false, "still in the window");
	CHECK(aprsDigiRateAllows(61000, 6) == true, "first one left the window");
	CHECK(aprsDigiRateAllows(61500, 6) == false, "window full again");
	CHECK(aprsDigiRateAllows(61500, 7) == true, "higher limit allows one more");

	aprsDigiRateClear();
	for (int i = 0; i < (int)APRS_DIGI_RATE_MAX; i++)
	{
		CHECK(aprsDigiRateAllows(i, 200) == true, "max slot %d", i); // capped at APRS_DIGI_RATE_MAX
	}
	CHECK(aprsDigiRateAllows(100, 200) == false, "capped");
	CHECK(aprsDigiRateAllows(70000, 1) == true, "after a minute");
	CHECK(aprsDigiRateAllows(70001, 1) == false, "one a minute");
}

static void testSettings(void)
{
	aprsDigiSettings_t s;

	aprsDigiSettingsDefault(&s);
	CHECK(s.mode == APRS_DIGI_MODE_OFF && s.ssid == 1 && s.maxN == 2 && s.ratePerMin == 6 && s.alias[0] == 0, "defaults");

	memset(&s, 0xFF, sizeof(s)); // erased flash
	aprsDigiSettingsSanitise(&s);
	CHECK(s.mode == APRS_DIGI_MODE_OFF && s.ssid == 1 && s.maxN == 2 && s.ratePerMin == 6 && s.power == APRS_DIGI_POWER_DEFAULT && s.alias[0] == 0, "erased -> defaults");

	aprsDigiSettingsDefault(&s);
	strcpy(s.alias, "emcom");
	s.mode = APRS_DIGI_MODE_WIDE;
	s.ssid = 15;
	aprsDigiSettingsSanitise(&s);
	CHECK(strcmp(s.alias, "EMCOM") == 0 && s.mode == APRS_DIGI_MODE_WIDE && s.ssid == 15, "alias upper case, values kept");

	strcpy(s.alias, "BAD-1");
	aprsDigiSettingsSanitise(&s);
	CHECK(s.alias[0] == 0, "invalid alias cleared");

	CHECK(aprsDigiCallIsValid("DL1XYZ", false) && !aprsDigiCallIsValid("DL1XYZA", false) && !aprsDigiCallIsValid("", false) && aprsDigiCallIsValid("", true), "call validation");
	CHECK(strcmp(aprsDigiModeName(APRS_DIGI_MODE_FILL_IN), "Fill-in") == 0, "mode name");
}

int main(void)
{
	testRewrite();
	testDupes();
	testRate();
	testSettings();

	printf("test_digi: %d checks, %d failed\n", checks, fails);
	return (fails ? 1 : 0);
}
