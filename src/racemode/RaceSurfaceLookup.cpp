#include "RaceSurfaceLookup.h"
#include "RaceTrackProvider.h"

#include <QPointF>
#include <QRectF>
#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace race {

namespace {

constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;

float distSqPointToSegment(float px, float py, float ax, float ay, float bx, float by) {
    const float dx = bx - ax;
    const float dy = by - ay;
    const float lenSq = dx * dx + dy * dy;
    if (lenSq < 1e-6f) {
        return (px - ax) * (px - ax) + (py - ay) * (py - ay);
    }
    const float t = std::clamp(((px - ax) * dx + (py - ay) * dy) / lenSq, 0.0f, 1.0f);
    const float cx = ax + t * dx;
    const float cy = ay + t * dy;
    return (px - cx) * (px - cx) + (py - cy) * (py - cy);
}

} // namespace

void RaceSurfaceLookup::initialize(const MapLoader *loader, const RaceTrackProvider *trackProvider) {
    m_loader = loader;
    m_trackProvider = trackProvider;
}

SurfaceProps RaceSurfaceLookup::propsFor(RaceSurface s) {
    switch (s) {
    case RaceSurface::Asphalt:
        return {s, 1.00f, 1.00f, 145.0f, 1.00f, 0.000f, "Asphalt"};
    case RaceSurface::Concrete:
        return {s, 0.95f, 0.98f, 170.0f, 1.02f, 0.002f, "Concrete"};
    case RaceSurface::Paving:
        return {s, 0.90f, 0.90f, 210.0f, 1.05f, 0.004f, "Paving"};
    case RaceSurface::Footpath:
        return {s, 0.85f, 0.86f, 260.0f, 1.08f, 0.008f, "Footpath"};
    case RaceSurface::Gravel:
        return {s, 0.65f, 0.60f, 440.0f, 1.25f, 0.015f, "Gravel"};
    case RaceSurface::Dirt:
        return {s, 0.60f, 0.55f, 510.0f, 1.32f, 0.018f, "Dirt"};
    case RaceSurface::Grass:
        return {s, 0.55f, 0.50f, 580.0f, 1.40f, 0.014f, "Grass"};
    case RaceSurface::Sand:
        return {s, 0.45f, 0.40f, 760.0f, 1.55f, 0.022f, "Sand"};
    case RaceSurface::Water:
        return {s, 0.35f, 0.25f, 1450.0f, 3.60f, 0.025f, "Water"};
    }
    return {RaceSurface::Concrete, 0.95f, 0.98f, 170.0f, 1.02f, 0.002f, "Concrete"};
}

RaceSurface RaceSurfaceLookup::surfaceAtPoint(float worldX, float worldZ, float vehicleY) const {
    if (!m_loader) return RaceSurface::Asphalt;

    // 1. Flyovers & elevated decks ALWAYS use their elevated asphalt surface, never ground below
    ElevationSystem::SurfaceInfo elevInfo;
    m_loader->elevationSystem().getSurfaceHeight(worldX, worldZ, vehicleY, &elevInfo);
    if (elevInfo.isBridge || elevInfo.isRamp || vehicleY >= 2.2f) {
        return RaceSurface::Asphalt;
    }

    const MapData &mapData = m_loader->mapData();
    const SpatialGrid &grid = mapData.grid();
    const float mapX = worldX;
    const float mapY = -worldZ;
    const QPointF mapPt(mapX, mapY);

    int minCx = 0, maxCx = 0, minCy = 0, maxCy = 0;
    grid.getCellRange(QRectF(mapX - 18.0, mapY - 18.0, 36.0, 36.0), minCx, maxCx, minCy, maxCy);

    // 2. Check drivable roads & footpaths first
    const auto &edges = mapData.edges();
    float bestRoadDist = 1e9f;
    float bestRoadHalfW = 4.0f;
    bool bestIsPavedLane = false;
    std::unordered_set<int> visitedRoads;

    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            for (int ei : grid.roadCells[cy * grid.cols + cx]) {
                if (!visitedRoads.insert(ei).second) continue;
                if (m_loader->elevationSystem().isElevatedOrRampEdge(ei)) continue;
                const RoadEdge &e = edges[ei];
                if (!e.bounds.adjusted(-16, -16, 16, 16).contains(mapPt)) continue;

                const float halfW = ElevationSystem::roadWidthForEdge(e) * 0.5f;
                for (int k = 0; k + 1 < e.points.size(); ++k) {
                    const float dSq = distSqPointToSegment(
                        mapX, mapY,
                        static_cast<float>(e.points[k].x()), static_cast<float>(e.points[k].y()),
                        static_cast<float>(e.points[k + 1].x()), static_cast<float>(e.points[k + 1].y()));
                    const float d = std::sqrt(dSq);
                    if (d <= halfW + 0.35f) {
                        const QString hw = e.highway.toLower();
                        if (hw == QLatin1String("footway") || hw == QLatin1String("pedestrian") ||
                            hw == QLatin1String("path") || hw == QLatin1String("cycleway")) {
                            return RaceSurface::Footpath;
                        }
                        if (hw == QLatin1String("track")) {
                            return RaceSurface::Dirt;
                        }
                        return RaceSurface::Asphalt;
                    }
                    if (d < bestRoadDist) {
                        bestRoadDist = d;
                        bestRoadHalfW = halfW;
                        bestIsPavedLane = (e.highwayType == HighwayType::Residential ||
                                           e.highwayType == HighwayType::Other);
                    }
                }
            }
        }
    }

    if (bestRoadDist <= bestRoadHalfW + 2.3f) {
        return bestIsPavedLane ? RaceSurface::Paving : RaceSurface::Footpath;
    }

    // 3. Check Water polygons
    const auto &waters = mapData.waterPolys();
    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            for (int wi : grid.waterPolyCells[cy * grid.cols + cx]) {
                const WaterPoly &wp = waters[wi];
                if (wp.rings.isEmpty() || !wp.bounds.contains(mapPt)) continue;
                if (wp.rings[0].containsPoint(mapPt, Qt::OddEvenFill)) {
                    return RaceSurface::Water;
                }
            }
        }
    }

    // 4. Check Parks -> Grass
    const auto &parks = mapData.parks();
    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            for (int pi : grid.parkCells[cy * grid.cols + cx]) {
                const Park &pk = parks[pi];
                if (pk.rings.isEmpty() || !pk.bounds.contains(mapPt)) continue;
                if (pk.rings[0].containsPoint(mapPt, Qt::OddEvenFill)) {
                    return RaceSurface::Grass;
                }
            }
        }
    }

    // 5. Consult baked RaceTrackProvider urban classification if available
    if (m_trackProvider) {
        return m_trackProvider->groundSurfaceAt(worldX, worldZ);
    }

    // 6. Default urban ground classification: concrete/paving near city blocks, gravel/sand on outer banks
    if (bestRoadDist <= bestRoadHalfW + 8.5f) {
        return RaceSurface::Concrete;
    }
    const float distFromCenter = std::hypot(mapX, mapY);
    if (distFromCenter > 3900.0f) {
        return RaceSurface::Dirt;
    }
    return RaceSurface::Gravel;
}

BlendedSurface RaceSurfaceLookup::sampleVehicleSurfaces(float carX, float carY, float carZ, float yawDeg,
                                                        float halfWheelbase, float halfTrack) const {
    const float rad = yawDeg * kDegToRad;
    const float fwdX = std::sin(rad);
    const float fwdZ = -std::cos(rad);
    const float rgtX = std::cos(rad);
    const float rgtZ = std::sin(rad);

    const float wx[4] = {
        carX + fwdX * halfWheelbase - rgtX * halfTrack,
        carX + fwdX * halfWheelbase + rgtX * halfTrack,
        carX - fwdX * halfWheelbase - rgtX * halfTrack,
        carX - fwdX * halfWheelbase + rgtX * halfTrack
    };
    const float wz[4] = {
        carZ + fwdZ * halfWheelbase - rgtZ * halfTrack,
        carZ + fwdZ * halfWheelbase + rgtZ * halfTrack,
        carZ - fwdZ * halfWheelbase - rgtZ * halfTrack,
        carZ - fwdZ * halfWheelbase + rgtZ * halfTrack
    };

    BlendedSurface out;
    out.gripMult = 0.0f;
    out.maxSpeedMult = 0.0f;
    out.rollingResistanceN = 0.0f;
    out.dragMult = 0.0f;
    out.bumpAmp = 0.0f;

    int counts[9] = {};
    int bestCount = -1;
    RaceSurface bestSurf = RaceSurface::Asphalt;

    for (int i = 0; i < 4; ++i) {
        const RaceSurface s = surfaceAtPoint(wx[i], wz[i], carY);
        const SurfaceProps p = propsFor(s);
        out.gripMult += p.gripMult * 0.25f;
        out.maxSpeedMult += p.maxSpeedMult * 0.25f;
        out.rollingResistanceN += p.rollingResistanceN * 0.25f;
        out.dragMult += p.dragMult * 0.25f;
        out.bumpAmp += p.bumpAmp * 0.25f;
        const int idx = static_cast<int>(s);
        counts[idx]++;
        if (counts[idx] > bestCount) {
            bestCount = counts[idx];
            bestSurf = s;
        }
    }

    out.dominant = bestSurf;
    out.dominantName = QString::fromLatin1(propsFor(bestSurf).name);
    return out;
}

} // namespace race
