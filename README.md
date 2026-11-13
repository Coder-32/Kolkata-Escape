# Last Road Out: Kolkata Escape 🚗💨

[![C++17](https://img.shields.io/badge/C%2B%2B-17-blue.svg)](https://en.cppreference.com/w/cpp/17)
[![Qt 6](https://img.shields.io/badge/Qt-6.5%20to%206.12%2B-green.svg)](https://www.qt.io/)
[![Qt Quick 3D](https://img.shields.io/badge/Render-Qt%20Quick%203D-brightgreen.svg)](https://doc.qt.io/qt-6/qtquick3d-index.html)
[![License](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

*A story-driven, real-world disaster survival driving game set in South Kolkata across a 5 km map centered on Jadavpur University.*

Built using **C++17**, **Qt 6 (compatible with Qt 6.5 LTS up through Qt 6.12+)**, and **Qt Quick 3D**, featuring real-world geospatial building and road streaming, custom 120 Hz arcade vehicle physics, a detailed right-hand drive (RHD) cockpit view with working instruments, dynamic traffic, and procedural Bengali streetscapes.

---

## 🌟 Key Features

- **Real Kolkata Map Streaming (5 km × 5 km)**:
  - 116,000+ building footprints, 59,000+ road arcs, railway tracks, water bodies, and parks loaded from OpenStreetMap data.
  - Dynamically streamed in 500 m tiles with frustum culling and LOD rendering.
  - Jadavpur University Campus Gate 3, Central Library, High Tension Lab, KPC Medical College, 8B Bus Terminal, and Jadavpur Railway Station.

- **Arcade Vehicle Physics (120 Hz Fixed Timestep)**:
  - 4 physics substeps per frame on the ground plane.
  - Heading, velocity vectors, angular velocity, lateral grip, drag, braking, and handbrake drift.
  - Speed-sensitive steering limiter preventing high-speed spinouts.
  - 6-speed gearbox with engine RPM simulation, torque curves, and automatic/manual transmission modes.
  - 3 selectable drive modes:
    - `CITY`: Smooth cruising, max 60 km/h.
    - `SPORT`: Responsive handling, max 140 km/h.
    - `TURBO`: Aggressive acceleration, looser grip, max 240 km/h.

- **Fully Realized 3D Cockpit (First-Person View - Press `C`)**:
  - **Right-Hand Drive (India RHD)**: Positioned at $(+0.38\,\text{m}, 1.12\,\text{m}, 0.08\,\text{m})$ looking forward through the windscreen.
  - **Steering Wheel Assembly**: 24-segment tangent cylindrical rim (diameter 0.38 m), 3 satin chrome spokes, hub badge, driver hands at 9 & 3 o'clock, rotating synchronously $\pm 450^\circ$ with steering.
  - **Instrument Cluster**:
    - Speedometer ($0\text{--}240\text{ km/h}$) with 13 radial 3D ticks and illuminated orange-red sweeping needle.
    - Tachometer ($0\text{--}8000\text{ RPM}$) with cyan scale and $6000\text{--}8000\text{ RPM}$ redline.
    - Central digital MFD screen displaying active drive mode, current gear (`D`, `N`, `R`, `1`–`6`), digital speedometer, and vehicle health bar.
  - **Interior Cabin Details**: 4 slatted chrome AC vents, passenger glovebox, center console tunnel with gear shift lever and handbrake, footwell pedals, rearview mirror, and functional side mirrors.
  - **Head Look & Decay**: Right-click mouse drag allows free cockpit look around the cabin with smooth spring-back decay.

- **Crash Realism & Damage System**:
  - Impulse-based collisions with campus walls, trees, lamp posts, and traffic vehicles.
  - Directional camera hit-stop, chassis vibration, and progressive windscreen glass cracking.
  - Anti-glitch depenetration (static resting contacts never drain health).

- **Living Kolkata Atmosphere**:
  - Citywide street lamps with overhead power lines, functioning traffic signals, bus shelters, roadside tea/chai stalls, and street trees.
  - Autonomous dynamic vehicle and pedestrian traffic with collision avoidance.
  - Gate 3 security boom barrier with toggleable opening/closing (`F9`).

---

## 🎮 Controls Reference

| Key | Action | Mode |
|---|---|---|
| **W / Up Arrow** | Throttle / Accelerate | Driving |
| **S / Down Arrow** | Foot Brake / Reverse (when stopped) | Driving |
| **A / Left Arrow** | Steer Left | Driving |
| **D / Right Arrow** | Steer Right | Driving |
| **Space** | Handbrake (Drift) | Driving |
| **C** | Cycle Camera Mode (Chase → Cockpit RHD → Hood) | Driving |
| **V** | Cycle Drive Mode (`CITY` → `SPORT` → `TURBO`) | Driving |
| **T** | Toggle Transmission (Automatic `D` / Manual `1-6`) | Driving |
| **Shift** | Shift Up (Manual Transmission) | Driving |
| **Ctrl** | Shift Down (Manual Transmission) | Driving |
| **H** | Sound Car Horn | Driving |
| **B** | Look Behind (Chase Camera) | Driving |
| **R** | Reset Car to Road (JU Gate 3) | Driving |
| **F2** | Toggle Mode (Driving Car ↔ Free-Fly Camera) | All |
| **F6** | Run Diagnostic Collision Impulse Test | All |
| **F7** | Toggle Input & Telemetry Debug HUD | All |
| **F8** | Toggle 3D Collision Hull Geometry Overlay | All |
| **F9** | Toggle JU Gate 3 Boom Barrier (Open / Close) | All |
| **F10** | Run Heading Sanity & Steering Geometry Test | All |
| **F11** | Toggle Camera & Cockpit Diagnosis Report | All |
| **F12** | Toggle 3D Car Viewer Studio (1–6 Turntable Inspection) | All |

---

## 📋 System Requirements

- **Operating System**: Windows 10/11 (64-bit), Linux (64-bit), or macOS 12+
- **Compiler**: C++17 compatible:
  - GCC / MinGW 11.2 or higher
  - MSVC 2019 / 2022 (v142 / v143)
  - Clang 13 or higher
- **Build System**: CMake 3.21 or higher
- **Framework**: **Qt 6.5 up through Qt 6.12+** (tested across Qt 6.8 LTS, Qt 6.11, and Qt 6.12)
  - Required Qt Modules:
    - `Qt6::Quick`
    - `Qt6::Quick3D`
    - `Qt6::Widgets`
    - `Qt6::Qml`

---

## 🚀 Building & Running

### Option 1: Using Qt Creator (Recommended)

1. Launch **Qt Creator**.
2. Click **File** → **Open File or Project...**
3. Select the `CMakeLists.txt` file in the root of this repository.
4. Select your preferred Qt 6 Kit (Qt 6.5 up through Qt 6.12+).
5. Click **Configure Project**.
6. Press `Ctrl + R` (or click the green **Run** triangle) to build and start the game!

---

### Option 2: Command Line (Windows - MinGW)

Ensure your Qt and MinGW compiler `bin` directories are present in your `PATH`:

```powershell
# Example path adjustment (adjust to your Qt install location):
$env:PATH = "C:\Qt\6.11.1\mingw_64\bin;C:\Qt\Tools\mingw1310_64\bin;" + $env:PATH

# Configure project with CMake
cmake -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release

# Build executable
cmake --build build -j 8

# Run the game
.\build\KolkataEscape.exe
```

---

### Option 3: Command Line (Windows - MSVC)

Open the **x64 Native Tools Command Prompt for VS 2022**:

```cmd
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j
.\build\Release\KolkataEscape.exe
```

---

### Option 4: Command Line (Linux / Ubuntu)

Install dependencies:
```bash
sudo apt update
sudo apt install build-essential cmake qt6-base-dev qt6-quick3d-dev qt6-declarative-dev libgl1-mesa-dev
```

Build and run:
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j $(nproc)
./build/KolkataEscape
```

---

## 📁 Repository Structure

```text
Kolkata_Escape/
├── CMakeLists.txt              # CMake build configuration
├── README.md                   # This project guide
├── .gitignore                  # Git ignore rules for build, caches, & binaries
├── cache/
│   ├── .gitkeep
│   └── textures/
│       ├── .gitkeep            # Procedural PBR textures generated automatically on first run
│       └── partB/
│           └── .gitkeep
├── data/
│   ├── .gitkeep
│   ├── kolkata.json            # 5 km real-world OpenStreetMap parsed city dataset (31.8 MB)
│   └── landmarks_manual.json   # Hand-calibrated landmark positions & replacements
├── docs/
│   ├── .gitkeep
│   └── GAME_DESIGN.md          # Full game design document & story act specs
├── qml/
│   ├── Scene.qml               # Main Qt Quick 3D scene, HUD overlay, and camera rigs
│   ├── CarVisualModel.qml      # Hatchback 3D model, wheels, lighting, & exterior parts
│   ├── CockpitVisualModel.qml  # Complete RHD interior, steering wheel, and cluster dials
│   ├── ground.frag             # Multi-layer terrain shader (roads, earth, dust)
│   ├── facade.frag             # Procedural building facade atlas shader
│   └── shopfront.frag          # Ground-floor Indian shopfront signboard shader
├── src/
│   ├── main.cpp                # Application entry point and QML engine initialization
│   ├── VehicleController.h/.cpp# 120 Hz vehicle physics, gearbox, and camera systems
│   ├── MapLoader.h/.cpp        # Geo-spatial OSM parser and tile spatial index
│   ├── TileBuilder.h/.cpp      # Asynchronous 500m tile mesh generator
│   ├── TextureGenerator.h/.cpp # Procedural 1024x1024 PBR texture generator
│   ├── FacadeAtlas.h/.cpp      # 16-variant building facade and shopfront atlas builder
│   ├── LandmarkBuilder.h/.cpp  # Hero landmark building geometry
│   ├── CampusBuilder.h/.cpp    # Jadavpur University campus grounds and structures
│   ├── StreetFurniture.h/.cpp  # Lamp posts, wires, traffic signals, stalls, and bus stops
│   ├── TrafficSystem.h/.cpp    # Autonomous city traffic simulation
│   └── CollisionDebugGeometry  # Real-time collision mesh debug visualizer
├── third_party/
│   └── earcut.hpp              # Fast polygon triangulation header
└── tools/
    ├── fetch_osm.py            # Optional Python pipeline to re-fetch OSM data
    └── requirements.txt        # Python dependencies for OSM data refresh tool
```

---

## 🛠️ Notes for Developers

- **Automatic Asset Generation**: On the very first run, `TextureGenerator` and `FacadeAtlas` procedurally generate all required 1024×1024 PBR normal, roughness, and albedo maps directly into `cache/textures/`. Subsequent launches load instantly from disk cache.
- **Map Data**: The preprocessed `data/kolkata.json` file is committed to the repository so you do **not** need Python, GDAL, or OSMnx installed to build and play the game immediately.

---

## 📄 License

This project is licensed under the MIT License - see the [LICENSE](LICENSE) file for details.

#   K o l k a t a - E s c a p e  
 