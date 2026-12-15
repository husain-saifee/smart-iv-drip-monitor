<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/hero-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="assets/hero-light.png">
  <img alt="Smart IV Drip Monitor banner with IR pulse trace and ESP32 telemetry specs" src="assets/hero-dark.png" width="100%">
</picture>

# smart-iv-drip-monitor

**ESP32 optical drop counter, 16x2 I2C LCD monitor, 15s occlusion alarm, and Blynk Cloud telemetry backed by a deterministic C++17 host simulator.**

[![License](https://img.shields.io/github/license/husain-saifee/smart-iv-drip-monitor?style=flat-square&color=39D0D8&labelColor=090B0E)](LICENSE)
[![Last Commit](https://img.shields.io/github/last-commit/husain-saifee/smart-iv-drip-monitor?style=flat-square&color=39D0D8&labelColor=090B0E)](https://github.com/husain-saifee/smart-iv-drip-monitor/commits/main)
[![Repo Size](https://img.shields.io/github/repo-size/husain-saifee/smart-iv-drip-monitor?style=flat-square&color=39D0D8&labelColor=090B0E)](https://github.com/husain-saifee/smart-iv-drip-monitor)
[![Stars](https://img.shields.io/github/stars/husain-saifee/smart-iv-drip-monitor?style=flat-square&color=39D0D8&labelColor=090B0E)](https://github.com/husain-saifee/smart-iv-drip-monitor/stargazers)

![ESP32 Arduino](https://img.shields.io/badge/ESP32-Arduino_Framework-1E2631?style=flat-square&labelColor=090B0E&color=3FB950)
![C++17 Core](https://img.shields.io/badge/Core-C%2B%2B17-1E2631?style=flat-square&labelColor=090B0E&color=39D0D8)
![PlatformIO 6.1.18](https://img.shields.io/badge/PlatformIO-espressif32%406.12.0-1E2631?style=flat-square&labelColor=090B0E&color=39D0D8)
![Blynk 1.4.0](https://img.shields.io/badge/Blynk-1.4.0-1E2631?style=flat-square&labelColor=090B0E&color=39D0D8)

</div>

> [!WARNING]
> **Educational prototype only.** This firmware is not a certified medical device and must not be used for clinical patient care. Always copy [secrets.h.example](secrets.h.example) to a local gitignored `secrets.h` rather than committing Wi-Fi or Blynk credentials.

## Contents

- [What & Why](#what--why)
- [Features](#features)
- [Architecture](#architecture)
- [Hardware & Telemetry Replay](#hardware--telemetry-replay)
- [Quickstart](#quickstart)
- [Usage & Output](#usage--output)
- [Configuration](#configuration)
- [Project Structure](#project-structure)
- [Testing](#testing)
- [Roadmap & Stack](#roadmap--stack)
- [Contributing & License](#contributing--license)

## What & Why

Gravity-fed IV drips fail silently when tubing kinks or bags empty, leaving clinicians without real-time flow feedback unless someone watches the drip chamber. `smart-iv-drip-monitor` reads an optical IR drop sensor on an ESP32 to compute drop counts, minute flow rate, remaining mL, and estimated completion time on both a local 16x2 I2C LCD and Blynk Cloud datastreams. By isolating the infusion state machine into a dependency-free C++17 header ([include/iv_monitor_core.h](include/iv_monitor_core.h)), the exact firmware math runs and verifies deterministically on host machines without physical hardware.

<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/cli-sim-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="assets/cli-sim-light.png">
  <img alt="Real host unit tests and occlusion simulation output for examples/demo_infusion.json" src="assets/cli-sim-dark.png" width="94%">
</picture>

*Captured stdout from running the 5 host C++17 unit test suites and replaying `examples/demo_infusion.json` through `iv_sim`.*

</div>

## Features

- **Debounced single-edge drop detection**: Filters optical glitches shorter than `5 ms` and latches until the IR beam clears (`HIGH`), preventing double-counts on slow drops.
- **15-second occlusion alarm with auto-recovery**: Drives non-blocking `300 ms` buzzer pulses and sets `FLOW STOPPED!` on the LCD and Blynk `V4` whenever drops pause past `DROP_TIMEOUT_MS`; clears automatically on the next confirmed drop.
- **Wraparound-safe infusion math**: Uses `uint32_t` unsigned subtraction across `millis()` rollovers, clamps `remainingDrops` at `0` on over-delivery, and validates configuration limits at boot.
- **Offline fallback mode**: Detects placeholder credentials in [secrets.h.example](secrets.h.example) and runs local LCD + buzzer monitoring without stalling on Wi-Fi/Blynk connections.
- **Parity host simulator (`iv_sim`)**: Replays deterministic JSON drop schedules (`--input`) or built-in scenarios (`steady`, `occlusion`, `empty`) using the identical firmware header.

## Architecture

```mermaid
flowchart LR
    IR["IR Drop Sensor (GPIO 27)"] -->|Active-LOW pulse| CORE["iv_monitor_core.h<br/>5ms debounce · 60s window · 15s timeout"]
    CORE -->|New drop 50ms pulse| LED["Status LED (GPIO 2)"]
    CORE -->|300ms non-blocking alarm| BUZ["Alert Buzzer (GPIO 25)"]
    CORE -->|1 Hz refresh| LCD["16x2 I2C LCD (SDA 21 / SCL 22)"]
    CORE -->|2s BlynkTimer| BLYNK["Blynk Cloud (V0..V4)"]
    SIM["Host Tests & iv_sim CLI"] -->|Shared C++17 header| CORE
```

## Hardware & Telemetry Replay

<div align="center">

<img alt="ESP32 GPIO pinout, 16x2 LCD display states, and Blynk virtual pin mappings" src="assets/hardware-pinout.png" width="94%">

*GPIO/I2C wiring, Blynk datastream mapping (`V0`–`V4`), and 16x2 LCD state transitions verified from [iv_drip.ino](iv_drip.ino).*

<br>

<img alt="Dual-panel chart of cumulative drops and 60s flow rate during a 22-second occlusion replay" src="assets/infusion-telemetry.png" width="94%">

*Telemetry derived from `iv_sim --input examples/demo_infusion.json --format json`: 40 drops before the 80s pause, alert at 95s, and flow restoration at 102s.*

</div>

## Quickstart

**Prerequisites** (tested versions):
- `g++` with C++17 support (verified on Windows `w64devkit` GCC; Linux/macOS `g++ >= 9` or `clang++`)
- Optional for ESP32 firmware builds: [PlatformIO Core](https://platformio.org/) (`6.1.18`, `espressif32@6.12.0`)

**PowerShell (Windows):**

```powershell
git clone https://github.com/husain-saifee/smart-iv-drip-monitor.git ; Set-Location smart-iv-drip-monitor
New-Item -ItemType Directory -Force -Path build | Out-Null
g++ -std=c++17 -Wall -Wextra -Werror -Iinclude tests/test_iv_monitor.cpp -o build/test_iv_monitor.exe ; .\build\test_iv_monitor.exe
g++ -std=c++17 -Wall -Wextra -Werror -Iinclude tools/iv_sim.cpp -o build/iv_sim.exe ; .\build\iv_sim.exe --input examples/demo_infusion.json
pio run
```

**POSIX (`bash` / `zsh`):**

```bash
git clone https://github.com/husain-saifee/smart-iv-drip-monitor.git && cd smart-iv-drip-monitor
mkdir -p build
g++ -std=c++17 -Wall -Wextra -Werror -Iinclude tests/test_iv_monitor.cpp -o build/test_iv_monitor && ./build/test_iv_monitor
g++ -std=c++17 -Wall -Wextra -Werror -Iinclude tools/iv_sim.cpp -o build/iv_sim && ./build/iv_sim --input examples/demo_infusion.json
pio run
```

> [!TIP]
> To flash physical hardware, copy [secrets.h.example](secrets.h.example) to `secrets.h`, fill in your Wi-Fi and Blynk credentials, and run `pio run --target upload`.

## Usage & Output

Display all CLI flags (`--help`):

```powershell
.\build\iv_sim.exe --help
```

```text
iv_sim - Host simulator for Smart IV Drip Monitor core logic

Usage:
  iv_sim [options]

Options:
  --help                 Show this help message and exit
  --scenario NAME        Built-in profile: steady | occlusion | empty (default: occlusion)
  --input PATH           Load synthetic drop schedule from JSON file
  --bag-ml N             IV bag volume in mL (> 0, default: 500)
  --drop-factor N        Drops per mL (> 0, default: 20)
  --timeout-ms N         No-drop alert timeout in ms (> 0, default: 15000)
  --duration-ms N        Total simulation window in ms (default: 135000)
  --format FMT           Output format: table | json (default: table)
```

Replay the bundled synthetic occlusion schedule (`55` drops across `135s` with a `22s` pause starting at `80s`):

```powershell
.\build\iv_sim.exe --input examples/demo_infusion.json
```

<details>
<summary>Full captured table output, JSON sample, and ESP32 PlatformIO footprint</summary>

```text
Smart IV Drip Monitor Simulation | bag=500mL | factor=20drops/mL | timeout=15000ms
TIME(s)   DROPS    FLOW(dpm)  REM(mL)     ETA       STATUS
-----------------------------------------------------------------
0.0       0        0          500.00      0 min     Monitoring
60.0      29       29         498.55      5h 43m    Monitoring
80.0      39       29         498.05      4h 15m    Monitoring
95.0      40       29         498.00      4h 9m     Monitoring
95.0      40       29         498.00      4h 9m     Flow Stopped
100.0     40       29         498.00      4h 9m     Flow Stopped
102.0     41       29         497.95      4h 2m     Monitoring
120.0     49       20         497.55      6h 46m    Monitoring
135.0     55       20         497.25      6h 1m     Monitoring
-----------------------------------------------------------------
Summary: total_drops=55, alerts=1, restorations=1, remaining=497.25 mL
```

`--scenario steady --duration-ms 65000 --format json` summary:

```json
{
  "config": {"bag_volume_ml": 500, "drop_factor": 20, "drop_timeout_ms": 15000},
  "summary": {"total_drops": 32, "final_flow_rate_dpm": 29, "remaining_volume_ml": 498.4, "alerts_triggered": 0, "flow_restorations": 0}
}
```

PlatformIO `esp32dev` build (`pio run`):

```text
Dependency Graph: Blynk @ 1.4.0, hd44780 @ 1.3.2, WiFi @ 2.0.0, Wire @ 2.0.0
RAM:   [=         ]   8.1% (used 26688 bytes from 327680 bytes)
Flash: [===       ]  31.1% (used 407605 bytes from 1310720 bytes)
========================= [SUCCESS] Took 84.51 seconds =========================
```

</details>

## Configuration

| Symbol / File | Default / Placeholder | Constraint | Description |
| :--- | :--- | :--- | :--- |
| `BAG_VOLUME_ML` | `500U` | `> 0` and no `uint32_t` overflow | Total IV bag capacity in mL ([iv_drip.ino](iv_drip.ino)) |
| `DROP_FACTOR` | `20U` | `> 0` | Drip chamber calibration in drops/mL[^1] |
| `DROP_TIMEOUT_MS` | `15000U` | `> 0` | Elapsed ms without a drop before triggering `Flow Stopped` |
| `DROP_DEBOUNCE_MS` | `5U` | `>= 0` | Minimum `LOW` IR pulse width to register a drop |
| `FLOW_WINDOW_MS` | `60000U` | `> 0` | Aggregation interval for `flowRateDpm` |
| `BUZZER_INTERVAL_MS` | `300U` | `>= 0` | Non-blocking alarm toggle half-period |
| `BLYNK_AUTH_TOKEN` | `BLYNK_AUTH_TOKEN_REPLACE_ME` | Valid token in `secrets.h` | Blynk Cloud device token ([secrets.h.example](secrets.h.example)) |
| `WIFI_SSID` / `WIFI_PASS` | `YOUR_WIFI_SSID` | Local `secrets.h` only | Wi-Fi credentials; falls back to offline LCD mode if unchanged |

[^1]: Standard macro-drip tubing is typically 10, 15, or 20 drops/mL; micro-drip tubing is 60 drops/mL.

## Project Structure

```text
smart-iv-drip-monitor/
├── .github/
│   ├── ISSUE_TEMPLATE/
│   │   ├── bug_report.yml
│   │   └── feature_request.yml
│   └── PULL_REQUEST_TEMPLATE.md
├── assets/                   # Terminal captures, telemetry charts, pinout card, banners
├── examples/
│   └── demo_infusion.json    # Synthetic 135s occlusion drop schedule
├── include/
│   └── iv_monitor_core.h     # Portable C++17 infusion state machine & math
├── tests/
│   └── test_iv_monitor.cpp   # 5 host unit test suites
├── tools/
│   └── iv_sim.cpp            # Host CLI telemetry simulator (--help, table/json)
├── .editorconfig
├── .env.example
├── .gitattributes
├── .gitignore
├── CHANGELOG.md
├── CONTRIBUTING.md
├── LICENSE
├── platformio.ini            # Pinned ESP32 + Blynk@1.4.0 + hd44780@1.3.2 manifest
├── secrets.h.example         # Local credential template (copy to secrets.h)
├── SECURITY.md
└── iv_drip.ino               # ESP32 Arduino sketch entrypoint
```

## Testing

All verification runs below were executed locally on Windows 10 after final code changes:

1. **Host C++17 Unit Tests** (`.\build\test_iv_monitor.exe`): `ALL 5 TEST SUITES PASSED` — covers zero/overflow boundary rejection, 5 ms glitch suppression & single-edge latching, 60s flow-rate & clamping at empty bag, 15s timeout alert + 300 ms buzzer cadence + auto-restore, and 32-bit `millis()` wraparound + duration formatting.
2. **Boundary Error Handling Check** (`.\build\iv_sim.exe --bag-ml 0`): exits with code `2` and `Error: bagVolumeMl must be greater than 0`.
3. **Clean-Room ESP32 Build** (`pio run` in isolated temp copy): compiled `esp32dev` release image (`407,605` bytes flash / `26,688` bytes RAM) with exit code `0`.

> [!NOTE]
> Physical hardware bench flashing and live Blynk Cloud round-trip telemetry were **not** executed in this environment because no ESP32 dev board or Blynk device token was attached during verification.

## Roadmap & Stack

- [x] Extract hardcoded credentials into gitignored `secrets.h` with offline fallback mode
- [x] Separate portable C++17 infusion logic (`include/iv_monitor_core.h`) and host unit tests
- [x] Add deterministic CLI simulator (`iv_sim`) and PlatformIO dependency pins (`Blynk@1.4.0`, `hd44780@1.3.2`)
- [ ] Add GitHub Actions workflow (`g++` host tests + `pio run` check) after authorizing `workflow` token scope
- [ ] Verify end-to-end optical drop sensitivity and Blynk dashboard widgets on physical ESP32 hardware
- [ ] Support runtime bag volume / drop-factor selection via pushbuttons or Blynk virtual input

**Stack**: ESP32 (`framework-arduinoespressif32`), C++17, PlatformIO `6.1.18`, `blynkkk/Blynk@1.4.0`, `duinowitchery/hd44780@1.3.2`, `g++` (w64devkit).

## Contributing & License

Contributions and bug reports are welcome — see [CONTRIBUTING.md](CONTRIBUTING.md), [SECURITY.md](SECURITY.md), and [CHANGELOG.md](CHANGELOG.md). Released under the [MIT License](LICENSE).
