/* The I2C bus behind the Melexis glue. Private to src/hal/pi. */
#ifndef STILLHERE_MLX_I2C_H
#define STILLHERE_MLX_I2C_H

/* Opens the I2C bus device ("/dev/i2c-1"). Returns 0 or a negative errno. */
int mlx_i2c_open(const char *path);

/* Safe to call when the bus is not open. */
void mlx_i2c_close(void);

#endif
