# Last Road Out: Kolkata Escape

[![C++17](https://img.shields.io/badge/C%2B%2B-17-blue.svg)](https://en.cppreference.com/w/cpp/17)
[![Qt 6](https://img.shields.io/badge/Qt-6.5%20to%206.12%2B-green.svg)](https://www.qt.io/)
[![Qt Quick 3D](https://img.shields.io/badge/Render-Qt%20Quick%203D-brightgreen.svg)](https://doc.qt.io/qt-6/qtquick3d-index.html)

*A story-driven, real-world alien-invasion survival driving game set in South Kolkata across a 5 km x 5 km OpenStreetMap city centered on Jadavpur University.*

Built using **C++17**, **Qt 6 (6.5 LTS through 6.12+)**, and **Qt Quick 3D** with zero external asset downloads required — all 3D geometry, PBR textures, VFX particles, and city props are generated procedurally from `data/kolkata.json`.

---

## Key Features

- **Real Kolkata Map Streaming (5 km x 5 km)**:
  - 116,000+ building footprints, 59,000+ road edges, railway corridors, flyovers, water bodies, and parks loaded from OpenStreetMap (`data/kolkata.json`).
  - Streamed in 500 m tiles with frustum culling, LOD, and an elevation/parapet system for flyovers and bridges.
  - Key landmarks: Jadavpur University Gate 3 & Campus, Jadavpur 8B Bus Terminal, Jadavpur Railway Station, KPC Medical College & Hospital, INOX South City, South City International School, and Bijoygarh State General Hospital.

- **Story Mode & Explore Map Sandbox**:
  - **Story Mode**: Begins with a 7-slide illustrated intro cinematic (`assets/story_intro/`), followed by **Act 0: The Arrival** (walk to the car at JU Gate 3, evacuate across the collapsing campus, reach the shelter), **Act 1+** missions, progressive city damage (`DamageStateSystem`), and a continuous **Invasion Director** (sky Mothership/Carriers/Fighters, mid-layer beam strikes & dropships, near-layer telegraphed hazards).
  - **Explore Map (Sandbox)**: Clean, peaceful free-roam & driving sandbox across Kolkata with zero invasion hazards, no Veil barrier, undamaged roads/buildings, and live EMU trains + city traffic.

- **Jadavpur Railway Station & Broad-Gauge Rail**:
  - Indian broad-gauge (`1.676 m`) track corridor with ballast, sleepers, catenary masts, signal posts, automated level crossings with boom barriers, platforms (`Platform 1 / প্ল্যাটফর্ম ১`), footbridge, forecourt stands, roadside shops, and scheduled EMU local trains.

- **Procedural VFX & Alien Fleet**:
  - Soft-particle flipbooks, depth-faded smoke/fire, irregular shard debris, branching lightning, swirling portals, Mothership/Carrier/Dropship/Fighter models with ground shadows, and the shimmering hexagonal **Veil** perimeter dome.

- **Arcade Vehicle Physics (120 Hz Fixed Timestep) & RHD Cockpit**:
  - 4 physics substeps per frame, speed-sensitive steering, 6-speed gearbox (Auto/Manual), `CITY` / `SPORT` / `TURBO` drive modes, impulse crash damage, and a detailed Right-Hand Drive (RHD) 3D cockpit with working speedometer, tachometer, MFD, and head-look.

---

## Controls Reference

| Key | Action | Mode |
|---|---|---|
| **W / Up Arrow** | Throttle / Accelerate | Driving / On Foot |
| **S / Down Arrow** | Brake / Reverse | Driving / On Foot |
| **A / D (Left / Right)** | Steer Left / Right | Driving / On Foot |
| **Space** | Handbrake (Drift) | Driving |
| **C** | Cycle Camera (Chase / Cockpit RHD / Hood) | Driving |
| **V** | Cycle Drive Mode (`CITY` / `SPORT` / `TURBO`) | Driving |
| **T** | Toggle Transmission (Auto / Manual) | Driving |
| **Shift / Ctrl** | Shift Up / Down (Manual) | Driving |
| **H / B / R** | Horn / Look Behind / Reset Car | Driving |
| **M / Tab / X** | Toggle Minimap North-Up / Full Map / Cancel Route | All |
| **Enter** | Advance / Skip Dialogue & Cutscenes | Story Mode |
| **Esc** | Pause Menu | Playing |
| **F2** | Toggle Driving / Free-Fly Camera | Explore Map |
| **F7 / F8 / F9** | Telemetry HUD / Collision Overlay / Toggle JU Gate 3 | Debug |
| **F12** | 3D Car Viewer Studio | Debug |
| **F14 / Shift+F14** | Station View / Cycle Train Camera | Debug |
| **F19 / F22** | VFX & Fleet Test / Invasion Director Controls | Debug |

---

## System Requirements

- **OS**: Windows 10/11 (64-bit), Linux (64-bit), or macOS 12+
- **Compiler**: C++17 (MinGW GCC 11.2+, MSVC 2019/2022, or Clang 13+)
- **Build System**: CMake 3.21+
- **Framework**: Qt 6.5 through Qt 6.12+ (`Qt6::Quick`, `Qt6::Quick3D`, `Qt6::Widgets`, `Qt6::Qml`)

---

## Building & Running

### Option 1: Qt Creator (Recommended)
1. Open **Qt Creator** -> **File** -> **Open File or Project...** -> select `CMakeLists.txt`.
2. Choose a **Qt 6** kit (6.5 – 6.12+).
3. Click **Configure Project**, then press `Ctrl + R` to build and run.

### Option 2: Command Line (Windows - MinGW)
Run from the repository root, with your Qt and MinGW `bin` folders on `PATH`:

```powershell
$env:PATH = "C:\Qt\6.11.1\mingw_64\bin;C:\Qt\Tools\mingw1310_64\bin;" + $env:PATH

cmake -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
.\build\KolkataEscape.exe
```

### Option 3: Command Line (Windows - MSVC)
From an **x64 Native Tools Command Prompt for VS 2022** (with Qt `bin` on `PATH`):

```cmd
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
.\build\Release\KolkataEscape.exe
```

### Option 4: Command Line (Linux / Ubuntu)
```bash
sudo apt update
sudo apt install build-essential cmake qt6-base-dev qt6-quick3d-dev qt6-declarative-dev libgl1-mesa-dev

cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j $(nproc)
./build/KolkataEscape
```

---

## Automated Verification Suite

You can run the built-in automated test suite from the repository root:

```powershell
.\build\KolkataEscape.exe --test-framework
```

---

## Repository Structure

```text
Kolkata_Escape/
├── CMakeLists.txt              # CMake build configuration
├── README.md                   # Project guide
├── .gitignore                  # Ignores build/, cache/, saves/, captures
├── assets/                     # Story intro key art slides & timeline
├── cache/                      # Auto-generated PBR textures on first launch
├── data/                       # OpenStreetMap city data (kolkata.json) & JSON configs
├── docs/                       # Game design & mission map documentation
├── qml/                        # Qt Quick 3D scene, HUD, menus, & GLSL shaders
├── saves/                      # Runtime save slots & settings (gitignored)
├── src/                        # C++17 simulation, rendering, AI, VFX, & story systems
├── third_party/                # earcut.hpp polygon triangulation
└── tools/                      # Optional Python OSM fetch utilities
```

---

## Developer Notes

- **First-Run Texture Cache**: On first launch, `TextureGenerator` and `FacadeAtlas` procedurally generate 1024x1024 PBR maps into `cache/textures/`. Subsequent launches load from disk.
- **No Network Required**: `data/kolkata.json` and all mission/story JSON files are included in the repository.
- **Run from Repo Root**: Run the executable from the repository root directory so relative paths such as `assets/` and `saves/` resolve cleanly.
