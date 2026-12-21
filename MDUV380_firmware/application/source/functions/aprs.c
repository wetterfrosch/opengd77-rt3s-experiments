/*
 * Copyright (C) 2023-2025 Roger Clark, VK3KYY / G4KYF
 *                         Daniel Caujolle-Bert, F1RMB
 *
 *
 *
 * Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions
 * are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer
 *    in the documentation and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its contributors may be used to endorse or promote products derived
 *    from this software without specific prior written permission.
 *
 * 4. Use of this source code or binary releases for commercial purposes is strictly forbidden. This includes, without limitation,
 *    incorporation in a commercial product or incorporation into a product or project which allows commercial use.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON
 * ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE
 * USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 */

#if !defined(PLATFORM_GD77S)

#include "main.h"
#include "functions/settings.h"
#include "user_interface/uiLocalisation.h"
#include "user_interface/uiUtilities.h"
#include "interfaces/clockManager.h"
#if defined(PLATFORM_MDUV380)
#include "interfaces/adc.h"
#include "interfaces/i2s.h"
#endif
#include "functions/rxPowerSaving.h"

#if defined(CPU_MK22FN512VLL12)
#include "fsl_ftm.h"
#else // CPU_MK22FN512VLL12
#if !defined(PLATFORM_MD9600)
#include "hardware/AT1846S.h"
#endif
#endif // CPU_MK22FN512VLL12
#include "functions/aprs.h"
#include "functions/aprsSchedule.h"
#include "functions/dmrSms.h"
#include "interfaces/i2s.h"
#include "hardware/HR-C6000.h"
#include "functions/satellite.h"
#if defined(HAS_GPS)
#include "interfaces/gps.h"
#endif
#include "user_interface/menuSystem.h"
#include "user_interface/uiEmcom.h"
#if defined(HAS_EVENT_LOG)
#include "functions/eventLog.h"
#endif

#define AX25_PACKET_BUFFER_SIZE        256U
#define SMART_BEACONING_SPEED_MIN       54U // more than 1km/h (0.5399568034557235 kn == 1km/h)
#define APRS_DESTINATION            "APOG77" // MAX 6 char (excluding terminator)
#define APRS_CONFIG_SATELLITE            0U
#define APRS_CONFIG_BEACON              1U
#define APRS_ANTI_COLLISION_MS_MAX    2000U
#define APRS_USE_COURSETO_FOR_BEARING     1


#if defined(CPU_MK22FN512VLL12)
// On MK22, isnan macro has a bug, circumvent it
#undef isnan
#define isnan(x) (__builtin_isnan(x))

// On MK22, round() doesn't exist, __builtin_round() is also not functionnal
// from newlib-cygwin:
//    https://sourceware.org/git/gitweb.cgi?p=newlib-cygwin.git;a=blob;f=newlib/libm/common/s_round.c;hb=master
typedef union
{
		double value;
		struct
		{
				uint32_t lsw;
				uint32_t msw;
		} parts;
} ieee_double_shape_type;

#define EXTRACT_WORDS(ix0,ix1,d)         \
		do {                             \
			ieee_double_shape_type ew_u; \
			ew_u.value = (d);            \
			(ix0) = ew_u.parts.msw;      \
			(ix1) = ew_u.parts.lsw;      \
		} while (0)

#define INSERT_WORDS(d,ix0,ix1)          \
		do {                             \
			ieee_double_shape_type iw_u; \
			iw_u.parts.msw = (ix0);      \
			iw_u.parts.lsw = (ix1);      \
			(d) = iw_u.value;            \
		} while (0)

double round(double x)
{
	/* Most significant word, least significant word. */
	int32_t msw, exponent_less_1023;
	uint32_t lsw;

	EXTRACT_WORDS(msw, lsw, x);

	/* Extract exponent field. */
	exponent_less_1023 = ((msw & 0x7ff00000) >> 20) - 1023;

	if (exponent_less_1023 < 20)
	{
		if (exponent_less_1023 < 0)
		{
			msw &= 0x80000000;
			if (exponent_less_1023 == -1)
				/* Result is +1.0 or -1.0. */
				msw |= ((int32_t)1023 << 20);
			lsw = 0;
		}
		else
		{
			uint32_t exponent_mask = 0x000fffff >> exponent_less_1023;
			if ((msw & exponent_mask) == 0 && lsw == 0)
				/* x in an integral value. */
				return x;

			msw += 0x00080000 >> exponent_less_1023;
			msw &= ~exponent_mask;
			lsw = 0;
		}
	}
	else if (exponent_less_1023 > 51)
	{
		if (exponent_less_1023 == 1024)
			/* x is NaN or infinite. */
			return x + x;
		else
			return x;
	}
	else
	{
		uint32_t exponent_mask = 0xffffffff >> (exponent_less_1023 - 20);
		uint32_t tmp;

		if ((lsw & exponent_mask) == 0)
			/* x is an integral value. */
			return x;

		tmp = lsw + (1 << (51 - exponent_less_1023));
		if (tmp < lsw)
			msw += 1;
		lsw = tmp;

		lsw &= ~exponent_mask;
	}
	INSERT_WORDS(x, msw, lsw);

	return x;
}
#endif

typedef struct
{
	uint8_t                      packetBuffer[AX25_PACKET_BUFFER_SIZE];
	uint16_t                     packetBufferBitPosition;
	uint16_t                     bitStuffingCounter;
	uint16_t                     crc;
	bool                         currentBitNRZI;
	bool                         baudIs300;
} AX25Encoder_t;

// Beaconing

typedef struct
{
	double                       latitude;
	double                       longitude;
} aprsBeaconingCoordinates_t;

typedef struct
{
	uint32_t                     time; // ms
	uint16_t                     bearing; // hundredth degree
	uint16_t                     speed; // hundredth of knots
	aprsBeaconingCoordinates_t   coords;
} aprsBeaconingLocation_t;

typedef struct
{
	ticksTimer_t                 checkTimer;
	ticksTimer_t                 nextBeaconTimer;
	aprsSchedule_t               fixedSchedule;

#if defined(APRS_USE_COURSETO_FOR_BEARING)
	aprsBeaconingCoordinates_t   previousBearingPosition;
	uint16_t                     currentCourse;
#endif

	aprsBeaconingLocation_t      currentLocation;
	aprsBeaconingLocation_t      previousLocation;

	CodeplugAPRSConfig_t        aprsConfig[APRS_CONFIG_BEACON + 1];

	double                       fixedLocationLat;
	double                       fixedLocationLon;

#if defined(RATE_MESSAGE_FEATURE)
	uint8_t                      rateMessageCount;
#endif

	bool                         triggerBeaconing;
	uint8_t                      decayMult; // 1 to 32

	aprsBeaconingSettings_t      settings;

	bool                         hasDoneQSY;
	uint8_t                      beaconingFailureCounter;
	bool                         scanWasActive;
	bool                         fixedScheduleBeaconTx; // In-flight beacon for the current fixed schedule
	uint8_t                      waitReason;      // aprsBeaconWait_t, see aprsBeaconingUpdateWait()
	uint8_t                      sendFailReason;  // aprsBeaconWait_t of the last aprsBeaconingSendBeacon() refusal
	uint32_t                     waitSinceMs;     // 0: not waiting
	uint32_t                     busyRefreshMs;   // last stale busy refresh
	bool                         waitLogged;
}  aprsBeaconingData_t;

typedef struct
{
	uint32_t rxFreq;
	uint32_t txFreq;
	uint16_t rxTone;
	uint8_t  chMode;
	bool     wideBW;
} aprsChannelSettingsInUse_t;

aprsBeaconingData_t aprsBcnData =
{
	.checkTimer = { 0U, 0U },
	.nextBeaconTimer = { 0U, 0U },
#if defined(APRS_USE_COURSETO_FOR_BEARING)
	.previousBearingPosition = { 0.0, 0.0 },
	.currentCourse = 0U,
#endif
	.currentLocation = { .time = 0U, .coords = { .latitude = 0.0, .longitude = 0.0 }, .bearing = UINT16_MAX, .speed = 0U },
	.previousLocation = { .time = 0U, .coords = { .latitude = 0.0, .longitude = 0.0 }, .bearing = UINT16_MAX, .speed = 0U },
	.fixedLocationLat = NAN,
	.fixedLocationLon = NAN,
#if defined(RATE_MESSAGE_FEATURE)
	.rateMessageCount = 0U,
#endif
	.triggerBeaconing = false,
	.decayMult = APRS_BEACON_DECAY_MULT_MIN,
	.settings =
	{
		.state = (APRS_BEACONING_STATE_LOCATION_FROM_CHANNEL | APRS_BEACONING_STATE_DECAY_ALGO_ENABLED | APRS_BEACONING_STATE_COMPRESSED_FORMAT),
		.mode = APRS_BEACONING_MODE_OFF,
		.initialInterval = APRS_BEACON_INITIAL_INTERVAL_DEFAULT, // Offset in initialIntervals[]
#if defined(RATE_MESSAGE_FEATURE)
		.messageInterval = APRS_BEACON_MESSAGE_INTERVAL_DEFAULT,
#endif
		.power = 0U,
		.globalConfigIndex = 0U,
		.smart =
		{
			.slowRate = APRS_SMART_BEACON_SLOW_RATE_DEFAULT,
			.fastRate = APRS_SMART_BEACON_FAST_RATE_DEFAULT,
			.lowSpeed = APRS_SMART_BEACON_LOW_SPEED_DEFAULT,
			.highSpeed = APRS_SMART_BEACON_HIGH_SPEED_DEFAULT,
			.turnAngle = APRS_SMART_BEACON_TURN_ANGLE_DEFAULT,
			.turnSlope = APRS_SMART_BEACON_TURN_SLOPE_DEFAULT,
			.turnTime = APRS_SMART_BEACON_TURN_TIME_DEFAULT,
		}
	},
	.hasDoneQSY = false,
	.beaconingFailureCounter = 0U
};

const uint16_t initialIntervalsInSecs[APRS_BEACON_INITIAL_INTERVAL_MAX + 1] = { 12U, 30U, 60U, 120U, 180U, 300U, 600U, 1200U, 1800U, 3600U };

static char myCall[16];
static int lenBytes = 0;
static volatile uint32_t lastTone;
static volatile int bytePos = 0;
static volatile int bitPos = 0;
static volatile uint8_t dataByte;
static AX25Encoder_t encoderData;
static CodeplugAPRSConfig_t channelMessageConfig;
static uint8_t channelMessageConfigIndex;
static bool channelMessageConfigValid;

volatile aprsSendProgress_t aprsTxProgress = APRS_TX_IDLE; // used in the ISR
static int16_t digiSavedPowerLevel = -1; // Fork: channel power level to restore after a digipeated frame


static bool aprsBeaconingStateEnabled(aprsBeaconingStates_t s);
static bool aprsBeaconingLocationIsValid(const aprsBeaconingLocation_t *location);
static void enqueueCharNrzi(AX25Encoder_t *encoderData, uint8_t data, bool useBitStuffing);

static void enqueueBit(AX25Encoder_t *encoderData, bool data)
{
	if ((encoderData->packetBufferBitPosition / 8U) >= AX25_PACKET_BUFFER_SIZE)
	{
		return; // Fork: never write past the buffer (the frame is cut, its FCS fails)
	}

	if (data)
	{
		encoderData->packetBuffer[encoderData->packetBufferBitPosition / 8U] |= 0x01 << (encoderData->packetBufferBitPosition % 8U);
	}
	encoderData->packetBufferBitPosition++;
}

static void updateCRC(AX25Encoder_t *encoderData, bool dataBit)
{
	uint16_t crcXorDataBit = (encoderData->crc ^ dataBit);

	encoderData->crc >>= 1;

	if (crcXorDataBit & 0x01)
	{
		encoderData->crc ^= 0x8408;
	}
}

static void enqueueCRC(AX25Encoder_t *encoderData)
{
	uint8_t crc_lo = (encoderData->crc ^ 0xff);
	uint8_t crc_hi = ((encoderData->crc >> 8) ^ 0xff);

	enqueueCharNrzi(encoderData, crc_lo, true);
	enqueueCharNrzi(encoderData, crc_hi, true);
}

static void enqueuePadOfLength(AX25Encoder_t *encoderData, uint8_t len)
{
	for (uint8_t j = 0; j < len; j++)
	{
		enqueueCharNrzi(encoderData, (' ' << 1), true);
	}
}

static void enqueueCharNrzi(AX25Encoder_t *encoderData, uint8_t data, bool useBitStuffing)
{
	bool currentBit;

	for (uint8_t i = 0; i < 8U; i++)
	{
		currentBit = (data & 0x01);

		updateCRC(encoderData, currentBit);

		if (currentBit)
		{
			enqueueBit(encoderData, encoderData->currentBitNRZI);
			encoderData->bitStuffingCounter++;

			if (useBitStuffing && (encoderData->bitStuffingCounter == 5))
			{
				encoderData->currentBitNRZI ^= 1;
				enqueueBit(encoderData, encoderData->currentBitNRZI);

				encoderData->bitStuffingCounter = 0U;
			}
		}
		else
		{
			encoderData->currentBitNRZI ^= 1;
			enqueueBit(encoderData, encoderData->currentBitNRZI);

			encoderData->bitStuffingCounter = 0U;
		}

		data >>= 1;
	}
}

static void enqueueString(AX25Encoder_t *encoderData, const char *str)
{
	uint8_t i = 0;

	while (str[i] != 0)
	{
		enqueueCharNrzi(encoderData, str[i], true);
		i++;
	};
}

static void enqueueFlagOfLength(AX25Encoder_t *encoderData, uint8_t len)
{
	for (uint8_t i = 0; i < len; i++)
	{
		enqueueCharNrzi(encoderData, 0x7E, false); // 0x7E flag
	}
}

static void enqueueHeader(AX25Encoder_t *encoderData, const CodeplugAPRSConfig_t *aprsConfig)
{
	//int len = MIN(strlen(APRS_DESTINATION), 6U);

	for (uint32_t i = 0; i < strlen(APRS_DESTINATION); i++)
	{
		enqueueCharNrzi(encoderData, (APRS_DESTINATION[i] << 1), true);
	}

	//if (len < 6U)
	//{
	//	enqueuePadOfLength(encoderData, (6U - len));
	//}

	enqueueCharNrzi(encoderData, ('0' << 1), true);

	uint8_t len = MIN(strlen(myCall), 6U);

	for (uint8_t i = 0; i < len; i++)
	{
		enqueueCharNrzi(encoderData, (myCall[i] << 1), true);
	}

	if (len < 6U)
	{
		enqueuePadOfLength(encoderData, (6U - len));
	}

	enqueueCharNrzi(encoderData, ((aprsConfig->senderSSID + '0') << 1), true);

	uint8_t numPaths = ((strlen(aprsConfig->paths[1].name) == 0) ? 1U : 2U);

	for (uint8_t p = 0; p < numPaths; p++)
	{
		len = MIN(strlen(aprsConfig->paths[p].name), 6U);

		for (uint8_t i = 0; i < len; i++)
		{
			enqueueCharNrzi(encoderData, (aprsConfig->paths[p].name[i] << 1), true);
		}

		if (len < 6U)
		{
			enqueuePadOfLength(encoderData, (6U - len));
		}

		uint8_t isEnd = (p == (numPaths - 1)) ? 1U : 0U;

		enqueueCharNrzi(encoderData, (((aprsConfig->paths[p].SSID + '0') << 1) + isEnd), true);
	}

	enqueueCharNrzi(encoderData, 0x03, true);
	enqueueCharNrzi(encoderData, 0xF0, true);
}

static void enqueuePayload(AX25Encoder_t *encoderData, const CodeplugAPRSConfig_t *aprsConfig, const char *latStr, const char *lonStr, const char *courseAndSpeed, const aprsChannelSettingsInUse_t *channelSettings, bool fromSatScreen)
{
	static const uint8_t DT_POS = '!';
	uint8_t symbol = (aprsConfig->iconIndex + '!'); //'+'; // + = cross symbol. Y = yacht etc
	uint8_t symTable = ((aprsConfig->iconTable == 0) ? '/' : '\\'); //' = secondary table
	bool hasComment = (aprsConfig->comment[0] != 0);

	enqueueCharNrzi(encoderData, DT_POS, true);

	if (aprsBeaconingStateEnabled(APRS_BEACONING_STATE_COMPRESSED_FORMAT))
	{
		enqueueCharNrzi(encoderData, symTable, true);
		enqueueString(encoderData, latStr);
		enqueueString(encoderData, lonStr);
		enqueueCharNrzi(encoderData, symbol, true);
		enqueueString(encoderData, (courseAndSpeed ? courseAndSpeed : "  "));
		enqueueCharNrzi(encoderData, (courseAndSpeed ? (/*0x26 (Other)*/ 0x3E /* (RMC)*/ + '!') : '!'), true);
	}
	else
	{
		enqueueString(encoderData, latStr);
		enqueueCharNrzi(encoderData, symTable, true);
		enqueueString(encoderData, lonStr);
		enqueueCharNrzi(encoderData, symbol, true);

		if (courseAndSpeed != NULL)
		{
			enqueueString(encoderData, courseAndSpeed);
		}
	}

	if ((fromSatScreen == false) &&
			(aprsConfig->flags & CODEPLUG_APRS_CONFIG_FLAG_TRANSMIT_QSY_INFO) && (aprsConfig->txFrequency != 0U))
	{
		uint32_t rxFrequency = channelSettings->rxFreq / 100U;
		uint32_t txFrequency = channelSettings->txFreq / 100U;
		int32_t offsetValue = (txFrequency - rxFrequency);
		bool cssEnabled = ((channelSettings->chMode == RADIO_MODE_ANALOG) && (channelSettings->rxTone != CODEPLUG_CSS_TONE_NONE));
		bool wideBW = channelSettings->wideBW;
		uint32_t fMHz = (uint32_t)(rxFrequency * 1E-3);
		uint32_t fKHz = (rxFrequency - (fMHz * 1000U));
		char cssStr[6U] = { ' ', (wideBW ? 'T' : 't'), 'o', 'f', 'f', 0 }; // " Toff"
		char freqStr[23U]; // "FFF.FFFMHz Toff +000 "

		// There is a limit of 9.90MHz, as the document I found stated (why no 9.99MHz, no idea).
		if (abs(offsetValue) > 9900)
		{
			offsetValue = 0;
		}

		if (cssEnabled)
		{
			CodeplugCSSTypes_t RxCSSType = codeplugGetCSSType(channelSettings->rxTone);

			if (RxCSSType == CSS_TYPE_CTCSS)
			{
				snprintf(cssStr, sizeof(cssStr), " %c%03u", (wideBW ? 'C' : 'c'), (channelSettings->rxTone / 10U));
			}
			else if (RxCSSType & CSS_TYPE_DCS)
			{
				snprintf(cssStr, sizeof(cssStr), " %c%03X", (wideBW ? 'D' : 'd'), (channelSettings->rxTone & ~CSS_TYPE_DCS_MASK));
			}
		}

		// Even if the offset is equal to zero, and no CSS is set,
		// we send that information, which permits to give the bandwidth information
		snprintf(freqStr, sizeof(freqStr), "%03u.%03uMHz%s %c%03d%c", fMHz, fKHz, cssStr,
				(offsetValue < 0 ? '-' : '+'), abs((offsetValue / 10)), (hasComment ? ' ' : 0));

		enqueueString(encoderData, freqStr);
	}

	if (hasComment)
	{
		enqueueString(encoderData, aprsConfig->comment);
	}
}

static void aprsTxEnded(void)
{
#if defined(CPU_MK22FN512VLL12)
	trxSelectVoiceChannel(AT1846_VOICE_CHANNEL_MIC);
	audioAmpDisable(AUDIO_AMP_CHANNEL_RF);
#else // CPU_MK22FN512VLL12
#if defined(PLATFORM_MD9600)
	trxDTMFoff(true);
	trxSelectVoiceChannel(AT1846_VOICE_CHANNEL_MIC);
#else // PLATFORM_MD9600
	AT1846sWriteTone1Reg(0);

	audioAmpDisable(AUDIO_AMP_CHANNEL_RF);
	HAL_GPIO_WritePin(RX_AUDIO_MUX_GPIO_Port, RX_AUDIO_MUX_Pin, GPIO_PIN_SET);
#if defined(PLATFORM_MDUV380)
	// APRS TX borrows this register for tone level; restore FM RX's knob gain.
	radioSetFMRxAudioGain(lastVolume); // the applied volume (follows the volume lock)
#else
	radioWriteReg2byte(0x44, 0x06, 0xCC); // set back to FM default
#endif

	trxSelectVoiceChannel(AT1846_VOICE_CHANNEL_MIC);
#endif // PLATFORM_MD9600
	HRC6000SetMic(true);
#endif // CPU_MK22FN512VLL12
}

static void aprsConvertAndSplitCoord(double coord, bool isAmbiguous, uint32_t *degrees, uint32_t *minutesIntegral, uint32_t *minutesFractional)
{
	*degrees = (uint32_t)coord;

	double minutes = ((coord - (double)*degrees) * 60.0);
	double minutesIntegralDouble;

	if (isAmbiguous)
	{
		minutes += 0.000000001;
	}

	*minutesFractional = (uint32_t)abs((int)(modf(minutes, &minutesIntegralDouble) * 100));
	*minutesIntegral = (uint32_t)(minutesIntegralDouble);
}

static void aprsCompressLatitude(double lat, char *str)
{
	int latRes;
	int lat0, lat1, lat2, lat3;

	latRes = (int)round(380926.0 * (90.0 - lat));

	lat0 = (latRes / (91 * 91 * 91));
	latRes -= (lat0 * (91 * 91 * 91));

	lat1 = (latRes / (91 * 91));
	latRes -= (lat1 * (91 * 91));

	lat2 = (latRes / 91);
	latRes -= (lat2 * 91);

	lat3 = latRes;

	str[0] = (lat0 + '!');
	str[1] = (lat1 + '!');
	str[2] = (lat2 + '!');
	str[3] = (lat3 + '!');
	str[4] = 0;
}

static void aprsCompressLongitude(double lon, char *str)
{
	int lonRes;
	int lon0, lon1, lon2, lon3;

	lonRes = (int)round(190463.0 * (180.0 + lon));

	lon0 = (lonRes / (91 * 91 * 91));
	lonRes -= (lon0 * (91 * 91 * 91));

	lon1 = (lonRes / (91 * 91));
	lonRes -= (lon1 * (91 * 91));

	lon2 = (lonRes / 91);
	lonRes -= (lon2 * 91);

	lon3 = lonRes;

	str[0] = (lon0 + '!');
	str[1] = (lon1 + '!');
	str[2] = (lon2 + '!');
	str[3] = (lon3 + '!');
	str[4] = 0;
}

static void enqueuePositionPayload(const CodeplugAPRSConfig_t *config, const aprsChannelSettingsInUse_t *channelSettings, bool fromSatScreen)
{
	const aprsBeaconingLocation_t *previousLocation = &aprsBcnData.previousLocation;
	const aprsBeaconingLocation_t *currentLocation = &aprsBcnData.currentLocation;
	double lat;
	double lon;
	char latStr[16];
	char lonStr[16];
	char courseSpeedStr[16];
	bool courseAndSpeed = false;
	bool usePosition = ((config->flags & CODEPLUG_APRS_CONFIG_FLAG_USE_POSITION) != 0);
	bool gpsAndLocationAreValid = ((fromSatScreen == false) && (usePosition == false) &&
			aprsBeaconingStateEnabled(APRS_BEACONING_STATE_HAS_GPS_FIX) &&
			aprsBeaconingLocationIsValid(previousLocation) && aprsBeaconingLocationIsValid(currentLocation));

	if (usePosition)
	{
		uint32_t lat24bits, lon24bits;

		lat24bits = ((config->latitude[2] << 16) | ( config->latitude[1] << 8) | config->latitude[0]);
		lat = latLonFixed24ToDouble(lat24bits);

		lon24bits = ((config->longitude[2] << 16) | (config->longitude[1] << 8) | config->longitude[0]);
		lon = latLonFixed24ToDouble(lon24bits);
	}
	else
	{
		lat = currentLocation->coords.latitude;
		lon = currentLocation->coords.longitude;
	}

	uint8_t ambiguity = (config->flags & CODEPLUG_APRS_CONFIG_FLAG_AMBIGUITY_MASK) >> 5;
	if (ambiguity != 0U)
	{
		double ambCoeff;

		switch (ambiguity)
		{
			case 1U: //0.0005 deg
				ambCoeff = 5000.0;
				break;
			case 2U: //0.001 deg
				ambCoeff = 1000.0;
				break;
			case 3U: //0.005 deg
				ambCoeff = 500.0;
				break;
			case 4U: //0.01 deg
				ambCoeff = 100.0;
				break;
			case 5U: //0.05 deg
				ambCoeff = 50.0;
				break;
			case 6U: //0.1 deg
				ambCoeff = 10.0;
				break;
			case 7U: //0.5 deg
				ambCoeff = 5.0;
				break;
			default:
				ambCoeff = 1;
				break;
		}

		// Fork: the centre of the grid cell, not its corner: the (int) truncation put every
		// masked position up to a whole cell south-west of the station (e.g. 48 km at 0.5 deg).
		lat = ((floor(lat * ambCoeff) + 0.5) / ambCoeff);
		lon = ((floor(lon * ambCoeff) + 0.5) / ambCoeff);
	}

	if (aprsBeaconingStateEnabled(APRS_BEACONING_STATE_COMPRESSED_FORMAT))
	{
		aprsCompressLatitude(lat, latStr);
		aprsCompressLongitude(lon, lonStr);

		if (gpsAndLocationAreValid)
		{
			// Altitude ?

			if (currentLocation->speed > 0)
			{
				int iSpeed = (int)(currentLocation->speed * 1E-2);
				int iCourse = (int)(currentLocation->bearing * 1E-2);
				int c; // speed
				int s; // course

				// Course
				c = (iCourse / 4);

				if (c < 0)
				{
					c += 90;
				}

				if (c >= 90)
				{
					c -= 90;
				}

				c += '!';

				// Speed
				s = (int)round(log(iSpeed + 1.0) / log(1.08));
				s += '!';

				courseSpeedStr[0] = c;
				courseSpeedStr[1] = s;
				courseSpeedStr[2] = 0;
				courseAndSpeed = true;
			}

		}
	}
	else
	{
		uint32_t latDeg, lonDeg;
		uint32_t latMinsInt, lonMinsInt;
		uint32_t latMinsDecimal, lonMinsDecimal;
		bool latHemisphere = (lat >= 0.0);
		bool lonHemisphere = (lon >= 0.0);

		lat = fabs(lat);
		lon = fabs(lon);

		aprsConvertAndSplitCoord(lat, (ambiguity > 3), &latDeg, &latMinsInt, &latMinsDecimal);
		aprsConvertAndSplitCoord(lon, (ambiguity > 3), &lonDeg, &lonMinsInt, &lonMinsDecimal);

		snprintf(latStr, 16, "%02u%02u.%02u%c", latDeg, latMinsInt, latMinsDecimal, latHemisphere ? 'N' : 'S');
		snprintf(lonStr, 16, "%03u%02u.%02u%c", lonDeg, lonMinsInt, lonMinsDecimal, lonHemisphere ? 'E' : 'W');

		if (gpsAndLocationAreValid)
		{
			// Altitude ?

			if (currentLocation->speed > 0)
			{
				snprintf(courseSpeedStr, 16, "%03u/%03u", (uint16_t)(currentLocation->bearing * 1E-2), (uint16_t)(currentLocation->speed * 1E-2));
				courseAndSpeed = true;
			}
		}
	}

	enqueuePayload(&encoderData, config, latStr, lonStr, (courseAndSpeed ? courseSpeedStr : NULL), channelSettings, fromSatScreen);
}

// Starts the AFSK bit stream of the frame in encoderData (flags, frame, FCS, flags already queued).
static void aprsStartBitStream(bool baudIs300, bool silently)
{
#if defined(PLATFORM_MD9600)
	UNUSED_PARAMETER(silently);
#endif
	lenBytes = encoderData.packetBufferBitPosition / 8;
	bytePos = 0;
	bitPos = 0;
	lastTone = 0xFFFFFFFF;

	encoderData.baudIs300 = baudIs300;

#if defined(CPU_MK22FN512VLL12)
	ftm_config_t ftmInfo;
	FTM_GetDefaultConfig(&ftmInfo);
	ftmInfo.prescale = kFTM_Prescale_Divide_4;
	FTM_Init(FTM1, &ftmInfo);
	FTM_SetTimerPeriod(FTM1, USEC_TO_COUNT((!encoderData.baudIs300 ? 833U : 3333U), (CLOCK_GetFreq(kCLOCK_BusClk) / 4)));//use 2087U instead of 833 if in HS_RUN clock speed mode
	FTM_EnableInterrupts(FTM1, kFTM_TimeOverflowInterruptEnable);

	GPIO_PinWrite(GPIO_RX_audio_mux, Pin_RX_audio_mux, 1);

	if (silently)
	{
		audioAmpDisable(AUDIO_AMP_CHANNEL_RF);
	}
	else
	{
		audioAmpEnable(AUDIO_AMP_CHANNEL_RF);
	}
	AT1846sWriteTone1Reg(lastTone);
	trxSelectVoiceChannel(AT1846_VOICE_CHANNEL_TONE1);

	aprsTxProgress = APRS_TX_IN_PROGRESS;

	EnableIRQ(FTM1_IRQn);
	FTM_StartTimer(FTM1, kFTM_SystemClock);
#else // CPU_MK22FN512VLL12
	htim6.Instance = TIM6;
	htim6.Init.Prescaler = encoderData.baudIs300 ? 7 : 1; // 7 gives 300 baud. 1 gives 1200 baud
	htim6.Init.CounterMode = TIM_COUNTERMODE_UP;

#if defined(PLATFORM_MD9600)
	htim6.Init.Period = 15000;
#else // PLATFORM_MD9600
	htim6.Init.Period = 30000;
#endif // PLATFORM_MD9600

	htim6.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
	if (HAL_TIM_Base_Init(&htim6) != HAL_OK)
	{
		Error_Handler();
	}

	TIM_MasterConfigTypeDef sMasterConfig = { 0 };
	sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
	sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
	if (HAL_TIMEx_MasterConfigSynchronization(&htim6, &sMasterConfig) != HAL_OK)
	{
		Error_Handler();
	}

	HRC6000SetMic(false);

#if defined(PLATFORM_MD9600)
	uint32_t lastTone = 1;
	trxSetTone1(lastTone);
#else // PLATFORM_MD9600
	uint32_t lastTone = 0;
	AT1846sWriteTone1Reg(lastTone);
	trxSelectVoiceChannel(AT1846_VOICE_CHANNEL_TONE1);

	int volume = getVolumeControl() + 30;

#if defined(PLATFORM_MDUV380)
	// APRS TX reuses AT1846S register 0x44 for tone level. Stop the
	// upstream I2S capture and release its stock-gain override first.
	i2sAprsRxStop();
	radioSetFMRxAudioCaptureActive(false);
#endif

	if (volume >= 0)
	{
		radioWriteReg2byte(0x44, 0x06, volume);
		HAL_GPIO_WritePin(RX_AUDIO_MUX_GPIO_Port, RX_AUDIO_MUX_Pin, GPIO_PIN_RESET);

		if (silently)
		{
			audioAmpDisable(AUDIO_AMP_CHANNEL_RF);
		}
		else
		{
			audioAmpEnable(AUDIO_AMP_CHANNEL_RF);
		}
	}
#endif // PLATFORM_MD9600

	aprsTxProgress = APRS_TX_IN_PROGRESS;
	HAL_TIM_Base_Start_IT(&htim6);
#endif // CPU_MK22FN512VLL12
}

static void aprsSendPacket(const CodeplugAPRSConfig_t *config, const aprsChannelSettingsInUse_t *channelSettings, bool fromSatScreen, const char *info)
{
#if ! defined(PLATFORM_MD9600)
	bool beaconingSilently = ((config->flags & CODEPLUG_APRS_CONFIG_FLAG_BEACONING_SILENTLY) != 0);
#endif

	encoderData.bitStuffingCounter = 0;
	encoderData.currentBitNRZI = false;
	memset(encoderData.packetBuffer, 0, AX25_PACKET_BUFFER_SIZE);
	encoderData.packetBufferBitPosition = 0;

	codeplugGetRadioName(myCall);
	myCall[6] = 0; //truncate to 6 chars max

	enqueueFlagOfLength(&encoderData, 16U);
	encoderData.crc = 0xFFFF; // CRC starts after the preamble.
	enqueueHeader(&encoderData, config);
	if (info != NULL)
	{
		enqueueString(&encoderData, info);
	}
	else
	{
		enqueuePositionPayload(config, channelSettings, fromSatScreen);
	}
	enqueueCRC(&encoderData);
	enqueueFlagOfLength(&encoderData, 3U);

#if defined(PLATFORM_MD9600)
	aprsStartBitStream(false, false);
#else // PLATFORM_MD9600
	aprsStartBitStream(((config->flags & CODEPLUG_APRS_CONFIG_FLAG_300_BAUDS) != 0), beaconingSilently);
#endif // PLATFORM_MD9600
}

void aprsBitStreamSender(void)
{
	uint32_t newTone;

	if (aprsTxProgress != APRS_TX_IN_PROGRESS)
	{
		return;
	}

	if (bitPos % 8 == 0)
	{
		dataByte = encoderData.packetBuffer[bytePos];
		bytePos++;

		if (bytePos == lenBytes)
		{
//			AT1846SWriteTone1Reg(0);
			// just stop the ISR and flag that the data has been sent.

#if defined(CPU_MK22FN512VLL12)
			FTM_StopTimer(FTM1);
			DisableIRQ(FTM1_IRQn);
#else // CPU_MK22FN512VLL12
			HAL_TIM_Base_Stop_IT(&htim6);
#endif // CPU_MK22FN512VLL12

			aprsTxProgress = APRS_TX_FINISHED;			// Tell the foreground we've finished, so it can do the speaker and other stuff
			return;
		}
	}

#if defined(CPU_MK22FN512VLL12)
	newTone = (encoderData.baudIs300 ? 16000 : 12000) + ((dataByte & 0x01) ? (encoderData.baudIs300 ? 2000 : 10000) : 0);

	if (newTone != lastTone)
	{
		AT1846sWriteTone1Reg(newTone);
	}
#else // CPU_MK22FN512VLL12
#if defined(PLATFORM_MD9600)
	newTone = 1200 + ((dataByte & 0x01) ? 1000 : 0);
	if (newTone != lastTone)
	{
		int tval = (newTone * 65536) / 32000;												//calculate the value required to generate this tone
		uint8_t tH = (tval >> 8) & 0xFF;
		uint8_t tL = tval & 0xFF;
		SPI0WritePageRegByteExtended(0x01, 0x11B, tH);// Set  DTMF tone osc 1 to frequency of the required tone
		SPI0WritePageRegByteExtended(0x01, 0x11A, tL);


		SPI0WritePageRegByteExtended(0x01, 0x123, tH);// Set  DTMF tone osc 2 to frequency of the required tone
		SPI0WritePageRegByteExtended(0x01, 0x122, tL);
		lastTone = newTone;
	}
#else // PLATFORM_MD9600
	newTone = (encoderData.baudIs300 ? 16000 : 12000) + ((dataByte & 0x01) ? (encoderData.baudIs300 ? 2000 : 10000) : 0);
	if (newTone != lastTone)
	{
		AT1846sWriteTone1Reg(newTone);
		lastTone = newTone;
	}
#endif // PLATFORM_MD9600
#endif // CPU_MK22FN512VLL12

	dataByte >>= 1;
	bitPos++;
}

#if defined(CPU_MK22FN512VLL12)
void FTM1_IRQHandler(void)
{
    /* Clear interrupt flag.*/
    FTM_ClearStatusFlags(FTM1, kFTM_TimeOverflowFlag);
	aprsBitStreamSender();
    __DSB();
}

#endif // CPU_MK22FN512VLL12

//
// *****************
// *** Beaconing ***
// *****************
//
// Aknowlegments:
//     - SmartBeaconing™ is a beaconing algorithm invented by Tony Arnerich KD7TA and Steve Bragg KA9MVA.
//     - largely inspired by https://github.com/erstec/APRS-ESP/blob/master/src/smartBeaconing.cpp from Ernest Stepanov LY3PH.
//

static bool aprsBeaconingStateEnabled(aprsBeaconingStates_t s)
{
	return ((aprsBcnData.settings.state & s) == s);
}

// Returns true if the bit value has changed.
static bool aprsBeaconingStateSetEnable(aprsBeaconingStates_t s, bool enabled)
{
	if ((s & (APRS_BEACONING_STATE_LOCATION_FROM_CHANNEL | APRS_BEACONING_STATE_LOCATION_FROM_GPS)) != 0)
	{
		return false;
	}

	bool ret = (((aprsBcnData.settings.state & s) != 0) != enabled);

	if (enabled)
	{
		aprsBcnData.settings.state |= s;
	}
	else
	{
		aprsBcnData.settings.state &= ~s;
	}

	return ret;
}

static bool gpsFixIsValid(void)
{
#if defined(HAS_GPS)
	if (SETTINGS_GPS_MODE_GET(nonVolatileSettings) > GPS_MODE_OFF)
	{
		const uint32_t required = (GPS_STATUS_HAS_FIX | GPS_STATUS_HAS_POSITION);
		return ((gpsData.Status & required) == required);
	}
#endif

	return false;
}

static void aprsBeaconingInvalidateLocation(aprsBeaconingLocation_t *location)
{
	location->bearing = UINT16_MAX;
	location->coords.latitude = location->coords.longitude = 0.0;
	location->speed = 0U;
	location->time = 0U;
}

static bool aprsBeaconingLocationIsValid(const aprsBeaconingLocation_t *location)
{
	return (location->bearing != UINT16_MAX);
}

static double aprsGetFixedPositionLatitude(void)
{
	double lat = 0.0;

	if (isnan(aprsBcnData.fixedLocationLat) == 0)
	{
		return aprsBcnData.fixedLocationLat;
	}
	else
	{
		if (aprsBeaconingStateEnabled(APRS_BEACONING_STATE_HAS_APRS_CONFIG))
		{
			if (aprsBcnData.aprsConfig[APRS_CONFIG_BEACON].flags & CODEPLUG_APRS_CONFIG_FLAG_USE_POSITION)
			{
				uint32_t tLat = aprsBcnData.aprsConfig[APRS_CONFIG_BEACON].latitude[2];
				tLat = (tLat << 8) + aprsBcnData.aprsConfig[APRS_CONFIG_BEACON].latitude[1];
				tLat = (tLat << 8) + aprsBcnData.aprsConfig[APRS_CONFIG_BEACON].latitude[0];

				aprsBcnData.fixedLocationLat = latLonFixed24ToDouble(tLat);

				return aprsBcnData.fixedLocationLat;
			}
		}

		// Returns NAN if no position is valid, not even the one stored in the settings.
		if (settingsLocationIsValid() == false)
		{
			return NAN;
		}
		else
		{
			aprsBcnData.fixedLocationLat = lat = settingsLocationGetLatitude();
		}
	}

	return lat;
}

static double aprsGetFixedPositionLongitude(void)
{
	double lon = 0.0;

	if (isnan(aprsBcnData.fixedLocationLon) == 0)
	{
		return aprsBcnData.fixedLocationLon;
	}
	else
	{
		if (aprsBeaconingStateEnabled(APRS_BEACONING_STATE_HAS_APRS_CONFIG))
		{
			if (aprsBcnData.aprsConfig[APRS_CONFIG_BEACON].flags & CODEPLUG_APRS_CONFIG_FLAG_USE_POSITION)
			{
				uint32_t tLon = aprsBcnData.aprsConfig[APRS_CONFIG_BEACON].longitude[2];
				tLon = (tLon << 8) + aprsBcnData.aprsConfig[APRS_CONFIG_BEACON].longitude[1];
				tLon = (tLon << 8) + aprsBcnData.aprsConfig[APRS_CONFIG_BEACON].longitude[0];

				aprsBcnData.fixedLocationLon = latLonFixed24ToDouble(tLon);

				return aprsBcnData.fixedLocationLon;
			}
		}

		if (settingsLocationIsValid() == false)
		{
			return NAN;
		}
		else
		{
			aprsBcnData.fixedLocationLon = lon = settingsLocationGetLongitude();
		}
	}

	return lon;
}

static double aprsGetBearingAngleDiff(double a, double b)
{
	double delta = fmod(fabs(a - b), 360.0);

	return (delta <= 180.0 ? delta : (360.0 - delta));
}

#if defined(APRS_USE_COURSETO_FOR_BEARING)
uint16_t aprsBeaconingGetBearing(void)
{
	if (distanceBetweenTwoCoords(aprsBcnData.previousBearingPosition.latitude, aprsBcnData.previousBearingPosition.longitude,
			aprsBcnData.currentLocation.coords.latitude, aprsBcnData.currentLocation.coords.longitude, false) > 2.0)
	{
		aprsBcnData.currentCourse = (uint16_t)(courseTo(aprsBcnData.previousBearingPosition.latitude, aprsBcnData.previousBearingPosition.longitude,
				aprsBcnData.currentLocation.coords.latitude, aprsBcnData.currentLocation.coords.longitude) * 1E2);

		memcpy(&aprsBcnData.previousBearingPosition, &aprsBcnData.currentLocation.coords, sizeof(aprsBeaconingCoordinates_t));
	}

	return aprsBcnData.currentCourse;
}
#endif // APRS_USE_COURSETO_FOR_BEARING

static bool aprsBeaconingUpdateCurrentLocation(void)
{
	// A profile's fixed position takes precedence over either Location setting.
	bool useProfilePosition = (aprsBeaconingStateEnabled(APRS_BEACONING_STATE_HAS_APRS_CONFIG) &&
			((aprsBcnData.aprsConfig[APRS_CONFIG_BEACON].flags & CODEPLUG_APRS_CONFIG_FLAG_USE_POSITION) != 0));
	bool locFromGPS = ((useProfilePosition == false) && aprsBeaconingStateEnabled(APRS_BEACONING_STATE_LOCATION_FROM_GPS));
	bool gpsFix = (locFromGPS && gpsFixIsValid());

	if (gpsFix != aprsBeaconingStateEnabled(APRS_BEACONING_STATE_HAS_GPS_FIX))
	{
		aprsBeaconingInvalidateLocation(&aprsBcnData.previousLocation);
		aprsBeaconingStateSetEnable(APRS_BEACONING_STATE_HAS_GPS_FIX, gpsFix);
	}

	aprsBcnData.currentLocation.time = ticksGetMillis();
	aprsBcnData.currentLocation.bearing = 0U;
	aprsBcnData.currentLocation.speed = 0U;

	if (useProfilePosition)
	{
		aprsBcnData.currentLocation.coords.latitude = aprsGetFixedPositionLatitude();
		aprsBcnData.currentLocation.coords.longitude = aprsGetFixedPositionLongitude();
	}
	else if (locFromGPS)
	{
		// Location: GPS only uses a current fix; without one, nothing is sent.
		aprsBcnData.currentLocation.coords.latitude = NAN;
		aprsBcnData.currentLocation.coords.longitude = NAN;
#if defined(HAS_GPS)
		if (gpsFix)
		{
			aprsBcnData.currentLocation.coords.latitude = gpsData.LatitudeHiRes;
			aprsBcnData.currentLocation.coords.longitude = gpsData.LongitudeHiRes;

			if ((gpsData.Status & GPS_STATUS_HAS_SPEED) != 0)
			{
				if (gpsData.SpeedInHundredthKn > SMART_BEACONING_SPEED_MIN)
				{
#if defined(APRS_USE_COURSETO_FOR_BEARING)
					aprsBcnData.currentLocation.bearing = aprsBeaconingGetBearing();
#else
					aprsBcnData.currentLocation.bearing = gpsData.CourseInHundredthDeg;
#endif
				}
				if (gpsData.SpeedInHundredthKn > GPS_SPEED_THRESHOLD_MIN)
				{
					aprsBcnData.currentLocation.speed = gpsData.SpeedInHundredthKn;
				}
			}
		}
#endif
	}
	else
	{
		// Location: Radio info. Read it on every refresh, without caching, as
		// a GPS fix keeps updating the saved position.
		aprsBcnData.currentLocation.coords.latitude = (settingsLocationIsValid() ? settingsLocationGetLatitude() : NAN);
		aprsBcnData.currentLocation.coords.longitude = (settingsLocationIsValid() ? settingsLocationGetLongitude() : NAN);
	}

	if ((isnan(aprsBcnData.currentLocation.coords.latitude) != 0) ||
			(isnan(aprsBcnData.currentLocation.coords.longitude) != 0))
	{
		aprsBeaconingInvalidateLocation(&aprsBcnData.currentLocation);
		aprsBeaconingInvalidateLocation(&aprsBcnData.previousLocation);
		aprsBeaconingInvalidateFixedPosition();
		return false;
	}

	return true;
}

static bool aprsSmartBeaconingCornerPegging(double *currentSpeedMPS, uint32_t *timeDiff)
{
	*currentSpeedMPS = ((aprsBcnData.currentLocation.speed * 1E-2) * MPS_PER_KNOT);
	*timeDiff = (aprsBcnData.currentLocation.time - aprsBcnData.previousLocation.time);

	if (aprsBcnData.currentLocation.speed > SMART_BEACONING_SPEED_MIN)
	{
		if (aprsBeaconingLocationIsValid(&aprsBcnData.currentLocation) == false)
		{
			return false;
		}

		// if last bearing unknown, deploy turn_time
		if (aprsBeaconingLocationIsValid(&aprsBcnData.previousLocation) == false)
		{
			return ((*timeDiff / MILLISECS_PER_SEC) >= aprsBcnData.settings.smart.turnTime);
		}

		double turnDiff = aprsGetBearingAngleDiff((aprsBcnData.currentLocation.bearing * 1E-2), (aprsBcnData.previousLocation.bearing * 1E-2));
		double turnThreshold = MIN(120.0, ((aprsBcnData.settings.smart.turnAngle * 1.0) + ((aprsBcnData.settings.smart.turnSlope * 10.0) / (*currentSpeedMPS * MPS_TO_MPH))));

		return (((*timeDiff / MILLISECS_PER_SEC) >= ((uint32_t)aprsBcnData.settings.smart.turnTime)) && (turnDiff > turnThreshold));
	}

	return false;
}

static double aprsSmartBeaconingGetMaxSpeed(double currentSpeedMPS, uint32_t timeDiff)
{
    double dist = distanceBetweenTwoCoords(aprsBcnData.currentLocation.coords.latitude, aprsBcnData.currentLocation.coords.longitude, aprsBcnData.previousLocation.coords.latitude, aprsBcnData.previousLocation.coords.longitude, false);

    return MAX(MAX((dist / (timeDiff / MILLISECS_PER_SEC)), currentSpeedMPS), ((aprsBcnData.previousLocation.speed * 1E-2) * MPS_PER_KNOT));
}

static uint32_t aprsSmartBeaconingSpeedRate(double speedMPS)
{
	int32_t slowRate = (aprsBcnData.settings.smart.slowRate * 60); // min => s
	int32_t fastRate = aprsBcnData.settings.smart.fastRate; // s
	double lowSpeed = (aprsBcnData.settings.smart.lowSpeed * MPS_PER_KMPH); // => m/s
	double highSpeed = (aprsBcnData.settings.smart.highSpeed * MPS_PER_KMPH); // => m/s

	if (speedMPS <= lowSpeed)
	{
		return slowRate;
	}
	else if (speedMPS >= highSpeed)
	{
		return fastRate;
	}

	return (uint32_t)(fastRate + (slowRate - fastRate) * (highSpeed - speedMPS) / (highSpeed - lowSpeed));
}

static bool aprsSmartBeaconingCheck(void)
{
	double currentSpeedMPS;
	uint32_t timeDiff;

	if ((aprsBeaconingLocationIsValid(&aprsBcnData.previousLocation) == false) || aprsSmartBeaconingCornerPegging(&currentSpeedMPS, &timeDiff))
	{
		return true;
	}

	uint32_t speedRate = aprsSmartBeaconingSpeedRate(aprsSmartBeaconingGetMaxSpeed(currentSpeedMPS, timeDiff));

	// timediff in seconds.
	if ((timeDiff / MILLISECS_PER_SEC) >= speedRate)
	{
		return true;
	}

	return false;
}

static void aprsBeaconingDecayTick(bool reset)
{
	if ((aprsBcnData.settings.mode != APRS_BEACONING_MODE_SMART_BEACONING) && aprsBeaconingStateEnabled(APRS_BEACONING_STATE_DECAY_ALGO_ENABLED))
	{
		if (reset)
		{
			aprsBcnData.decayMult = APRS_BEACON_DECAY_MULT_MIN;
		}
		else if (aprsBcnData.decayMult < APRS_BEACON_DECAY_MULT_MAX)
		{
			aprsBcnData.decayMult *= APRS_BEACON_DECAY_MULT_STEP;
		}
	}
}

static bool aprsBeaconingUsesFixedSchedule(void)
{
	return (aprsBeaconingUsesGlobalConfiguration() &&
			(aprsBcnData.settings.mode == APRS_BEACONING_MODE_AUTO) &&
			(aprsBeaconingStateEnabled(APRS_BEACONING_STATE_DECAY_ALGO_ENABLED) == false));
}

static uint8_t aprsBeaconingConfigIndex(void)
{
	return (aprsBeaconingUsesGlobalConfiguration() ? aprsBcnData.settings.globalConfigIndex : currentChannelData->aprsConfigIndex);
}

static void aprsBeaconingReloadConfiguration(void)
{
	uint8_t index = aprsBeaconingConfigIndex();
	CodeplugAPRSConfig_t *config = &aprsBcnData.aprsConfig[APRS_CONFIG_BEACON];
	memset(config, 0, sizeof(*config));
	bool valid = ((index > 0U) && ((aprsBeaconingUsesGlobalConfiguration() == false) || (index <= APRS_GLOBAL_CONFIG_MAX)) &&
			codeplugAPRSGetDataForIndex(index, config));

	if (valid && aprsBeaconingUsesGlobalConfiguration())
	{
		valid = ((config->txFrequency != 0U) && (trxGetBandFromFrequency(config->txFrequency) != FREQUENCY_OUT_OF_BAND));
	}
	aprsBeaconingStateSetEnable(APRS_BEACONING_STATE_HAS_APRS_CONFIG, valid);
	aprsBeaconingInvalidateFixedPosition();
}

static void aprsBeaconingResetSchedule(void)
{
#if defined(RATE_MESSAGE_FEATURE)
	aprsBcnData.rateMessageCount = 0U;
#endif
	aprsBcnData.decayMult = APRS_BEACON_DECAY_MULT_MIN;
	aprsBcnData.triggerBeaconing = false;
	aprsBcnData.beaconingFailureCounter = 0U;
	aprsBeaconingInvalidateLocation(&aprsBcnData.previousLocation);
	ticksTimerStart(&aprsBcnData.checkTimer, MILLISECS_PER_SEC);
	aprsScheduleDisarm(&aprsBcnData.fixedSchedule);

	uint32_t interval = initialIntervalsInSecs[aprsBcnData.settings.initialInterval] * MILLISECS_PER_SEC;
	if (aprsBeaconingUsesGlobalConfiguration() && (aprsBcnData.settings.mode == APRS_BEACONING_MODE_AUTO))
	{
		// The first global automatic beacon is due after a full interval.
		ticksTimerStart(&aprsBcnData.nextBeaconTimer, interval);
		if (aprsBeaconingUsesFixedSchedule())
		{
			aprsScheduleArm(&aprsBcnData.fixedSchedule, ticksGetMillis(), interval);
		}
	}
	else
	{
		ticksTimerReset(&aprsBcnData.nextBeaconTimer);
	}
}

static void aprsBeaconingTxStateTick(uiEvent_t *ev)
{
	switch(aprsTxProgress)
	{
		case APRS_TX_IDLE:
		case APRS_TX_IN_PROGRESS:
			break;

		case APRS_TX_FINISHED:
			if (aprsBcnData.fixedScheduleBeaconTx)
			{
				// One completed beacon also satisfies slots elapsed during transmission.
				(void)aprsScheduleTick(&aprsBcnData.fixedSchedule, ticksGetMillis());
				aprsScheduleAcknowledge(&aprsBcnData.fixedSchedule);
				aprsBcnData.triggerBeaconing = false;
				aprsBcnData.beaconingFailureCounter = 0U;
			}
			aprsTxEnded();// foreground parts of APRS send finished
			// deliberate fall through
		case APRS_TX_TERMINATE:
			trxTransmissionEnabled = false;
			// In analog mode. Stop transmitting immediately
			LedWrite(LED_RED, 0);
#if defined(HAS_GPS)
			if (SETTINGS_GPS_MODE_GET(nonVolatileSettings) > GPS_MODE_OFF)
			{
				gpsDataInputStartStop(true);
			}
#endif
			// Need to wrap this in Task Critical to avoid bus contention on the I2C bus.
			trxSetRxCSS(RADIO_DEVICE_PRIMARY, currentChannelData->rxTone);
			trxActivateRx(true);
			trxIsTransmitting = false;
			PTTToggledDown = false;
			aprsTxProgress = APRS_TX_WAIT_PTT_OFF;
			break;

		case APRS_TX_WAIT_PTT_OFF:
		case APRS_TX_FAILED_WAITING_TO_BEACON:
			if ((ev->buttons & BUTTON_PTT) == 0)
			{
				aprsTxProgress = APRS_TX_FINAL_STAGE;
			}
			break;

		case APRS_TX_FINAL_STAGE:
			// Needs to restore frequency/CSS/Mode after an APRS's config QSY
			// That never happen in APRS_BEACONING_MODE_PTT or Satellite modes
			if (aprsBcnData.hasDoneQSY)
			{
				radioSetTRxDevice(RADIO_DEVICE_PRIMARY);

				if (menuSystemGetRootMenuNumber() == UI_CHANNEL_MODE)
				{
					uint32_t rxFreq = (uiDataGlobal.reverseRepeaterChannel ? currentChannelData->txFreq : currentChannelData->rxFreq);
					uint32_t txFreq = (uiDataGlobal.talkaround ? rxFreq : (uiDataGlobal.reverseRepeaterChannel ? currentChannelData->rxFreq : currentChannelData->txFreq));

					trxSetFrequency(rxFreq, txFreq, (((currentChannelData->chMode == RADIO_MODE_DIGITAL) && (uiDataGlobal.reverseRepeaterChannel || codeplugChannelGetFlag(currentChannelData, CHANNEL_FLAG_FORCE_DMO))) ? DMR_MODE_DMO : DMR_MODE_AUTO));
				}
				else
				{
					uint32_t rxFreq = (uiDataGlobal.reverseRepeaterVFO ? currentChannelData->txFreq : currentChannelData->rxFreq);
					uint32_t txFreq = (uiDataGlobal.reverseRepeaterVFO ? currentChannelData->rxFreq : currentChannelData->txFreq);

					trxSetFrequency(rxFreq, txFreq, (((currentChannelData->chMode == RADIO_MODE_DIGITAL) && codeplugChannelGetFlag(currentChannelData, CHANNEL_FLAG_FORCE_DMO)) ? DMR_MODE_DMO : DMR_MODE_AUTO));
				}

				trxSetModeAndBandwidth(currentChannelData->chMode, (codeplugChannelGetFlag(currentChannelData, CHANNEL_FLAG_BW_25K) != 0));

				if (currentChannelData->chMode == RADIO_MODE_ANALOG)
				{
					trxSetRxCSS(RADIO_DEVICE_PRIMARY, currentChannelData->rxTone);
				}

				vTaskDelay((40U / portTICK_PERIOD_MS));

				if (currentChannelData->chMode == RADIO_MODE_DIGITAL)
				{
					HRC6000ResetTimeSlotDetection();
					HRC6000ClearActiveDMRID();
				}

				aprsBcnData.hasDoneQSY = false;
			}

			aprsBcnData.fixedScheduleBeaconTx = false;

			if (digiSavedPowerLevel >= 0)
			{
				trxSetPowerFromLevel((uint8_t)digiSavedPowerLevel);
				digiSavedPowerLevel = -1;
			}

			if (aprsBcnData.scanWasActive && uiDataGlobal.Scan.active && (uiDataGlobal.Scan.state == SCAN_STATE_SCANNING))
			{
				// Restart the dwell on the restored frequency. Paused scans keep their countdown.
				uiDataGlobal.Scan.timer.timeout = uiDataGlobal.Scan.dwellTime;
			}
			aprsBcnData.scanWasActive = false;

			uiDataGlobal.displayQSOState = QSO_DISPLAY_DEFAULT_SCREEN;
			aprsTxProgress = APRS_TX_IDLE;
			break;
	}
}

void aprsBeaconingInit(void)
{
	aprsBcnData.decayMult = APRS_BEACON_DECAY_MULT_MIN;
	aprsBeaconingStateSetEnable(APRS_BEACONING_STATE_ENABLED, false);
	aprsBeaconingStateSetEnable(APRS_BEACONING_STATE_HAS_GPS_FIX, false);
}

void aprsBeaconingStart(void)
{
	aprsBeaconingReloadConfiguration();
	if (aprsBcnData.settings.mode != APRS_BEACONING_MODE_OFF)
	{
		aprsBeaconingResetSchedule();
		aprsBeaconingInvalidateLocation(&aprsBcnData.currentLocation);
		aprsBeaconingStateSetEnable(APRS_BEACONING_STATE_ENABLED, true);
		aprsBeaconingStateSetEnable(APRS_BEACONING_STATE_HAS_GPS_FIX, false);
	}
}

void aprsBeaconingStop(void)
{
	// Let the active frame finish with its already encoded payload. Its
	// completion belongs to the old settings and cannot clear the next slot.
	aprsBcnData.fixedScheduleBeaconTx = false;
	aprsBeaconingStateSetEnable(APRS_BEACONING_STATE_ENABLED, false);
	ticksTimerReset(&aprsBcnData.checkTimer);
	aprsScheduleDisarm(&aprsBcnData.fixedSchedule);
}

void aprsBeaconingResetTimers(void)
{
	// A global profile and its cadence are independent of channel/VFO changes.
	if ((aprsBeaconingUsesGlobalConfiguration() == false) &&
			(uiDataGlobal.Scan.active == false) && (aprsBcnData.settings.mode != APRS_BEACONING_MODE_OFF))
	{
		aprsBeaconingReloadConfiguration();
		aprsBeaconingResetSchedule();
	}

	if (aprsBeaconingStateEnabled(APRS_BEACONING_STATE_HAS_APRS_SATELLITE_CONFIG))
	{
		aprsBeaconingStateSetEnable(APRS_BEACONING_STATE_HAS_APRS_SATELLITE_CONFIG, false);
		if (aprsBeaconingUsesGlobalConfiguration())
		{
			aprsBeaconingReloadConfiguration();
		}
	}
}

void aprsBeaconingPrepareSatelliteConfig(void)
{
	bool hasAprsConfig = false;
	int APRSConfigIndex = codeplugAPRSGetIndexOfName(currentActiveSatellite->name);
	memset(&aprsBcnData.aprsConfig[APRS_CONFIG_SATELLITE], 0, sizeof(CodeplugAPRSConfig_t));

	if (APRSConfigIndex != 0)
	{
		if (codeplugAPRSGetDataForIndex(APRSConfigIndex, &aprsBcnData.aprsConfig[APRS_CONFIG_SATELLITE]))
		{
			hasAprsConfig = true;
		}
	}
	else
	{
		if (satelliteDataNative[uiDataGlobal.SatelliteAndAlarmData.currentSatellite].AdditionalData[0] != 0)
		{
			aprsBcnData.aprsConfig[APRS_CONFIG_SATELLITE].senderSSID = 7U;
			aprsBcnData.aprsConfig[APRS_CONFIG_SATELLITE].comment[0] = 0U;
			aprsBcnData.aprsConfig[APRS_CONFIG_SATELLITE].iconTable = 0U;
			aprsBcnData.aprsConfig[APRS_CONFIG_SATELLITE].iconIndex = ('0' - '!');

			memcpy(aprsBcnData.aprsConfig[APRS_CONFIG_SATELLITE].paths[0].name, &satelliteDataNative[uiDataGlobal.SatelliteAndAlarmData.currentSatellite].AdditionalData[0], 6U);
			aprsBcnData.aprsConfig[APRS_CONFIG_SATELLITE].paths[0].SSID = satelliteDataNative[uiDataGlobal.SatelliteAndAlarmData.currentSatellite].AdditionalData[6] - '0';
			memcpy(aprsBcnData.aprsConfig[APRS_CONFIG_SATELLITE].paths[1].name, &satelliteDataNative[uiDataGlobal.SatelliteAndAlarmData.currentSatellite].AdditionalData[7], 6U);
			aprsBcnData.aprsConfig[APRS_CONFIG_SATELLITE].paths[1].SSID = satelliteDataNative[uiDataGlobal.SatelliteAndAlarmData.currentSatellite].AdditionalData[13] - '0';

			hasAprsConfig = true;
		}
	}

	aprsBeaconingStateSetEnable(APRS_BEACONING_STATE_HAS_APRS_SATELLITE_CONFIG, hasAprsConfig);

	aprsBeaconingSetCurrentLocation(settingsLocationGetLatitude(), settingsLocationGetLongitude());

	// Ensure to get fixed position updated, when entering the Satellite
	// screen, as aprsBeaconingTick() could invalidate it when Satellite screen
	// isn't running.
	if (hasAprsConfig)
	{
		(void)aprsGetFixedPositionLatitude();
		(void)aprsGetFixedPositionLongitude();
	}
}

void aprsBeaconingSetCurrentLocation(double lat, double lon)
{
	aprsBcnData.currentLocation.coords.latitude = lat;
	aprsBcnData.currentLocation.coords.longitude = lon;
}

void aprsBeaconingInvalidateFixedPosition(void)
{
	aprsBcnData.fixedLocationLat = aprsBcnData.fixedLocationLon = NAN;
}

bool aprsBeaconingIsSuspended(void)
{
	return ((aprsBcnData.settings.mode != APRS_BEACONING_MODE_OFF) && (aprsBeaconingStateEnabled(APRS_BEACONING_STATE_ENABLED) == false));
}

void aprsBeaconingSetSuspend(bool suspend)
{
	if (aprsBcnData.settings.mode != APRS_BEACONING_MODE_OFF)
	{
		if (suspend)
		{
			aprsBeaconingStateSetEnable(APRS_BEACONING_STATE_ENABLED, false);
		}
		else
		{
			if (aprsBeaconingStateEnabled(APRS_BEACONING_STATE_ENABLED) == false)
			{
				//aprsBcnData.decayMult = APRS_BEACON_DECAY_MULT_MIN;
				aprsBcnData.beaconingFailureCounter = 0U;
				ticksTimerStart(&aprsBcnData.checkTimer, MILLISECS_PER_SEC); // 1s timer
				aprsBeaconingStateSetEnable(APRS_BEACONING_STATE_ENABLED, true);
			}
		}
	}
}

void aprsBeaconingToggles(void)
{
	if (aprsBcnData.settings.mode != APRS_BEACONING_MODE_OFF)
	{
		char buf[SCREEN_LINE_BUFFER_SIZE];
		bool running = aprsBeaconingStateEnabled(APRS_BEACONING_STATE_ENABLED);

		aprsBeaconingSetSuspend(running);

		snprintf(buf, SCREEN_LINE_BUFFER_SIZE, "Beaconing: %s", (running ? currentLanguage->off : currentLanguage->on));
		uiNotificationShow(NOTIFICATION_TYPE_MESSAGE, NOTIFICATION_ID_MESSAGE, 1000, buf, false);
	}
}

aprsBeaconingMode_t aprsBeaconingGetMode(void)
{
	return aprsBcnData.settings.mode;
}

static void aprsBeaconingRenderTxLabel(bool fromSatScreen, const char *label)
{
	if (uiNotificationIsVisible())
	{
		uiNotificationHide(false);
	}
#if defined(HAS_EMCOM_UI)
	if ((fromSatScreen == false) && emcomScreenActive())
	{
		emcomDrawTxBanner(label);
		displayRender();
		return;
	}
#endif

	int16_t yPos = (fromSatScreen ?
#if defined(HAS_COLOURS)
			(DISPLAY_SIZE_Y / 4)
#else
			DISPLAY_Y_POS_CONTACT
#endif
			: DISPLAY_Y_POS_TX_TIMER);
	ucFont_t font = (fromSatScreen ? FONT_SIZE_3 : FONT_SIZE_4);
	int16_t fontHeight = (fromSatScreen ? FONT_SIZE_3_HEIGHT : FONT_SIZE_4_HEIGHT);
	displayThemeApply(THEME_ITEM_FG_TX_COUNTER, THEME_ITEM_BG);
#if defined(HAS_COLOURS)
	displayFillRect(0, yPos, DISPLAY_SIZE_X, fontHeight, true);
#else
	int16_t tBorder = (fromSatScreen ? 0 : 6);
	int16_t bBorder = (fromSatScreen ? -1 : 12);
	displayFillRect(0, (yPos + tBorder), DISPLAY_SIZE_X, (fontHeight - bBorder), true);
#endif
	displayPrintCentered(yPos, label, font);
	displayThemeResetToDefault();
	displayRender();
}

static bool aprsRfBusy(bool appendToVoiceTx)
{
#if defined(HAS_DMR_SMS_TX)
	// Its last burst may be out, but SMS still owns RF until its TX cleanup.
	if (dmrSmsTxBusy())
	{
		return true;
	}
#endif
	return ((appendToVoiceTx == false) && (trxTransmissionEnabled || trxIsTransmitting));
}

static inline bool aprsCurrentChannelBusy(int radioMode)
{
	return (LedRead(LED_GREEN) || ((audioAmpGetStatus() & AUDIO_AMP_CHANNEL_RF) != 0) ||
			((radioMode == RADIO_MODE_DIGITAL) && (slotState != DMR_STATE_IDLE)) ||
			(uiDataGlobal.Scan.active && (uiDataGlobal.Scan.state != SCAN_STATE_SCANNING)));
}

// Position beacons and data frames borrow the same RF path. Let the APRS
// state machine restore it after a successful TX or a busy-channel rejection.
static bool aprsStartIndependentTx(uint32_t txFrequency, bool qsy)
{
#if defined(I2S_APRS_RX)
	i2sAprsRxStop(); // aprsRxTick() can resume capture when RF is restored
#endif
	rxPowerSavingSetState(ECOPHASE_POWERSAVE_INACTIVE);
#if defined(HAS_GPS)
	if (SETTINGS_GPS_MODE_GET(nonVolatileSettings) > GPS_MODE_OFF)
	{
		gpsDataInputStartStop(false);
	}
#endif

	watchdogRun(false);
	if (qsy)
	{
		radioSetTRxDevice(RADIO_DEVICE_PRIMARY);
		trxSetFrequency(txFrequency, txFrequency, DMR_MODE_AUTO);
		trxSetModeAndBandwidth(RADIO_MODE_ANALOG, false);
		trxSetRxCSS(RADIO_DEVICE_PRIMARY, CODEPLUG_CSS_TONE_NONE);
		aprsBcnData.hasDoneQSY = true;
		vTaskDelay((40U / portTICK_PERIOD_MS));
		// Refresh the RX indicators on the APRS frequency before the busy check.
		trxCheckAnalogSquelch();
	}

	// Avoid a collision on the APRS frequency.
	uint32_t waitingForXmit = (APRS_ANTI_COLLISION_MS_MAX / RSSI_NOISE_SAMPLE_PERIOD_PIT);
	while ((waitingForXmit > 0U) && (LedRead(LED_GREEN) || ((audioAmpGetStatus() & AUDIO_AMP_CHANNEL_RF) != 0)))
	{
		vTaskDelay((RSSI_NOISE_SAMPLE_PERIOD_PIT / portTICK_PERIOD_MS));
		waitingForXmit--;
		trxCheckAnalogSquelch();
	}
	watchdogRun(true);

	if (waitingForXmit == 0U)
	{
#if defined(HAS_GPS)
		if (SETTINGS_GPS_MODE_GET(nonVolatileSettings) > GPS_MODE_OFF)
		{
			gpsDataInputStartStop(true);
		}
#endif
		return false;
	}

	if (qsy && (aprsBcnData.settings.power != 0U))
	{
		trxSetPowerFromLevel((aprsBcnData.settings.power - 1U));
	}

	LedWrite(LED_GREEN, 0);
	LedWrite(LED_RED, 1);
	HRC6000ClearIsWakingState();
	// TX CSS shares registers with RX CSS, so leave the RX filter intact during the busy check.
	trxSetTxCSS(CODEPLUG_CSS_TONE_NONE);
	trxSetTX();

	uint32_t start = ticksGetMillis();
	while ((ticksGetMillis() - start) < APRS_XMIT_TX_DELAY)
	{
		vTaskDelay((1U / portTICK_PERIOD_MS));
	}

	return true;
}

// Returns true if the beacon has started.
bool aprsBeaconingSendBeacon(bool fromSatScreen, bool forcedManualBeaconing)
{
	const CodeplugAPRSConfig_t *config = &aprsBcnData.aprsConfig[(fromSatScreen ? APRS_CONFIG_SATELLITE : APRS_CONFIG_BEACON)];
	aprsBeaconingMode_t beaconMode = aprsBcnData.settings.mode;
	int radioMode = trxGetMode();
	bool pttMode = ((fromSatScreen == false) && (beaconMode == APRS_BEACONING_MODE_PTT));
	bool useExistingTx = (fromSatScreen || pttMode);
	bool globalBeacon = ((fromSatScreen == false) && aprsBeaconingUsesGlobalConfiguration());
	bool unsupportedScan = (uiDataGlobal.Scan.toneActive ||
			((menuSystemGetRootMenuNumber() == UI_VFO_MODE) && uiVFOModeSweepSessionIsActive()));

	aprsBcnData.sendFailReason = APRS_BEACON_WAIT_NONE;
	if ((uiDataGlobal.Scan.active && (globalBeacon == false)) || unsupportedScan)
	{
		aprsBcnData.sendFailReason = APRS_BEACON_WAIT_SCAN;
		return false;
	}
	if (settingsIsOptionBitSet(BIT_TX_INHIBIT))
	{
		aprsBcnData.sendFailReason = APRS_BEACON_WAIT_NO_TX;
		return false;
	}
	if ((radioMode == RADIO_MODE_NONE) || aprsBeaconingIsTransmitting() || aprsRfBusy(useExistingTx))
	{
		return false;
	}

	if (fromSatScreen)
	{
		if ((radioMode != RADIO_MODE_ANALOG) || (aprsBeaconingStateEnabled(APRS_BEACONING_STATE_HAS_APRS_SATELLITE_CONFIG) == false))
		{
			return false;
		}
	}
	else if ((beaconMode == APRS_BEACONING_MODE_OFF) || (beaconMode > APRS_BEACONING_MODE_SMART_BEACONING) ||
			(aprsBeaconingStateEnabled(APRS_BEACONING_STATE_ENABLED) == false) ||
			(aprsBeaconingStateEnabled(APRS_BEACONING_STATE_HAS_APRS_CONFIG) == false))
	{
		return false;
	}

	// PTT appends to the analog voice transmission and cannot use a global profile.
	if ((pttMode && (globalBeacon || (radioMode != RADIO_MODE_ANALOG) || (ticksTimerHasExpired(&aprsBcnData.nextBeaconTimer) == false))) ||
			((radioMode == RADIO_MODE_DIGITAL) && (config->txFrequency == 0U)))
	{
		return false;
	}

	bool anyManualMode = (useExistingTx || forcedManualBeaconing || (beaconMode == APRS_BEACONING_MODE_MANUAL));
	bool positionIsValid;
	if (fromSatScreen)
	{
		// A fixed satellite profile is sufficient on its own. Otherwise use the
		// radio's saved/current position, as for the original satellite screen.
		positionIsValid = ((config->flags & CODEPLUG_APRS_CONFIG_FLAG_USE_POSITION) != 0);
		if ((positionIsValid == false) && settingsLocationIsValid())
		{
			aprsBeaconingSetCurrentLocation(settingsLocationGetLatitude(), settingsLocationGetLongitude());
			positionIsValid = true;
		}
	}
	else
	{
		positionIsValid = aprsBeaconingUpdateCurrentLocation();
	}

	if (positionIsValid == false)
	{
		aprsBcnData.sendFailReason = APRS_BEACON_WAIT_POSITION;
		if (anyManualMode)
		{
			char buffer[SCREEN_LINE_BUFFER_SIZE];
			snprintf(buffer, sizeof(buffer), "%s?", currentLanguage->location);
			uiNotificationShowKind(UI_ALERT_ERROR, NOTIFICATION_TYPE_MESSAGE, NOTIFICATION_ID_MESSAGE, 1500, buffer, true);
			soundSetMelody(MELODY_ERROR_BEEP);
		}
		return false;
	}

	aprsChannelSettingsInUse_t channelSettings =
	{
		.chMode = currentChannelData->chMode,
		.rxFreq = currentChannelData->rxFreq,
		.txFreq = currentChannelData->txFreq,
		.rxTone = currentChannelData->rxTone,
		.wideBW = trxGetBandwidthIs25kHz(),
	};

	if (useExistingTx == false)
	{
		bool qsy = (config->txFrequency != 0U);
		uint32_t txFrequency = (qsy ? config->txFrequency : radioDevices[RADIO_DEVICE_PRIMARY].currentTxFrequency);
		if ((txFrequency == 0U) || (trxGetBandFromFrequency(txFrequency) == FREQUENCY_OUT_OF_BAND) ||
				((qsy == false) && (codeplugChannelGetFlag(currentChannelData, CHANNEL_FLAG_RX_ONLY) != 0)) ||
				((nonVolatileSettings.txFreqLimited != BAND_LIMITS_NONE) && (trxCheckFrequencyInAmateurBand(txFrequency) == false)
#if defined(PLATFORM_MD9600)
					&& (qsy == false) && (codeplugChannelGetFlag(currentChannelData, CHANNEL_FLAG_OUT_OF_BAND) == 0)
#endif
				))
		{
			aprsBcnData.sendFailReason = APRS_BEACON_WAIT_NO_TX;
			return false;
		}

		// Defer before retuning so the pending beacon can retry on the next check.
		if (qsy && (anyManualMode == false) && aprsCurrentChannelBusy(radioMode))
		{
			aprsBcnData.sendFailReason = APRS_BEACON_WAIT_BUSY;
			return false;
		}

		aprsBcnData.scanWasActive = uiDataGlobal.Scan.active;
		if (aprsStartIndependentTx(txFrequency, qsy) == false)
		{
			aprsBcnData.sendFailReason = APRS_BEACON_WAIT_BUSY;
			aprsTxProgress = APRS_TX_FAILED_WAITING_TO_BEACON;
			return false;
		}
	}
#if defined(I2S_APRS_RX)
	else
	{
		i2sAprsRxStop();
	}
#endif

	aprsBcnData.fixedScheduleBeaconTx = ((useExistingTx == false) && aprsBeaconingUsesFixedSchedule());

	// Render before AFSK starts. Background transmissions do not draw over menus.
	int currentMenu = menuSystemGetCurrentMenuNumber();
	if (anyManualMode || (currentMenu == UI_CHANNEL_MODE) || (currentMenu == UI_VFO_MODE))
	{
		aprsBeaconingRenderTxLabel(fromSatScreen, "APRS Tx");
	}

	aprsSendPacket(config, &channelSettings, fromSatScreen, NULL);

#if defined(RATE_MESSAGE_FEATURE)
	aprsBcnData.rateMessageCount = (aprsBcnData.rateMessageCount + 1) % aprsBcnData.settings.messageInterval;
#endif

	if (anyManualMode && (fromSatScreen == false))
	{
		if (pttMode)
		{
			ticksTimerStart(&aprsBcnData.nextBeaconTimer, (initialIntervalsInSecs[aprsBcnData.settings.initialInterval] * MILLISECS_PER_SEC));
		}
		memcpy(&aprsBcnData.previousLocation, &aprsBcnData.currentLocation, sizeof(aprsBeaconingLocation_t));
	}

	return true;
}

// Messages, ACKs and SOS prefer the current channel's profile and fall back to a valid global one.
static const CodeplugAPRSConfig_t *aprsLoadInfoConfig(void)
{
	uint8_t index = currentChannelData->aprsConfigIndex;
	if (channelMessageConfigIndex != index)
	{
		memset(&channelMessageConfig, 0, sizeof(channelMessageConfig));
		channelMessageConfigIndex = index;
		channelMessageConfigValid = ((index != 0U) && codeplugAPRSGetDataForIndex(index, &channelMessageConfig));
	}

	if (channelMessageConfigValid)
	{
		return &channelMessageConfig;
	}

	return ((aprsBeaconingUsesGlobalConfiguration() && aprsBeaconingStateEnabled(APRS_BEACONING_STATE_HAS_APRS_CONFIG)) ?
			&aprsBcnData.aprsConfig[APRS_CONFIG_BEACON] : NULL);
}

bool aprsGetOwnCallsign(char *buf, size_t size)
{
	char call[16];
	const CodeplugAPRSConfig_t *config = aprsLoadInfoConfig();

	codeplugGetRadioName(call);
	call[6] = 0;

	for (char *c = call; *c; c++)
	{
		if ((*c >= 'a') && (*c <= 'z'))
		{
			*c -= ('a' - 'A');
		}
		if (*c == ' ')
		{
			*c = 0;
			break;
		}
	}

	if ((config != NULL) && (config->senderSSID != 0))
	{
		snprintf(buf, size, "%s-%u", call, (unsigned)config->senderSSID);
	}
	else
	{
		snprintf(buf, size, "%s", call);
	}

	return ((call[0] != 0) && (config != NULL));
}

// Fork: comment of the active beacon profile (global or channel / VFO),
// edited on the radio (Options > APRS > Comment) and written back to the codeplug,
// so the CPS reads the same text. The codeplug field holds 23 chars + NUL.
bool aprsBeaconingCommentGet(char *buf, size_t size)
{
	CodeplugAPRSConfig_t cfg = { 0 };
	uint8_t index = aprsBeaconingConfigIndex();
	size_t n = 0;

	buf[0] = 0;
	if ((index == 0) || (codeplugAPRSGetDataForIndex(index, &cfg) == false))
	{
		return false;
	}

	while ((n < APRS_COMMENT_MAX_LEN) && ((n + 1) < size) && (cfg.comment[n] != 0) && ((uint8_t)cfg.comment[n] != 0xFF))
	{
		buf[n] = cfg.comment[n];
		n++;
	}
	buf[n] = 0;
	return true;
}

bool aprsBeaconingCommentSet(const char *text)
{
	CodeplugAPRSConfig_t cfg = { 0 };
	uint8_t index = aprsBeaconingConfigIndex();
	size_t n = strlen(text);

	char current[APRS_COMMENT_MAX_LEN + 1];

	if (aprsBeaconingCommentGet(current, sizeof(current)) == false)
	{
		return false; // no APRS configuration
	}

	if (strncmp(current, text, APRS_COMMENT_MAX_LEN) == 0)
	{
		return true; // unchanged: no codeplug write
	}

	if (aprsBeaconingIsTransmitting() || (codeplugAPRSGetDataForIndex(index, &cfg) == false))
	{
		return false;
	}

	memset(cfg.comment, 0, sizeof(cfg.comment));
	memcpy(cfg.comment, text, ((n > APRS_COMMENT_MAX_LEN) ? APRS_COMMENT_MAX_LEN : n));

	if (codeplugAPRSSetDataForIndex(index, &cfg) == false)
	{
		return false;
	}

	if (index == channelMessageConfigIndex)
	{
		channelMessageConfig = cfg;
		channelMessageConfigValid = true;
	}
	aprsBeaconingReloadConfiguration();
	return true;
}

// Sends one UI frame with the given information field (e.g. ":SP5ABC   :hello{1"),
// with the source, SSID and path of the selected info frame profile, on the APRS
// QSY frequency when one is configured. Blocks for the channel-busy wait, like
// the beacons. The end of the transmission is handled by aprsBeaconingTick().
aprsInfoTxResult_t aprsSendInfoFrame(const char *info)
{
	if (aprsBeaconingIsTransmitting() || uiDataGlobal.Scan.active || uiDataGlobal.Scan.toneActive ||
			aprsRfBusy(false) || (trxGetMode() == RADIO_MODE_NONE))
	{
		return APRS_INFO_TX_BUSY;
	}

	if ((info == NULL) || settingsIsOptionBitSet(BIT_TX_INHIBIT))
	{
		return APRS_INFO_TX_NOT_ALLOWED;
	}

	const CodeplugAPRSConfig_t *config = aprsLoadInfoConfig();
	if (config == NULL)
	{
		return APRS_INFO_TX_NO_CONFIG;
	}

	bool qsy = (config->txFrequency != 0U);
	uint32_t txFrequency = (qsy ? config->txFrequency : radioDevices[RADIO_DEVICE_PRIMARY].currentTxFrequency);

	if ((txFrequency == 0U) || (trxGetBandFromFrequency(txFrequency) == FREQUENCY_OUT_OF_BAND) ||
			((qsy == false) && ((trxGetMode() != RADIO_MODE_ANALOG) || codeplugChannelGetFlag(currentChannelData, CHANNEL_FLAG_RX_ONLY))) ||
			((nonVolatileSettings.txFreqLimited != BAND_LIMITS_NONE) && (trxCheckFrequencyInAmateurBand(txFrequency) == false)))
	{
		return APRS_INFO_TX_NOT_ALLOWED;
	}

	if (aprsStartIndependentTx(txFrequency, qsy) == false)
	{
		aprsTxProgress = (aprsBcnData.hasDoneQSY ? APRS_TX_FAILED_WAITING_TO_BEACON : APRS_TX_IDLE);
		return APRS_INFO_TX_CHANNEL_BUSY;
	}

	aprsSendPacket(config, NULL, false, info);
	return APRS_INFO_TX_SENT;
}

// Fork: digipeater. Sends an AX.25 frame as it is (no FCS: added here) on the current
// simplex FM channel, at 'power' (0: the channel power, else level + 1), silently and at
// 1200 baud. Blocks for the channel-busy wait, like the beacons; the end of the
// transmission (and the power level restore) is handled by aprsBeaconingTick().
aprsInfoTxResult_t aprsSendRawFrame(const uint8_t *frame, uint16_t len, uint8_t power)
{
	if (aprsBeaconingIsTransmitting() || uiDataGlobal.Scan.active || uiDataGlobal.Scan.toneActive ||
			aprsRfBusy(false) || (trxGetMode() == RADIO_MODE_NONE))
	{
		return APRS_INFO_TX_BUSY;
	}

	uint32_t rxFrequency = radioDevices[RADIO_DEVICE_PRIMARY].currentRxFrequency;
	uint32_t txFrequency = radioDevices[RADIO_DEVICE_PRIMARY].currentTxFrequency;

	// Relayed on the frequency it was heard on: FM simplex channels only
	if ((frame == NULL) || (len < 16U) || (((uint32_t)len * 8U * 6U / 5U) > ((AX25_PACKET_BUFFER_SIZE - 19U - 3U) * 8U)) ||
			settingsIsOptionBitSet(BIT_TX_INHIBIT) || (trxGetMode() != RADIO_MODE_ANALOG) ||
			(txFrequency == 0U) || (txFrequency != rxFrequency) ||
			(trxGetBandFromFrequency(txFrequency) == FREQUENCY_OUT_OF_BAND) ||
			codeplugChannelGetFlag(currentChannelData, CHANNEL_FLAG_RX_ONLY) ||
			((nonVolatileSettings.txFreqLimited != BAND_LIMITS_NONE) && (trxCheckFrequencyInAmateurBand(txFrequency) == false)))
	{
		return APRS_INFO_TX_NOT_ALLOWED;
	}

	if (power != 0U)
	{
		digiSavedPowerLevel = trxGetPowerLevel();
		trxSetPowerFromLevel((power - 1U));
	}

	if (aprsStartIndependentTx(txFrequency, false) == false)
	{
		if (digiSavedPowerLevel >= 0)
		{
			trxSetPowerFromLevel((uint8_t)digiSavedPowerLevel);
			digiSavedPowerLevel = -1;
		}
		aprsTxProgress = APRS_TX_IDLE;
		return APRS_INFO_TX_CHANNEL_BUSY;
	}

	int currentMenu = menuSystemGetCurrentMenuNumber();
	if ((currentMenu == UI_CHANNEL_MODE) || (currentMenu == UI_VFO_MODE))
	{
		aprsBeaconingRenderTxLabel(false, "DIGI Tx");
	}

	encoderData.bitStuffingCounter = 0;
	encoderData.currentBitNRZI = false;
	memset(encoderData.packetBuffer, 0, AX25_PACKET_BUFFER_SIZE);
	encoderData.packetBufferBitPosition = 0;

	enqueueFlagOfLength(&encoderData, 16U);
	encoderData.crc = 0xFFFF; // CRC starts after the preamble.
	for (uint16_t i = 0U; i < len; i++)
	{
		enqueueCharNrzi(&encoderData, frame[i], true);
	}
	enqueueCRC(&encoderData);
	enqueueFlagOfLength(&encoderData, 3U);

	aprsStartBitStream(false, true);
	return APRS_INFO_TX_SENT;
}

bool aprsBeaconingIsTransmitting(void)
{
	return (((aprsTxProgress == APRS_TX_IDLE) && (aprsBcnData.hasDoneQSY == false)) == false);
}

bool aprsBeaconingOnDifferentFrequency(void)
{
	return aprsBcnData.hasDoneQSY;
}

bool aprsBeaconingHasSatelliteConfiguration(void)
{
	return (aprsBeaconingStateEnabled(APRS_BEACONING_STATE_HAS_APRS_SATELLITE_CONFIG));
}

bool aprsBeaconingUsesGlobalConfiguration(void)
{
	return (aprsBcnData.settings.globalConfigIndex != 0U);
}

bool aprsBeaconingHasConfiguration(void)
{
	return (aprsBeaconingUsesGlobalConfiguration() ?
			aprsBeaconingStateEnabled(APRS_BEACONING_STATE_HAS_APRS_CONFIG) :
			(currentChannelData->aprsConfigIndex != 0U));
}

void aprsBeaconingUpdateConfigurationFromSystemSettings(void)
{
	// Unpack
	aprsBcnData.settings.mode            = ((nonVolatileSettings.aprsBeaconingSettingsPart1[0] >> 29) & 0x7);
	aprsBcnData.settings.smart.lowSpeed  = ((nonVolatileSettings.aprsBeaconingSettingsPart1[0] >> 24) & 0x1F);
	aprsBcnData.settings.smart.fastRate  = ((nonVolatileSettings.aprsBeaconingSettingsPart1[0] >> 16) & 0xFF);
	aprsBcnData.settings.smart.turnSlope = ((nonVolatileSettings.aprsBeaconingSettingsPart1[0] >> 8) & 0xFF);
	aprsBcnData.settings.smart.turnTime  =  (nonVolatileSettings.aprsBeaconingSettingsPart1[0] & 0xFF);

	uint8_t messageInterval = 0;

	messageInterval                      = (((nonVolatileSettings.aprsBeaconingSettingsPart1[1] >> 21) & 0x1F) + APRS_BEACON_MESSAGE_INTERVAL_MIN);
	aprsBcnData.settings.smart.slowRate  = ((nonVolatileSettings.aprsBeaconingSettingsPart1[1] >> 14) & 0x7F);
	aprsBcnData.settings.smart.highSpeed = ((nonVolatileSettings.aprsBeaconingSettingsPart1[1] >> 7) & 0x7F);
	aprsBcnData.settings.smart.turnAngle =  (nonVolatileSettings.aprsBeaconingSettingsPart1[1] & 0x7F);
	aprsBcnData.settings.globalConfigIndex = ((nonVolatileSettings.aprsBeaconingSettingsPart1[1] >> 26) & 0x0F);
	if (aprsBcnData.settings.globalConfigIndex > APRS_GLOBAL_CONFIG_MAX)
	{
		aprsBcnData.settings.globalConfigIndex = 0U;
	}

#if defined(RATE_MESSAGE_FEATURE)
	aprsBcnData.settings.messageInterval = messageInterval;
#else
	(void)messageInterval;
#endif

	aprsBcnData.settings.power = ((nonVolatileSettings.aprsBeaconingSettingsPart2 >> 12) & 0x0F);
	aprsBcnData.settings.state = ((nonVolatileSettings.aprsBeaconingSettingsPart2 >> 4) & 0xFF);
	aprsBcnData.settings.initialInterval = (nonVolatileSettings.aprsBeaconingSettingsPart2 & 0x0F);
	if (aprsBcnData.settings.initialInterval > APRS_BEACON_INITIAL_INTERVAL_MAX)
	{
		aprsBcnData.settings.initialInterval = APRS_BEACON_INITIAL_INTERVAL_DEFAULT;
	}
}

void aprsBeaconingUpdateSystemSettingsFromConfiguration(void)
{
	uint8_t messageInterval = APRS_BEACON_MESSAGE_INTERVAL_MIN;
	uint16_t v16;
	uint32_t v32;

	// Pack
	v32 = (((aprsBcnData.settings.mode & 0x7) << 29) | ((aprsBcnData.settings.smart.lowSpeed & 0x1F) << 24) |
			(aprsBcnData.settings.smart.fastRate << 16) | (aprsBcnData.settings.smart.turnSlope << 8) |
			aprsBcnData.settings.smart.turnTime);

	settingsSet(nonVolatileSettings.aprsBeaconingSettingsPart1[0], v32);

#if defined(RATE_MESSAGE_FEATURE)
	messageInterval = (aprsBcnData.settings.messageInterval - APRS_BEACON_MESSAGE_INTERVAL_MIN);
#endif

	v32 = (((uint32_t)(aprsBcnData.settings.globalConfigIndex & 0x0F) << 26) |
			((messageInterval & 0x1F) << 21) | ((aprsBcnData.settings.smart.slowRate & 0x7F) << 14) |
			((aprsBcnData.settings.smart.highSpeed & 0x7F) << 7) | (aprsBcnData.settings.smart.turnAngle & 0x7F));

	settingsSet(nonVolatileSettings.aprsBeaconingSettingsPart1[1], v32);

	v16 = (((aprsBcnData.settings.power & 0x0F) << 12) | ((aprsBcnData.settings.state & 0xFF) << 4) | (aprsBcnData.settings.initialInterval & 0x0F));

	settingsSet(nonVolatileSettings.aprsBeaconingSettingsPart2, v16);
}

void aprsBeaconingGetSettings(aprsBeaconingSettings_t *dest)
{
	memcpy(dest, &aprsBcnData.settings, sizeof(aprsBeaconingSettings_t));
}

void aprsBeaconingSetSettings(aprsBeaconingSettings_t *src)
{
	if (memcmp(src, &aprsBcnData.settings, sizeof(aprsBeaconingSettings_t)) != 0)
	{
		aprsBeaconingStop();
		memcpy(&aprsBcnData.settings, src, sizeof(aprsBeaconingSettings_t));
		aprsBeaconingUpdateSystemSettingsFromConfiguration();
		aprsBeaconingStart();
	}
}

// Fork: what holds an automatic beacon, whatever the screen (beaconing off / manual / PTT: nothing)
static aprsBeaconWait_t aprsBeaconingStaticWait(void)
{
	if ((aprsBcnData.settings.mode != APRS_BEACONING_MODE_AUTO) && (aprsBcnData.settings.mode != APRS_BEACONING_MODE_SMART_BEACONING))
	{
		return APRS_BEACON_WAIT_NONE;
	}
	if (aprsBeaconingStateEnabled(APRS_BEACONING_STATE_ENABLED) == false)
	{
		return APRS_BEACON_WAIT_SUSPENDED;
	}
	if (aprsBeaconingStateEnabled(APRS_BEACONING_STATE_HAS_APRS_CONFIG) == false)
	{
		return APRS_BEACON_WAIT_CONFIG;
	}
	if (settingsIsOptionBitSet(BIT_TX_INHIBIT))
	{
		return APRS_BEACON_WAIT_NO_TX;
	}
	if (uiDataGlobal.Scan.active && (aprsBeaconingUsesGlobalConfiguration() == false))
	{
		return APRS_BEACON_WAIT_SCAN;
	}
	return APRS_BEACON_WAIT_NONE;
}

#define APRS_BEACON_BUSY_REFRESH_MS   30000U

// Fork: keeps the reason (APRS screens), logs a beacon held for longer than one interval, and
// refreshes a squelch state left "busy" with nothing audible: on the MD-9600 the noise can stay
// between the open and close thresholds (hysteresis) on a CTCSS channel, so the channel looked busy
// until a menu reloaded it. A real carrier reopens the squelch at the next check.
static void aprsBeaconingUpdateWait(aprsBeaconWait_t reason)
{
	uint32_t now = ticksGetMillis();

	if (reason == APRS_BEACON_WAIT_NONE)
	{
		aprsBcnData.waitReason = APRS_BEACON_WAIT_NONE;
		aprsBcnData.waitSinceMs = 0U;
		aprsBcnData.waitLogged = false;
		return;
	}

	if (aprsBcnData.waitSinceMs == 0U)
	{
		aprsBcnData.waitSinceMs = (now | 1U);
	}
	aprsBcnData.waitReason = reason;

	uint32_t waited = (now - aprsBcnData.waitSinceMs);
#if defined(HAS_EVENT_LOG)
	if ((aprsBcnData.waitLogged == false) && (waited >= (initialIntervalsInSecs[aprsBcnData.settings.initialInterval] * MILLISECS_PER_SEC)))
	{
		eventLogAdd(EVENT_LOG_APRS, "beacon waits: %s", aprsBeaconingWaitText(reason));
		aprsBcnData.waitLogged = true;
	}
#endif

	if ((reason == APRS_BEACON_WAIT_BUSY) && (waited >= APRS_BEACON_BUSY_REFRESH_MS) &&
			((now - aprsBcnData.busyRefreshMs) >= APRS_BEACON_BUSY_REFRESH_MS) &&
			(trxGetMode() == RADIO_MODE_ANALOG) && ((audioAmpGetStatus() & AUDIO_AMP_CHANNEL_RF) == 0))
	{
		trxResetSquelchesState(RADIO_DEVICE_PRIMARY);
		LedWrite(LED_GREEN, 0);
		aprsBcnData.busyRefreshMs = now;
	}
}

aprsBeaconWait_t aprsBeaconingWaitReason(void)
{
	return (aprsBeaconWait_t)aprsBcnData.waitReason;
}

const char *aprsBeaconingWaitText(aprsBeaconWait_t reason)
{
	static const char *const texts[] = { "", "PAUSED", "NO CFG", "SCAN", "NO POS", "NO TX", "BUSY" };

	return (((uint32_t)reason < (sizeof(texts) / sizeof(texts[0]))) ? texts[reason] : "");
}

void aprsBeaconingTick(uiEvent_t *ev)
{
	if (aprsTxProgress != APRS_TX_IDLE)
	{
		aprsBeaconingTxStateTick(ev);
		return;
	}

	int currentMenu = menuSystemGetCurrentMenuNumber();

	// Do not automatically beaconing while in Satellite or TX screens
	if ((currentMenu == MENU_SATELLITE) || (currentMenu == UI_TX_SCREEN) || (currentMenu == UI_HOTSPOT_MODE) || (currentMenu == UI_CPS))
	{
		return;
	}
#if defined(HAS_SSTV_MENU)
	// Fork: nor while receiving SSTV (a beacon would ruin the picture, and the screen may be on a downlink)
	if (currentMenu == MENU_SSTV)
	{
		return;
	}
#endif

	bool fixedSchedule = aprsBeaconingUsesFixedSchedule();
	if (fixedSchedule && aprsScheduleTick(&aprsBcnData.fixedSchedule, ticksGetMillis()))
	{
		aprsBcnData.triggerBeaconing = true;
	}

	aprsBeaconWait_t staticWait = aprsBeaconingStaticWait();
	if (staticWait != APRS_BEACON_WAIT_NONE)
	{
		aprsBeaconingUpdateWait(staticWait);
	}
	else if ((aprsBcnData.settings.mode != APRS_BEACONING_MODE_AUTO) && (aprsBcnData.settings.mode != APRS_BEACONING_MODE_SMART_BEACONING))
	{
		aprsBeaconingUpdateWait(APRS_BEACON_WAIT_NONE);
	}

	if ((((uiDataGlobal.Scan.active == false) || aprsBeaconingUsesGlobalConfiguration()) &&
			(aprsBcnData.settings.mode != APRS_BEACONING_MODE_OFF) && aprsBeaconingStateEnabled(APRS_BEACONING_STATE_ENABLED))
			&& aprsBeaconingStateEnabled(APRS_BEACONING_STATE_HAS_APRS_CONFIG) &&
			(settingsIsOptionBitSet(BIT_TX_INHIBIT) == false))
	{
		if (ticksTimerHasExpired(&aprsBcnData.checkTimer))
		{
			bool positionReady = aprsBeaconingUpdateCurrentLocation();
			uint32_t rearmTimerMilliseconds = MILLISECS_PER_SEC;
			aprsBeaconWait_t wait = (positionReady ? APRS_BEACON_WAIT_NONE : APRS_BEACON_WAIT_POSITION);

			if (positionReady && (aprsBcnData.triggerBeaconing == false))
			{
				if (aprsBcnData.settings.mode == APRS_BEACONING_MODE_SMART_BEACONING)
				{
					if (aprsSmartBeaconingCheck())
					{
						aprsBcnData.triggerBeaconing = true;
					}
				}
				else if ((aprsBcnData.settings.mode == APRS_BEACONING_MODE_AUTO) && (fixedSchedule == false) && ticksTimerHasExpired(&aprsBcnData.nextBeaconTimer))
				{
					aprsBcnData.triggerBeaconing = true;
				}
			}

			if (aprsBcnData.triggerBeaconing && positionReady)
			{
				bool beaconSent = false;

				// in MANUAL and PTT modes, we just need the updated position (even on fixed one, as aprsBeaconingResetTimers() also invalidate positions).
				if ((aprsBcnData.settings.mode == APRS_BEACONING_MODE_AUTO) || (aprsBcnData.settings.mode == APRS_BEACONING_MODE_SMART_BEACONING))
				{
					beaconSent = aprsBeaconingSendBeacon(false, false);

					if (beaconSent && (aprsBcnData.settings.mode != APRS_BEACONING_MODE_SMART_BEACONING) && (fixedSchedule == false)) // Pure time driven
					{
						double dist = 0.0;

						if (aprsBeaconingLocationIsValid(&aprsBcnData.currentLocation) && aprsBeaconingLocationIsValid(&aprsBcnData.previousLocation))
						{
							dist = distanceBetweenTwoCoords(aprsBcnData.currentLocation.coords.latitude, aprsBcnData.currentLocation.coords.longitude, aprsBcnData.previousLocation.coords.latitude, aprsBcnData.previousLocation.coords.longitude, false);
						}

						ticksTimerStart(&aprsBcnData.nextBeaconTimer, ((initialIntervalsInSecs[aprsBcnData.settings.initialInterval] * MILLISECS_PER_SEC) * aprsBcnData.decayMult));

						// Reset the Decay mult if we moved outside a radius of APRS_BEACON_DECAY_RESET_DISTANCE_MIN meters.
						aprsBeaconingDecayTick((dist > APRS_BEACON_DECAY_RESET_DISTANCE_MIN));
					}
				}

				// store current position as previous one for the next run
				if (beaconSent)
				{
					// Fixed cadence is acknowledged after the frame finishes, not at key-up.
					if (fixedSchedule == false)
					{
						aprsBcnData.triggerBeaconing = false;
					}
					memcpy(&aprsBcnData.previousLocation, &aprsBcnData.currentLocation, sizeof(aprsBeaconingLocation_t));
					aprsBcnData.beaconingFailureCounter = 0U;
				}
				else
				{
					wait = (aprsBeaconWait_t)aprsBcnData.sendFailReason;
					if (aprsTxProgress == APRS_TX_FAILED_WAITING_TO_BEACON)
					{
						aprsBcnData.beaconingFailureCounter = SAFE_MIN((aprsBcnData.beaconingFailureCounter + 1), APRS_BEACONING_FAILURE_MAX);
						rearmTimerMilliseconds = (MILLISECS_PER_SEC * (aprsBcnData.beaconingFailureCounter * 2));
					}
				}
			}

			if ((aprsBcnData.settings.mode == APRS_BEACONING_MODE_AUTO) || (aprsBcnData.settings.mode == APRS_BEACONING_MODE_SMART_BEACONING))
			{
				aprsBeaconingUpdateWait(wait);
			}
			ticksTimerStart(&aprsBcnData.checkTimer, rearmTimerMilliseconds); // 1s timer
		}
	}
}
#endif // PLATFORM_GD77S
