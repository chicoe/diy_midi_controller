# DIY MIDI Controller Firmware

ESP32-S3 based MIDI controller firmware for rapid prototyping.

> Disclaimer: This firmware was built for educational purposes and partially authored with the assistance of LLMs. While it’s designed to be clear and modifiable for students, additional validation and testing are recommended before any production or commercial use.

## What it does
- 16 potentiometers (CC 16–31)
- 2 joystick axes (CC 1 Mod Wheel, CC 2 Breath)
- 1 joystick button (CC 80)
- Optional IMU (BMI160): sends Pitch and Roll only (CC 50 = Pitch, CC 51 = Roll)
- MIDI over USB and Bluetooth LE (Control Surface library)
- Anti-flicker analog handling: EMA smoothing + per-step hysteresis


```

## Hardware pins (ESP32-S3)
| Function        | Default Pin(s) | Notes |
|-----------------|----------------|-------|
| Pots (16)       | 3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18 | ADC-capable |
| Joystick Axes   | 1 (X), 2 (Y)   | ADC |
| Joystick Button | 42             | Digital input |
| IMU SDA / SCL   | 41 / 40        | I2C @ 400 kHz |
| IMU Addr        | 0x68           | SDO tied low |

Note: BMI160 has no magnetometer; only accel + gyro.

## MIDI map
| Control             | CC(s)          |
|---------------------|----------------|
| Pots 1–16           | 16–31          |
| Joystick X / Y      | 1 / 2          |
| Joystick Button     | 80             |
| IMU Pitch / Roll    | 50 / 51        |

## Build (Arduino IDE or PlatformIO)
Install libraries:
- Control Surface: https://github.com/tttapa/Control-Surface
- FastIMU (only if using IMU)

Board settings (ESP32-S3):
- USB CDC On Boot: Enabled
- Partition: Default
- CPU Freq: default OK

## Configure features (td_midi_usb_ble/config.h)
```
ENABLE_POTS        // 1 = include potentiometers
ENABLE_JOYSTICK    // 1 = include joystick axes + button
ENABLE_IMU         // 1 = include IMU (pitch & roll only)
ENABLE_IMU_CALIB   // 1 = run accel/gyro calibration at startup (blocking)
IMU_SDA_PIN / IMU_SCL_PIN  // I2C pins (default 41 / 40)

// Analog behavior
// MIDI_SMOOTH_SHIFT is defined in the main sketch (fixed EMA), but you can tune hysteresis here:
MIDI_HYSTERESIS_COUNTS  // ADC-count hysteresis around CC step boundaries (default 16)
IMU_COMP_ALPHA          // Complementary filter alpha (default 0.98)
IMU_PITCH_RANGE_DEG     // Pitch range mapped to 0..127 (default ±60°)
IMU_ROLL_RANGE_DEG      // Roll range mapped to 0..127 (default ±60°)
```



## How analog filtering works (teaching notes)
- EMA smoothing: a light low-pass filter on raw ADC to reduce random noise.
- Hysteresis: prevents rapid toggling at 7‑bit CC boundaries by requiring a small “push” to change steps. No extra lag versus time-based filters.
- You can tune hysteresis via `MIDI_HYSTERESIS_COUNTS`; higher = more stable, lower = more responsive.

## Common customizations (for students/LLMs)
- Change pot CCs: edit `ANALOG_CCS[]` in `td_midi_usb_ble.ino` (keep the pin/CC pairs).
- Add buttons: create `CCButton button{ pin, { cc, Channel_1 } };` and call `button.update();` in the loop via Control Surface (or use the built-in components).
- Add more pots: extend `POT_PINS[]` and append entries to `ANALOG_CCS[]` with new CC numbers.
- Change IMU CCs: edit `CC_PITCH` / `CC_ROLL` inside `imu.cpp`.
- Adjust IMU feel: tweak `IMU_COMP_ALPHA`, `IMU_PITCH_RANGE_DEG`, `IMU_ROLL_RANGE_DEG` in `config.h`.

When using an LLM to modify code:
- Mention board (ESP32-S3), libraries (Control Surface, FastIMU), and file names.
- Ask for minimal diffs and to preserve existing style and pins.
- Validate pin choices: use ADC-capable pins; avoid strapping pins (0, 3, 45, 46) and USB D+/D- (19, 20).

## Troubleshooting
- No MIDI over USB: ensure “USB CDC On Boot” is enabled and try another cable/port.
- Jitter or flicker near values: raise `MIDI_HYSTERESIS_COUNTS` or `MIDI_SMOOTH_SHIFT` (in code).
- IMU not responding: check address 0x68 wiring and SDA=41 / SCL=40; ensure pull-ups if your breakout needs them.
- Pitch/Roll inverted or off: swap axes or adjust signs in `imu.cpp` (atan2 formulas) and ranges in `config.h`.

## License
This project is licensed under GPL-3.0-or-later (see LICENSE).

What this means for you (short version):
- You can use, remix, and distribute this project for any purpose.
- If you distribute binaries or modified versions, you must provide the source code of your modifications under GPL-3.0-or-later and keep attribution.
- There is no warranty.


## Credits
Control Surface (MIDI) and FastIMU (sensor abstraction).

---
Have fun building and hacking your MIDI controller!