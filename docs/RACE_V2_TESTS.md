# Kolkata Street Racing V2 — Automated Verification Results

## Offline Map Bake (`RaceMapBake.exe`)
- Executed directly against read-only `data/kolkata.json`: `4,202 ms`, exit code `0`.
- Outputs (`data/race/kolkata_race_v2.bin`, `data/race/bake_stats.json`):
  - Infill buildings: `9,742`
  - Compound walls: `5,988`
  - Dead-end barriers: `4,143`
  - Avenue trees: `11,700`
  - Street lamps: `18,397`
  - Parked vehicles: `180`
  - Skyline blocks: `360`

## `ENABLE_RACE_MODE=OFF` Isolation Build
- Configured and built `KolkataEscape.exe` in isolated build directory with `-DENABLE_RACE_MODE=OFF`: exit code `0`, `[100%] Built target KolkataEscape` with zero racemode dependencies.

## `--test-race-v2` Suite Results
- `[V2-T1 BakedMap]`: `loaded=true infills=9742 walls=5988 deadEnds=4143 trees=11700 lamps=18397 parked=180` -> **PASS**
- `[V2-T2 PhysicsCal]`: `t60=4.46667 s | t100=9.01667 s | top=170.232 km/h | nitroTop=220.676 km/h | brake100Dist=40.4699 m | revSpd=24.0506 km/h` -> **PASS**
- `[V2-T3 FpsInvariance]`: `30fps=67.2394 | 60fps=67.1398 | 144fps=67.0291 | spread=0.210327 km/h` -> **PASS**
- `[V2-T4 Surfaces]`: `asphGrip=1 grassGrip=0.55 waterGrip=0.35` -> **PASS**
- `[V2-T5 Econ&Nav]`: `coins=224 nav="JU Gate No. 3" buy=true emp=true cdBlk=true ctr=true finZero=true` -> **PASS**
- `[V2-T6 Render]`: Split-screen frame rendered (`1600x1000`, `race_v2_splitscreen.png`) -> **PASS**
