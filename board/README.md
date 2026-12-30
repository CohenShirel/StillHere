# board

The Buildroot side of StillHere. Buildroot itself is not in this repository.

The image is built with the Buildroot package handed out in the course, `rpi-buildroot-2026.08`
(Buildroot 2026.08 with the course's Raspberry Pi 5 board files, root file system overlay and kernel
patch). That tree is used as it is: none of its files is changed. Everything StillHere adds is in this
directory, which is given to Buildroot as an external tree (`BR2_EXTERNAL`).

| File | What it is |
|---|---|
| `external.desc`, `external.mk`, `Config.in` | The three files that make a directory an external tree, here named `STILLHERE` |
| `configs/stillhere_defconfig` | The configuration of the image: the course's `trn_raspberrypi5_defconfig` with the four changes listed below |
| `config.txt` | The boot settings of the Pi: I2C at 400 kHz, SPI, and KEY1, KEY2 and the PIR as `gpio-key` devices |
| `package/stillhere/Config.in`, `stillhere.mk` | The package: cross-compiles this repository with `make pi` and installs the two programs |
| `package/stillhere/S99stillhere` | The start script. It becomes `/etc/init.d/S99stillhere` and starts the supervisor at boot |
| `package/stillhere/stillhere-modules.conf` | The kernel modules to load at boot. All are stock drivers: the project has no kernel code |

## What changed against the course's configuration

`configs/stillhere_defconfig` against `configs/trn_raspberrypi5_defconfig`:

| Change | Why |
|---|---|
| `BR2_PACKAGE_STILLHERE=y` added | builds and installs the app, the supervisor and the start script |
| `BR2_PACKAGE_RPI_FIRMWARE_CONFIG_FILE` points to `config.txt` here | the boot settings come from this repository |
| `BR2_PACKAGE_DROPBEAR=y`, `BR2_PACKAGE_GESFTPSERVER=y` added | ssh, to copy a new build to the Pi during development |
| `BR2_PACKAGE_LIBGPIOD=y` removed | the `stillhere` package selects libgpiod itself |

`config.txt` against the course's `board/raspberrypi/config_5.txt`: the I2C lines (on, 400 kHz),
`dtparam=spi=on`, and three `dtoverlay=gpio-key` lines (KEY1 on GPIO21, KEY2 on GPIO20, PIR on GPIO17).

## Building the image

```bash
cd rpi-buildroot-2026.08
make BR2_EXTERNAL=/path/to/StillHere/board stillhere_defconfig
make
```

The result is `output/images/sdcard.img`. The package takes the sources from the directory above `board/`,
so the image always holds the code of the checkout it was built from.

What the package puts in the image:

| Path on the device | From |
|---|---|
| `/usr/bin/stillhere`, `/usr/bin/stillhere-supervisor` | `make pi` |
| `/etc/init.d/S99stillhere` | `package/stillhere/S99stillhere` |
| `/etc/modules-load.d/stillhere.conf` | `package/stillhere/stillhere-modules.conf` |
| `/root/stillhere/` | an empty directory for the saved calibration (`/tmp` and `/var` are in RAM) |

## The same files as a patch

`stillhere-buildroot.patch`, in the top directory of the repository, holds this whole directory as one patch.
It is written by `tools/make-buildroot-patch.sh`. Its base is the course's `rpi-buildroot-2026.08` package,
which it leaves unchanged: every file in the patch is a new file of the external tree.
