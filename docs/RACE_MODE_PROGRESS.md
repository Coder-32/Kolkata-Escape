# Kolkata Street Racing (2P) — Development Progress

- [x] **M0**: Repository inspection, baseline build verification, architecture plan (`docs/RACE_MODE_PLAN.md`).
- [x] **M1**: Racing sandbox foundation (`ENABLE_RACE_MODE` CMake option, `race::` namespace, `KolkataRace` static QML module, minimal menu & `Loader` integration).
- [x] **M2**: Isolated Kolkata racing world & multi-focus tile streaming (`RaceTileStreamer`, `SplitScreenView.qml`, static landmarks/campus, Gate 3 open pillars, zero invasion/traffic/pedestrians).
- [x] **M3**: Two-player vehicles, simultaneous input (`RaceInputManager` with Windows `VK_LSHIFT`/`VK_RSHIFT`/`VK_RCONTROL` separation), ground & flyover elevation alignment, and 50:50 split-screen `View3D` cameras (`importScene: raceWorldRoot`).
- [x] **M4**: Elevation-aware static collision world (`RaceCollisionSystem`: buildings including JU hero & repaired landmark clusters, water polygons, campus walls with open gates, spatial-hashed trees/lamps/signals, and flyover parapets).
- [x] **M5**: Competitive car-to-car SAT OBB impulse physics (`RacePhysics`: side-swipes, rear hits, PIT torque, symmetrical depenetration, wall-pin & high-impulse takedowns with nitro reward).
- [x] **M6**: Race setup (5 km Kolkata pin-drop map, quick presets, road snapping, side-by-side/staggered dual spawn validation, A* routing to JU Gate No. 3, `3-2-1-GO` countdown, strict swept Gate 3 finish crossing, results/rematch).
- [x] **M7**: Arcade features (Nitro boost & FOV widening, drifting & drift scoring, slipstream drafting, instanced tire smoke/skid marks/sparks/nitro flames, split-screen HUD & minimaps, optional `Qt6::Multimedia` procedural SFX).
- [x] **M8 (Core)**: Quality presets (`LOW`/`MEDIUM`/`HIGH`), horizontal/vertical split toggle, and `F3` performance diagnostics overlay.

## Remaining / Future Polish Opportunities
- Interactive physical keyboard multi-key rollover verification in live gameplay window (automated smoke test exercised `applyGamepadInput` + full C++ physics/collision; live `VK_LSHIFT` vs `VK_RSHIFT` window filter compiled & attached, awaiting live human two-player keyboard session).
- Optional nitro road pickups placed on drivable streets.
- Additional camera shake / audio engine RPM continuous synthesis.
- Full 5 km playtest across multiple starting points and flyovers (Dhakuria/Gariahat).
