# Kolkata Street Racing V2 — Technical Implementation Plan

## R0 Audit Findings
1. **Physics (`src/racemode/RacePhysics.cpp`)**:
   - Current `peakTorque = 880 N*m` accelerates 0–100 km/h in ~1.2 s (excessively fast). Needs realistic powertrain calibration (`~4.5 s` 0–60 km/h, `~9.5–10.5 s` 0–100 km/h, `~170 km/h` normal top speed, `~40 m` 100–0 km/h braking).
   - Reverse previously required holding brake for 0.22 s (`m_reverseHoldTimer`); V2 replaces this with a clean signed longitudinal speed state machine (`vEps = 0.8 m/s`) so holding S transitions `Forward -> Braking -> Stopped -> Reverse` seamlessly.
   - No per-wheel surface lookup existed; V2 adds `RaceSurfaceLookup` (Asphalt, Concrete, Paving, Gravel, Dirt, Sand, Grass, Footpath, Water) with elevation-aware flyover masking.
2. **Kolkata Map (`GeometryBuilders.cpp`, `ground.frag`, `StreetFurniture.cpp`)**:
   - `ground.frag` renders earth/dust textures across all unmapped space (`y = -0.08`), causing residential compounds and outer areas to look like sandy wasteland.
   - `SplitScreenView.qml` omitted `StreetFurniture` trees and lamp posts (`hitLampPost` shake animation).
   - OSM `kolkata.json` has incomplete residential building infill, open compounds without fences, abrupt dead-end roads, and no perimeter horizon skyline.
3. **Controls & Economy**:
   - Updating `RaceInputManager` to exact V2 bindings (`E`/`Numpad0` Nitro, `Q`/`RShift` Buy Nitro, `F`/`RCtrl` EMP Attack, `G`/`Numpad1` Counter EMP).
   - Adding `RaceCoinManager` (race-only wallets reset to 0 on every start/rematch, swept collection, instanced golden coins) and EMP status-effect state machine (exact 5.0 s duration, 20.0 s cooldown, 50-coin attack, 15-coin counter).
4. **Intelligent Navigation**:
   - Adding road-topology manoeuvre extraction (`Straight`, `Slight/Normal/Sharp Left/Right`, `U-Turn`), speed-adaptive distance warnings, `BRAKE FOR TURN` + suggested speed calculation, 3D junction arrows, and per-player dynamic off-route A* recomputation.

## Milestone Sequence
- **R0**: Audit & Plan (`docs/RACE_V2_PLAN.md`, `docs/MAP_V2_REPORT.md`)
- **R1**: Physics & Surface-Dependent Dynamics (`RaceSurfaceLookup`, `RaceConfig`, `RacePhysics`, `RaceVehicle`)
- **R2**: Map Bake Pipeline (`tools/racemap_bake/`) -> `data/race/kolkata_race_v2.bin` + `RaceTrackProvider` + `shaders/racemode/race_ground.frag`
- **R3**: Environment Props (`RaceEnvironmentProps`: trees, lamps with shake animation, parked vehicles, dead-end barriers, compound walls, skyline)
- **R4**: Intelligent Navigation & Turn Assistance (`RaceRouteManager` manoeuvre engine + `RaceHUD` turn/brake UI + 3D junction arrows)
- **R5–R6**: Coin Economy, Purchasable Nitro & EMP/Countermeasure (`RaceCoinManager`, `RaceVehicle`, `RaceInputManager`, `RaceManager`)
- **R7–R8**: Split-Screen HUD/Audio/Perf Optimization & Full Automated Verification (`--test-race-v2`)
