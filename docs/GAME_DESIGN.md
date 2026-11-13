# LAST ROAD OUT — GAME DESIGN DOCUMENT

> **Project:** *Last Road Out* (Kolkata Escape)  
> **Platform & Engine:** Qt 6.11.1 / C++17 / CMake / Qt Quick 3D  
> **Target Frame Rate:** 60+ FPS (Street Level & Overview)  
> **World Scope:** Real-world Southern Kolkata (5 km radius centered at Jadavpur University, ORIGIN_LAT=22.4967, ORIGIN_LON=88.3714)  
> **Document Status:** Reference Specification (Mandatory reading before every subsequent implementation task)

---

## 1. Executive Summary

*Last Road Out* is a high-tension, story-driven driving survival game set in the detailed, real-world street network of Kolkata, India. Players navigate authentic arterial roads, narrow residential lanes, tram tracks, and the historic campus of Jadavpur University during a rapidly escalating catastrophic seismic anomaly.

Unlike open-world destruction simulators, *Last Road Out* focuses on desperate evacuation, precision urban navigation, humanitarian rescue, and high-speed escape through crumbling infrastructure.

### Core Pillars
1. **Authentic Urban Geometry:** Real OpenStreetMap-derived road networks, kerbs, footpaths, tram rails, institutional campuses, and iconic landmarks.
2. **Kinetic Driving Survival:** Tight vehicle dynamics calibrated for Kolkata's dense streets, obstacle dodges, sharp alley maneuvers, and emergency detours.
3. **Compassionate Stakes:** Zero gore. Civilians actively scramble to safety; the challenge lies in reaching stranded groups, managing vehicle durability, beating evacuation clocks, and safely escorting survivors to emergency shelters.
4. **Fair, Readable Hazards:** Dynamic hazards (fissures, falling structures, collapsed spans) are always telegraphed with clear audio-visual warning zones before impact.
5. **Rock-Solid Performance:** Guaranteed 60+ FPS on target hardware with procedural textures, 150 m cascaded shadows, and zero external downloads.

---

## 2. Game Modes & Menu Flow

The game launches into a crisp, atmospheric main menu with two distinct operational modes:

```
                            +--------------------------+
                            |        MAIN MENU         |
                            +------------+-------------+
                                         |
               +-------------------------+-------------------------+
               |                                                   |
      +--------v--------+                                 +--------v--------+
      |   EXPLORE MAP   |                                 |   STORY MODE    |
      +--------+--------+                                 +--------+--------+
               |                                                   |
       [Free-Fly Camera]                                   +-------+-------+
               |                                           |               |
         (Press F2)                                   +----v-----+   +-----v----+
               |                                      | Continue |   | New Game |
       [Sandbox Driving]                              +----+-----+   +-----+----+
       (No timers/story)                                   |               |
                                                      [Select Slot]  [Select Slot]
                                                      (Slots 1..3)   (Slots 1..3)
                                                                           |
                                                                     [Difficulty]
                                                                     (Easy/Norm/Hard)
                                                                           |
                                                                     [Intro Screen]
                                                                     (Image + Text)
                                                                           |
                                                                     [Start Game]
```

### 2.1 Explore Map (Sandbox)
* **Initial State:** Launches with the unrestricted free-fly orbital camera across the entire 5 km modeled Kolkata city landscape (the Stage 2/3 viewer mode).
* **F2 Toggle (Free Driving):** Pressing `F2` instantly drops the player vehicle at the current camera ground projection or Jadavpur University Gate 2, switching to sandbox vehicle physics.
* **Characteristics:** Pure exploration, zero timers, zero story constraints, zero disaster triggers. Ideal for inspecting map fidelity, testing handling, and free cruising.

### 2.2 Story Mode
Features three dedicated local save slots (`Slot 1`, `Slot 2`, `Slot 3`) with two primary entry points:
* **Continue:** Reads the active save slot metadata (Act, mission title, timestamp, difficulty, completion percentage, car health) and instantly spawns the player at the last reached checkpoint.
* **New Game Flow:**
  1. *Slot Selection:* Choose an empty or existing save slot to overwrite.
  2. *Difficulty Selection:* Choose between **Easy**, **Normal**, or **Hard** (stored permanently in that save profile).
  3. *Story Intro Screen:* Displays an evocative procedural narrative illustration (dawn over JU campus with ominous atmospheric distortion) accompanied by the official prologue brief.
  4. *Campaign Launch:* Transitions seamlessly into the Prologue at Jadavpur University.

---

## 3. Difficulty Settings

Difficulty is chosen upon starting a New Game and serialized inside the save slot JSON:

| Parameter | Easy | Normal (Standard) | Hard |
|:---|:---:|:---:|:---:|
| **Collision Damage Multiplier** | `0.5x` | `1.0x` | `1.5x` |
| **Mission Timers Multiplier** | `1.5x` (Generous) | `1.0x` (Balanced) | `0.8x` (Urgent & Tight) |
| **Telegraphed Strike Warning** | `4.5 seconds` | `3.0 seconds` | `2.0 seconds` |
| **Checkpoint Distribution** | Mission start + Mid-mission | Mission start + Mid-mission | Mission start only |
| **Health Regeneration** | Slow auto-regen when idle | None | None |
| **Minimap Navigation Route** | Visible breadcrumb line | Visible breadcrumb line | **Hidden** (Compass/Radar only) |

---

## 4. Narrative & Story Acts

### Story Intro Screen Brief
The Story Mode intro screen presents the following official narrative prologue:

> *"Kolkata, an ordinary morning. At Jadavpur University the first classes are about to begin. Then the sky changes. Strange lights fall over the city, the ground splits, and the roads begin to break. You have a car, a city that is coming apart, and people who need you. Rescue them. Find the way out. Escape the city."*

### Prologue: Morning on Raja S.C. Mullick Road
* **Setting:** Early morning inside Jadavpur University Main Campus. Golden sunlight filters through banyan and neem trees. Soft morning traffic on Raja S.C. Mullick Road.
* **Situation:** Arin arrives at JU Gate 2 to meet fellow student and close friend Mira near Prayukti Bhavan. Everything feels normal: morning tea stalls are steaming, students walk along the central spine, buses pull into the 8B terminal.
* **Gameplay:**
  - Tutorial on driving controls, steering sensitivity, braking, reverse, and camera toggle (Chase Cam, Hood Cam, Cockpit View).
  - Low-speed cruise from JU Gate 2 to Prayukti courtyard.
  - Mira boards the car. Dialogue introduces their impending graduation project and mundane concerns before faint seismic vibrations begin rattling teacups and streetlights.

### Act 1: The Initial Fracture
* **Setting:** Jadavpur Station & 8B Bus Terminal.
* **Incident:** A sudden deep subterranean tremor rips along the railway corridor. Sirens sound; emergency broadcasts flare up over civil defense radio.
* **Missions:**
  1. *Station Rescue:* Drive through Gate 1 onto Raja S.C. Mullick Road, bypass panic-stricken commuter traffic, and reach the stranded commuters at Jadavpur Railway Station platform approach.
  2. *8B Terminal Evacuation:* Rush across the intersection to the 8B Bus Stand where a damaged transformer and panicked crowds are trapped.
  3. *Return to the Sanctuary:* Transport survivors through JU Gate 1 into the central campus shelter organized at the Dr. Triguna Sen Auditorium and Aurobindo Bhavan quad.

### Act 2: Southern Arteries Under Fire
* **Setting:** Greater Jadavpur network — KPC Medical College, Jadavpur Central Road, South City corridor.
* **Incident:** Fissures propagate northward. Major civil infrastructure begins buckling. A flyover ramp and canal bridges show critical structural failure.
* **Missions:**
  1. *Medical Supplies at KPC:* Navigate congested streets toward KPC Medical College & Hospital to secure emergency medical packs and an injured doctor.
  2. *The South City Crowd:* Cut through back alleys to evacuate stranded youth and mall workers as main avenue asphalt fractures.
  3. *School Escort:* Reach a stranded primary school minibus near Jadavpur Vidyapith; guide them along alternate non-collapsed secondary roads back to the JU sanctuary.
* **Hazards Introduced:** Falling commercial hoardings, road chasm fissures, crumbling masonry walls, and bridge collapse bottlenecks requiring alternate routing.

### Act 3: The Data of Jadavpur
* **Setting:** Jadavpur University Internal Campus (Nightfall/Dust Storm atmosphere).
* **Incident:** Radio signals fade. Civil Defense informs Arin that the epicentral frequency pattern was recorded by Prof. Sen's specialized seismic monitoring array housed inside the High Tension Laboratory / Electrical Engineering Department.
* **Missions:**
  1. *Campus Traverse:* Race across the internal university roadways past fallen trees and damaged boundary walls to the High Tension Lab.
  2. *Retrieve the Arrays:* Hold position in the courtyard while Prof. Sen finishes backing up the sensor data telemetry.
  3. *Save the Professor:* Evacuate Prof. Sen and his equipment before structural collapse seals the building.

### Act 4: The Final Road Out
* **Setting:** Eastern escape corridor toward EM Bypass / Eastern boundary.
* **Incident:** The ground fracture expands into an unstoppable propagating collapse wave tearing through South Kolkata.
* **Missions:**
  1. *The Run for the Boundary:* High-speed gauntlet east along Jadavpur Central Road / Prince Anwar Shah connector / Eastern arterial avenues.
  2. *Dynamic Pursuit Hazard:* The collapse wave chases the player from behind; lingering or stalling means instant vehicle entrapment.
  3. *The Last Leap:* Navigate past collapsing flyover pillars and detour around road sinkholes to cross the final perimeter safety checkpoint.

### Epilogue: Dawn Over the Wetlands
* **Setting:** Perimeter hill overlooking the eastern Kolkata wetlands at dawn.
* **Resolution:** The vehicle halts at the military disaster relief staging area. Mira, Prof. Sen, and the rescued passengers disembark. Radio confirms that the sensor telemetry allows regional command to map safe evacuation corridors for the rest of the city. Camera pans up into the morning haze as emergency helicopters fly overhead.

---

## 5. Characters & Voice

| Character | Role | Persona & Function |
|:---|:---|:---|
| **Arin** | Protagonist & Driver | Engineering student; calm under pressure, pragmatic, focused on vehicle preservation and safe routing. Speaks sparingly during high-intensity driving. |
| **Mira** | Co-passenger & Navigator | Quick-witted, observant; tracks the radio, calls out hazards in advance according to difficulty warning windows, manages GPS detours, and calms passengers. |
| **Prof. Sen** | High Tension Lab Lead | Veteran academic; stubborn and dedicated to research; realizes the scientific gravity of the seismic anomaly and provides vital technical context. |
| **Control** | Emergency Radio Operator | Distant civil defense voice heard through crackling vehicle AM radio; broadcasts evacuation corridor status, road closure alerts, and priority rescue requests. |

---

## 6. Core Gameplay Mechanics & Player Systems

### 6.1 Vehicle Dynamics & Controls
* **Handling Profile:** Responsive urban sedan/hatchback with realistic weight transfer, noticeable brake distance, and handbrake capability for tight 90° Kolkata street corner turns.
* **Suspension & Ground Clearance:** Kerbs (0.15 m) and road debris cause suspension compression and speed loss; jumping kerbs at excessive speed damages steering alignment and chassis health.
* **Surfaces:**
  - *Asphalt:* High traction, standard braking.
  - *Pavement/Footpath:* Low traction, raised kerb bump on entry/exit.
  - *Tram Tracks:* Wet metallic slip when braking over steel rails.
  - *Earth/Grass (Campus/Parks):* Reduced acceleration, longer braking lines.
* **Control Scheme:**
  - `W` / `Up Arrow`: Throttle (Linear acceleration with gear torque curve).
  - `S` / `Down Arrow`: Brake / Reverse.
  - `A` / `D` or `Left` / `Right`: Smooth progressive steering with speed-sensitive damping.
  - `Space`: Handbrake (initiates rear wheel break-away for hairpins).
  - `C`: Cycle Cameras (Chase Cam, Hood Cam, Cockpit View).
  - `R`: Reset vehicle orientation (if rolled over, with 2s penalty).
  - `F2`: Toggle between free-fly orbital camera and vehicle driving (in Explore Map mode).

### 6.2 Vehicle Health & Durability
* **Health Pool:** 100 HP represented by a persistent HUD integrity gauge and visual vehicle degradation.
* **Damage Sources:**
  - High-speed collisions with solid masonry walls, piers, or tree trunks (-15 to -35 HP scaled by difficulty).
  - Low-speed nudges against barricades or lampposts (-2 to -5 HP).
  - Direct hits from telegraphed falling debris (-25 HP).
  - Driving into active ground fissures (Instant failure / checkpoint reload).
* **Game Over Condition:** Reaching 0 HP causes engine failure; triggers immediate respawn at the last reached checkpoint.

### 6.3 Mission Timers & Checkpoints
* **Pacing:** Each mission features a primary timer for Act completion and tighter sub-timers for urgent rescues, scaled by the chosen difficulty multiplier.
* **Checkpoint Hierarchy:**
  1. *Major Checkpoint:* At the start of each Act/Mission.
  2. *Mid-Mission Checkpoint:* Immediately upon securing passengers at a pickup zone before beginning the return/transit leg (omitted in Hard mode).
* **Instant Recovery:** Reloading a checkpoint takes < 0.5 seconds, resetting car position, heading, vehicle health, and active mission state without reloading map geometry or 3D tiles.

### 6.4 Pickup Zones (Strict Geometry Decoupling)
* **Design Rule:** Mission targets **NEVER** use raw building meshes or invisible collision boxes for pickup detection.
* **Implementation:**
  - Every objective uses an explicit `PickupZone` entity: a cylindrical trigger volume (radius 6.0 m to 10.0 m) anchored on road/courtyard asphalt.
  - Visual indicator: A pulsing ground decal ring with a hovering translucent beacon column.
  - Activation condition: Player car must come to a near stop ($\le 3\text{ km/h}$) within the zone for 2.0 seconds while passengers embark (accompanied by door slam audio and passenger counter HUD update).

### 6.5 Pedestrian Behavior (No-Gore Rule)
* **Ethos:** Strictly non-violent; pedestrians are active participants in urban survival.
* **AI Reaction:**
  - Pedestrians within 15 meters of an oncoming vehicle immediately sprint laterally toward footpaths, shop verandas, or open gates.
  - Vehicle physics include an invisible soft repulsive deflection field that prevents physical vehicular crushing.
  - Hitting obstacles or stalling near pedestrians causes them to wave and shout guidance toward open roads.

---

## 7. Crash Realism & Collision Physics

Vehicle collisions are simulated using physical impulses rather than simple arcade overlaps, giving high tactical weight to driving decisions:

### 7.1 Impulse Mechanics
* **Variables:** Considers vehicle mass ($1,250\text{ kg}$), velocity vectors, rotational inertia, angle of impact, restitution (bounciness: $0.15$), and surface friction ($0.65$).
* **Directional Damage:**
  - *Frontal Impact:* Damages engine, radiator, and hood; triggers front bumper deformation, coolant steam/smoke, and forward steering pull.
  - *Side Impact:* Dents side doors, cracks side windows, induces vehicle yaw spin.
  - *Rear Impact:* Crushes trunk, jars camera backward, minimal steering effect.

### 7.2 Sensory & Visual Feedback
* **Visible Dents:** Procedurally distorted vehicle body panels (mesh displacement along collision normal).
* **Glass Cracking:** Windshield and side windows shatter into realistic spiderweb fracture decals upon heavy impacts ($\Delta v > 35\text{ km/h}$).
* **Particle FX:**
  - *Sparks:* Scrapes along concrete barriers and metallic tram rails.
  - *Smoke & Steam:* Radiator hiss when health drops below 50%; dark engine smoke below 25%.
  - *Dust & Brick Rubble:* Emitted on masonry impacts and unpaved shoulder collisions.
* **Hit-Stop & Camera Shake:**
  - Severe impacts ($\Delta v > 45\text{ km/h}$) trigger a subtle 2-frame ($33\text{ ms}$) hit-stop micro-pause to deliver punchy kinetic weight.
  - Directional camera impulse shake decaying over $0.4\text{ seconds}$.

### 7.3 Environmental Collision Classifications
Objects in Kolkata respond distinctly based on their physical nature:
* **Walls & Buildings (Immovable):** Infinite mass. Absorbs impact entirely; full kinetic energy transfers into car damage and deflection. Brick chips and dust particles spawn at contact point.
* **Trees & Lampposts (Resistant & Deformable):**
  - *Neem & Banyan Trees:* Rigid trunks (immovable below $80\text{ km/h}$); triggers foliage shower and camera shake.
  - *Steel Lampposts & Wire Poles:* High resistance at low speed; at high impact speeds ($\Delta v > 50\text{ km/h}$) shear off at the base with spark bursts and topple.
* **Traffic Vehicles (Dynamic Obstacles):** Yellow ambassador taxis, private hatchbacks, and auto-rickshaws have real mass ($450\text{ kg} - 1,400\text{ kg}$). Collisions cause both vehicles to deflect, rotate, spin, and dent according to momentum conservation.
* **Small Street Props (Breakable):** Wooden roadside stalls, tea stalls, chai kettles, plastic crates, fabric umbrellas, and lightweight bamboo barricades shatter and fly apart upon collision with minimal speed loss to the car.
* **Zero Gore Guarantee:** No biological damage or gory visuals under any circumstance.

---

## 8. Disaster & Hazard Systems

### 8.1 Telegraphed Warning System
To ensure fair gameplay and avoid arbitrary player deaths, **all dynamic hazards are strictly telegraphed prior to impact** (warning duration determined by difficulty: Easy = 4.5 s, Normal = 3.0 s, Hard = 2.0 s):
1. **Audio Cue:** Low-frequency seismic rumble and cracking concrete audio, accompanied by Mira's verbal callout (*"Look out, hoarding collapsing on the left!"*).
2. **Visual Hazard Decal:** A brightly pulsating diagonal yellow-and-black hazard zone projected onto the asphalt ground mesh indicating the impact footprint.
3. **Screen Effect:** Faint directional camera shake and dust particle emission from the fracture point.
4. **Execution:** At the conclusion of the telegraph window, the hazard physics actuate (debris falls, road surface sinks, or wall topples).

### 8.2 Dynamic Hazard Types
* **Ground Fissures:** Step fractures in road asphalt (0.4 m to 1.5 m drop-offs) requiring drivers to either straddle unbroken shoulders or find alternate parallel residential streets.
* **Falling Hoardings & Lamp Posts:** Rooftop billboard gantries swinging down across primary avenues.
* **Debris Barricades:** Brick rubble avalanches from weathered building parapets blocking lanes.
* **Chasm Chase Wave (Act 4):** A cascading trench opening behind the player vehicle at a calibrated pursuit speed (45–60 km/h), forcing relentless forward momentum.

---

## 9. World Environment & Key Coordinates

All mission locations use verified coordinates relative to the project origin (`E 0.0, N 0.0` at Latitude `22.4967°`, Longitude `88.3714°`):

| Landmark / Mission Hub | Map Coordinates (East, North) | World Metres (X, Z) | Elevation (Y) | Function |
|:---|:---|:---|:---|:---|
| **JU Main Campus Center** | `(0.0, 100.0)` | `(0.0, -100.0)` | `0.0 m` | Base of operations & central lawn |
| **JU Gate No. 1** | `(-44.3, -114.6)` | `(-44.3, 114.6)` | `0.0 m` | Southern campus exit to 8B Terminal |
| **JU Gate No. 2** | `(-74.7, 29.5)` | `(-74.7, -29.5)` | `0.0 m` | Main avenue entry / Prayukti plaza |
| **JU Gate No. 3** | `(-119.5, 174.2)` | `(-119.5, -174.2)` | `0.0 m` | West gate beside Indoor Stadium |
| **JU Gate No. 4** | `(-195.8, 348.9)` | `(-195.8, -348.9)` | `0.0 m` | North gate / Arts quadrangle |
| **Aurobindo Bhavan** | `(86.2, -11.1)` | `(86.2, 11.1)` | `0.0 m` | Admin refuge & coordination center |
| **Prayukti Bhavan (CSE/ETCE)** | `(2.5, 34.6)` | `(2.5, -34.6)` | `0.0 m` | Prologue start & tech rally point |
| **Electrical Eng & High Tension Lab**| `(3.2, -44.8)` | `(3.2, 44.8)` | `0.0 m` | Act 3 scientific data recovery |
| **Chemical Engineering Dept** | `(191.8, 10.1)` | `(191.8, -10.1)` | `0.0 m` | Eastern campus perimeter landmark |
| **JU Central Sports Ground** | `(95.0, 104.0)` | `(95.0, -104.0)` | `0.0 m` | Emergency helipad & staging ground |
| **Jadavpur 8B Bus Terminal** | `(-86.1, -114.9)` | `(-86.1, 114.9)` | `0.0 m` | Act 1 mass civilian evacuation point |
| **Jadavpur Railway Station** | `(372.0, -179.7)` | `(372.0, 179.7)` | `0.0 m` | Act 1 rail commuter rescue point |
| **KPC Medical College & Hospital** | `(-380.0, -420.0)` | `(-380.0, 420.0)` | `0.0 m` | Act 2 medical triage pickup point |
| **South City Corridor** | `(-950.0, 850.0)` | `(-950.0, -850.0)` | `0.0 m` | Act 2 urban crowd evacuation |
| **Dhakuria Lake / Lake Promenade**| `(-694.5, 1548.0)`| `(-694.5, -1548.0)`| `0.0 m` | Scenic detour route |
| **Gariahat Crossing & Flyover** | `(-588.9, 3068.6)`| `(-588.9, -3068.6)`| `0.0 m` | Northern boundary constraint |
| **Eastern Escape Checkpoint** | `(2100.0, -250.0)`| `(2100.0, 250.0)` | `0.0 m` | Act 4 final extraction perimeter |

---

## 10. Technical Constraints & Design Principles

1. **60+ FPS Hard Floor:** Target frame time $\le 16.6\text{ ms}$ at all times on the benchmark hardware. Never drop below 55 FPS even during multi-car traffic or particle hazard events.
2. **Procedural Autonomy:**
   - 100% procedural textures, heightmaps, skyboxes, and atlases.
   - Zero external binary assets, zero third-party downloads, zero network requests during runtime.
3. **Shadow Budget:**
   - Directional sunlight shadow map distance strictly limited to 150 m from the active camera rig.
   - Geometry beyond 150 m has shadows culled automatically.
4. **Tile Streaming Preservation:**
   - Maintain the existing $500\text{ m} \times 500\text{ m}$ background tile streaming architecture without hitching during high-speed driving ($> 80\text{ km/h}$).
5. **Clean Modular Isolation:** Every game subsystem is decoupled into a focused, single-responsibility C++ class exposed cleanly to QML via declarative context properties or invokable methods.

---

## 11. ARCHITECTURE: Subsystem Modules Specification

The following 13 C++ / QML modules are proposed for seamless integration into the existing codebase without rewriting stages 1–3:

```
                                  +---------------------+
                                  |    GameManager      |
                                  |   (State Machine)   |
                                  +----------+----------+
                                             |
         +-----------------+-----------------+-----------------+-----------------+
         |                 |                 |                 |                 |
+--------v-------+ +-------v-------+ +-------v-------+ +-------v-------+ +-------v-------+
| MissionSystem  | | DisasterSystem| | DialogueSystem| | CutsceneSystem| |  SaveSystem   |
+--------+-------+ +-------+-------+ +-------+-------+ +-------+-------+ +-------+-------+
         |                 |                 |                 |                 |
         +-----------------+--------+--------+-----------------+-----------------+
                                    |
                         +----------v----------+
                         |   EventScheduler    |
                         +----------+----------+
                                    |
         +-----------------+--------+--------+-----------------+
         |                 |                 |                 |
+--------v-------+ +-------v-------+ +-------v-------+ +-------v-------+
|VehicleControl- | |   CameraRig   | |    Minimap    | |   HUD View    |
|     ler        | | & CockpitView | |   Component   | |  & Dialogues  |
+--------+-------+ +-------+-------+ +-------+-------+ +-------+-------+
         |                 |                 |                 |
         +-----------------+-----------------+-----------------+
                                    |
                         +----------v----------+
                         |    LandmarkAudit    |
                         |  (Verification Tool)|
                         +---------------------+
```

### Module 1: `VehicleController` (`src/VehicleController.h`, `.cpp`)
* **Role:** Player vehicle physics simulation, impulse collisions, and wheel-surface traction resolution.
* **Key Responsibilities:**
  - Raycast suspension simulation over road, kerb, and footpath elevations.
  - Linear acceleration, dynamic gear ratios, engine braking, aerodynamic drag, and friction circles.
  - Directional damage model, impact impulse resolution, handbrake slide dynamics, and mesh deformation hooks.
  - Exposes QML properties: `speedKmh`, `engineRpm`, `health`, `steeringAngle`, `heading`, `position`, `gear`, `handbrakeActive`.

### Module 2: `CameraRig` (`src/CameraRig.h`, `.cpp`)
* **Role:** Adaptive camera positioning, spring-damper following, and cinematic transition coordinator.
* **Key Responsibilities:**
  - *Chase View:* Smooth lag-follow behind player car with look-ahead targeting vehicle velocity vector.
  - *Bumper / Hood View:* Crisp low-slung perspective for intense high-speed street driving.
  - *Cinematic View:* Scripted tracking during mission cutscenes and telegraphed hazard events.
  - Directional impact impulse shake decaying over 0.4 seconds upon collisions.
  - Collision avoidance: Pulls camera closer if buildings or wall meshes obstruct line of sight.

### Module 3: `CockpitView` (`qml/CockpitView.qml`)
* **Role:** Immersive interior view from the driver's perspective.
* **Key Responsibilities:**
  - 3D dashboard model with illuminated procedural speedometer and tachometer needles.
  - Rearview and side mirror reflections.
  - Windshield rain/dust vibration shaders and progressive spiderweb cracked glass overlays tied to health.

### Module 4: `Minimap` (`src/Minimap.h`, `.cpp`, `qml/Minimap.qml`)
* **Role:** Real-time navigation radar overlay in the HUD corner.
* **Key Responsibilities:**
  - High-performance 2D orthographic renderer utilizing the existing `MapLoader` road graph.
  - Renders player cursor, orientation cone, active waypoint route line (toggled off on Hard difficulty), and hazard warning radius circles.
  - Dynamic scale switching ($150\text{ m}$ radius in alleys vs $400\text{ m}$ on primary avenues).

### Module 5: `GameManager` (`src/GameManager.h`, `.cpp`)
* **Role:** High-level game state machine governing session lifecycle.
* **Key States:**
  - `State::Boot` $\rightarrow$ `State::MainMenu` $\rightarrow$ `State::ExploreMap` $\rightarrow$ `State::IntroScreen` $\rightarrow$ `State::Cutscene` $\rightarrow$ `State::Gameplay` $\rightarrow$ `State::DialoguePause` $\rightarrow$ `State::MissionSuccess` $\rightarrow$ `State::GameOver` $\rightarrow$ `State::Victory`.
* **Key Responsibilities:**
  - Manages transitions, loads Acts, handles save slot selection, coordinates pause/resume, and orchestrates instant checkpoint reloading.

### Module 6: `MissionSystem` (`src/MissionSystem.h`, `.cpp`)
* **Role:** Objective tracking, passenger manifest, and win/loss verification.
* **Key Responsibilities:**
  - Parses JSON mission manifests containing stage goals, timers, passenger quotas, and zone coordinates.
  - Applies difficulty multipliers to countdown timers.
  - Spawns active `PickupZone` volumes and validates parking dwell time ($\ge 2\text{ s}$).
  - Triggers mid-mission checkpoints and fires signals upon objective completion or expiry.

### Module 7: `DialogueSystem` (`src/DialogueSystem.h`, `.cpp`, `qml/DialogueBox.qml`)
* **Role:** Narrative delivery through in-car radio communications and conversational subtitles.
* **Key Responsibilities:**
  - Queue-based dialogue engine with character portraits, speaker tags, and audio beep/squawk triggers.
  - Priority overrides (urgent disaster warnings interrupt routine passenger banter).
  - Text typewriter effect with configurable reading speeds and auto-dismiss timers.

### Module 8: `CutsceneSystem` (`src/CutsceneSystem.h`, `.cpp`)
* **Role:** Scripted camera tracks and in-engine cinematic vignettes.
* **Key Responsibilities:**
  - Keyframed camera fly-bys for Act introductions (e.g., initial tremor at Jadavpur Station).
  - Interpolates camera position, orientation, and FOV smoothly into active gameplay without visual cuts or hitching.

### Module 9: `EventScheduler` (`src/EventScheduler.h`, `.cpp`)
* **Role:** Time-stamped and spatial-trigger event coordinator.
* **Key Responsibilities:**
  - Evaluates player distance to trigger boundaries and mission elapsed timers.
  - Dispatches coordinated events (e.g., *When player crosses E -80, N 120 and Act == 2 $\rightarrow$ fire KPC transformer explosion*).

### Module 10: `DisasterSystem` (`src/DisasterSystem.h`, `.cpp`)
* **Role:** Procedural disaster generation and hazard warning telegraphing.
* **Key Responsibilities:**
  - Spawns dynamic road fissure meshes, falling debris models, and ground hazard decals.
  - Enforces the difficulty-dependent telegraph window (Easy: 4.5s, Normal: 3.0s, Hard: 2.0s) before physics collapse.
  - Updates road routing availability dynamically so the `Minimap` reflects blocked streets.

### Module 11: `SaveSystem` (`src/SaveSystem.h`, `.cpp`)
* **Role:** Local persistence of game progress, 3 save slots, vehicle status, and user settings.
* **Key Responsibilities:**
  - Serializes state into atomic JSON files (`cache/savegame_slot1.json`, etc.).
  - Stores: save slot ID, chosen difficulty, current Act, active checkpoint index, passenger counts, vehicle health, and best times.
  - Provides instantaneous, seamless restore on player respawn.

### Module 12: `HUD` (`qml/HUD.qml`)
* **Role:** Consolidated in-game user interface overlay.
* **Key Responsibilities:**
  - Digital & analog speedometer dial, gear indicator, and damage integrity bar.
  - Active mission objective card with real-time countdown timer.
  - Passenger seats indicator (showing boarded survivors).
  - Mini-radio dialogue card at top-center and warning flash indicators during telegraphed hazards.

### Module 13: `LandmarkAudit` (`src/LandmarkAudit.h`, `.cpp`)
* **Role:** Quality assurance verification tool and coordinate validation inspector.
* **Key Responsibilities:**
  - Automated startup audit checking that all 17 mission hubs and gates exist within $\le 1.0\text{ m}$ of their designated OSM road kerbs.
  - Validates that pickup zones do not intersect solid building geometry or impassable water bodies.
  - Can be toggled on/off in debug mode to visualize trigger spheres and hazard bounding boxes directly in 3D.

---

## 12. Verification & Quality Standards

Before declaring any future implementation step complete, the following checklist must be satisfied:
* [ ] **Compilation:** Zero warnings, zero errors on Qt 6.11.1 MinGW 64-bit (`cmake --build`).
* [ ] **Target Frame Rate:** Measured runtime FPS $\ge 60$ at street level and elevated views.
* [ ] **Visual Integrity:** No z-fighting, no inverted/mirrored textures, no clipping into building geometry.
* [ ] **Telegraphing Compliance:** Every hazard adheres to difficulty telegraphing thresholds ($2.0\text{ s} - 4.5\text{ s}$).
* [ ] **Collision Realism:** Obstacles react according to physical classification (buildings immovable, trees resistant, traffic dynamic, small props breakable). Zero gore.
* [ ] **Asset Purity:** Zero downloaded external files; all textures, audio, and meshes generated procedurally in C++.
* [ ] **Performance Reporting:** Exact FPS, triangle count, and memory footprint logged and reported to the user after every task.
