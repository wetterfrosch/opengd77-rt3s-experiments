# Host tests for the RX audio decoders (APRS, DTMF, CW, SSTV, POCSAG), the APRS digipeater, the DMR SMS receive path, the GPS NMEA receive path, the APRS parsing and scheduling, net roster, battery estimate and sked timing, the RSSI graph history (no hardware needed).
#   make -C MDUV380_firmware/tests/aprs_rx
APP    := ../../application
CFLAGS := -O2 -Wall -Wno-misleading-indentation -I$(APP)/include

.PHONY: all clean
all: test_decoder test_parse test_decode test_tones test_sstv test_text test_sstv_store test_net test_batt test_sked test_dmr_rx_agc test_emcom_distance test_stqc test_dmr_sms test_gps test_schedule test_pocsag test_pocsag_ric test_field_pocsag test_rssi_history test_digi

	./test_decoder
	./test_parse
	./test_decode
	./test_tones
	./test_sstv
	./test_text
	./test_sstv_store
	./test_net
	./test_batt
	./test_sked
	./test_dmr_rx_agc
	./test_emcom_distance
	./test_stqc
	./test_dmr_sms
	./test_gps
	./test_schedule
	./test_pocsag
	./test_pocsag_ric
	./test_field_pocsag
	./test_rssi_history
	./test_digi

test_decoder: test_decoder.c $(APP)/source/functions/aprsRxDecoder.c
	$(CC) $(CFLAGS) -o $@ $^ -lm

test_parse: test_parse.c $(APP)/source/functions/aprsRxParse.c
	$(CC) $(CFLAGS) -o $@ $^ -lm

test_decode: test_decode.c $(APP)/source/functions/aprsRxDecode.c $(APP)/source/functions/aprsRxParse.c
	$(CC) $(CFLAGS) -o $@ $^ -lm

test_tones: test_tones.c $(APP)/source/functions/toneRxDecoders.c
	$(CC) $(CFLAGS) -o $@ $^ -lm

test_sstv: test_sstv.c $(APP)/source/functions/sstvRx.c
	$(CC) $(CFLAGS) -o $@ $^ -lm

test_text: test_text.c $(APP)/source/functions/aprsText.c
	$(CC) $(CFLAGS) -o $@ $^

test_sstv_store: test_sstv_store.c $(APP)/source/functions/sstvStore.c
	$(CC) $(CFLAGS) -DPLATFORM_MDUV380 -Istubs -o $@ $^

test_net: test_net.c $(APP)/source/functions/netRoster.c
	$(CC) $(CFLAGS) -o $@ $^

test_batt: test_batt.c $(APP)/source/functions/batteryRuntime.c
	$(CC) $(CFLAGS) -o $@ $^ -lm

test_sked: test_sked.c $(APP)/source/functions/skedMath.c
	$(CC) $(CFLAGS) -o $@ $^

test_dmr_rx_agc: test_dmr_rx_agc.c $(APP)/source/functions/dmrRxAgc.c
	$(CC) $(CFLAGS) -std=c11 -o $@ $^ -lm

test_rssi_history: test_rssi_history.c $(APP)/source/functions/rssiHistory.c
	$(CC) $(CFLAGS) -o $@ $^

test_emcom_distance: test_emcom_distance.c $(APP)/source/user_interface/emcomDistance.c
	$(CC) $(CFLAGS) -std=c11 -o $@ $^ -lm

test_stqc: test_stqc.c $(APP)/source/functions/toneRxDecoders.c
	$(CC) $(CFLAGS) -o $@ $^ -lm

test_dmr_sms: test_dmr_sms.c $(APP)/source/functions/dmrSmsPdu.c
	$(CC) $(CFLAGS) -DPLATFORM_MDUV380 -o $@ $^

test_gps: test_gps.c $(APP)/source/interfaces/gps.c
	$(CC) -Istubs/gps $(CFLAGS) -DSTM32F405xx -DPLATFORM_MDUV380 -DHAS_GPS -Wno-parentheses -o $@ test_gps.c -lm

test_pocsag: test_pocsag.c $(APP)/source/functions/pocsagRx.c
	$(CC) $(CFLAGS) -std=gnu11 -DPOCSAG_RX_TEST_TABLE -o $@ $^ -lm

test_pocsag_ric: test_pocsag_ric.c $(APP)/source/functions/pocsagRic.c
	$(CC) $(CFLAGS) -std=gnu11 -o $@ $^

test_field_pocsag: test_field_pocsag.c $(APP)/source/functions/fieldData.c $(APP)/source/functions/pocsagRic.c $(APP)/source/functions/aprsText.c $(APP)/source/functions/skedMath.c $(APP)/source/functions/aprsDigi.c
	$(CC) $(CFLAGS) -std=gnu11 -DPLATFORM_MDUV380 -Istubs -Istubs/flash -o $@ $^ -lm

test_digi: test_digi.c $(APP)/source/functions/aprsDigi.c
	$(CC) $(CFLAGS) -std=c11 -Wextra -o $@ $^

test_schedule: test_schedule.c $(APP)/include/functions/aprsSchedule.h
	$(CC) $(CFLAGS) -std=c11 -Wextra -Werror -pedantic -o $@ $<

clean:
	rm -f test_field_pocsag test_pocsag_ric test_pocsag test_stqc test_dmr_sms test_decoder test_parse test_decode test_tones test_sstv test_text test_sstv_store test_net test_batt test_sked test_dmr_rx_agc test_emcom_distance test_gps test_schedule test_rssi_history test_digi
