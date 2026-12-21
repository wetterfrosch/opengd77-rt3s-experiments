/*
 * Fork: single frequency repeater (SFR), step 0: RX/TX switching timing test.
 *
 * A normal DMR transmission on this radio leaves the synthesizer on the TX
 * frequency during the idle timeslot and only gates the PA. A single
 * frequency repeater has to really receive in that slot, so it needs a full
 * TX -> RX -> TX switch every 60 ms. This test does exactly that during an
 * ordinary DMR PTT transmission and measures what it costs.
 *
 * Activation (nothing is stored in the settings, nothing on by default):
 *   - the current channel is a DMR channel whose name starts with "SFRTEST"
 *       "SFRTEST"   late switch:  full TX setup inside the TX interrupt, i.e.
 *                   just in time (the worst case for a repeater)
 *       "SFRTEST2"  early switch: full TX setup (PA still off) in the timeslot
 *                   interrupt before our burst, the TX interrupt only keys
 *                   the PA (what a repeater would want to do)
 *   - the power level is 1 W or less (levels 50 mW .. 1 W), otherwise the
 *     transmission runs completely normally and "SFR power>1W" is logged
 *   - use a dummy load
 *
 * In the idle slot the AT1846S receives (RSSI is read at its end and sampled as a
 * curve), and the HR-C6000 is told to receive there too (0x41 = 0x50 instead of
 * 0x00). Whatever it decodes there is only counted and logged; none of the normal
 * receive logic runs during the test transmission.
 *
 * Every switch is timed with the Cortex-M4 cycle counter. When the
 * transmission ends, the results are written to the event log (main menu >
 * Event log, or tools/opengd77_event_log.py), see sfrTest.c for the lines.
 *
 * Use of this source code or binary releases for commercial purposes is
 * strictly forbidden (see license.txt).
 */
#ifndef _OPENGD77_SFR_TEST_H_
#define _OPENGD77_SFR_TEST_H_

#include <stdint.h>
#include <stdbool.h>

#include "functions/eventLog.h"

#if defined(PLATFORM_MDUV380) && defined(HAS_EVENT_LOG)
#define HAS_SFR_TEST   // remove to build without the test

#define SFR_TEST_MAX_POWER_LEVEL   4   // 0 = 50 mW, 1 = 250 mW, 2 = 500 mW, 3 = 750 mW, 4 = 1 W

// Interrupt side (hardware/HR-C6000.c), all at EXTI priority 5.
bool sfrTestBurstStart(void);   // HR-C6000 TX interrupt: true when the test keyed the transmitter
bool sfrTestBurstEnd(void);     // instead of trxFastDMRTx(false): true when the test switched to RX
void sfrTestTimeslotIsr(void);  // top of hrc6000TimeslotInterruptHandler(), every timeslot
bool sfrTestRxSlotActive(void); // the HR-C6000 is told to receive in our idle timeslot
void sfrTestNoteReceived(uint8_t reg51, uint8_t reg5F, uint8_t colourCode); // HR-C6000 received data there

// Main loop: writes the results of a finished test transmission to the event log.
void sfrTestTick(void);

#endif
#endif
