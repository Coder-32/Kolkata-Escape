#pragma once

#include "ElevationSystem.h"
#include "MapLoader.h"

#include <QString>

namespace race {

class RaceTrackProvider;

enum class RaceSurface {
    Asphalt = 0,
    Concrete = 1,
    Paving = 2,
    Gravel = 3,
    Dirt = 4,
    Sand = 5,
    Grass = 6,
    Footpath = 7,
    Water = 8
};

struct SurfaceProps {
    RaceSurface surface = RaceSurface::Concrete;
    float gripMult = 0.95f;
    float maxSpeedMult = 0.98f;
    float rollingResistanceN = 165.0f;
    float dragMult = 1.0f;
    float bumpAmp = 0.0f;
    const char *name = "Concrete";
};

struct BlendedSurface {
    float gripMult = 1.0f;
    float maxSpeedMult = 1.0f;
    float rollingResistanceN = 145.0f;
    float dragMult = 1.0f;
    float bumpAmp = 0.0f;
    RaceSurface dominant = RaceSurface::Asphalt;
    QString dominantName = QStringLiteral("Asphalt");
};

class RaceSurfaceLookup {
public:
    RaceSurfaceLookup() = default;

    void initialize(const MapLoader *loader, const RaceTrackProvider *trackProvider = nullptr);

    static SurfaceProps propsFor(RaceSurface s);

    // Elevation-aware single-wheel surface query at world (x, z) and vehicle Y
    RaceSurface surfaceAtPoint(float worldX, float worldZ, float vehicleY) const;

    // 4-wheel blended surface query for smooth transition between asphalt, footpath, grass, dirt, sand
    BlendedSurface sampleVehicleSurfaces(float carX, float carY, float carZ, float yawDeg,
                                         float halfWheelbase = 1.20f, float halfTrack = 0.85f) const;

private:
    const MapLoader *m_loader = nullptr;
    const RaceTrackProvider *m_trackProvider = nullptr;
};

} // namespace race
