# src

The source code of the two programs that run on the device: the app (`stillhere`) and its supervisor
(`stillhere-supervisor`).

| Directory | What is in it |
|---|---|
| `core/` | The logic, with no hardware and no threads. `detect.c` finds people in a frame, `calib.c` learns the empty room and keeps it in a file, `state.c` is the state machine. Unit-tested on the PC. |
| `gfx/` | Draws the status screen and the heat map into a 240×240 buffer in memory (`render.c`), with a 5×7 font (`font.c`). |
| `hal/pi/` | The real hardware: the thermal camera over I2C (`camera.c`, `mlx_i2c.c`), the LCD over SPI (`display_st7789.c`), the keys and the PIR as input devices (`input.c`), the LEDs (`leds.c`). The GPIO output pins are in `pins.h`; the pins of the keys and the PIR are set in `config.txt` of the [Buildroot patch](https://github.com/CohenShirel/StillHere-buildroot). |
| `hal/sim/` | The same four interfaces without hardware: a recording (or a generated empty room) as the camera, the keyboard as the keys and the PIR, an image file as the screen, printed LED colours. |
| `app/` | `main.c` reads the options, starts the threads and sends the heartbeat. `threads.c` holds the four threads and the data they share. `log.c` writes one CSV line per frame when `--log` is given. |
| `supervisor/` | A separate small program. It starts the app, restarts it when it dies or stops sending heartbeats, and feeds the hardware watchdog. |

## How a frame becomes a picture

```
camera thread ──frame──┐
                       ├──> decision thread ──view──> display thread ──> LCD + LEDs
input thread ──events──┘     detect → state
```

- The camera thread reads a full image about 8 times a second.
- The input thread waits for KEY1, KEY2 and the PIR.
- The decision thread subtracts the empty room, counts the people and steps the state machine.
- The display thread draws only when the picture changes.
- `main` checks once a second that all four threads moved, and only then writes one heartbeat byte to the
  supervisor.

## One code base, two builds

`make host` links `core`, `gfx` and `app` with `hal/sim` into `build/host/stillhere`.
`make pi` links the same files with `hal/pi`, the Melexis library and libgpiod into `build/pi/stillhere`.
Both also build `stillhere-supervisor` from `supervisor/`.
The hardware layer is chosen when linking, so the logic has no `#ifdef`.

Nothing in `core/` includes a Linux device header, `<pthread.h>` or a file from `hal/`. That is what lets the
unit tests run on the PC.
