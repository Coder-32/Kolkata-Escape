# LAST ROAD OUT — ROLE-BASED MISSION MAP & PACING

> **Scope:** Full 5 km Southern Kolkata campaign centered on Jadavpur University (`E 0.0, N 0.0`)  
> **Source Data:** 100% verified offline from `data/kolkata.json` (59,774 road edges, 23,026 nodes)  
> **Runtime Config:** Driven directly by [`data/mission_map.json`](../data/mission_map.json) and [`data/event_beats.json`](../data/event_beats.json) — edit target coordinates or role assignments in JSON without changing C++ code.

---

## 1. Baseline Measurement (Before Re-Pacing)

Measured directly from JU Gate Emergency Shelter `(-76.0, 200.0)` and across the prior `GAME_DESIGN.md` story order on the OSM road graph (`@ 40 km/h`):

| Leg (Previous Story Order) | Straight | Road Drive Dist | Time @ 40 km/h | Status |
|---|---:|---:|---:|---|
| JU Gate 3 -> 8B Bus Terminal | 283.0 m | 292.0 m | 0.44 min | **SHORT (`< 1.5 km`)** |
| 8B Terminal -> Jadavpur Station | 462.3 m | 560.0 m | 0.84 min | **SHORT (`< 1.5 km`)** |
| Jadavpur Station -> JU Shelter | 586.6 m | 795.8 m | 1.19 min | **SHORT (`< 1.5 km`)** |
| JU Shelter -> 8B Terminal | 315.1 m | 306.5 m | 0.46 min | **SHORT (`< 1.5 km`)** |
| 8B Terminal -> KPC Hospital | 274.6 m | 316.6 m | 0.47 min | **SHORT (`< 1.5 km`)** |
| KPC Hospital -> South City Corridor | 1405.8 m | 1763.8 m | 2.65 min | OK (`>= 1.5 km`) |
| South City -> Gariahat Flyover | 2500.9 m | 3052.6 m | 4.58 min | OK (`>= 1.5 km`) |
| Gariahat Flyover -> High Tension Lab | 3178.5 m | 3425.6 m | 5.14 min | OK (`>= 1.5 km`) |
| High Tension Lab -> Jadavpur Station | 396.7 m | 405.6 m | 0.61 min | **SHORT (`< 1.5 km`)** |
| Jadavpur Station -> South City Harvester | 1566.9 m | 1992.3 m | 2.99 min | OK (`>= 1.5 km`) |
| South City -> East Exit (Current Manual) | 3187.4 m | 3899.0 m | 5.85 min | OK (`>= 1.5 km`) |
| **Total Previous Campaign** | — | **16.81 km** | **25.2 min** | **FAILED (`< 25 km`, 6 legs `< 1.5 km`)** |

---

## 2. Candidate Verification & Ring Distribution (`data/kolkata.json`)

All user-nominated areas and Ring A (`1.5–2.5 km`), Ring B (`2.5–3.5 km`), and Ring C (`3.5–4.8 km`) POIs were verified near ground-level drivable OSM roads:

| Region / Ring | Compass | Verified Place / Role | Coordinates `(E, N)` m | Ground Road (`highway`) | Dist from JU |
|---|---|---|---|---|---:|
| Inner / North | `NW/N` | `Jodhpur Park` / Boys School / Park | `(-613.1, 852.0)` / `(-673.6, 864.8)` | `residential` (`25.7 m`) | 1.07–1.26 km |
| Inner / North | `N` | `Selimpur Jagaran` | `(-58.5, 905.5)` | `Selimpur Road` (`8.5 m`) | 0.90 km |
| Inner / North | `N` | `Aikatan` / `Aaaikatan Playground` | `(-274.0, 824.7)` / `(186.6, 898.7)` | `residential` / `Selimpur Road` (`14.4 m`) | 0.88–0.89 km |
| **Ring A** | `NE` | `Madhya Garfa Sarbojanin` | `(1435.8, 638.5)` | `Kalikapur Road` (`secondary`, `11.6 m`) | 1.58 km |
| **Ring A** | `E` | `Pally Mangal` (Santoshpur East) | `(1509.9, -377.7)` | `East Road` (`residential`, `19.1 m`) | 1.55 km |
| Corridor SE | `SE` | `Santoshpur` (Lake Park / Jora Bridge) | `(1154.8, -582.4)` / `(1962.1, -315.0)` | `residential` / `secondary` (`3.9–16.1 m`) | 1.31–1.99 km |
| Corridor SW | `SW` | `Bijoygarh` (State Gen. Hospital) | `(-672.0, -1028.0)` | `Bijoygarh Main Road` / `residential` (`45.6 m`) | 1.24 km |
| Corridor SW | `S/SW` | `Pallishree Sarbojanin` | `(-618.1, -1270.2)` | `residential` (`14.6 m`) | 1.40 km |
| **Ring A** | `SW` | `Azadgarh Sebak Sangha` | `(-1542.0, -967.8)` | `residential` (`32.1 m`) | 1.85 km |
| Inner / West | `W` | `Golf Green Sharodotsab` | `(-928.6, -292.0)` | `residential` (`43.1 m`) | 0.98 km |
| **Ring A** | `N` | `Dhakuria Flyover` (North Touchdown) | `(-436.9, 1894.1)` | `Raja Subodh Chandra Mullick Rd` (`primary`, deck `edge 42679`) | 1.94 km |
| **Ring B** | `S/SW` | `Shree Guru Sangha Hospital` | `(-255.8, -2527.2)` | `residential` (`16–32 m`) | 2.54 km |
| **Ring B** | `SE` | `Satyajit Ray Metro Corridor` | `(2177.4, -1325.2)` | `Eastern Metropolitan Bypass` (`primary`, `8.5 m`) | 2.55 km |
| **Ring B** | `SW` | `Bansdroni Sarat Sangha` | `(-1213.7, -2353.8)` | `Netaji Subhash Chandra Bose Rd` (`primary`, `24.8 m`) | 2.65 km |
| **Ring C** | `E` | `Central Park Open Ground` | `(3602.8, -780.9)` | `residential` (`30.9 m`) | 3.69 km |
| **Ring C** | `SE` | `Block G Park` (Panchasayar / Patuli) | `(1860.0, -3141.9)` | `residential` (`9.2 m`) | 3.65 km |
| **Ring C** | `S` | `Acharya Roy Park` (Garia South) | `(597.0, -3583.2)` | `residential` (`19.4 m`) | 3.63 km |
| **Ring C** | `NE` | `Eastern Metropolitan Bypass NE Exit` | `(2505.4, 3185.2)` | `Eastern Metropolitan Bypass` (`primary`, edge `18208`) | 4.05 km |

---

## 3. Final Role-Based Story Campaign (`18` Stages, `39.60 km` Total)

All legs after the Tutorial (`M01`) and First Rescue (`M02`) measure **`1.71 km` – `2.83 km`** (`2.57 – 4.24 min @ 40 km/h`), and the **Act 4 Final Escape** spans **`6.00 km`** (`>= 4.0 km` required) at `TURBO` speed. Four legs enforce mandatory road-graph detours using blocked edge IDs.

| ID | Act | Story Role | Assigned Location (`Flag`) | Ring / Dir | Straight | Direct Drive | Routed Drive | Time @40km/h | Detour / Beats |
|---|---|---|---|:---:|---:|---:|---:|---:|---|
| `M01` | Prologue | Start Gate -> Supply Terminal | JU Gate 3 -> **Jadavpur 8B Bus Terminal** | Center / `S` | 286 m | 299 m | **299 m** | 0.45 m | Tutorial (short allowed) |
| `M02` | Act 1 | Rail Station Rescue (`CLIMAX 1`) | 8B -> **Jadavpur Railway Station** | Center / `E` | 409 m | 560 m | **560 m** | 0.84 m | 1st Rescue (short allowed) |
| `M03` | Act 1 | Safe Haven Shelter (Drone Loop) | Station -> **JU Gate Emergency Shelter** `[APPROXIMATE]` | Center / `N` | 597 m | 796 m | **2037 m** | 3.05 m | **FORCED DETOUR (+1241 m, 15e)** · 2 beats |
| `M04` | Act 2 | Bus Escort -> Far Hospital | 8B -> **Shree Guru Sangha Hospital** *(via Bijoygarh/Pallishree)* | **Ring B** / `S/SW` | 2426 m | 2830 m | **2830 m** | 4.24 m | 3 beats |
| `M05` | Act 2 | Medical Rescue Hub (On Foot vs Skitters) | Southern Hosp -> **KPC Medical College & Hospital** | Center / `SE` | 2188 m | 2567 m | **2567 m** | 3.85 m | 3 beats |
| `M06` | Act 2 | NW Crowd & School Evacuation Hub | KPC -> **South City International School** *(via Golf Green)* | **Ring A** / `NW` | 1184 m | 1550 m | **1855 m** | 2.78 m | **FORCED DETOUR (+304 m, 10e)** · 2 beats |
| `M07` | Act 2 | Elevated Flyover Set Piece (`CLIMAX 2`) | School -> **Dhakuria Flyover North Touchdown** *(566 m real deck)* | **Ring A** / `N` | 1556 m | 1929 m | **1929 m** | 2.89 m | Uses bridge edge `42679` · 2 beats |
| `M08` | Act 3 | Jammer Blueprint & Data Core Lab | Flyover -> **High Tension Laboratory (JU)** | Center / `S` | 2048 m | 2106 m | **2106 m** | 3.16 m | 2 beats |
| `M09` | Act 3 | Mira Trapped at Station (`CLIMAX 3`) | HT Lab -> **Jadavpur Railway Station** | Center / `E` | 394 m | 487 m | **1924 m** | 2.89 m | **FORCED DETOUR (+1437 m, edges `131,158`)** · 2 beats |
| `M10` | Act 3 | Eastern Corridor Breach Relay | Station -> **Pally Mangal (Santoshpur East)** | **Ring A** / `E` | 1190 m | 2683 m | **2683 m** | 4.02 m | 3 beats |
| `M11` | Act 3 | **Anchor Spire 1** (Far East Open Ground) | Pally Mangal -> **Central Park Open Ground** | **Ring C** / `E` | 2131 m | 2508 m | **2508 m** | 3.76 m | On-foot rockets · 3 beats |
| `M12` | Act 3 | Bypass Staging Hub | Central Park -> **Satyajit Ray Metro Corridor** | **Ring B** / `SE` | 1526 m | 1950 m | **1950 m** | 2.93 m | 2 beats |
| `M13` | Act 3 | Southern Fracture Chokepoint | Satyajit Ray -> **Block G Park (Panchasayar)** | **Ring C** / `SE` | 1844 m | 2087 m | **2087 m** | 3.13 m | 2 beats |
| `M14` | Act 3 | **Anchor Spire 2** (Far South, Walkers) | Block G -> **Acharya Roy Park (Garia South)** | **Ring C** / `S` | 1338 m | 1739 m | **1739 m** | 2.61 m | Car missiles vs Walkers · 1 beat |
| `M15` | Act 3 | SW Escort & Approach Relay | Acharya Roy -> **Bansdroni Sarat Sangha** | **Ring B** / `SW` | 2189 m | 2259 m | **2259 m** | 3.39 m | 2 beats |
| `M16` | Act 3 | SW Perimeter Staging | Bansdroni -> **Azadgarh Sebak Sangha** | **Ring A** / `SW` | 1424 m | 1711 m | **1711 m** | 2.57 m | 1 beat |
| `M17` | Act 3 | **Anchor 3 & Harvester Boss** (`CLIMAX 4`) | Azadgarh -> **South City Mall / INOX Arena** | **Ring A** / `NW` | 1663 m | 2555 m | **2555 m** | 3.83 m | Passing Golf Green · 3 beats |
| `M18` | Act 4 | **Final Escape Exit** (`FINAL CLIMAX`) | South City -> **EM Bypass NE Primary Exit** `[APPROXIMATE]` | **Ring C** / `NE` | 4346 m | 5893 m | **6004 m** | 9.01 m *(3.60 m @ TURBO 100 km/h)* | **FORCED DETOUR (+111 m, 8e)** · 8 beats |
| **ALL** | — | **TOTAL STORY CAMPAIGN** | **All 8 Compass Sectors · Rings A, B, C** | **N/NE/E/SE/S/SW/W/NW** | — | **36.51 km** | **39.60 km** | **59.4 min @40km/h** | **4 Detours · 41 Event Beats** |

### Entries Flagged `APPROXIMATE`
1. `JU Gate Emergency Shelter` (`(-130.0, 177.7)` road pickup / `(-76.0, 200.0)` bay): Absent from OSM; emergency shelter bay placed on open ground north of Gate 3 Avenue.
2. `Eastern Metropolitan Bypass North-East Exit` (`(2505.4, 3185.2)` on OSM `primary` edge `18208`): Checkpoint extraction barrier placed at the Ring C primary highway north-east exit.

---

## 4. En-Route Event Beats & Forced Detours (`data/event_beats.json`)

- **Spacing:** `41` scripted beats placed every **619 m – 870 m** along every leg `>= 1.5 km` (`M03`–`M18`), sampled directly on valid drivable road polylines.
- **All 8 Beat Types Included:** `drone_ambush`, `blocked_detour`, `stranded_vehicle`, `crowd_fleeing`, `small_strike`, `radio_message`, `collapsing_shopfront`, `train_derail_crossing`.
- **Telegraphing & Radio:** Every beat opens a `3.0 s` telegraphed warning zone (`55 m` trigger radius) and dispatches a priority radio call from **Control** (Inspector Dutta).
- **Forced Detours (`>= 4` missions):** `M03` (+1241 m), `M06` (+304 m), `M09` (+1437 m), and `M18` (+111 m) carry explicit `blockedEdges` arrays enforced by the live C++ A* router (`MissionSystem`).

---

## 5. Editing Locations Without Recompiling

- Edit any location in [`data/mission_map.json`](../data/mission_map.json) (`locations[]` or `missions[].targetLocationId` / `blockedEdges`) or [`data/event_beats.json`](../data/event_beats.json).
- `MissionSystem` reloads both files at startup, snaps targets to the road graph, computes live A* distances, updates the 3D GPS ribbon and pickup markers, and binds HUD debug keys:
  - **`F5`:** Skip forward to next mission stage (`M01`..`M18`).
  - **`Shift + F5`:** Reset campaign to `M01`.
  - **Distance HUD Line:** Displays `Straight` vs `GPS Routed` remaining distance, `Leg Baseline / Total Story (39.60 km)`, active detour status, next event beat distance, and Control radio feed.
