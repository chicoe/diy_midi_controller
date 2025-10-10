// IMU module (optional) - accelerometer & gyro to MIDI CC
#pragma once
#include "config.h"

#if ENABLE_IMU
#include <Wire.h>
#include "FastIMU.h"
#endif

// Initialize IMU (safe no-op if disabled)
void imu_init();
// Update IMU and send MIDI CC for accel/gyro (safe no-op if disabled)
void imu_update();
