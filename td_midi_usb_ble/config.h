// Feature configuration (override by defining before inclusion or editing here)
#include <stdint.h>
#pragma once

#define ENABLE_POTS 1
#define ENABLE_JOYSTICK 1
#define ENABLE_IMU 1
#define ENABLE_IMU_CALIB 1


// Pots: define pins and matching CC list (same length)
static const uint8_t POT_PINS[] = {  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15, 16, 17, 18};
static const uint8_t POT_CCS[]  = { 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31};

// Joystick
static const uint8_t JOY_AXES[] = { 1, 2 }; // X, Y pins
#define JOY_BTN_PIN 42
#define CC_JOY_X 1
#define CC_JOY_Y 2
#define CC_JOY_BUTTON 80

// IMU parameters
#define IMU_I2C_ADDRESS 0x68
#define IMU_SDA_PIN 41
#define IMU_SCL_PIN 40
#define IMU_ACCEL_RANGE_G 2
#define IMU_GYRO_RANGE_DPS 500
#define IMU_SMOOTH_SHIFT 3
#define IMU_DEADBAND 1
#define IMU_FLUSH_INTERVAL_MS 8
#define IMU_COMP_ALPHA 0.98f
#define IMU_PITCH_RANGE_DEG 180.0f
#define IMU_ROLL_RANGE_DEG 180.0f
// IMU CCs (pitch/roll)
#define CC_PITCH 50
#define CC_ROLL 51


// MIDI analog-to-CC hysteresis to avoid boundary flicker
#define MIDI_HYSTERESIS_COUNTS 32  // in 12-bit ADC counts (~0.4% FS)

// MIDI output rate limiting / batching
#define MIDI_FLUSH_INTERVAL_MS 8  // send at most every 8 ms (~125 Hz)
#define MIDI_MAX_MSGS_PER_FLUSH 16 // cap number of CCs per flush to avoid queue buildup



