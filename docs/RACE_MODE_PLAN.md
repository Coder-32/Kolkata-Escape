# Kolkata Street Racing (2P Split-Screen) — Architecture & Implementation Plan

## 1. Repository & Baseline Verification
- **Primary Target**: `3D version/` (`Coder-32/Kolkata-Escape`)
- **Reference Only (Untouched)**: `Somdevs_Version/` (`NoviceDev92/Kolkata-Escape`)
- **Git State**: Preserved uncommitted `-Wa,-mbig-obj` / `/bigobj` fix in `CMakeLists.txt`; working safely on `main`.
- **Baseline**: Verified full compilation (`KolkataEscape.exe`, `KolkataEscape2D.exe`) with Qt 6.12.0 MinGW 64-bit.

## 2. File Map of Existing Systems (Read-Only / Reused Sources)
- `src/MapData.h/.cpp`: OSM `kolkata.json` loader (`23,026` nodes, `59,774` road edges, buildings, water polygons, trees, parks, railways, 250 m `SpatialGrid`).
- `src/MapLoader.h/.cpp`: Precomputes building info, landmark exclusions, suppressed buildings, `TileContent` buckets (500 m × 500 m tiles).
- `src/ElevationSystem.h/.cpp`: Ground/ramp/flyover deck height sampling (`getSurfaceHeight`) and flyover parapet segments (`queryParapets`).
- `src/GeometryBuilders.h/.cpp` & `src/TileBuilder.h/.cpp`: Procedural PBR meshes (`TileGeometry`, `TreeInstancing`) built asynchronously on `QThreadPool`.
- `src/CampusBuilder.h/.cpp`, `src/LandmarkBuilder.h/.cpp`, `src/LandmarkAudit.h/.cpp`: Static 3D geometries for JU campus, Gate 3 pillars, and landmarks.
- `src/CarModelGeometry.h/.cpp`: Procedural 3D hatchback + wheel + cockpit meshes (`CarModel`).
- `src/VehicleController.h/.cpp`: 120 Hz (4-substep) vehicle dynamics, steering, 6-speed gearbox, OBB/segment collision logic.
- `src/Minimap.h/.cpp`: A* road routing (`snapToRoad`, `computeRouteAStar`), cached 9600 m × 9600 m base map PNGs (`cache/minimap_z0..3.png`).
- `data/landmarks_manual.json`: Authoritative coordinates for Jadavpur University Gate 3: map `(x: -119.5, y: 174.2)` -> world `(-119.5, -174.2)`, pillars at `(-119.5, -177.7)` and `(-119.5, -170.7)`.

## 3. Sandbox Isolation Strategy
- **CMake Flag**: `option(ENABLE_RACE_MODE "Enable local split-screen racing mode" ON)`.
  - When `OFF`, `ENABLE_RACE_MODE` is undefined, `src/racemode/` and `KolkataRace` QML module are excluded, and `MenuScreens.qml` / `Scene.qml` behave identically to the original.
- **Minimal Integration Points**:
  1. `CMakeLists.txt`: `ENABLE_RACE_MODE` option + `src/racemode/*` + `KolkataRace` QML module (+ optional `Qt6::Multimedia`).
  2. `src/main.cpp`: Conditional `#ifdef ENABLE_RACE_MODE` instantiation of `race::RaceManager` and QML context registration.
  3. `qml/MenuScreens.qml`: Conditional `Street Race (2P)` main-menu button when `raceManager` is present.
  4. `qml/Scene.qml`: `Loader` hosting `RaceModeOverlay.qml` and pausing Story/Explore simulation + hiding `view3d` when `raceManager.active` is true.
- **Independent Runtime (`namespace race` & `KolkataRace` QML)**:
  - Owns isolated `RaceWorld`, `RaceTileStreamer` (multi-focus union of P1 & P2), `RaceCollisionSystem`, `RacePhysics` (120 Hz dual-vehicle + car-to-car SAT OBB impulse solver), `RaceInputManager` (Qt window event filter distinguishing `VK_LSHIFT` vs `VK_RSHIFT`/`VK_RCONTROL` + simultaneous state), `RaceRouteManager`, `RaceFxManager`, `RaceAudioManager`, and `RaceManager`.
  - Split-screen rendering uses Qt Quick 3D `importScene: raceWorldRoot` shared across two side-by-side `View3D`s (`PlayerViewport.qml`), preserving one authoritative physical world with independent P1 & P2 cameras.

## 4. Key Engineering Decisions & Assumptions
- **Coordinate System**: Map `(east, north)` maps to 3D world `(east, y, -north)`. Heading `0 deg` = North (`-Z`), `90 deg` = East (`+X`).
- **Gate No. 3 Finish Detection**: Swept line-segment crossing across the Gate 3 opening `(-119.5, -177.7)` to `(-119.5, -170.7)` (plus inward depth box `X in [-124.5, -119.5]`, `Z in [-177.7, -170.7]`, ground layer `y < 2.5 m`) ensures passing near campus or hitting Gates 1/2/4 never triggers victory.
- **Elevation-Aware Collision**: Ground buildings and water polygons only collide at `y < 2.5 m`; flyover parapets collide only within `[deckY, deckY + 1.1 m]`.
- **Keyboard Distinction on Windows**: `RaceInputManager` uses `QKeyEvent::nativeVirtualKey()` / `nativeScanCode()` in an active-only window event filter so `Left Shift` (P1 Nitro) and `Right Shift` / `Right Ctrl` (P2 Nitro) never collide.
