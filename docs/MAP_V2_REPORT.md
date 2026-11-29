# Kolkata Map V2 — Audit & Reconstruction Report

## Baseline Diagnosis (Before V2 Bake)
- Source `data/kolkata.json`: `59,774` road edges, `116,847` buildings, `613` water polygons, `283` parks, `182` railways, `382` park trees.
- **Root causes of visual & physical gaps**:
  1. Unmapped ground outside road/building polygons uses `ground.frag` earth/dusty texture, making residential compounds and perimeter zones look sandy.
  2. OSM residential blocks contain unmapped courtyard gaps allowing cars to cut between houses without boundary walls or fences.
  3. `SplitScreenView.qml` did not render `StreetFurniture` avenue trees or lamp posts.
  4. Degree-1 dead-end roads terminate abruptly into the ground plane with no physical barrier or gate.
  5. Map perimeter beyond ~4.8 km lacks an urban horizon skyline.

## Baked V2 Reconstruction (`data/race/kolkata_race_v2.bin`)
Generated deterministically from read-only `data/kolkata.json` in `4,202 ms` via `RaceMapBake.exe`:
- **Infill Buildings**: `9,742`
- **Compound Boundary Walls**: `5,988`
- **Dead-End Street Barriers**: `4,143`
- **Avenue Trees**: `11,700`
- **Street Lamps**: `18,397`
- **Parked Vehicles**: `180`
- **Urban Horizon Skyline Blocks**: `360`
- **Ground Classification Grid**: `88 x 88` (`100 m` cells over `[-4400, 4400]`)
