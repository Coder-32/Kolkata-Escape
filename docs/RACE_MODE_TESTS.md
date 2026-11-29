# Kolkata Street Racing (2P) — Test Log

## 1. Build Verification
- **ENABLE_RACE_MODE=ON (Qt 6.12.0 MinGW 64-bit Debug)**:
  - Command: `cmake . && mingw32-make.exe -j4`
  - Result: **PASSED (exit code 0)** — built `KolkataRace`, `KolkataRaceplugin`, `KolkataEscape2D.exe`, and `KolkataEscape.exe`.
- **ENABLE_RACE_MODE=OFF (Isolation Verification)**:
  - Command: `cmake -S . -B <temp> -G "MinGW Makefiles" -DENABLE_RACE_MODE=OFF && cmake --build <temp> -j4`
  - Result: **PASSED (exit code 0)** — original application builds cleanly without `src/racemode` or `KolkataRace`.

## 2. Automated Smoke & Physics Suite (`KolkataEscape.exe --test-race-smoke`)
- **Command**: `.\build\Desktop_Qt_6_12_0_MinGW_64_bit_Debug\KolkataEscape.exe --test-race-smoke`
- **Result**: **ALL PASSED (exit code 0)**
  - `[RaceTest 1: Routing & Snapping]`: `nearGateRejected=true`, `southCity=true`, `railway=true`, `bypass=true`, `distM=4438.62`
  - `[RaceTest 2: Start & Countdown]`: `started=true`, `state=3 (StateRacing)` after `3.0s` countdown
  - `[RaceTest 3: Simultaneous Physics]`: `P1=102.378 km/h`, `P2=72.9704 km/h`, `P1Nitro=true`
  - `[RaceTest 4: Car-to-Car SAT]`: `contacts=1`, `sepM=11.4442` (zero overlap/sticking)
  - `[RaceTest 5: Elevation]`: `groundY=0`, `flyoverY=7` at `(-404, -1441.3)`
  - `[RaceTest 6: Gate 3 Finish]`: `gate1Rejected=true`, `gate3Triggered=true`
  - `[RaceTest 7: SplitScreen Render]`: Rendered `1600x1000` split-screen frame with zero QML errors; verified both P1 (Red) and P2 (Blue) vehicles side-by-side on Prince Anwar Shah Rd with HUD, minimaps, route chevrons, and `3` countdown; `CleanExit=true`.

## 3. Items Pending Live Interactive Verification
- Simultaneous physical keyboard rollover (`WASD+Space+LShift` + `Arrows+Enter+RShift`) on user's hardware keyboard.
- Live continuous 60 FPS profiling across full-length multi-minute 2P split-screen runs on target hardware.
