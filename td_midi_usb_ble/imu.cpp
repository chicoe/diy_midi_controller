#include "imu.h"
#include "config.h"

#if ENABLE_IMU
#include <Control_Surface.h>
#include <math.h>

// IMU instance (FastIMU)
BMI160 g_imu;
static calData g_calib = {0};
static AccelData g_accel;
static GyroData g_gyro;

static bool imuInited = false;
static float pitch_deg = 0.0f; // filtered pitch angle
static float roll_deg  = 0.0f; // filtered roll angle
static unsigned long lastMicros = 0;
static uint8_t lastPitchCC = 0xFF;
static uint8_t lastRollCC  = 0xFF;
static uint8_t pendingPitchCC = 0;
static uint8_t pendingRollCC  = 0;
static bool pendingPitchDirty = false;
static bool pendingRollDirty  = false;
static unsigned long lastImuFlushMs = 0;

static inline uint8_t angleToCC(float angle_deg, float range_deg) {
    if (angle_deg < -range_deg) angle_deg = -range_deg;
    if (angle_deg >  range_deg) angle_deg =  range_deg;
    float norm01 = (angle_deg + range_deg) / (2.0f * range_deg); // 0..1
    int cc = (int)(norm01 * 127.0f + 0.5f);
    if (cc < 0) cc = 0; else if (cc > 127) cc = 127;
    return (uint8_t)cc;
}

void imu_init() {
    if (imuInited) return;
    Wire.begin(IMU_SDA_PIN, IMU_SCL_PIN);
    Wire.setClock(400000);
    int err = g_imu.init(g_calib, IMU_I2C_ADDRESS);
    if (err == 0) {
        g_imu.setAccelRange(IMU_ACCEL_RANGE_G);
        g_imu.setGyroRange(IMU_GYRO_RANGE_DPS);
#if ENABLE_IMU_CALIB
        g_imu.calibrateAccelGyro(&g_calib);
        g_imu.init(g_calib, IMU_I2C_ADDRESS);
#endif
        pitch_deg = 0.0f;
        roll_deg = 0.0f;
        lastMicros = micros();
        lastPitchCC = 0xFF;
        lastRollCC  = 0xFF;
        pendingPitchDirty = false;
        pendingRollDirty  = false;
        lastImuFlushMs = millis();
        imuInited = true;
    }
}

void imu_update() {
    if (!imuInited) return;

    // Time delta in seconds
    unsigned long now = micros();
    float dt = (lastMicros == 0) ? 0.0f : (float)(now - lastMicros) * 1e-6f;
    lastMicros = now;
    if (dt <= 0.0f || dt > 0.1f) dt = 0.01f; // clamp dt to sane range

    // Read sensor
    g_imu.update();
    g_imu.getAccel(&g_accel);
    g_imu.getGyro(&g_gyro);

    // Compute accelerometer-only angles (degrees)
    // roll  (phi)   ~ atan2(ay, az)
    // pitch (theta) ~ atan2(-ax, sqrt(ay^2 + az^2))
    float accRoll  = atan2f(g_accel.accelY, g_accel.accelZ) * 180.0f / PI;
    float accPitch = atan2f(-g_accel.accelX, sqrtf(g_accel.accelY * g_accel.accelY + g_accel.accelZ * g_accel.accelZ)) * 180.0f / PI;

    // Integrate gyro rates (deg/s) and fuse with accelerometer using complementary filter
    // Assuming BMI160 axes: gyroX ~ roll rate, gyroY ~ pitch rate
    float alpha = IMU_COMP_ALPHA;
    roll_deg  = alpha * (roll_deg  + g_gyro.gyroX * dt) + (1.0f - alpha) * accRoll;
    pitch_deg = alpha * (pitch_deg + g_gyro.gyroY * dt) + (1.0f - alpha) * accPitch;

    // Map to MIDI CC
    uint8_t ccRoll  = angleToCC(roll_deg,  IMU_ROLL_RANGE_DEG);
    uint8_t ccPitch = angleToCC(pitch_deg, IMU_PITCH_RANGE_DEG);

    // Coalesce changes beyond deadband; send later in timed flush
    if (lastRollCC == 0xFF || (ccRoll > lastRollCC ? ccRoll - lastRollCC : lastRollCC - ccRoll) >= IMU_DEADBAND) {
        lastRollCC = ccRoll;
        pendingRollCC = ccRoll;
        pendingRollDirty = true;
    }
    if (lastPitchCC == 0xFF || (ccPitch > lastPitchCC ? ccPitch - lastPitchCC : lastPitchCC - ccPitch) >= IMU_DEADBAND) {
        lastPitchCC = ccPitch;
        pendingPitchCC = ccPitch;
        pendingPitchDirty = true;
    }

    // Timed IMU flush
    unsigned long nowMs = millis();
    if ((unsigned long)(nowMs - lastImuFlushMs) >= IMU_FLUSH_INTERVAL_MS) {
        if (pendingRollDirty) {
            Control_Surface.sendControlChange({CC_ROLL, Channel_1}, pendingRollCC);
            pendingRollDirty = false;
        }
        if (pendingPitchDirty) {
            Control_Surface.sendControlChange({CC_PITCH, Channel_1}, pendingPitchCC);
            pendingPitchDirty = false;
        }
        lastImuFlushMs = nowMs;
    }
}

#else
void imu_init() {}
void imu_update() {}
#endif
