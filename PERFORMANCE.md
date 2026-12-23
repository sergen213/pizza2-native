# Performance

Rules: give machine, build type, window size, settings and sample count. Average = frames divided by time. "1 % low" =
1000 divided by the mean of the slowest 1 % of frame times in ms. A queued frame is not a displayed frame.

## Measured

| Item | Result | Conditions |
|---|---|---|
| Guest to host round trip, prototype | 60.9 to 65.9 ns, 6 runs | Ryzen 7 5700X3D, Linux 7.4.0-2-cachyos, GCC 16.2 `-O2`, 1,000,000 calls each, no argument handling |

The game itself has **not been measured yet**.

## The original

| Item | Value | Source |
|---|---|---|
| City and restaurant picture when idle | 83 ms, 12 per second | constant at 0x481713, [timing analysis](docs/timing-analysis.md) |
| Main loop | wakes at least every 20 ms | constant at 0x404e48 |
