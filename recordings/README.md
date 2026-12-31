# recordings

Recordings of the thermal camera, made on the Pi and replayed on the PC to tune and test the detection
without the hardware. A recording holds only temperatures (24 rows × 32 columns per frame), never an image.

The recordings themselves are not in git (they are large); this file describes their format.

## Format

Little endian. A 12-byte header, then one record per frame:

| Part | Field | Type |
|---|---|---|
| header | `"SHRC"` | 4 bytes |
| header | version (1), rows (24), cols (32), reserved (0) | 4 × `uint16` |
| frame | sequence number | `uint32` |
| frame | time in ms (monotonic clock) | `uint64` |
| frame | 768 temperatures in °C, row by row from the top | 768 × `float` |

One frame is 3084 bytes, so 30 s at about 7.8 frames a second is about 725 KB.

## Recording and replaying

```bash
# on the Pi. Stop the app first: two programs that read the camera take frames from each other
/root/mlxdump -s 30 -o p1_sit_2m5.bin

# on the PC
build/host/stillhere --replay recordings/p1_sit_2m5.bin --calib calib.bin
```

The file name is an example: use a recording of your own. Without `--replay` the simulator shows an empty
room at 22 °C.

`mlxdump` is built with `make mlxdump` (see [tools](../tools/README.md)). The replay keeps the recorded
timing, except gaps of a second or more, and starts again at the end of the file.
