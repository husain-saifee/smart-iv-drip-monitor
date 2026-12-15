# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [0.1.0] - 2026-12-15

### Added
- Portable C++17 infusion core (`include/iv_monitor_core.h`) handling debounced IR drop counting, 60-second flow rate aggregation, average-rate ETA estimation, remaining mL calculation, 15-second occlusion alert state, and non-blocking 300 ms buzzer cadence.
- PlatformIO build configuration (`platformio.ini`) targeting `esp32dev` with pinned `blynkkk/Blynk@1.4.0` and `duinowitchery/hd44780@1.3.2` dependencies.
- Credential templates (`secrets.h.example`, `.env.example`) and offline fallback mode when placeholder credentials are detected.
- Host unit test suite (`tests/test_iv_monitor.cpp`) and synthetic infusion CLI simulator (`tools/iv_sim.cpp`) with sample schedule (`examples/demo_infusion.json`).
- Repository standards: MIT `LICENSE`, `.gitignore`, `.gitattributes`, `.editorconfig`, `CONTRIBUTING.md`, `SECURITY.md`, and GitHub issue/PR templates.

### Changed
- Refactored `iv_drip.ino` to extract Wi-Fi/Blynk credentials into a gitignored `secrets.h`, add integer-overflow and division-by-zero configuration guards, use `millis()`-safe wraparound arithmetic, switch buzzer alerting to non-blocking intervals, and align Serial telemetry with the 1 Hz LCD refresh cadence.
