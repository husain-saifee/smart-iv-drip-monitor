# Contributing

Thank you for contributing to **Smart IV Drip Monitor**.

## Development Setup

1. Copy `secrets.h.example` to `secrets.h` before flashing physical ESP32 hardware. Never commit `secrets.h` or `.env`.
2. Build and run the host unit tests and simulator (requires `g++` with C++17 support):
   ```powershell
   g++ -std=c++17 -Wall -Wextra -Werror -Iinclude tests/test_iv_monitor.cpp -o build/test_iv_monitor.exe
   .\build\test_iv_monitor.exe
   ```
3. Verify the ESP32 firmware build via PlatformIO:
   ```powershell
   pio run
   ```

## Submitting Changes

- Keep core infusion logic hardware-independent inside `include/iv_monitor_core.h` so host tests cover every state transition.
- Add or update tests in `tests/test_iv_monitor.cpp` for any calculation, boundary, or timing change.
- Run both the host test suite and `pio run` before opening a pull request.
- Follow [Conventional Commits](https://www.conventionalcommits.org/) (`feat:`, `fix:`, `docs:`, `test:`, `chore:`).
