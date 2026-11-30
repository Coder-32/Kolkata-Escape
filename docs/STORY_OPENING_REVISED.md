# Revised Story Opening — Same-Morning Structure

All opening events take place on the **same Friday morning (`08:12 AM — ATTACK DAY`)** with no multi-day time jump.

## Phase Sequence

### Phase A — `08:12 AM` Peaceful Morning at Jadavpur University (`StagePeacefulMorningCall1`)
- **State:** `TrafficSystem::EmergencyNormal`, `DamageStateSystem::setActLevel(-1)`, `InvasionDirector` paused (`attackStarted == false`), `RoadObstacleSystem` inactive.
- **Visuals:** Existing JU Gate 3 morning scene with active students/pedestrians and ordinary Raja Subodh Chandra Mullick Road traffic. HUD clock badge displays **`08:12 AM — ATTACK DAY`**.
- **First Call (`DLG_PHASE_A_CALL1`):** Professor Sen calls Ramesh calmly regarding steady anomalous ~4.2 GHz harmonic patterns noticed in yesterday's Signal Processing Laboratory recordings, inviting him to drop by Prajukti Bhavan when convenient. Zero knowledge or visual sign of alien attack. Call ends normally.

### Phase B — Sky Breaks Open (`StageSkyFracture`)
- **Reuse:** Triggers the existing baked/live **`IncidentPlayer`** sequence (`incident_timeline.json`, 26 s ring-buffer frames, sky portal fracture, armada silhouette, horizon flash, and title slam) without recreating or replacing it.

### Phase C — City Emergency & Second Call Failure (`StageEmergencyCall2`)
- **State:** `TrafficSystem::CityUnderAttack`, `DamageStateSystem::setActLevel(1)`, `InvasionDirector` active, `RoadObstacleSystem` active (`5` corridor obstacles).
- **World Behavior:** Traffic brakes, pulls to curbs, and stops spawning cruising vehicles; street pedestrians sprint toward building entrances and enter shelter (`PedSheltered`).
- **Second Call (`DLG_PHASE_C_CALL2`):** Professor Sen calls urgently from his residence in Ranikuthi (`east_m: -1917.6, north_m: -1635.1`) requesting pickup back to Prajukti Bhavan. Line degrades under electromagnetic interference (`SIGNAL INTERFERENCE • CONNECTION DEGRADING...`) and drops.
- **Persistent Outage:** HUD displays **`CELLULAR NETWORK UNAVAILABLE — MOBILE CALLS DISABLED`** (`phoneCallsDisabled = true`).

## Mission M01 — Rescue Professor Sen (`M01_RESCUE_SEN`)
1. **Drive to Ranikuthi (`M01_S1`):** Verified 3.15 km southwest route via Bijoygarh Main Road & Minapara Road under countdown pressure (`300 s` Normal). Fallen trees (`obs_bijoygarh_tree`) and branch tangles (`obs_minapara_branches`) can be winched off-road **from inside the car** by holding `E` (`RoadObstacleSystem`), dynamically updating minimap/A* GPS edges.
2. **Contact & Board Professor Sen (`M01_S2`):** Stopping beside his Ranikuthi home (`professor_sen_home`, Building `#87751`) shows `E: CONTACT PROFESSOR SEN`. Pressing `E` triggers dialogue (`DLG_M01_SEN_CONTACT`) and seats Professor Sen in the car passenger seat via `NpcSystem`.
3. **Transport to Signal Processing Laboratory (`M01_S3` -> `StageM01LabArrival` -> `StageM01Complete`):** Driving north to Jadavpur University Gate 2 Grand Avenue (`high_tension_lab`, courtyard `east_m: 26.0, north_m: 48.0` beside `Prayukti Tower / Doeacc Society`) lets Professor Sen alight into the lab, activates the emergency UPS bench waveform telemetry readout (`DLG_M01_LAB_ARRIVAL`), and concludes Part 2 cleanly at **M01 Complete**.
