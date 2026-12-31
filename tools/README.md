# tools

Helper programs and scripts. None of them is part of the product image.

| File | What it is for |
|---|---|
| `mlxdump.c` | Runs on the Pi. Shows the thermal picture in the terminal, measures how long a bus read takes, and records frames to a file. It was the first program that talked to the camera, and it made all the recordings. |
| `setup-dev.sh` | One-time setup of a development machine (written for Oracle Linux 10): turns on the git hooks, checks that the needed tools are installed, installs the pinned clang-format, creates `config.mk`. |
| `ci/build-libgpiod-arm64.sh` | Used only by the CI on GitHub: cross-builds libgpiod v1 for the Pi, because the x86 runner has no arm64 copy of it to link with. |

## mlxdump

```bash
make mlxdump                          # cross-compile to build/pi/mlxdump
scp -O build/pi/mlxdump root@stillhere-pi:/root/

/etc/init.d/S99stillhere stop         # the app and mlxdump cannot share the camera
/root/mlxdump -s 20                         # live picture for 20 s
/root/mlxdump -t                            # time 20 reads of a full subpage
/root/mlxdump -q -s 30 -o empty_room.bin    # record 30 s without the picture
```

It uses the same camera code as the app (`src/hal/pi/camera.c`), so a recording is exactly what the app
would have seen. It never overwrites an existing file. The file format is described in
[recordings](../recordings/README.md).
