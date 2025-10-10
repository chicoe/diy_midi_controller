// MIDI Controller (ESP32-S3)
// Features:
//   - 16 potentiometers (CC 16–31)
//   - 2 joystick axes (CC 1 & 2)
//   - 1 joystick button (CC 80, momentary)
//   - Optional IMU (BMI160) mapped to CC 50–55
//   - MIDI over USB + BLE using Control Surface
// Smoothing (EMA) + deadband applied to all analog CCs.
// Libraries required: Control Surface, FastIMU (for IMU feature).
#include "config.h"
#include <Control_Surface.h>
#include "imu.h"

// Instantiate MIDI over USB and BLE interfaces
USBMIDI_Interface midi_usb;
BluetoothMIDI_Interface midi_ble; // Requires a BLE-capable board (e.g., ESP32, Nano 33 BLE) and board v3.0.7
MIDI_Pipe pipe_tx_usb, pipe_tx_ble;

// Pin assignments are defined in config.h
// Use only ADC-capable pins for pots/axes; avoid strapping pins (0, 3, 45, 46) & USB D+/D- (19, 20).

#if ENABLE_POTS
static constexpr uint8_t NUM_POTS = sizeof(POT_PINS) / sizeof(POT_PINS[0]);
#else
static constexpr uint8_t NUM_POTS = 0;
#endif
#if ENABLE_JOYSTICK
static constexpr uint8_t NUM_AXES = sizeof(JOY_AXES) / sizeof(JOY_AXES[0]);
#else
static constexpr uint8_t NUM_AXES = 0;
#endif
static constexpr uint8_t NUM_ANALOG_CCS = NUM_POTS + NUM_AXES;

static inline void getChannelPinCC(uint8_t index, uint8_t &pin, uint8_t &cc) {
	if (index < NUM_POTS) {
		pin = POT_PINS[index];
		cc  = POT_CCS[index];
	} else {
		uint8_t j = index - NUM_POTS;
		pin = JOY_AXES[j];
		cc  = (j == 0) ? CC_JOY_X : CC_JOY_Y; // assumes two axes
	}
}

// Smoothing & deadband
static const uint8_t MIDI_SMOOTH_SHIFT = 4; // EMA factor (1/16 effective step due to shift dynamics)
static const uint8_t MIDI_DEADBAND = 1;     // Ignore <1 step change (7-bit)

static uint16_t analogSmooth[NUM_ANALOG_CCS > 0 ? NUM_ANALOG_CCS : 1];
static uint8_t lastCCValue[NUM_ANALOG_CCS > 0 ? NUM_ANALOG_CCS : 1];
static int16_t lastSwitchUpThreshold[NUM_ANALOG_CCS > 0 ? NUM_ANALOG_CCS : 1];
static int16_t lastSwitchDownThreshold[NUM_ANALOG_CCS > 0 ? NUM_ANALOG_CCS : 1];
// Pending CC coalescing
static uint8_t pendingCC[NUM_ANALOG_CCS > 0 ? NUM_ANALOG_CCS : 1];
static bool pendingDirty[NUM_ANALOG_CCS > 0 ? NUM_ANALOG_CCS : 1];
static unsigned long lastMidiFlushMs = 0;
static uint8_t rrStartIndex = 0; // round-robin start index for fairness

#if ENABLE_JOYSTICK
CCButton joystick_button { JOY_BTN_PIN, { CC_JOY_BUTTON, Channel_1 } };
#endif


void setup() {
	Control_Surface >> pipe_tx_usb >> midi_usb;
	Control_Surface >> pipe_tx_ble >> midi_ble;
	Control_Surface.begin();
	#if ENABLE_IMU
	imu_init();
	#endif
}

void loop() {
	Control_Surface.loop();

#if ENABLE_IMU
	imu_update();
#endif

	// Update and send smoothed MIDI CC for all analog controls
	static bool init = false;
	if (!init) {
		memset(analogSmooth, 0, sizeof(analogSmooth));
		memset(lastCCValue, 0xFF, sizeof(lastCCValue)); // force initial send
		for (uint8_t i = 0; i < NUM_ANALOG_CCS; ++i) { lastSwitchUpThreshold[i] = -1; lastSwitchDownThreshold[i] = -1; }
		memset(pendingDirty, 0, sizeof(pendingDirty));
		init = true;
	}
	for (uint8_t i = 0; i < NUM_ANALOG_CCS; ++i) {
		uint8_t pin; uint8_t cc;
		getChannelPinCC(i, pin, cc);
		uint16_t raw = analogRead(pin); // 0..4095
		// EMA on raw directly (fixed-point scaled by 1<<MIDI_SMOOTH_SHIFT)
		uint16_t s = analogSmooth[i];
		s += (((uint16_t)raw << MIDI_SMOOTH_SHIFT) - s) >> MIDI_SMOOTH_SHIFT;
		analogSmooth[i] = s;
		uint16_t smoothed = s >> MIDI_SMOOTH_SHIFT; // back to 0..4095
		// Map to 7-bit CC 0..127 with hysteresis in ADC counts
		uint8_t prev = lastCCValue[i];
		if (prev == 0xFF) {
			uint8_t ccVal = (uint8_t)((smoothed * 127U + 2047U) / 4095U);
			lastCCValue[i] = ccVal;
			// Set initial thresholds centered around the current step
			int32_t stepLowADC  = (int32_t)ccVal * 4095 / 127;
			int32_t stepHighADC = (int32_t)(ccVal + 1) * 4095 / 127;
			int32_t stepMidADC  = (stepLowADC + stepHighADC) / 2;
			lastSwitchUpThreshold[i]   = (int16_t)(stepMidADC + MIDI_HYSTERESIS_COUNTS);
			lastSwitchDownThreshold[i] = (int16_t)(stepMidADC - MIDI_HYSTERESIS_COUNTS);
			pendingCC[i] = ccVal; pendingDirty[i] = true;
			continue;
		}

		int16_t adc = (int16_t)smoothed; // 0..4095
		// Determine the current ADC step boundaries
		int32_t currStepLowADC  = (int32_t)prev * 4095 / 127;
		int32_t currStepHighADC = (int32_t)(prev + 1) * 4095 / 127;
		int32_t currStepMidADC  = (currStepLowADC + currStepHighADC) / 2;

		// Update hysteresis thresholds around the mid-point if we changed prev earlier
		if (lastSwitchUpThreshold[i] < 0 || lastSwitchDownThreshold[i] < 0) {
			lastSwitchUpThreshold[i]   = (int16_t)(currStepMidADC + MIDI_HYSTERESIS_COUNTS);
			lastSwitchDownThreshold[i] = (int16_t)(currStepMidADC - MIDI_HYSTERESIS_COUNTS);
		}

		// Decide if we should move to the next/prev CC step
		uint8_t newCC = prev;
		if (adc >= lastSwitchUpThreshold[i] && prev < 127) {
			newCC = prev + 1;
			// Recompute thresholds for the new step
			int32_t low  = (int32_t)newCC * 4095 / 127;
			int32_t high = (int32_t)(newCC + 1) * 4095 / 127;
			int32_t mid  = (low + high) / 2;
			lastSwitchUpThreshold[i]   = (int16_t)(mid + MIDI_HYSTERESIS_COUNTS);
			lastSwitchDownThreshold[i] = (int16_t)(mid - MIDI_HYSTERESIS_COUNTS);
		} else if (adc <= lastSwitchDownThreshold[i] && prev > 0) {
			newCC = prev - 1;
			int32_t low  = (int32_t)newCC * 4095 / 127;
			int32_t high = (int32_t)(newCC + 1) * 4095 / 127;
			int32_t mid  = (low + high) / 2;
			lastSwitchUpThreshold[i]   = (int16_t)(mid + MIDI_HYSTERESIS_COUNTS);
			lastSwitchDownThreshold[i] = (int16_t)(mid - MIDI_HYSTERESIS_COUNTS);
		}

		if (newCC != prev) {
			lastCCValue[i] = newCC;
			pendingCC[i] = newCC; pendingDirty[i] = true;
		}
	}

	// Timed MIDI flush to avoid queuing: send at most the latest state per control
	unsigned long nowMs = millis();
	if ((unsigned long)(nowMs - lastMidiFlushMs) >= MIDI_FLUSH_INTERVAL_MS) {
		uint16_t sent = 0;
		uint8_t start = rrStartIndex;
		for (uint8_t k = 0; k < NUM_ANALOG_CCS; ++k) {
			uint8_t idx = (start + k) % (NUM_ANALOG_CCS == 0 ? 1 : NUM_ANALOG_CCS);
			if (NUM_ANALOG_CCS == 0) break;
			if (pendingDirty[idx]) {
				uint8_t pin; uint8_t cc;
				getChannelPinCC(idx, pin, cc);
				Control_Surface.sendControlChange({cc, Channel_1}, pendingCC[idx]);
				pendingDirty[idx] = false;
				if (++sent >= MIDI_MAX_MSGS_PER_FLUSH) break;
			}
		}
		// Next flush starts from the next index to be fair when capped
		rrStartIndex = (uint8_t)((start + sent) % (NUM_ANALOG_CCS == 0 ? 1 : NUM_ANALOG_CCS));
		lastMidiFlushMs = nowMs;
	}
}

