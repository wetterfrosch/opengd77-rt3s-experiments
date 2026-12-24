/*
 * Fork: APRS receive - decoded view of a frame (see aprsRxDecode.h). No
 * hardware dependency, also compiled by the host test harness.
 *
 * Only what is recognised for certain is turned into a field and taken out of
 * the text; all the rest stays visible as received.
 *
 * Units on the air are fixed by the protocol (mph, F, 1/100 inch, feet, miles)
 * all over the world; they are shown as km/h, C, mm, m, km.
 *
 * Use of this source code or binary releases for commercial purposes is
 * strictly forbidden (see license.txt).
 */
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>
#include "functions/aprsRxDecode.h"

typedef struct
{
	char    *out;
	uint32_t size; // for the fields, the room of the rest is already taken off
	uint32_t n;
} fieldWriter_t;

static void field(fieldWriter_t *w, const char *label, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void field(fieldWriter_t *w, const char *label, const char *fmt, ...)
{
	uint32_t start = w->n;
	int l = snprintf(&w->out[start], (w->size - start), "%s%c", label, APRS_DECODE_FIELD_SEP);

	if ((l > 0) && ((start + (uint32_t)l) < w->size))
	{
		va_list ap;
		int v;

		va_start(ap, fmt);
		v = vsnprintf(&w->out[start + (uint32_t)l], (w->size - start - (uint32_t)l), fmt, ap);
		va_end(ap);

		if ((v >= 0) && ((start + (uint32_t)l + (uint32_t)v + 1U) < w->size))
		{
			w->n = (start + (uint32_t)l + (uint32_t)v);
			w->out[w->n++] = '\n';
		}
	}
	w->out[w->n] = 0; // a field that does not fit is left out as a whole
}

// --- Helpers ---------------------------------------------------------------------
static bool isDigit(char c)
{
	return ((c >= '0') && (c <= '9'));
}

static bool allDigits(const char *s, uint32_t n)
{
	for (uint32_t i = 0U; i < n; i++)
	{
		if (isDigit(s[i]) == false)
		{
			return false;
		}
	}
	return true;
}

static int number(const char *s, uint32_t n)
{
	int v = 0;

	for (uint32_t i = 0U; i < n; i++)
	{
		v = ((v * 10) + (s[i] - '0'));
	}
	return v;
}

static bool isB91(char c)
{
	return ((c >= '!') && (c <= '{'));
}

static int roundDiv(int v, int d)
{
	return ((v >= 0) ? ((v + (d / 2)) / d) : -((-v + (d / 2)) / d));
}

static int feetToM(int ft)
{
	return roundDiv((ft * 381), 1250); // 0.3048
}

static int mphToKmh(int mph)
{
	return roundDiv((mph * 1609), 1000);
}

// Take 'n' chars out of the text at 'at'
static void cut(char *s, uint32_t at, uint32_t n)
{
	memmove(&s[at], &s[at + n], (strlen(&s[at + n]) + 1U));
}

// --- Parts found in many formats -----------------------------------------------------
// 7 chars: DDHHMMz (UTC), DDHHMM/ (local), HHMMSSh (UTC)
static bool timestamp(fieldWriter_t *w, const char *t)
{
	if (allDigits(t, 6U) == false)
	{
		return false;
	}
	if ((memcmp(t, "000000z", 7) == 0) || (memcmp(t, "111111z", 7) == 0))
	{
		return true; // no clock / permanent object
	}

	int a = number(t, 2U), b = number(&t[2], 2U), c = number(&t[4], 2U);

	if ((t[6] == 'h') && (a < 24) && (b < 60) && (c < 60))
	{
		field(w, "TIME", "%02d:%02d:%02d UTC", a, b, c);
		return true;
	}
	if (((t[6] == 'z') || (t[6] == '/')) && (b < 24) && (c < 60))
	{
		if ((a >= 1) && (a <= 31))
		{
			field(w, "TIME", "%02d. %02d:%02d%s", a, b, c, ((t[6] == 'z') ? " UTC" : " local"));
			return true;
		}
	}
	return false;
}

static void courseSpeed(fieldWriter_t *w, const aprsRxPosition_t *pos)
{
	if (pos->speedKmh >= 0)
	{
		field(w, "SPD", "%dkm/h", pos->speedKmh);
		if (pos->speedKmh > 0)
		{
			field(w, "CRS", "%03d", pos->courseDeg);
		}
	}
}

// "/A=001234" anywhere (feet)
static void altitude(fieldWriter_t *w, char *s)
{
	char *p = strstr(s, "/A=");

	if (p != NULL)
	{
		bool neg = (p[3] == '-');

		if ((strlen(p) >= 9U) && allDigits(&p[neg ? 4 : 3], (neg ? 5U : 6U)))
		{
			int ft = number(&p[neg ? 4 : 3], (neg ? 5U : 6U));

			field(w, "ALT", "%dm", feetToM(neg ? -ft : ft));
			cut(s, (uint32_t)(p - s), 9U);
		}
	}
}

// "!W12!" / "!wXY!": the third decimal of the minutes and more
static void daoPosition(aprsRxDecoded_t *d, char *s)
{
	for (char *p = strchr(s, '!'); p != NULL; p = strchr(p + 1, '!'))
	{
		double lat, lon;

		if ((strlen(p) < 5U) || (p[4] != '!'))
		{
			continue;
		}
		if ((p[1] == 'W') && isDigit(p[2]) && isDigit(p[3]))
		{
			lat = ((p[2] - '0') / 1000.0);
			lon = ((p[3] - '0') / 1000.0);
		}
		else if ((p[1] == 'W') && (p[2] == ' ') && (p[3] == ' '))
		{
			lat = lon = 0.0; // the datum only
		}
		else if ((p[1] == 'w') && isB91(p[2]) && isB91(p[3]))
		{
			lat = ((p[2] - 33) / 9100.0);
			lon = ((p[3] - 33) / 9100.0);
		}
		else
		{
			continue;
		}
		d->lat += (((d->lat < 0.0) ? -lat : lat) / 60.0);
		d->lon += (((d->lon < 0.0) ? -lon : lon) / 60.0);
		cut(s, (uint32_t)(p - s), 5U);
		return;
	}
}

// "|ss1122334455!!|": base 91 sequence, 1..5 channels, binary
static void base91Telemetry(fieldWriter_t *w, char *s)
{
	for (char *p = strchr(s, '|'); p != NULL; p = strchr(p + 1, '|'))
	{
		uint32_t n = 0U;

		while (isB91(p[1U + n]))
		{
			n++;
		}
		if ((p[1U + n] != '|') || (n < 4U) || (n > 14U) || ((n % 2U) != 0U))
		{
			continue;
		}

		int v[7];
		for (uint32_t i = 0U; i < (n / 2U); i++)
		{
			v[i] = (((p[1U + (i * 2U)] - 33) * 91) + (p[2U + (i * 2U)] - 33));
		}
		field(w, "SEQ", "%d", v[0]);
		for (uint32_t i = 1U; (i < (n / 2U)) && (i <= 5U); i++)
		{
			char label[4] = { 'A', (char)('0' + i), 0, 0 };
			field(w, label, "%d", v[i]);
		}
		if (n == 14U)
		{
			char bits[9];
			for (uint32_t i = 0U; i < 8U; i++)
			{
				bits[i] = (((v[6] >> i) & 1) ? '1' : '0'); // B1 first
			}
			bits[8] = 0;
			field(w, "BITS", "%s", bits);
		}
		cut(s, (uint32_t)(p - s), (n + 2U));
		return;
	}
}

// "145.650MHz T088 -060 R25k" at the start of the comment (APRS 1.2 frequency format)
static void frequency(fieldWriter_t *w, char *s)
{
	static const uint16_t ctcss[] = {
			670, 693, 719, 744, 770, 797, 825, 854, 885, 915, 948, 974, 1000, 1035, 1072, 1109, 1148, 1188, 1230, 1273, 1318,
			1365, 1413, 1462, 1514, 1567, 1598, 1622, 1655, 1679, 1713, 1738, 1773, 1799, 1835, 1862, 1899, 1928, 1966, 1995,
			2035, 2065, 2107, 2181, 2257, 2291, 2336, 2418, 2503, 2541 };
	uint32_t at = 0U;

	while ((s[at] == ' ') || (s[at] == '/'))
	{
		at++;
	}

	const char *f = &s[at];

	if ((strlen(f) < 10U) || (allDigits(f, 3U) == false) || (f[3] != '.') || (allDigits(&f[4], 2U) == false) ||
			((isDigit(f[6]) || (f[6] == ' ')) == false) || (strncmp(&f[7], "MHz", 3) != 0))
	{
		return;
	}
	field(w, "FREQ", "%.*sMHz", ((f[6] == ' ') ? 6 : 7), f);

	uint32_t end = (at + 10U);

	for (;;)
	{
		const char *t = &s[end];
		uint32_t len = 0U;

		if (t[0] != ' ')
		{
			break;
		}
		t++;
		while ((t[len] != 0) && (t[len] != ' '))
		{
			len++;
		}
		if (len != 4U)
		{
			break;
		}

		if (((t[0] == 'T') || (t[0] == 't') || (t[0] == 'C') || (t[0] == 'c')) && allDigits(&t[1], 3U))
		{
			int hz = number(&t[1], 3U);
			int tenths = (hz * 10);

			for (uint32_t i = 0U; i < (sizeof(ctcss) / sizeof(ctcss[0])); i++)
			{
				if ((ctcss[i] / 10) == hz)
				{
					tenths = ctcss[i];
				}
			}
			field(w, "TONE", "%d.%d", (tenths / 10), (tenths % 10));
		}
		else if (((t[0] == 'D') || (t[0] == 'd')) && allDigits(&t[1], 3U))
		{
			field(w, "DCS", "%.3s", &t[1]);
		}
		else if ((strncmp(t, "1750", 4) == 0) || (strncmp(t, "l750", 4) == 0))
		{
			field(w, "TONE", "1750");
		}
		else if ((strncmp(t, "Toff", 4) == 0) || (strncmp(t, "toff", 4) == 0))
		{
			field(w, "TONE", "off");
		}
		else if (((t[0] == '+') || (t[0] == '-')) && allDigits(&t[1], 3U))
		{
			int o = number(&t[1], 3U); // 10 kHz

			if ((o % 10) == 0)
			{
				field(w, "SHFT", "%c%d.%dMHz", t[0], (o / 100), ((o / 10) % 10));
			}
			else
			{
				field(w, "SHFT", "%c%d.%02dMHz", t[0], (o / 100), (o % 100));
			}
		}
		else if ((t[0] == 'R') && allDigits(&t[1], 2U) && ((t[3] == 'k') || (t[3] == 'm')))
		{
			int r = number(&t[1], 2U);

			field(w, "RNG", "%dkm", ((t[3] == 'k') ? r : mphToKmh(r)));
		}
		else
		{
			break;
		}
		end += 5U;
	}
	cut(s, 0U, end);
}

// Data extension right after the position. Returns the chars used.
static uint32_t dataExtension(fieldWriter_t *w, const char *s)
{
	if (strlen(s) < 7U)
	{
		return 0U;
	}

	if ((strncmp(s, "PHG", 3) == 0) && isDigit(s[3]) && (s[4] >= '0') && (s[4] <= '?') && isDigit(s[5]) && (s[6] >= '0') && (s[6] <= '8'))
	{
		int p = (s[3] - '0');
		int dir = ((s[6] - '0') * 45);

		field(w, "PWR", "%dW", (p * p));
		field(w, "GAIN", "%cdB", s[5]);
		field(w, "HGT", "%dm", feetToM(10 << (s[4] - '0')));
		if (dir == 0)
		{
			field(w, "DIR", "omni");
		}
		else
		{
			field(w, "DIR", "%03d", dir);
		}
		return 7U;
	}
	if ((strncmp(s, "RNG", 3) == 0) && allDigits(&s[3], 4U))
	{
		field(w, "RNG", "%dkm", mphToKmh(number(&s[3], 4U)));
		return 7U;
	}
	return 0U;
}

// Weather fields: a letter and a fixed number of digits. Dots / spaces: no sensor.
// Returns the chars used; stops at the first thing that is not a weather field.
static uint32_t weather(fieldWriter_t *w, const char *s, int windDir, int windMph, bool positionless)
{
	uint32_t at = 0U;
	bool hasGust = false, hasRain1 = false, hasRain24 = false, hasRainDay = false;
	int gust = 0, rain1 = 0, rain24 = 0, rainDay = 0;
	bool hasTemp = false, hasHum = false, hasPress = false, hasSnow = false, hasLight = false;
	int temp = 0, hum = 0, press = 0, snow = 0, light = 0;

	while (s[at] != 0)
	{
		char c = s[at];
		const char *v = &s[at + 1U];
		uint32_t n = ((c == 'h') ? 2U : ((c == 'b') ? 5U : 3U));

		if ((strchr("cgtrpPshbLl#", c) == NULL) || (strlen(v) < n))
		{
			break;
		}

		bool missing = true;
		for (uint32_t i = 0U; i < n; i++)
		{
			missing = (missing && ((v[i] == '.') || (v[i] == ' ')));
		}

		bool neg = ((c == 't') && (v[0] == '-'));

		if (missing == false)
		{
			if (allDigits(&v[neg ? 1 : 0], (neg ? 2U : n)) == false)
			{
				break;
			}

			int x = number(&v[neg ? 1 : 0], (neg ? 2U : n));

			if (c == '#')
			{
				break; // raw rain counter without a unit: left as received
			}
			switch (c)
			{
				case 'c': windDir = x; break;
				case 'g': gust = x; hasGust = true; break;
				case 't': temp = (neg ? -x : x); hasTemp = true; break;
				case 'r': rain1 = x; hasRain1 = true; break;
				case 'p': rain24 = x; hasRain24 = true; break;
				case 'P': rainDay = x; hasRainDay = true; break;
				case 'h': hum = ((x == 0) ? 100 : x); hasHum = true; break;
				case 'b': press = x; hasPress = true; break;
				case 'L': light = x; hasLight = true; break;
				case 'l': light = (x + 1000); hasLight = true; break;
				default: // 's': wind speed without a position, else snow
					if (positionless)
					{
						windMph = x;
					}
					else
					{
						snow = x;
						hasSnow = true;
					}
					break;
			}
		}
		at += (n + 1U);
	}

	if (hasTemp)
	{
		field(w, "TEMP", "%dC", roundDiv(((temp - 32) * 5), 9));
	}
	if (hasHum)
	{
		field(w, "HUM", "%d%%", hum);
	}
	if (windMph >= 0)
	{
		if ((windDir > 0) && (windMph > 0))
		{
			field(w, "WIND", "%03d %dkm/h", windDir, mphToKmh(windMph));
		}
		else
		{
			field(w, "WIND", "%dkm/h", mphToKmh(windMph));
		}
	}
	if (hasGust)
	{
		field(w, "GUST", "%dkm/h", mphToKmh(gust));
	}
	// 1/100 inch -> 1/10 mm
	rain1 = roundDiv((rain1 * 254), 100);
	rain24 = roundDiv((rain24 * 254), 100);
	rainDay = roundDiv((rainDay * 254), 100);
	if (hasRain1)
	{
		field(w, "RAIN", "%d.%dmm/h", (rain1 / 10), (rain1 % 10));
	}
	if (hasRain24)
	{
		field(w, "/24h", "%d.%dmm", (rain24 / 10), (rain24 % 10));
	}
	if (hasRainDay)
	{
		field(w, "DAY", "%d.%dmm", (rainDay / 10), (rainDay % 10));
	}
	if (hasPress)
	{
		field(w, "PRES", "%d.%dhPa", (press / 10), (press % 10));
	}
	if (hasSnow)
	{
		field(w, "SNOW", "%dcm", roundDiv((snow * 254), 100));
	}
	if (hasLight)
	{
		field(w, "SUN", "%dW/m2", light);
	}
	return at;
}

// --- Mic-E ----------------------------------------------------------------------------
static void micEStatus(fieldWriter_t *w, aprsRxDecoded_t *d, const char *dst)
{
	// index: message bits A B C
	static const char *const names[] = { "EMERGENCY", "Priority", "Special", "Committed", "Returning", "In service", "En route", "Off duty" };
	uint32_t bits = 0U;
	bool std = false, custom = false;

	for (uint32_t i = 0U; i < 3U; i++)
	{
		bits <<= 1;
		if ((dst[i] >= 'P') && (dst[i] <= 'Z'))
		{
			bits |= 1U;
			std = true;
		}
		else if ((dst[i] >= 'A') && (dst[i] <= 'K'))
		{
			bits |= 1U;
			custom = true;
		}
	}

	if (std && custom)
	{
		return; // not defined
	}
	d->emergency = (bits == 0U);
	if (custom)
	{
		field(w, "STAT", "Custom-%u", (unsigned)(7U - bits));
	}
	else
	{
		field(w, "STAT", "%s", names[bits]);
	}
}

// Radio from the first / last chars of the comment (list: github.com/aprsorg/aprs-deviceid)
static const char *micERadio(char *s)
{
	static const struct { char suffix[3]; const char *name; } radios[] = {
			{ "_ ", "Yaesu VX-8" }, { "_\"", "Yaesu FTM-350" }, { "_#", "Yaesu VX-8G" }, { "_$", "Yaesu FT1D" },
			{ "_(", "Yaesu FT2D" }, { "_0", "Yaesu FT3D" }, { "_3", "Yaesu FT5D" }, { "_1", "Yaesu FTM-300D" },
			{ "_2", "Yaesu FTM-200D" }, { "_4", "Yaesu FTM-500D" }, { "_5", "Yaesu FTM-510D" }, { "_6", "Yaesu FTX-1" },
			{ "_7", "Yaesu FTM-310D" }, { "_)", "Yaesu FTM-100D" }, { "_%", "Yaesu FTM-400DR" }, { "(5", "Anytone D578UV" },
			{ "(8", "Anytone D878UV" }, { "|3", "TinyTrak3" }, { "|4", "TinyTrak4" }, { " X", "AP510" }, { "[1", "APRSdroid" }
	};
	uint32_t len = strlen(s);

	if ((s[0] == '`') || (s[0] == '\''))
	{
		cut(s, 0U, 1U);
		len--;
		for (uint32_t i = 0U; (len >= 2U) && (i < (sizeof(radios) / sizeof(radios[0]))); i++)
		{
			if (memcmp(&s[len - 2U], radios[i].suffix, 2) == 0)
			{
				s[len - 2U] = 0;
				return radios[i].name;
			}
		}
	}
	else if ((s[0] == '>') || (s[0] == ']'))
	{
		bool handheld = (s[0] == '>');
		char last = ((len >= 2U) ? s[len - 1U] : 0);
		const char *name = (handheld ? "Kenwood TH-D7" : "Kenwood TM-D700");

		if (last == '=')
		{
			name = (handheld ? "Kenwood TH-D72" : "Kenwood TM-D710");
		}
		else if (last == '&')
		{
			name = (handheld ? "Kenwood TH-D75" : "Kenwood TM-D750");
		}
		else if (handheld && (last == '^'))
		{
			name = "Kenwood TH-D74";
		}
		else
		{
			last = 0;
		}
		if (last != 0)
		{
			s[len - 1U] = 0;
		}
		cut(s, 0U, 1U);
		return name;
	}
	return NULL;
}

// "xyz}" at the start of the comment: base 91 metres above -10000 m
static void micEAltitude(fieldWriter_t *w, char *s)
{
	if ((strlen(s) >= 4U) && (s[3] == '}') && isB91(s[0]) && isB91(s[1]) && isB91(s[2]))
	{
		field(w, "ALT", "%dm", ((((s[0] - 33) * 8281) + ((s[1] - 33) * 91) + (s[2] - 33)) - 10000));
		cut(s, 0U, 4U);
	}
}

// --- Other formats -----------------------------------------------------------------------
// "T#005,199,000,255,073,123,01101001comment"
static bool telemetry(fieldWriter_t *w, char *s)
{
	const char *p = &s[2];
	uint32_t n = 0U;

	if ((s[0] != 'T') || (s[1] != '#'))
	{
		return false;
	}

	for (uint32_t i = 0U; i <= 6U; i++)
	{
		n = 0U;
		while ((p[n] != 0) && (p[n] != ',') && ((i < 6U) || (n < 8U)))
		{
			n++;
		}
		if (n > 10U)
		{
			break;
		}
		if (i == 0U)
		{
			field(w, "SEQ", "%.*s", (int)n, p);
		}
		else if (i <= 5U)
		{
			char label[4] = { 'A', (char)('0' + i), 0, 0 };
			if (n > 0U)
			{
				field(w, label, "%.*s", (int)n, p);
			}
		}
		else
		{
			for (uint32_t b = 0U; b < n; b++)
			{
				if ((p[b] != '0') && (p[b] != '1'))
				{
					n = b;
				}
			}
			if (n > 0U)
			{
				field(w, "BITS", "%.*s", (int)n, p);
			}
		}
		p += n;
		if (i < 6U)
		{
			if (*p != ',')
			{
				break;
			}
			p++;
		}
	}
	cut(s, 0U, (uint32_t)(p - s));
	return true;
}

// Raw GPS sentences ($GPRMC / $GPGGA, any talker)
static bool nmeaField(const char *s, uint32_t index, const char **f, uint32_t *len)
{
	while (index > 0U)
	{
		s = strchr(s, ',');
		if (s == NULL)
		{
			return false;
		}
		s++;
		index--;
	}
	*f = s;
	*len = strcspn(s, ",*");
	return true;
}

// "28.05" -> 280 (tenths)
static int nmeaTenths(const char *s)
{
	bool neg = (*s == '-');
	int v = 0;

	if (neg)
	{
		s++;
	}
	for (uint32_t i = 0U; (i < 6U) && isDigit(*s); i++)
	{
		v = ((v * 10) + (*s++ - '0'));
	}
	v *= 10;
	if ((s[0] == '.') && isDigit(s[1]))
	{
		v += (s[1] - '0');
	}
	return (neg ? -v : v);
}

static bool nmeaCoord(const char *s, uint32_t index, uint32_t degDigits, double *out)
{
	const char *v, *h;
	uint32_t vl, hl;

	if ((nmeaField(s, index, &v, &vl) == false) || (nmeaField(s, (index + 1U), &h, &hl) == false) ||
			(vl < (degDigits + 4U)) || (hl != 1U) || (allDigits(v, (degDigits + 2U)) == false) || (v[degDigits + 2U] != '.'))
	{
		return false;
	}

	double min = number(&v[degDigits], 2U);
	double scale = 0.1;
	for (uint32_t i = (degDigits + 3U); (i < vl) && isDigit(v[i]); i++)
	{
		min += ((v[i] - '0') * scale);
		scale /= 10.0;
	}
	*out = (number(v, degDigits) + (min / 60.0));
	if ((h[0] == 'S') || (h[0] == 'W'))
	{
		*out = -*out;
	}
	return ((h[0] == 'N') || (h[0] == 'S') || (h[0] == 'E') || (h[0] == 'W'));
}

static bool nmea(fieldWriter_t *w, aprsRxDecoded_t *d, char *s)
{
	const char *f;
	uint32_t len;

	if ((s[0] != '$') || (strlen(s) < 7U) || (s[6] != ','))
	{
		return false;
	}

	bool rmc = (strncmp(&s[3], "RMC", 3) == 0);

	if (((rmc == false) && (strncmp(&s[3], "GGA", 3) != 0)) || (nmeaCoord(s, (rmc ? 3U : 2U), 2U, &d->lat) == false) ||
			(nmeaCoord(s, (rmc ? 5U : 4U), 3U, &d->lon) == false) || (fabs(d->lat) > 90.0) || (fabs(d->lon) > 180.0))
	{
		return false;
	}
	d->hasPos = true;

	if (nmeaField(s, 1U, &f, &len) && (len >= 6U) && allDigits(f, 6U))
	{
		field(w, "TIME", "%.2s:%.2s:%.2s UTC", f, &f[2], &f[4]);
	}
	if (rmc)
	{
		if (nmeaField(s, 7U, &f, &len) && (len > 0U))
		{
			field(w, "SPD", "%dkm/h", roundDiv((nmeaTenths(f) * 463), 2500));
		}
		if (nmeaField(s, 8U, &f, &len) && (len > 0U))
		{
			field(w, "CRS", "%03d", (roundDiv(nmeaTenths(f), 10) % 360));
		}
	}
	else if (nmeaField(s, 9U, &f, &len) && (len > 0U))
	{
		field(w, "ALT", "%dm", roundDiv(nmeaTenths(f), 10));
	}

	char *star = strchr(s, '*');
	if (star && (strlen(star) >= 3U))
	{
		cut(s, 0U, ((uint32_t)(star - s) + 3U)); // what follows the sentence
	}
	return true;
}

// --- Frame -----------------------------------------------------------------------------------
static bool isWeatherSymbol(const aprsRxPosition_t *pos)
{
	return (pos->symCode == '_');
}

static void decodePosition(fieldWriter_t *w, aprsRxDecoded_t *d, const aprsRxPosition_t *pos, const char *info, char *rest, bool micE)
{
	d->hasPos = (pos->killed == false);
	d->lat = pos->lat;
	d->lon = pos->lon;

	if (micE)
	{
		const char *radio = micERadio(rest);

		micEAltitude(w, rest);
		courseSpeed(w, pos);
		if (radio != NULL)
		{
			field(w, "RIG", "%s", radio);
		}
	}
	else if (isWeatherSymbol(pos))
	{
		int dir = -1, mph = -1;

		d->type = "WEATHER";
		if (pos->compressed)
		{
			char c = info[pos->commentPos - 3U], sp = info[pos->commentPos - 2U];

			if ((c >= '!') && (c <= 'z') && isB91(sp))
			{
				dir = ((c - 33) * 4);
				mph = (int)((pow(1.08, (sp - 33)) - 1.0) + 0.5);
			}
		}
		else if ((strlen(rest) >= 7U) && (rest[3] == '/'))
		{
			// The specification has this field in knots but the gust in mph; stations send both in mph
			bool hasDir = allDigits(rest, 3U), hasSpeed = allDigits(&rest[4], 3U);

			if ((hasDir || (strncmp(rest, "...", 3) == 0) || (strncmp(rest, "   ", 3) == 0)) &&
					(hasSpeed || (strncmp(&rest[4], "...", 3) == 0) || (strncmp(&rest[4], "   ", 3) == 0)))
			{
				dir = (hasDir ? number(rest, 3U) : -1);
				mph = (hasSpeed ? number(&rest[4], 3U) : -1);
				cut(rest, 0U, 7U);
			}
		}
		cut(rest, 0U, weather(w, rest, dir, mph, false));
	}
	else
	{
		if (pos->compressed)
		{
			char c = info[pos->commentPos - 3U], sp = info[pos->commentPos - 2U], t = info[pos->commentPos - 1U];

			if ((c != ' ') && isB91(c) && isB91(sp) && isB91(t))
			{
				if (((t - 33) & 0x18) == 0x10)
				{
					field(w, "ALT", "%dm", (int)((pow(1.002, (((c - 33) * 91) + (sp - 33))) * 0.3048) + 0.5));
				}
				else if (c == '{')
				{
					field(w, "RNG", "%dkm", (int)((2.0 * pow(1.08, (sp - 33)) * 1.609) + 0.5));
				}
				else
				{
					courseSpeed(w, pos);
				}
			}
		}
		else
		{
			if ((strlen(rest) >= 7U) && allDigits(rest, 3U) && (rest[3] == '/') && allDigits(&rest[4], 3U))
			{
				if (pos->speedKmh >= 0)
				{
					courseSpeed(w, pos);
				}
				if ((pos->speedKmh >= 0) || (strncmp(rest, "000/000", 7) == 0))
				{
					cut(rest, 0U, 7U);
				}
			}
			else
			{
				cut(rest, 0U, dataExtension(w, rest));
			}
		}
	}

	altitude(w, rest);
	base91Telemetry(w, rest);
	daoPosition(d, rest);
	frequency(w, rest);
}

void aprsRxDecode(const aprsRxFrame_t *frame, aprsRxDecoded_t *d, char *text, uint32_t textSize)
{
	aprsRxParsed_t p;
	aprsRxPosition_t pos;
	aprsRxMessage_t msg;
	char gate[APRS_RX_CALL_LEN];
	char *rest;

	memset(d, 0, sizeof(aprsRxDecoded_t));
	d->type = "UNKNOWN";

	// The rest is worked on at the end of the buffer (it only gets shorter), the fields go in front
	uint32_t restSize = (APRS_RX_STORED_LEN + 4U - 16U);

	fieldWriter_t w = { text, (textSize - restSize), 0U };
	text[0] = 0;
	rest = &text[textSize - restSize];
	rest[0] = 0;
	d->fields = text;
	d->rest = rest;

	if (aprsRxParse(frame, &p) == false)
	{
		strcpy(d->name, "?");
		d->type = "BAD HEADER";
		return;
	}

	strcpy(gate, p.src);
	bool thirdParty = ((p.infoLen > 0U) && (p.info[0] == '}'));
	bool broken = (aprsRxUnwrapThirdParty(&p) == false);

	strcpy(d->name, p.src);

	const char *info = (const char *)p.info;
	uint32_t len = p.infoLen;
	uint32_t from = 0U; // the rest starts here
	bool hasPos = ((broken == false) && aprsRxParsePosition(&p, &pos));
	char dti = ((len > 0U) ? info[0] : 0);
	bool micE = (hasPos && ((dti == '\'') || (dti == '`') || (dti == 0x1C) || (dti == 0x1D)));

	if (hasPos)
	{
		from = pos.commentPos;
		strcpy(d->name, pos.name);
	}

	// Printable copy. A NUL would end it early, bytes that cannot be shown become '.'
	uint32_t n = 0U;
	for (uint32_t i = from; (i < len) && (n < (restSize - 4U)); i++)
	{
		char c = info[i];
		rest[n++] = (((c >= 0x20) && (c <= 0x7E)) ? c : (((c == '\r') || (c == '\n')) ? '\n' : '.'));
	}
	while ((n > 0U) && (rest[n - 1U] == '\n'))
	{
		n--;
	}
	rest[n] = 0;
	for (uint32_t i = 0U; i < n; i++)
	{
		if (rest[i] == '\n')
		{
			rest[i] = ' ';
		}
	}

	if (hasPos)
	{
		d->type = (micE ? "MIC-E" : ((dti == ';') ? "OBJECT" : ((dti == ')') ? "ITEM" : "POSITION")));
		if (pos.killed)
		{
			field(&w, "STAT", "deleted");
		}
		if (micE)
		{
			micEStatus(&w, d, p.dstRaw);
		}
		decodePosition(&w, d, &pos, info, rest, micE);
		if ((dti == ';') || (dti == ')'))
		{
			field(&w, "FROM", "%s", p.src);
		}
		if ((dti == '/') || (dti == '@') || (dti == ';'))
		{
			const char *t = &info[(dti == ';') ? 11 : 1];

			if (timestamp(&w, t) == false)
			{
				field(&w, "TIME", "%.7s", t); // not understood: as received
			}
		}
	}
	else if (broken == false)
	{
		switch (dti)
		{
			case ':':
				if (aprsRxParseMessage(&p, &msg))
				{
					bool bulletin = ((strncmp(msg.addressee, "BLN", 3) == 0) || (strncmp(msg.addressee, "NWS", 3) == 0));

					d->type = (msg.isAck ? "ACK" : (msg.isRej ? "REJECT" : (bulletin ? "BULLETIN" : "MESSAGE")));
					field(&w, "TO", "%s", msg.addressee);

					// Number as received, with the reply-ack ("MM}AA") when there is one
					if (msg.isAck || msg.isRej)
					{
						field(&w, "NR", "%s", &rest[14]);
						rest[0] = 0;
					}
					else
					{
						cut(rest, 0U, 11U);
						char *id = (msg.msgId[0] ? strrchr(rest, '{') : NULL);
						if (id != NULL)
						{
							field(&w, "NR", "%s", (id + 1));
							*id = 0;
						}
					}
				}
				break;

			case '>':
				d->type = "STATUS";
				cut(rest, 0U, (((len >= 8U) && (info[7] == 'z') && timestamp(&w, &info[1])) ? 8U : 1U));
				break;

			case '_':
				if ((n >= 9U) && allDigits(&rest[1], 8U))
				{
					d->type = "WEATHER";
					field(&w, "TIME", "%.2s.%.2s. %.2s:%.2s", &rest[3], &rest[1], &rest[5], &rest[7]);
					cut(rest, 0U, 9U);
					cut(rest, 0U, weather(&w, rest, -1, -1, true));
				}
				break;

			case 'T':
				if (telemetry(&w, rest))
				{
					d->type = "TELEMETRY";
				}
				break;

			case '$':
				if (nmea(&w, d, rest))
				{
					d->type = "GPS";
				}
				break;

			case '?':
				d->type = "QUERY";
				break;

			case '{':
				d->type = "USER DATA";
				break;

			default:
				break;
		}
	}

	if (thirdParty)
	{
		if (broken)
		{
			d->type = "THIRD PARTY";
		}
		else
		{
			field(&w, "VIA", "%s", gate);
		}
	}

	// Spaces left around the parts taken out
	uint32_t lead = strspn(rest, " ");
	cut(rest, 0U, lead);
	n = strlen(rest);
	while ((n > 0U) && (rest[n - 1U] == ' '))
	{
		rest[--n] = 0;
	}
	if (frame->truncated)
	{
		strcpy(&rest[n], "..."); // the end of the frame was not kept
	}
}
