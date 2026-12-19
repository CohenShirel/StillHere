# StillHere

[![CI](https://github.com/CohenShirel/StillHere/actions/workflows/ci.yml/badge.svg)](https://github.com/CohenShirel/StillHere/actions/workflows/ci.yml)

**Knows the room isn't empty even when nobody moves.** Presence detection and people counting with a
32×24 thermal camera and a PIR sensor, on a Raspberry Pi 5 running a custom Buildroot Linux.
No images are stored — only temperatures, processed on the device.

<!-- TODO(21.12): demo GIF - heat map on the LCD with a box around each person -->

## Why
A PIR motion sensor alone switches the lights off on someone reading quietly at a desk. StillHere adds a thermal
camera that sees body heat, keeps the room "occupied" while a person sits still, and counts up to three people.

## Features
- 0 / 1 / 2 / 3 / 3+ people on a 240×240 LCD, live heat map with a box per person (KEY2 switches view)
- Sensor fusion: PIR for fast motion, thermal camera for still people; room is EMPTY only after both are quiet for 30 s
- One-button calibration of the empty room (KEY1), saved atomically and restored after a power cut
- Traffic-light LEDs: red = warming up / calibrating / sensor error, yellow = empty, green = occupied
- Self-healing: a supervisor process restarts the app if it crashes or hangs; a hardware watchdog covers the supervisor
- Runs offline on its own Buildroot image (no Raspberry Pi OS, no network needed)

## Hardware
| Part | Interface | Linux driver |
|---|---|---|
| Raspberry Pi 5 | — | custom Buildroot image |
| MLX90640 thermal camera, 55°×35° (Adafruit 4407) | I2C @ 400 kHz | `i2c-dev` |
| HC-SR501 PIR | GPIO17 | `gpio-keys` |
| Waveshare 1.3" LCD HAT (ST7789, 240×240) + 2 keys | SPI + GPIO | `spidev`, `gpio-keys`, libgpiod |
| 3-colour LED traffic light | GPIO 18/22/23 | libgpiod |

## Architecture
<!-- TODO: architecture diagram image -->
Four threads (camera · input · decision · display) in one process, a separate supervisor process, and the
hardware watchdog. Hardware sits behind a small HAL, so the same logic runs on the Pi and in a PC simulator.

## Build and run
```bash
make host && build/host/stillhere --sim    # PC, simulated camera
make test                                   # unit tests (Unity)
make pi                                     # cross-compile with the Buildroot toolchain
make run                                    # copy to the Pi and run
```
The Buildroot side (defconfigs, kernel fragment, `config.txt`, the `stillhere` package) is in [board/](board/).

## Quality
Every pull request runs: clang-format check · cppcheck · `-Werror` build · unit tests · AddressSanitizer/UBSan ·
ThreadSanitizer · cross-build for aarch64. A pre-commit hook runs the fast part locally.

## Results
<!-- TODO(29.12): acceptance test table - requirement, trials, result -->

## Project layout
```
src/core/      pure logic: detection, calibration, state machine (unit-tested on the PC)
src/hal/pi/    real hardware: I2C camera, SPI LCD, keys/PIR, LEDs
src/hal/sim/   the same interfaces, simulated
src/gfx/       drawing into a 240×240 RGB565 buffer
src/app/       threads, main, log
src/supervisor/ restarts the app, feeds the watchdog
board/         Buildroot configuration and the stillhere package
tests/unit/    Unity tests
third_party/   Melexis MLX90640 driver (Apache-2.0), Unity (MIT)
```

## About
Final project of the ABRA Embedded Linux bootcamp, December 2026 — Shirel Cohen.
