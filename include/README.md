# include

The interface of every module: one header per module, holding only what other modules need.

| Header | What it declares | Implemented in |
|---|---|---|
| `stillhere.h` | The shared types: `frame_t` (24 rows × 32 columns of temperatures in °C), `background_t`, the room modes, the events, the LED colours | — |
| `camera.h` | Open the camera, read one frame, close | `src/hal/pi/camera.c`, `src/hal/sim/camera.c` |
| `input.h` | Wait for an event: KEY1, KEY2, PIR on, PIR off | `src/hal/pi/input.c`, `src/hal/sim/input.c` |
| `display.h` | Send a finished picture to the screen | `src/hal/pi/display_st7789.c`, `src/hal/sim/display_ppm.c` |
| `leds.h` | Light one of the three LEDs | `src/hal/pi/leds.c`, `src/hal/sim/leds.c` |
| `detect.h` | Find the people in a frame, and steady the count | `src/core/detect.c` |
| `calib.h` | Learn the empty room, save it, load it | `src/core/calib.c` |
| `state.h` | The state machine and its times: 30 s hold, 10 s countdown, 5 min warm-up | `src/core/state.c` |
| `gfx.h` | `screen_t` and the two drawing functions | `src/gfx/render.c` |
| `log.h` | The per-frame log | `src/app/log.c` |

The four hardware headers (`camera.h`, `input.h`, `display.h`, `leds.h`) each have two implementations: the
real one in `src/hal/pi/` and a simulated one in `src/hal/sim/`. The Makefile links one of them.

Headers that only one directory uses (`threads.h`, `font.h`, `pins.h`, `mlx_i2c.h`) stay next to their
`.c` files in `src/`.

Functions that can fail return `0` on success and a negative `errno` value on failure.
`input_wait_event` returns `1` for an event and `0` for a timeout.
