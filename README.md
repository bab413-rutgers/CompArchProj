# ESP32 Execution Model Comparison: Sequential vs. Single-Core FreeRTOS vs. Dual-Core SMP

A comparative computer architecture project evaluating **bare-metal sequential execution**, **single-core preemptive concurrency**, and **dual-core simultaneous execution** on an **Inland ESP32-WROOM-32D** microcontroller using **ESP-IDF** and **PlatformIO**.

Built for **ECE 563: Advanced Topics in Computer Architecture** (Rutgers University, Fall 2026) to study Thread-Level Parallelism (TLP), real-time scheduling, shared-memory synchronization, and hardware core affinity on modern IoT silicon.

---

## Overview

Modern IoT devices must handle time-sensitive user interfaces alongside slower blocking I/O within tight power and thermal budgets. To quantify how OS scheduling and dual-core hardware overcome sequential bottlenecks, this project implements the same multifunction embedded application across three execution paradigms:

1. **Version 1 — Sequential Super-Loop:** Pure C single-threaded loop running all tasks strictly in order on Core 0.
2. **Version 2 — Single-Core Concurrent (FreeRTOS):** Splits the workload into 5 prioritized FreeRTOS tasks time-sliced on Core 0 using `vTaskDelay()`.
3. **Version 3 — Dual-Core Simultaneous (FreeRTOS SMP):** Distributes tasks across both Xtensa LX6 cores using `xTaskCreatePinnedToCore()` for true parallel execution.

### Application Features
- **Digital Clock:** Tracks `MM:SS` time using `esp_timer_get_time()` from a pre-configured start time.
- **Stopwatch Timer:** Interactive start, stop, and reset via dedicated pushbutton.
- **Thermometer:** Periodically reads ambient temperature from a DHT11 sensor (`0nism/ESP32-DHT11`) and displays it on a 4-digit 7-segment LED.
- **Live Telemetry:** Logs iteration counts, average execution time, minimum time, and worst-case stalls (in microseconds) over UART every 2 seconds.

---

## Hardware & Wiring

### Components
- **Microcontroller:** Inland ESP32-WROOM-32D (Dual-core Xtensa 32-bit LX6 @ 80–240 MHz, 520 KB SRAM, 4 MB SPI Flash)
- **Display:** 4-digit 7-segment LED display (software-multiplexed)
- **Sensor:** DHT11 temperature & humidity sensor
- **Controls:** 2 tactile pushbuttons (`MODE` and `TIMER`)
- **Protection:** Current-limiting resistors (330 Ω–470 Ω) on 7-segment pins

### GPIO Pin Mapping

| Component | ESP32 GPIO Pins | Notes |
| :--- | :--- | :--- |
| **7-Segment Segments (`A`–`G`, `DP`, `CLN`)** | `13, 14, 27, 26, 25, 33, 32, 18, 5` | Digital outputs |
| **7-Segment Digits (`DIG1`–`DIG4`)** | `19, 21, 22, 23` | Multiplexed digit select lines |
| **DHT11 Sensor** | `4` | Data pin |
| **Mode Button** | `16` | Cycles `CLOCK` → `TIMER` → `TEMP` (internal pull-up) |
| **Timer Button** | `17` | Start / Stop / Reset stopwatch (internal pull-up) |

---

## Software Architecture

### FreeRTOS Task Configuration (Versions 2 & 3)

| Task | Priority | Yield (`vTaskDelay`) | V2 Core (Single-Core) | V3 Core (Dual-Core) |
| :--- | :---: | :---: | :---: | :---: |
| `DISPLAY_TASK` | 1st (Highest) | ~2 ms | Core 0 | Core 0 (`PRO_CPU`) |
| `BUTTON_TASK` | 2nd | 20 ms | Core 0 | Core 1 (`APP_CPU`) |
| `CLOCK_TASK` | 3rd (Shared) | 100 ms | Core 0 | Core 1 (`APP_CPU`) |
| `TIMER_TASK` | 3rd (Shared) | 100 ms | Core 0 | Core 1 (`APP_CPU`) |
| `TEMPERATURE_TASK` | 4th (Lowest) | 100 ms | Core 0 | Core 0 (`PRO_CPU`) |

### Synchronization & Core Affinity
- **Thread Safety:** Shared clock, timer, and temperature variables are guarded by **3 dedicated binary semaphores** (one per resource), keeping critical sections as short as possible to minimize blocking delay. Program mode state is marked `volatile`.
- **Avoiding Starvation & SoC Overhead:** Core 0 (`PRO_CPU`) handles background ESP32 system operations. Pinning timing-sensitive tasks (`BUTTON`, `CLOCK`, `TIMER`) to Core 1 (`APP_CPU`) isolates them from Core 0 overhead while separating the two highest-priority tasks (`BUTTON` and `DISPLAY`) onto opposite cores.

---

## Benchmark Results

All three versions were evaluated on the physical Inland ESP32-WROOM-32D over 2-second reporting windows (`115200` baud).

| Version | Core(s) | Loops / 2 s | Avg Execution Time | Worst-Case Stall (Max) | Usability |
| :--- | :---: | :--- | :--- | :--- | :--- |
| **V1: Sequential** | Core 0 | 40 total | 40,500.9 µs (~40.5 ms) | 60,001 µs (~60.0 ms) | Visible display flicker; sluggish button response |
| **V2: Single-Core FreeRTOS** | Core 0 | Button: 99–100<br>Display: 50<br>Clock/Timer: 20<br>Temp: 4 | Button: 1.2–3.8 µs<br>Clock/Timer: 1.6–3.3 µs<br>Display: ~40.5 ms<br>Temp: ~6.0 ms | Button: 5–192 µs\*<br>Display: **64,262 µs** (Core 0 spike)<br>Temp: ~24,080 µs | Stable display; zero button lag |
| **V3: Dual-Core FreeRTOS** | Core 0 & Core 1 | Button: 100 (C1)<br>Display: 50 (C0)<br>Clock/Timer: 20 (C1)<br>Temp: 4 (C0) | Button: 1.3–3.2 µs<br>Clock/Timer: 1.2–2.2 µs<br>Display: ~40.3 ms<br>Temp: ~6.0 ms | Button: 5–192 µs\*<br>Display: **~59,987 µs** (stabilized)<br>Temp: ~24,080 µs | Stable display; zero lag; ~2× parallel throughput |

*\*`BUTTON_TASK` max is 5–6 µs while idle and 136–192 µs when logging an active button press.*

### Sample Serial Output (Version 3 — Multi-Core)
```text
I (13755) BSP_MODULE:       [INPUT] Timer STOPPED
I (14315) BUTTON_TASK:      Core=1 | Loops=100 | Avg=2.8 us     | Min=1 us     | Max=149 us   | Temp=23.0 C | Clock=00:13
I (14375) CLOCK_TASK:       Core=1 | Loops=20  | Avg=1.7 us     | Min=1 us     | Max=8 us     | Temp=23.0 C | Clock=00:13
I (14395) TIMER_TASK:       Core=1 | Loops=20  | Avg=2.0 us     | Min=1 us     | Max=8 us     | Temp=23.0 C | Clock=00:13
I (14425) DISPLAY_TASK:     Core=0 | Loops=50  | Avg=40298.8 us | Min=35576 us | Max=59987 us | Temp=23.0 C | Clock=00:13
I (14515) TEMPERATURE_TASK: Core=0 | Loops=4   | Avg=6022.0 us  | Min=2 us     | Max=24080 us | Temp=23.0 C | Clock=00:13
