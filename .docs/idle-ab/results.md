# Isolated shell comparison, 13 December 2026

The original is the December 4 revision immediately before the four optimization commits. The current build includes all four. Both were built from clean Git archives using the same compiler, build type and tools. Each ran with its own documented jemalloc settings and transparent huge pages disabled. This measures the combined changes.

All figures below are medians across three independent launches per build. Each idle window lasted 30 seconds. After panel use, all three current runs used less private RAM and GPU memory than any original run. Fresh idle CPU ranges overlapped. The difference in idle CPU time was about seven milliseconds per 30 seconds. GPU memory is separate from system RAM. The RAM rows describe overlapping pages and should never be added together.

## Fresh idle

| Measurement | Original | Current | Difference |
|---|---:|---:|---:|
| Private RAM, MiB | 308.7 | 263.0 | -45.7 (-14.8%) |
| Anonymous RAM, MiB | 207.0 | 198.8 | -8.2 (-4.0%) |
| Proportional RAM (PSS), MiB | 339.7 | 292.0 | -47.7 (-14.0%) |
| Resident RAM (RSS), MiB | 607.8 | 538.3 | -69.5 (-11.4%) |
| GPU memory, MiB | 244 | 180 | -64 (-26.2%) |
| CPU, % of one core | 0.0540 | 0.0294 | -0.0246 percentage points |
| CPU time, ms | 16.2 | 8.8 | -7.4 (-45.6%) |

## Idle after panel use

| Measurement | Original | Current | Difference |
|---|---:|---:|---:|
| Private RAM, MiB | 320.9 | 268.3 | -52.5 (-16.4%) |
| Anonymous RAM, MiB | 218.5 | 204.1 | -14.4 (-6.6%) |
| Proportional RAM (PSS), MiB | 352.2 | 297.8 | -54.4 (-15.4%) |
| Resident RAM (RSS), MiB | 629.5 | 543.7 | -85.8 (-13.6%) |
| GPU memory, MiB | 246 | 183 | -63 (-25.6%) |
| CPU, % of one core | 0.1164 | 0.0924 | -0.0240 percentage points |
| CPU time, ms | 34.9 | 27.7 | -7.2 (-20.6%) |

## Panel sequence

| Measurement | Original | Current | Difference |
|---|---:|---:|---:|
| CPU time, ms | 598.0 | 387.2 | -210.8 (-35.3%) |
| Elapsed time, s | 10.13 | 10.12 | -0.01 (-0.1%) |

## Individual runs

| Build | Run | Idle window | Private MiB | Anonymous MiB | PSS MiB | RSS MiB | GPU MiB | CPU % | Idle CPU ms |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|
| original | 1 | Fresh | 307.75 | 206 | 338.55 | 606.53 | 244 | 0.0545 | 16.36 |
| original | 1 | After use | 320.85 | 218.5 | 352.19 | 629.46 | 246 | 0.1195 | 35.87 |
| original | 2 | Fresh | 308.72 | 207.04 | 339.66 | 607.78 | 244 | 0.0296 | 8.88 |
| original | 2 | After use | 319.04 | 216.76 | 350.5 | 627.48 | 246 | 0.1164 | 34.94 |
| original | 3 | Fresh | 330.96 | 229.27 | 361.22 | 624.03 | 244 | 0.0540 | 16.20 |
| original | 3 | After use | 343.12 | 241.05 | 374.39 | 651.09 | 246 | 0.1010 | 30.31 |
| current | 1 | Fresh | 263.02 | 198.84 | 292.01 | 538.32 | 180 | 0.0504 | 15.11 |
| current | 1 | After use | 268.31 | 204.09 | 297.81 | 543.7 | 183 | 0.0941 | 28.22 |
| current | 2 | Fresh | 245.74 | 181.6 | 275.26 | 515.5 | 180 | 0.0287 | 8.60 |
| current | 2 | After use | 251.82 | 187.28 | 281.53 | 529.12 | 183 | 0.0797 | 23.91 |
| current | 3 | Fresh | 284.18 | 220.05 | 313.7 | 557.97 | 180 | 0.0294 | 8.82 |
| current | 3 | After use | 289.55 | 225.05 | 319.28 | 566.11 | 183 | 0.0924 | 27.73 |

| Build | Run | Panel CPU ms | Elapsed seconds |
|---|---:|---:|---:|
| original | 1 | 693.25 | 10.168 |
| original | 2 | 566.61 | 10.128 |
| original | 3 | 598.03 | 10.134 |
| current | 1 | 385.43 | 10.111 |
| current | 2 | 396.43 | 10.127 |
| current | 3 | 387.19 | 10.124 |

## Method and limits

1. Each run started a new headless Gamescope session, nested Hyprland and the full shell with its own native plugins. The order was original, current, current, original, original, current. The sandbox gave each run a fresh home, private session bus, network namespace and Wayland socket. It used the same shell settings, colour scheme, wallpaper, profile image, applications and icons. No shell code was instrumented. A compositor-only adapter requested the Wayland versions available from Gamescope.
2. The two outputs ran at 2560×1440 and 1920×1080, both at 60 Hz, with focus on the larger display. Qt reported OpenGL on the NVIDIA GeForce RTX 5070 in each run. The nested compositor had animations disabled. Shell animations used the same settings on both builds.
3. After about 13 seconds of startup, the sampler measured idle. It then opened and closed the dashboard five times, the sidebar once and the launcher once. Each cycle waited 750 ms after opening and 550 ms after closing. IPC confirmed every state change. The second idle window began 15 seconds later. The current dashboard remained preloaded on the focused display. The original dashboard unloaded when closed.
4. The sampler took seven snapshots of /proc/PID/smaps_rollup per idle window, five seconds apart. Each run uses the median. Private RAM is Private_Clean plus Private_Dirty. PSS divides shared pages among processes, while RSS counts every resident page in full. The shell had no swap in these samples.
5. CPU is the Linux process CPU clock for Quickshell across all threads, excluding helper processes, the compositor, the driver outside the shell process and the measurement client. The panel sequence includes IPC handling and animations. Its elapsed time includes deliberate delays. It does not measure first-frame latency.
6. GPU memory uses the NVIDIA driver’s per-process figure, sampled about every two seconds during idle. The first original run has three fresh samples near the end of that window. All other windows have at least 12 samples.
7. No live PipeWire, system bus, network, tray apps or other desktop clients were connected. These measurements describe the isolated workload. They cannot predict the exact memory or CPU of a populated desktop with a high-refresh display. Three runs give a practical comparison and limited evidence for tiny CPU differences.

## Reproduction on this machine

The revision files pin both builds. The local scripts assume the same device nodes, installed packages and desktop files. From this directory with no extracted builds present, run the following in Bash. The benchmark overwrites the numbered logs, so use a fresh directory for new results.

```bash
bash prepare
bash gpu >gpu.log &
sampler=$!
bash bench original-1 current-1 current-2 original-2 original-3 current-3
wait "$sampler"
```

The numbered logs contain raw samples in KiB in the order anonymous, private, PSS, RSS and swap. The GPU log records build, process ID, age in seconds and MiB.
