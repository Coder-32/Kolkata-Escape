# Kolkata Street Racing (2P) — Changelog

## Session 1 (2026-11-29)
- Added `ENABLE_RACE_MODE` CMake option (`ON` by default) and `KolkataRace` static QML module (+ optional `Qt6::Multimedia`).
- Created isolated C++ `race::` subsystem in `src/racemode/`:
  - `RaceConfig`, `RaceVehicle`, `RaceInputManager`, `RaceTileStreamer`, `RaceCollisionSystem`, `RacePhysics`, `RaceRouteManager`, `RaceFxManager`, `RaceAudioManager`, `RaceManager`.
- Created `KolkataRace` QML split-screen & UI views in `qml/racemode/`:
  - `RaceModeOverlay.qml`, `RaceSetup.qml`, `SplitScreenView.qml`, `PlayerViewport.qml`, `RaceHUD.qml`, `RaceMinimap.qml`, `RaceResults.qml`, `RaceCarModel.qml`.
- Added minimal integration in `src/main.cpp`, `qml/MenuScreens.qml` (`Street Race (2P)`), and `qml/Scene.qml` (`Loader`).
- Fixed QML `QtQuick3D.Helpers` import, HUD clock clearance, `3-2-1-GO` countdown ceiling, and South City Mall Prince Anwar Shah Rd start preset.
- Verified both `ENABLE_RACE_MODE=ON` (`--test-race-smoke` all passed, clean split-screen render) and `ENABLE_RACE_MODE=OFF` builds.
