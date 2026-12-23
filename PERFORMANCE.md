# Performance

Rules: give machine, build type, window size, settings and sample count. Average = frames divided by time. "1 % low" =
1000 divided by the mean of the slowest 1 % of frame times in ms. A queued frame is not a displayed frame.

Machine: Ryzen 7 5700X3D, GTX 1080 Ti (580.196.11), Linux 7.4.0-2-cachyos, RelWithDebInfo, private KWin session. Other work
was running on the machine during some of the measurements.

## The game

| Item | Result | Conditions |
|---|---|---|
| Presentation, no limit | 738 FPS average, 1 % low 380 | 3840x2160, Vulkan, Classic, running city, 10 s |
| Presentation, no limit, Enhanced with art | Vulkan 1926 FPS average, 1 % low 463; OpenGL 1112, 1 % low 267 | 3840x2160, 10 s; frames without new content repeat the last picture |
| Presentation, 60 Hz vsync, Enhanced with art | Vulkan 60.0 FPS average, 1 % low 52.6, 99 % of frames within 17.0 ms; OpenGL 60.0, 56.8, 16.9 ms | 3840x2160, 10 s |
| Pictures drawn by the game | 62.5 per second (original: 12) | the same |
| Memory, Enhanced with art at 4K | 319 MiB (Vulkan), 609 MiB (OpenGL) at most | the same |
| Input to game | 0.03 ms median, 3.1 ms at most (original loop: 16.6 and 33.7 ms) | posted events, no window |
| CPU in the idle city | 16.8 % of one core at 16 ms, 3.2 % at the original 83 ms | no window |
| Quick save / quick load | 51 to 66 ms / 128 to 147 ms | |
| HD mirror | 0.1 to 0.4 ms per frame on game threads, 0.2 to 1.1 ms on its own thread | up to 2.2 ms at the farthest zoom |

## Renderer alone

`pc2_renderer_bench`, 3840x2160, layers of 4264x2400, median and 99 % frame time in ms:

| Load | Vulkan | OpenGL |
|---|---|---|
| Present only | 0.46 / 1.36 | 0.80 / 3.23 |
| Full picture upload | 0.64 / 1.97 | 1.33 / 3.24 |
| 3000 sprites | 4.00 / 7.01 | 6.42 / 7.79 |
| Upload, 3000 sprites and copies | 4.83 / 7.51 | 9.11 / 11.25 |

## Guest calls

Guest to host round trip in the prototype: 60.9 to 65.9 ns in 6 runs of 1,000,000 calls.

## The original

| Item | Value | Source |
|---|---|---|
| City and restaurant picture when idle | 83 ms, 12 per second | constant at 0x481713, [timing analysis](docs/timing-analysis.md) |
| Main loop | wakes at least every 20 ms | constant at 0x404e48 |
