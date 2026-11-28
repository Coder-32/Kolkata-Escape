# LAST ROAD OUT — GAME DESIGN DOCUMENT

> **Project:** *Last Road Out* (Kolkata Escape)  
> **Platform & Engine:** Qt 6.11.1 / C++17 / CMake / Qt Quick 3D  
> **Target Frame Rate:** 60+ FPS (Street Level & Overview)  
> **World Scope:** Real-world Southern Kolkata (5 km radius centered at Jadavpur University, ORIGIN_LAT=22.4967, ORIGIN_LON=88.3714)  
> **Document Status:** Reference Specification (Mandatory reading before every subsequent implementation task)

---

## 1. Executive Summary

*Last Road Out* is a big, heroic, Hollywood-style driving survival adventure set in the detailed, real-world street network of Kolkata, India. Blending human warmth, dry humour, and banter between Ramesh and Mira with towering sci-fi stakes, players navigate authentic arterial roads, narrow residential lanes, tram tracks, and the historic campus of Jadavpur University as dimensional portals (**"rifts"**) tear open over the city and the **Harvest Armada** begins its assault.

Unlike open-world destruction simulators, *Last Road Out* focuses on desperate evacuation, precision urban navigation, humanitarian rescue, Dhoom-style vehicle upgrades, and high-speed escape through crumbling infrastructure.

### Core Pillars
1. **Authentic Urban Geometry:** Real OpenStreetMap-derived road networks, kerbs, footpaths, tram rails, institutional campuses, railway stations, and iconic landmarks.
2. **Heroic Tone & Human Warmth:** Big, cinematic Hollywood-scale spectacle grounded in friendship, loyalty, and sharp banter between Ramesh, Mira, and the people of Kolkata.
3. **Kinetic Driving Survival:** Tight vehicle dynamics calibrated for Kolkata's dense streets, elevated flyovers, sharp alley maneuvers, and story-earned Dhoom-style performance & visual upgrades.
4. **Compassionate Stakes:** Zero gore. Civilians actively scramble to safety; the challenge lies in reaching stranded groups, managing vehicle durability, beating evacuation clocks, and escorting survivors to emergency shelters.
5. **Fair, Readable Hazards:** Every dynamic strike, collapsing span, and rift hazard is strictly telegraphed with clear audio-visual warning zones before impact.
6. **Rock-Solid Performance:** Guaranteed 60+ FPS on target hardware with procedural textures & soft VFX, 150 m shadows, and zero external downloads or network access.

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

## 4. Story, Threat, Characters & Acts

### 4.1 Title & Tone
* **Title:** *LAST ROAD OUT*
* **Tone:** Big, heroic, Hollywood-style adventure with human warmth, banter and humour between **Ramesh** and **Mira**, high stakes, and **no gore**.

### 4.2 The Invasion — The Harvest Armada & The Veil
* **Rifts & Armada:** Portals (**"rifts"**) tear open in the sky over Kolkata, and the **Harvest Armada** pours through: a colossal **Mothership**, **Carriers**, **Dropships**, **Reaper Drones**, **Skitters**, **Walkers**, and towering **Reaper Walkers** (the big boss-class walkers).
* **Anchor Spires & The Veil:** The Armada plants tall **Anchor** spires across the city that jam electronics, project a dome-shaped energy barrier called **the Veil** around the 5 km city perimeter, and split the ground (**the fracture**).
* **Enemies (Fictional Machines Only):** Strictly alien war-machines; **no human enemies and no gore**. Defeated machines break apart into glowing irregular shards, soft sparks, dynamic flash light, and smoke.
  * **Reaper Drone:** Fast flying hunter that pursues vehicles through streets and flyovers.
  * **Skitter:** Agile ground swarmer operating in packs across station platforms, hospital courtyards, and narrow streets.
  * **Walker:** Heavily armoured combat walker requiring missiles or heavy ordnance to bring down.
  * **Reaper Walker:** Giant boss-class war machine guarding critical Anchor sites (CLIMAX 4 at South City).

### 4.3 Villain — Warlord Kael-Vor, the Harvest King
* **Appearance & Stature:** A 4.5 m armoured conqueror clad in black-and-gold armour with a glowing crest and wielding a massive energy glaive.
* **Voice & Presence:** Calm, philosophical, and terrifying: *"Every world is a field. I am the harvest."*
* **Gameplay Role:** Kael-Vor addresses the entire city through a towering sky broadcast in Act 1 and appears in person **only in scripted scenes** (notably CLIMAX 5 in Act 4). **The player can never defeat him.**

### 4.4 Characters
| Character | Role | Persona & Function |
|:---|:---|:---|
| **Ramesh** | Player (Driver & Fighter) | JU engineering student with dry humour; drives a battered red hatchback through the city's collapse and upgrades it into an escape machine. |
| **Mira** | Medical Student | Calm, brave medical student; treats the injured, joins frontline rescues, and shares warm, witty banter with Ramesh even under fire. |
| **Prof. Sen** | High Tension Lab Lead, JU | Senior JU researcher who decodes the Anchor spires powering the Veil and stays behind at the lab to build the jammer. |
| **Rohan** | Prof. Sen's Assistant | Assists lab operations and carries the critical sensor/jammer data core during the evacuation. |
| **Babu-da** | Tea Stall Owner (JU Gate) | Runs the familiar chai stall at the Jadavpur University gate during the calm morning opening. |
| **Gopal** | Mechanic (JU Shelter) | Master mechanic at the JU gate emergency shelter who installs every combat and performance upgrade on Ramesh's car. |
| **Control** | Inspector Dutta (Radio) | Civil defense / police radio coordinator guiding Ramesh through blocked corridors, hazard alerts, and rescue zones. |

### 4.5 Story Acts
* **Prologue:**
  * Calm morning at the Jadavpur University gate (Babu-da's tea stall, students arriving, ordinary traffic).
  * Phone call from Prof. Sen about erratic instrument readings in the High Tension Lab.
  * Dimensional portals tear open over the city and the **Harvest Armada** arrives (cinematic).
* **Act 1 — THE RIFT:**
  * Drive to **Jadavpur Railway Station**; an orbital strike hits just as a packed local train pulls in (**derailment, platform stampede — CLIMAX 1**).
  * Rescue stranded commuters alongside **Mira**.
  * **Kael-Vor** delivers his sky broadcast across Kolkata.
  * High-speed **Reaper Drone** chase back to the **JU shelter**; the campus gate slams shut behind Ramesh's car.
  * **Garage Upgrade (Gopal):** **Nitro** (`N`) installed.
* **Act 2 — BREAKING ROADS:**
  * Escort the stranded **8B bus** and rescue the injured at **KPC Medical College & Hospital**.
  * **FIRST ESCAPE ATTEMPT (East):** Ramesh drives east toward the exit, slams into **the Veil**, and the car is hurled backward.
  * **Prof. Sen** reveals the truth: **the Veil** is powered by the **Anchor** spires across Kolkata.
  * Elevated **flyover** chase and collapsing deck set piece (**CLIMAX 2**), followed by rescuing the **South City** crowd and school group.
  * **Garage Upgrades (Gopal):** **Armour** and **Turbo Engine**.
* **Act 3 — THE SIGNAL:**
  * Rendezvous at **Prof. Sen's High Tension Lab** to retrieve the **data core** and finalize the plan: destroy all **3 Anchors**.
  * **Prof. Sen** stays behind at JU to build a jammer against the Anchor network; **Rohan** helps relay the core.
  * **CLIMAX 3:** **Mira** is trapped inside a stalled train at **Jadavpur Station**; rescue her from the crowded platform.
  * Destroy **Anchor 1** on foot, then assault **Anchor 2** using car-mounted missiles.
  * **CLIMAX 4:** Boss battle against a giant **Reaper Walker** at **South City** to bring down **Anchor 3**.
  * **Garage Upgrades (Gopal):** **Roof Missile Pod**, **EMP**, **Jump Boosters** (`J`), and **Body Kit**.
* **Act 4 — LAST ROAD OUT:**
  * **The Veil** weakens as the jammer engages and the final eastern corridor opens.
  * **Garage Upgrades (Gopal):** **Overdrive** (`L`) and **Shield** (`K`).
  * Final high-speed eastern escape with the **fracture wave** tearing open the road behind and the **Armada** closing in overhead.
  * **CLIMAX 5:** At the city exit perimeter, **the Veil flares shut** and **Warlord Kael-Vor** lands in person — he wrecks the car and corners **Ramesh**.
* **FINALE (Secret):**
  * The sky splits with a colossal thunderstorm, and an unexpected guardian arrives and destroys the Armada and Warlord Kael-Vor.
  * Dawn breaks with rain falling softly over Kolkata; dynamic **Epilogue** determined by the **total number of people saved** throughout the campaign.

### 4.6 Strict Surprise Rule (Secret Finale)
> [!CAUTION]
> **MANDATORY SPOILER SHIELD:** The finale hero must **NOT** be named, shown, quoted, or hinted at anywhere before the finale mission begins:
> - **Forbidden everywhere prior to the finale mission:** Story slides, dialogue, subtitles, radio chatter, mission titles/descriptions, menus, loading tips, codex entries, UI tooltips, player-visible filenames, and world/minimap markers.
> - **Lazy Loading:** All finale-specific 3D meshes, textures, particle effects, and audio/dialogue assets load **only when the finale mission starts**.

---

## 5. Upgrades, VFX Rules & Mission Flow Rules

### 5.1 Car Upgrades (Dhoom-Style, Story-Earned via Gopal's Garage)
Performance, defensive, weapon, and visual upgrades are unlocked progressively through the Acts—never random:
* **Active & Performance Systems:**
  * **Nitro (`N`):** Act 1 — Sudden burst acceleration with blue/amber plasma exhaust trails.
  * **Armour:** Act 2 — Reinforced chassis plates raising collision and hazard survivability.
  * **Turbo Engine:** Act 2 — Higher top speed, sharper spool torque, and turbo blow-off cue.
  * **Roof Missile Pod:** Act 3 — Lock-on roof launcher for clearing Walkers, Drones, and Anchor targets.
  * **EMP:** Act 3 — Radial electromagnetic pulse disabling nearby drones, skitters, and incoming lock-ons.
  * **Jump Boosters (`J`):** Act 3 — Underbody thrusters for clearing fissures, roadblocks, and broken flyover gaps.
  * **Overdrive (`L`):** Act 4 — Maximum speed/handling surge with high-contrast motion bloom and turbine roar.
  * **Shield (`K`):** Act 4 — Temporary energy deflector absorbing incoming strikes and fracture debris.
* **Visual Customization (4 Progressive Tiers):**
  * **Body Kit** (Tier 1–4 aerodynamic splitters, wide arches, diffuser, aggressive aero)
  * **Paint** (Tier 1–4 metallic/pearlescent finishes)
  * **Underglow** (Tier 1–4 soft ground light pools)
  * **Spoiler** (Tier 1–4 street lip to multi-plane GT wing)
  * **Exhaust** (Tier 1–4 twin pipes to titanium quad outlets with pulse flame)

### 5.2 VFX Rules
* **Prohibited:** **No cube debris**, **no hard-edged particles**, and **no flat unlit effects**.
* **Required Procedural VFX:**
  * Soft, feathered alpha particles and smooth billboard sprites generated procedurally (`smoke`, `dust`, `mist`, `plasma`).
  * Additive glow passes and subtle bloom on thrusters, shields, Veil barriers, EMP bursts, Rift portals, and weapon discharges.
  * Irregular non-cubic angular shard meshes for glass, masonry chips, and destroyed Harvest machine plates.
  * Dynamic transient lights (`PointLight`) for muzzle flashes, explosions, sparks, Nitro/Overdrive jets, and Veil impacts.

### 5.3 Mission Flow & Marker Rules
* **Deterministic Progression:** **Nothing appears at random.** All encounters, hazards, waves, cutscenes, and transmissions trigger strictly from authored mission/event definitions.
* **Strict Marker Discipline:** World markers, pulsing `PickupZone` circles, vertical beacons, and 3D/minimap route chevrons/arrows exist **only as part of an active mission step** during story gameplay.
* **Clean Non-Mission Modes:** Mission markers, pickup rings, danger circles, and story routes must **never** appear in the Main Menu, cinematics, story slides, or Explore Map (sandbox), except when explicitly toggled via debug galleries (`F4`).

### 5.4 Story & Gameplay Safety Rules
1. **Telegraphed Disasters:** All orbital strikes, falling pods, fissures, and collapses are strictly telegraphed (`4.5 s` Easy / `3.0 s` Normal / `2.0 s` Hard) with warning markers and audio cues before impact.
2. **Checkpoints:** Automatic checkpoints at the start of every mission and mid-mission on Easy/Normal (mission start only on Hard).
3. **Pickup Zones:** Mission rescue and interaction targets always use explicit road/platform `PickupZone` triggers—never raw building meshes.
4. **No Gore / Civilian Safety:** Zero gore; fictional alien machine enemies only; civilians actively dodge vehicles.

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
* **Control Scheme (Driving & On-Foot):**
  - `WASD` / Arrow Keys: Drive (throttle, brake/reverse, steer) in car, or move on foot (`PlayerCharacter`).
  - `Mouse Look`: Free camera look / third- & first-person aiming.
  - `E`: Enter / exit vehicle, or interact with NPCs, vendors, and world triggers.
  - `Q`: Open weapon wheel (switch between Arc Pistol, Rocket Launcher, and car missiles).
  - `Left Mouse`: Fire equipped weapon / vehicle ordnance.
  - `Right Mouse`: Aim / lock-on targeting.
  - `Space`: Handbrake (car drift/hairpins) or Jump (on foot).
  - `C`: Cycle Cameras (Chase Cam, Cockpit View, Hood Cam).
  - `V`: Cycle Drive Mode (`CITY`, `SPORT`, `TURBO`).
  - `Tab`: Toggle full-screen city map overlay.
  - `T` / `Shift` / `Ctrl`: Toggle Auto/Manual transmission and shift gears (`1`–`6`).
  - `R`: Reset vehicle orientation to road (if rolled/stuck).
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

1. **60+ FPS Hard Floor:** Target frame time $\le 16.6\text{ ms}$ at all times (60+ FPS guaranteed during driving, combat, crowd simulation, and disaster waves). **Report measured FPS after every implementation task.**
2. **Procedural Content Only:**
   - 100% procedural textures, heightmaps, skyboxes, character/machine meshes, audio, and atlases.
   - **No external downloads** and **no network access** at runtime or build time.
3. **Shadow Budget (150 m):**
   - Directional sunlight shadows strictly limited to **within 150 m** of the active camera rig; beyond 150 m shadows are culled automatically.
4. **Tile Streaming Preservation:**
   - Maintain the existing $500\text{ m} \times 500\text{ m}$ background tile streaming architecture without hitching during high-speed driving ($> 80\text{ km/h}$).
5. **Small Modules:** Every game subsystem is kept as a small, focused, single-responsibility C++/QML module exposed cleanly to QML.

---

## 11. ARCHITECTURE: Systems & Subsystem Modules

All gameplay, rendering, AI, and story features are organized into the following small, decoupled C++ / QML **SYSTEMS (modules)**:

1. **`VehicleController`** (`src/VehicleController.h`, `.cpp`): 120 Hz vehicle arcade physics, 6-gear drivetrain, drive modes (`CITY`/`SPORT`/`TURBO`), surface traction, steering/pedal state, and car missile mount hooks.
2. **`CameraRig`** (`src/CameraRig.h`, `.cpp`): Chase spring-arm, hood cam, on-foot follow/aim cam, cinematic cutscene camera, impact shake, and obstacle collision pull-in.
3. **`CockpitView`** (`qml/CockpitVisualModel.qml`): Right-hand drive (RHD) 3D interior, rotating steering wheel, animated speedometer/tachometer needles, digital MFD, mirrors, and progressive glass cracks.
4. **`Minimap` and GPS routing** (`src/Minimap.h`, `.cpp`, `qml/Minimap.qml`): Real-time HUD radar and full-map (`Tab`) view with A* GPS routing over the OSM road graph, dynamic roadblock detours, and Hard-mode route hiding.
5. **`ElevationSystem` (flyovers)** (`src/ElevationSystem.h`, `.cpp`): Multi-level road heights, elevated flyover decks, ramps, gap-jump geometry, and vertical collision resolution.
6. **`CrashSystem`** (`src/CrashSystem.h`, `.cpp`): Impulse-based collision solver, directional damage, panel denting, glass cracking, hit-stop, and sparks/smoke/debris FX.
7. **`GameManager`** (`src/GameManager.h`, `.cpp`): Top-level state machine (`Boot`, `MainMenu`, `ExploreMap`, `IntroScreen`, `Cutscene`, `Gameplay`, `DialoguePause`, `MissionSuccess`, `GameOver`, `Victory`) and checkpoint reload coordinator.
8. **`MissionSystem`** (`src/MissionSystem.h`, `.cpp`): Act/mission progression, difficulty-scaled timers, `PickupZone` dwell validation, escort/boss objective tracking, and survivor count tracking for the Epilogue.
9. **`DialogueSystem`** (`src/DialogueSystem.h`, `.cpp`, `qml/DialogueBox.qml`): Priority-queued character radio/banter dialogue (Ramesh, Mira, Prof. Sen, Rohan, Babu-da, Gopal, Control/Inspector Dutta).
10. **`CutsceneSystem`** (`src/CutsceneSystem.h`, `.cpp`): Keyframed in-engine camera tracks and scripted set-piece framing (Prologue rift arrival, derailment, Kael-Vor broadcast & Act 4 ambush, flyover collapse, endings).
11. **`EventScheduler`** (`src/EventScheduler.h`, `.cpp`): Spatial and time-stamped trigger dispatcher coordinating mission beats, ambush spawns, and set-piece transitions.
12. **`DisasterSystem`** (`src/DisasterSystem.h`, `.cpp`): Harvest Armada rifts, falling pods, Anchor spire fracture fields, Veil domes, telegraphed warning decals/audio ($2.0\text{ s} - 4.5\text{ s}$ by difficulty), ground splitting, flyover collapse, and Act 4 fracture chase wave.
13. **`SaveSystem`** (`src/SaveSystem.h`, `.cpp`): Atomic JSON persistence for 3 save slots (difficulty, Act, checkpoint, rescued survivor count, unlocked upgrades/weapons, health).
14. **`RailwayStation` and `TrainSystem`** (`src/RailwayStation.h`, `.cpp`, `src/TrainSystem.h`, `.cpp`): Jadavpur Railway Station platforms/tracks, moving and derailed local train cars, and Act 1 / Act 3 train set-piece states.
15. **`CrowdSystem`** (`src/CrowdSystem.h`, `.cpp`): Dense station platform and campus commuter crowds, panic/stampede steering, and non-violent vehicle dodging behavior.
16. **`VendorSystem`** (`src/VendorSystem.h`, `.cpp`): Interactive campus/shelter stations including Babu-da's tea stall (JU gate) and Gopal's mechanic bay (car repairs, Dhoom-style upgrades, missile reloads at JU shelter).
17. **`PlayerCharacter` (on foot)** (`src/PlayerCharacter.h`, `.cpp`): Third/first-person on-foot locomotion (`WASD`, `Space` jump, mouse aim, `E` enter/exit car and interact) for KPC Medical College, station platform combat, and Anchor 1 assault.
18. **`NpcSystem` and `NpcTasks`** (`src/NpcSystem.h`, `.cpp`, `src/NpcTasks.h`, `.cpp`): Named companion/story AI behaviors (Mira treating injured and following, Rohan carrying the data core, Prof. Sen at the High Tension Lab, rescued civilians boarding/following).
19. **`WeaponSystem`** (`src/WeaponSystem.h`, `.cpp`): Weapon wheel (`Q`), aiming/lock-on (Right Mouse), firing (Left Mouse), **Arc Pistol**, **Rocket Launcher**, and **Roof Missile Pod**.
20. **`EnemySystem`** (`src/EnemySystem.h`, `.cpp`): Harvest Armada machine AI, spawning, weak points, Anchor spires, and procedural soft VFX destruction (zero gore) for **Reaper Drone**, **Skitter**, **Walker**, and **Reaper Walker** boss.
21. **`HUD`** (`qml/HUD.qml`): Unified driving & on-foot overlay showing speedometer/RPM/gear, health, Nitro/EMP/Jump/Overdrive/Shield cooldowns, weapon wheel/ammo, minimap, passenger rescue counter, dialogue box, and telegraphed hazard alerts.
* *(Verification Tooling)* **`LandmarkAudit`** (`src/LandmarkAudit.h`, `.cpp`): Startup coordinate and pickup-zone audit verifying alignment with OSM road kerbs.

---

## 12. Verification & Quality Standards

Before declaring any implementation step complete, the following checklist must be satisfied:
* [ ] **Compilation:** Zero warnings, zero errors with Qt 6 + CMake (`cmake --build`).
* [ ] **Target Frame Rate:** Measured runtime **FPS $\ge 60$** at street level, combat, and elevated views. **Report FPS after each task.**
* [ ] **Shadow Budget:** Shadows strictly within **150 m**.
* [ ] **Procedural & Offline Purity:** Procedural content only; **no downloads**, **no network access**.
* [ ] **VFX Compliance:** No cube debris, no hard-edged particles, no flat unlit effects; only procedural soft sprites, irregular shards, additive glow/bloom, and dynamic lights.
* [ ] **Visual Integrity:** No z-fighting, no inverted/mirrored textures, no clipping into building geometry.
* [ ] **Telegraphing Compliance:** Every disaster/hazard is telegraphed before impact ($2.0\text{ s} - 4.5\text{ s}$ by difficulty).
* [ ] **Strict Surprise Rule & Marker Rules:** Finale hero completely unreferenced until finale mission starts; markers/routes appear only during active mission steps.
* [ ] **No Gore / Fictional Machines Only:** Only Harvest Armada machine enemies breaking into irregular shards, sparks, and soft smoke; zero human enemies, zero gore; pedestrians dodge vehicles.
