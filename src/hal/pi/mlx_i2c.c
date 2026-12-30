/* The I2C functions the Melexis library expects, on top of i2c-dev. */
#include "mlx_i2c.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/i2c.h>
#include <linux/i2c-dev.h>

#include "MLX90640_I2C_Driver.h"

/* The EEPROM dump is the longest read. */
#define MAX_READ_WORDS MLX90640_EEPROM_DUMP_NUM

static int bus_fd = -1;

/* Only the camera thread reads. */
static uint8_t rx_bytes[MAX_READ_WORDS * 2];

int mlx_i2c_open(const char *path)
{
    bus_fd = open(path, O_RDWR | O_CLOEXEC);
    if (bus_fd < 0) {
        int err = errno;

        fprintf(stderr, "camera: open %s: %s\n", path, strerror(err));
        return -err;
    }
    return 0;
}

void mlx_i2c_close(void)
{
    if (bus_fd >= 0)
        close(bus_fd);
    bus_fd = -1;
}

void MLX90640_I2CInit(void)
{
}

/* The bus speed is set in the device tree. */
void MLX90640_I2CFreqSet(int freq)
{
    (void)freq;
}

/* It would reset every device on the bus, and we do not need it. */
int MLX90640_I2CGeneralReset(void)
{
    return -MLX90640_I2C_WRITE_ERROR;
}

/* 16-bit register addresses do not fit SMBus. I2C_RDWR uses a repeated start. */
int MLX90640_I2CRead(uint8_t slaveAddr, uint16_t startAddress, uint16_t nMemAddressRead,
                     uint16_t *data)
{
    uint8_t reg[2] = {(uint8_t)(startAddress >> 8), (uint8_t)(startAddress & 0xFF)};
    struct i2c_msg msgs[2] = {
        {.addr = slaveAddr, .flags = 0, .len = sizeof reg, .buf = reg},
        {.addr = slaveAddr,
         .flags = I2C_M_RD,
         .len = (uint16_t)(nMemAddressRead * 2),
         .buf = rx_bytes},
    };
    struct i2c_rdwr_ioctl_data xfer = {.msgs = msgs, .nmsgs = 2};

    if (nMemAddressRead > MAX_READ_WORDS)
        return -MLX90640_I2C_NACK_ERROR;
    if (ioctl(bus_fd, I2C_RDWR, &xfer) < 0)
        return -MLX90640_I2C_NACK_ERROR;

    /* High byte first. */
    for (int i = 0; i < nMemAddressRead; i++)
        data[i] = (uint16_t)((rx_bytes[2 * i] << 8) | rx_bytes[2 * i + 1]);
    return MLX90640_NO_ERROR;
}

/* Only control and status: a write into the EEPROM cannot be undone. */
int MLX90640_I2CWrite(uint8_t slaveAddr, uint16_t writeAddress, uint16_t data)
{
    uint8_t bytes[4] = {(uint8_t)(writeAddress >> 8), (uint8_t)(writeAddress & 0xFF),
                        (uint8_t)(data >> 8), (uint8_t)(data & 0xFF)};
    struct i2c_msg msg = {.addr = slaveAddr, .flags = 0, .len = sizeof bytes, .buf = bytes};
    struct i2c_rdwr_ioctl_data xfer = {.msgs = &msg, .nmsgs = 1};

    if (writeAddress != MLX90640_CTRL_REG && writeAddress != MLX90640_STATUS_REG)
        return -MLX90640_I2C_WRITE_ERROR;
    if (ioctl(bus_fd, I2C_RDWR, &xfer) < 0)
        return -MLX90640_I2C_NACK_ERROR;
    return MLX90640_NO_ERROR;
}
