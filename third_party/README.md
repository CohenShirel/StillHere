# third_party

Code that is **not ours**. Never edit these files — if a change is needed, wrap it in our own code.
`make format`, `cppcheck` and the review agents skip this folder.

| Folder | What | Version | License | Why we use it |
|---|---|---|---|---|
| `melexis/` | Official MLX90640 driver from Melexis (`MLX90640_API.c/.h`, `MLX90640_I2C_Driver.h`) | github.com/melexis/mlx90640-library @ `f6be7ca` (Feb 2023) | Apache-2.0 | Turns raw camera words into °C using the per-device calibration in the EEPROM (datasheet §11). Re-implementing it is ~600 lines of math with no learning value. **We write the 5 I2C glue functions it expects** in `src/hal/pi/mlx_i2c.c`. |
| `unity/` | Unity unit-test framework (`unity.c/.h`, `unity_internals.h`) | github.com/ThrowTheSwitch/Unity @ `fe4baa3` (Dec 2026) | MIT | Standard C test framework in embedded (used in "TDD for Embedded C"). One `.c` file, no dependencies. |

## The contract Melexis expects from us (`MLX90640_I2C_Driver.h`)
```c
void MLX90640_I2CInit(void);
int  MLX90640_I2CGeneralReset(void);
int  MLX90640_I2CRead(uint8_t slaveAddr, uint16_t startAddress, uint16_t nMemAddressRead, uint16_t *data);
int  MLX90640_I2CWrite(uint8_t slaveAddr, uint16_t writeAddress, uint16_t data);
void MLX90640_I2CFreqSet(int freq);
```
Return 0 on success, negative on error. Implemented with `/dev/i2c-1` + `ioctl(I2C_RDWR)` (16-bit register addresses —
the SMBus calls from the course slides only support 8-bit registers).

⚠️ **Gotcha:** `MLX90640_API.h` uses `uint16_t` without including `<stdint.h>`. Any file of ours that includes it must
`#include <stdint.h>` first (we don't edit third-party files).
