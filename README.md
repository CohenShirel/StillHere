# StillHere

[![CI](https://github.com/CohenShirel/StillHere/actions/workflows/ci.yml/badge.svg)](https://github.com/CohenShirel/StillHere/actions/workflows/ci.yml)

**Knows the room isn't empty even when nobody moves.** Presence detection and people counting with a
32×24 thermal camera and a PIR sensor, on a Raspberry Pi 5 running its own Buildroot Linux.
The camera sees temperatures, not pictures, and everything is processed on the device.

The Buildroot changes are one patch, in a repository of its own:
[stillhere-buildroot.patch](https://github.com/CohenShirel/StillHere-buildroot/blob/main/stillhere-buildroot.patch).

## Why
A PIR motion sensor alone switches the lights off on someone reading quietly at a desk. StillHere adds a thermal
camera that sees body heat, keeps the room "occupied" while a person sits still, and counts up to three people.

## What it does
- Shows 1, 2, 3 or 3+ people on a 240×240 LCD. KEY2 switches to a live heat map with a box around each person.
- Uses two sensors: the PIR for motion, the thermal camera for people who sit still. When people leave, the
  room becomes `EMPTY` after both sensors have been quiet for 30 s.
- Learns the empty room when KEY1 is pressed. The result is saved to a file and loaded again after a power cut.
- Shows the state on three LEDs: red, yellow and green.
- Recovers by itself: a supervisor process restarts the app when it crashes or stops responding, and the
  hardware watchdog resets the board if the supervisor itself stops.
- Starts by itself at power-on, from its own Buildroot image, and needs no network.

| State | Screen | LED |
|---|---|---|
| The camera is warming up (5 minutes from power-on) | `WARMING UP` | red |
| No saved calibration | `PRESS KEY1` | red |
| Calibrating, after KEY1 | `CALIBRATING 10` … `1`, then `CALIBRATING` while it learns (about 4 s) | red |
| Empty room | `EMPTY` | yellow |
| Only the PIR saw something | `MOTION` | green |
| People counted | `1 PERSON`, `2 PEOPLE`, `3 PEOPLE`, or `3+` for four or more | green |
| The first 30 s after the last detection | the last screen stays | green |
| The camera does not answer | `SENSOR ERROR` | red |

## Hardware
| Part | Connected through | Linux interface |
|---|---|---|
| Raspberry Pi 5 | | |
| MLX90640 thermal camera, 32×24 pixels, 55°×35° (Adafruit 4407) | I2C at 400 kHz | `/dev/i2c-1` (`i2c-dev`) |
| HC-SR501 PIR sensor | GPIO17 | input device (`gpio-keys`) |
| Waveshare 1.3" LCD HAT: ST7789 screen, 240×240 | SPI0 and GPIO 24, 25, 27 | `/dev/spidev0.0` (`spidev`), libgpiod |
| KEY1 and KEY2 on the HAT | GPIO21, GPIO20 | input devices (`gpio-keys`) |
| Red, yellow and green LEDs | GPIO 22, 23, 18 | libgpiod |
| The watchdog of the Pi | | `/dev/watchdog` |

The project has no kernel code. It uses only drivers that come with the kernel.

## How it works
```
                    hardware watchdog: resets the board after 10 s without a feed
                             ▲ fed once a second
                ┌────────────┴────────────┐
                │  stillhere-supervisor   │  starts the app; after 3 s without a heartbeat
                │  (a process of its own) │  it kills the app and starts it again
                └────────────▲────────────┘
                             │ pipe: one byte a second, only while all four threads keep moving
┌────────────────────────────┴─────────────────────────────────────┐
│ stillhere (one process: main and four worker threads)            │
│                                                                  │
│ camera thread ──frame───┐                                        │
│                         ├──> decision thread ──view──> display   │
│ input thread ──events───┘    detect → state machine    thread    │
└──────────────────────────────────────────────────────────────────┘
```

**Detection.** Each frame is compared with the empty room that was learned at calibration. The median
difference is removed first, so a room that warmed up as a whole does not look like a person. Pixels more than
2 °C above the room are grouped into blobs. A blob is a person when it has at least 6 pixels and its warmest
pixel is at least 4 °C above the room. A new count is shown after it stayed the same for 4 frames, about half
a second.

**State machine.** One function, `state_step()` in `src/core/state.c`, takes the current state, the inputs and
the time, and updates the state. The time is a parameter, so the unit tests go through a 30 s hold or a
5 minute warm-up without waiting.

**Hardware layer.** The camera, the keys and the PIR, the screen and the LEDs each sit behind a small header in
`include/`. Every one has a real implementation for the Pi and a simulated one for the PC, and the Makefile
links one of them. So the same logic runs on the device, in the PC simulator and in the unit tests.

More in [src](src/README.md) and [include](include/README.md).

## Build and run
On a PC, without any hardware:
```bash
make host                                             # build with the simulated hardware
build/host/stillhere --calib calib.bin --run-for 60   # type 1 = KEY1, 2 = KEY2, p / o = PIR on / off, x = freeze the input thread, then Enter
```
The picture of the screen is written to `screen.ppm` and the LED colour is printed. Without a recording the
simulated camera shows an empty room; `--replay <file>` plays a [recording](recordings/README.md) from the device.
As on the device, the app shows `WARMING UP` and ignores KEY1 until Linux has been up for 5 minutes.
`touch sim_camera_off` unplugs the simulated camera (`SENSOR ERROR`); deleting the file plugs it back,
and the 5 minute warm-up starts again.

For the Pi:
```bash
cp config.mk.example config.mk    # once: set BR_OUTPUT (the output directory of the Buildroot tree) and PI_HOST
make pi                           # cross-compile with the Buildroot toolchain
make deploy                       # stop the running service and copy both programs to the Pi over ssh
make run ARGS="--run-for 30"      # deploy, then run the app on the Pi for 30 s
```
On the device itself nothing has to be run: `/etc/init.d/S99stillhere` starts the supervisor at boot.
After `make deploy` the service stays stopped until the next boot, or until `/etc/init.d/S99stillhere start`.

| Option of `stillhere` | Meaning |
|---|---|
| `--calib <file>` | where the learned empty room is kept (default: `/root/stillhere/calib.bin`) |
| `--log <file>` | write one CSV line per frame: time, frame number, blobs, PIR, state, people |
| `--run-for <seconds>` | exit after this time |
| `--replay <file>` | PC build: use a recording as the camera |
| `--heartbeat-fd <fd>` | added by the supervisor: where the app writes its heartbeat |

## The Buildroot image and the patch
The image is built with the Buildroot package that was handed out in the course, `rpi-buildroot-2026.08`
(Buildroot 2026.08 with the course's Raspberry Pi 5 files). The changes to it are one patch, kept in a
repository of its own:
**[stillhere-buildroot.patch](https://github.com/CohenShirel/StillHere-buildroot/blob/main/stillhere-buildroot.patch)**
in [StillHere-buildroot](https://github.com/CohenShirel/StillHere-buildroot).

The origin of the patch is that course package. It changes none of its files: it adds one directory,
`stillhere/`, which Buildroot takes as an external tree (`BR2_EXTERNAL`):

- `configs/stillhere_defconfig`: the course's `trn_raspberrypi5_defconfig`, plus the `stillhere` package, ssh,
  and our own `config.txt`
- `config.txt`: I2C at 400 kHz, SPI, and the two keys and the PIR as `gpio-key` devices
- `package/stillhere/`: downloads this repository at a fixed commit, builds it with `make pi`, and installs the
  two programs, the list of kernel modules to load, and the start script `/etc/init.d/S99stillhere`

This repository is the source code of that package.

```bash
cd rpi-buildroot-2026.08
patch -p1 < /path/to/stillhere-buildroot.patch
make BR2_EXTERNAL=$PWD/stillhere stillhere_defconfig
make rpi-firmware-reinstall           # only in a tree that was built before
make                                  # the image is output/images/sdcard.img
```
Buildroot does not notice that the settings of a package changed. Without the fourth command, a tree that was
already built keeps the old `config.txt` in the image, without I2C, SPI and the keys.

## Tools
| Tool | Version | Used for |
|---|---|---|
| Buildroot | 2026.08, the course package | the whole image: Linux 6.12.61, BusyBox, the `stillhere` package |
| Bootlin aarch64 toolchain, through Buildroot | gcc 14.3, glibc 2.41 | cross-compiling for the Pi |
| GNU Make | 4.4 | one Makefile for the PC build, the Pi build, the tests and the checks |
| libgpiod | 1.6.5 (the v1 API) | the LEDs and the control pins of the screen |
| MLX90640 library from Melexis | commit `f6be7ca` | turning the raw words of the camera into °C |
| Unity | 2.7.2 | unit tests on the PC |
| AddressSanitizer, UBSan, ThreadSanitizer | part of gcc | memory errors, undefined behaviour, data races between the threads |
| cppcheck | 2.18 on the PC, 2.13 on GitHub | static analysis |
| clang-format | 20.1.8 | one code layout, checked before every commit |
| git hooks and GitHub Actions | | `make check` before every commit of code, all the checks on every pull request |
| dropbear | 2026.94 | ssh to the Pi, to copy a new build during development |

The two libraries that are not ours are in [third_party](third_party/README.md), unchanged.

## Tests and checks
- 61 unit tests of the logic and the drawing: `make test`. See [tests](tests/README.md).
- The same tests under AddressSanitizer and UBSan (`make asan`) and under ThreadSanitizer (`make tsan`), which
  also runs the whole app for 20 s with keys typed in.
- `make check` (format check, build with `-Werror`, unit tests) runs before every commit that touches a `.c`,
  `.h` or make file, through a [git hook](.githooks/README.md).
- GitHub runs all of it again for every pull request, with cppcheck and a cross-build for the Pi.
  See [.github/workflows](.github/workflows/README.md).

## Measured on the device
On the Pi, 30–31.12.2026. One run each, unless the row says otherwise.

| What | Target | Measured |
|---|---|---|
| Power on → `WARMING UP` on the screen, no network | under 60 s | 22 to 25 s (5 boots, stopwatch) |
| An empty room stays `EMPTY` | at least 98 % of 10 minutes | 100 % of 1,063 s |
| The last screen stays after the last detection | 30 s | 30.1 s |
| Complete thermal images read per second | | 7.8 |
| The app is killed (`kill -9`) → running again | | 1.1 s and 1.2 s (two runs) |
| The app freezes (`kill -STOP`) → restarted | 3 s without a heartbeat | 3.4 s |
| The supervisor freezes → the watchdog resets the board | 10 s | 9.7 s; after the boot the app starts by itself |
| The camera stops answering (simulated in software) → `SENSOR ERROR` | 3 s | 3.0 s; detecting again 0.7 s after the bus came back |

## Project layout
```
src/core/        the logic: detection, calibration, state machine (unit-tested on the PC)
src/gfx/         drawing into a 240×240 buffer
src/hal/pi/      the real hardware: camera, screen, keys and PIR, LEDs
src/hal/sim/     the same interfaces, simulated
src/app/         main, the four threads, the per-frame log
src/supervisor/  restarts the app, feeds the watchdog
include/         one header per module
tests/unit/      the unit tests
tools/           the recorder for the camera, the set-up script
recordings/      the format of the camera recordings
third_party/     the Melexis MLX90640 library (Apache-2.0) and Unity (MIT)
```
Every top-level directory has a readme: [src](src/README.md) · [include](include/README.md) ·
[tests](tests/README.md) · [tools](tools/README.md) · [recordings](recordings/README.md) ·
[third_party](third_party/README.md) · [.githooks](.githooks/README.md) ·
[.github/workflows](.github/workflows/README.md).

## About
Final project of the ABRA Embedded Linux bootcamp, December 2026 — Shirel Cohen.
