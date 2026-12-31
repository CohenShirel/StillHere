# tests

Unit tests for the code that needs no hardware (`src/core/` and `src/gfx/`). They run on the PC, with the
[Unity](../third_party/README.md) framework: every `unit/test_*.c` file is a small program of its own.

| File | Tests | What it checks |
|---|---|---|
| `unit/test_state.c` | 32 | The state machine, with a made-up clock: warm-up, calibration countdown, people and motion, the 30 s hold, a person who sits still for two minutes, the camera failing and coming back, the LED colour of every mode |
| `unit/test_detect.c` | 14 | Detection on made-up frames: one to four people, blobs that are too small or only lukewarm, a room that warmed up as a whole, the steady count |
| `unit/test_calib.c` | 10 | The background is the average of 32 frames; the file loads back; a file that is cut short, has one changed bit or holds only zeros is refused; a power cut during a save keeps the old file |
| `unit/test_gfx.c` | 5 | A few pixels of each screen: the background colour, the heat map colours, the box around a person |

## Running

```bash
make test       # build and run the four test programs
make asan       # the same under AddressSanitizer and UBSan
make tsan       # the same under ThreadSanitizer, then the whole app for 20 s with keys typed in
make check      # format check + build with -Werror + make test (what the pre-commit hook runs)
```

The threads in `src/app/` have no unit tests: `make tsan` runs them together for 20 s.
The hardware layer (`src/hal/pi/`) and the supervisor are tested on the device.
