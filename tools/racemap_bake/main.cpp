#include "ElevationSystem.h"
#include "MapData.h"
#include "RaceBakeFormat.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPolygonF>
#include <QRectF>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

const QPolygonF &juCampusPolygon() {
    static const QPolygonF kPoly = []() {
        QPolygonF p;
        const std::array<std::pair<double, double>, 50> pts = {{
            {-158.6, 702.2}, {-115.3, 604.0}, {-187.2, 571.3}, {-148.0, 491.3}, {-253.9, 443.8},
            {-249.6, 435.1}, {-191.6, 461.2}, {-169.8, 414.1}, {-226.3, 389.3}, {-218.8, 374.6},
            {-203.3, 345.0}, {-199.1, 337.0}, {-180.0, 345.1}, {-173.4, 329.2}, {-119.3, 350.5},
            { -96.7, 296.7}, {-125.3, 286.2}, {-124.6, 284.0}, {-134.2, 280.4}, {-129.1, 269.1},
            {-144.0, 263.2}, {-148.0, 272.9}, {-166.4, 266.5}, {-120.5, 154.6}, {-101.1, 107.2},
            { -92.9,  87.3}, { -92.0,  53.7}, { -80.3,   3.9}, { -64.9, -77.9}, { -57.7,-103.4},
            { -50.0,-131.4}, {  -8.3,-115.5}, { -12.7,-100.2}, {  41.4, -80.5}, { 109.9, -55.6},
            { 113.3, -54.4}, { 200.2, -24.8}, { 211.5, -22.6}, { 237.5,  50.5}, { 214.1, 125.0},
            { 187.5, 193.0}, { 154.2, 281.5}, { 118.6, 388.2}, {  92.4, 477.5}, {  69.3, 561.1},
            {  46.4, 637.2}, {  28.4, 716.4}, {  17.3, 783.8}, { -94.1, 762.4}, {-132.3, 755.0},
        }};
        p.reserve(52);
        for (const auto &pt : pts) p.append(QPointF(pt.first, pt.second));
        p.append(QPointF(-174.8, 738.7));
        return p;
    }();
    return kPoly;
}

constexpr float kPi = 3.14159265358979323846f;
constexpr float kRadToDeg = 180.0f / kPi;

inline uint32_t hashU32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

inline float rand01(uint32_t &state) {
    state = hashU32(state + 0x9e3779b9u);
    return static_cast<float>(state & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

float distSqPointToSegment(float px, float py, float ax, float ay, float bx, float by) {
    const float dx = bx - ax;
    const float dy = by - ay;
    const float lenSq = dx * dx + dy * dy;
    if (lenSq < 1e-6f) return (px - ax) * (px - ax) + (py - ay) * (py - ay);
    const float t = std::clamp(((px - ax) * dx + (py - ay) * dy) / lenSq, 0.0f, 1.0f);
    const float cx = ax + t * dx;
    const float cy = ay + t * dy;
    return (px - cx) * (px - cx) + (py - cy) * (py - cy);
}

bool nearGateOrClearanceZone(float wx, float wz) {
    // JU Gate 1..4 + Gate 3 finish approach corridor
    const float mapX = wx;
    const float mapY = -wz;
    const float gates[5][2] = {
        {-44.3f, -114.6f},
        {-74.7f,   29.5f},
        {-119.5f, 174.2f},
        {-195.8f, 348.9f},
        {-218.8f, 374.6f}
    };
    for (int i = 0; i < 5; ++i) {
        if (std::hypot(mapX - gates[i][0], mapY - gates[i][1]) < 26.0f) return true;
    }
    return false;
}

} // namespace

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    QElapsedTimer timer;
    timer.start();

    MapData mapData;
    if (!mapData.loadData(nullptr)) {
        qCritical() << "[RaceMapBake] Failed to load data/kolkata.json!";
        return 1;
    }

    ElevationSystem elev;
    elev.initialize(mapData);

    const auto &nodes = mapData.nodes();
    const auto &edges = mapData.edges();
    const auto &buildings = mapData.buildings();
    const auto &waterPolys = mapData.waterPolys();
    const auto &parks = mapData.parks();
    const auto &railways = mapData.railways();
    const SpatialGrid &grid = mapData.grid();

    // 1. Build 10m occupancy mask over [-4500, 4500] for fast conflict checks
    constexpr float kMaskMin = -4500.0f;
    constexpr float kMaskCell = 10.0f;
    constexpr int kMaskDim = 900;
    enum OccFlags : uint8_t {
        OccNone     = 0,
        OccRoad     = 1 << 0,
        OccBuilding = 1 << 1,
        OccWater    = 1 << 2,
        OccPark     = 1 << 3,
        OccRail     = 1 << 4,
        OccCampus   = 1 << 5
    };
    std::vector<uint8_t> occ(kMaskDim * kMaskDim, OccNone);

    auto markCircle = [&](float mx, float my, float rad, uint8_t flag) {
        const int minX = std::clamp(static_cast<int>(std::floor((mx - rad - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        const int maxX = std::clamp(static_cast<int>(std::floor((mx + rad - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        const int minY = std::clamp(static_cast<int>(std::floor((my - rad - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        const int maxY = std::clamp(static_cast<int>(std::floor((my + rad - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        for (int cy = minY; cy <= maxY; ++cy) {
            for (int cx = minX; cx <= maxX; ++cx) {
                occ[cy * kMaskDim + cx] |= flag;
            }
        }
    };

    auto queryOcc = [&](float mx, float my, float rad) -> uint8_t {
        const int minX = std::clamp(static_cast<int>(std::floor((mx - rad - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        const int maxX = std::clamp(static_cast<int>(std::floor((mx + rad - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        const int minY = std::clamp(static_cast<int>(std::floor((my - rad - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        const int maxY = std::clamp(static_cast<int>(std::floor((my + rad - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        uint8_t f = OccNone;
        for (int cy = minY; cy <= maxY; ++cy) {
            for (int cx = minX; cx <= maxX; ++cx) {
                f |= occ[cy * kMaskDim + cx];
            }
        }
        return f;
    };

    // Mark roads
    for (int ei = 0; ei < edges.size(); ++ei) {
        const RoadEdge &e = edges[ei];
        const float halfW = ElevationSystem::roadWidthForEdge(e) * 0.5f + 2.8f;
        for (int k = 0; k + 1 < e.points.size(); ++k) {
            const float ax = static_cast<float>(e.points[k].x());
            const float ay = static_cast<float>(e.points[k].y());
            const float bx = static_cast<float>(e.points[k + 1].x());
            const float by = static_cast<float>(e.points[k + 1].y());
            const float len = std::hypot(bx - ax, by - ay);
            const int steps = std::max(1, static_cast<int>(std::ceil(len / 6.0f)));
            for (int s = 0; s <= steps; ++s) {
                const float t = static_cast<float>(s) / static_cast<float>(steps);
                markCircle(ax + (bx - ax) * t, ay + (by - ay) * t, halfW, OccRoad);
            }
        }
    }

    // Mark buildings
    for (const Building &b : buildings) {
        if (!b.bounds.isValid()) continue;
        const int minX = std::clamp(static_cast<int>(std::floor((b.bounds.left() - 2.5 - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        const int maxX = std::clamp(static_cast<int>(std::floor((b.bounds.right() + 2.5 - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        const int minY = std::clamp(static_cast<int>(std::floor((b.bounds.top() - 2.5 - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        const int maxY = std::clamp(static_cast<int>(std::floor((b.bounds.bottom() + 2.5 - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        for (int cy = minY; cy <= maxY; ++cy) {
            for (int cx = minX; cx <= maxX; ++cx) {
                occ[cy * kMaskDim + cx] |= OccBuilding;
            }
        }
    }

    // Mark water polys, parks, railways, JU campus
    for (const WaterPoly &wp : waterPolys) {
        if (!wp.bounds.isValid()) continue;
        const int minX = std::clamp(static_cast<int>(std::floor((wp.bounds.left() - 3.0 - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        const int maxX = std::clamp(static_cast<int>(std::floor((wp.bounds.right() + 3.0 - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        const int minY = std::clamp(static_cast<int>(std::floor((wp.bounds.top() - 3.0 - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        const int maxY = std::clamp(static_cast<int>(std::floor((wp.bounds.bottom() + 3.0 - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        for (int cy = minY; cy <= maxY; ++cy) {
            for (int cx = minX; cx <= maxX; ++cx) {
                const float mx = kMaskMin + (cx + 0.5f) * kMaskCell;
                const float my = kMaskMin + (cy + 0.5f) * kMaskCell;
                if (!wp.rings.isEmpty() && wp.rings[0].containsPoint(QPointF(mx, my), Qt::OddEvenFill)) {
                    occ[cy * kMaskDim + cx] |= OccWater;
                }
            }
        }
    }
    for (const Park &pk : parks) {
        if (!pk.bounds.isValid()) continue;
        const int minX = std::clamp(static_cast<int>(std::floor((pk.bounds.left() - 2.0 - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        const int maxX = std::clamp(static_cast<int>(std::floor((pk.bounds.right() + 2.0 - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        const int minY = std::clamp(static_cast<int>(std::floor((pk.bounds.top() - 2.0 - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        const int maxY = std::clamp(static_cast<int>(std::floor((pk.bounds.bottom() + 2.0 - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        for (int cy = minY; cy <= maxY; ++cy) {
            for (int cx = minX; cx <= maxX; ++cx) {
                const float mx = kMaskMin + (cx + 0.5f) * kMaskCell;
                const float my = kMaskMin + (cy + 0.5f) * kMaskCell;
                if (!pk.rings.isEmpty() && pk.rings[0].containsPoint(QPointF(mx, my), Qt::OddEvenFill)) {
                    occ[cy * kMaskDim + cx] |= OccPark;
                }
            }
        }
    }
    for (const Railway &rw : railways) {
        for (int k = 0; k + 1 < rw.points.size(); ++k) {
            const float ax = static_cast<float>(rw.points[k].x());
            const float ay = static_cast<float>(rw.points[k].y());
            const float bx = static_cast<float>(rw.points[k + 1].x());
            const float by = static_cast<float>(rw.points[k + 1].y());
            const float len = std::hypot(bx - ax, by - ay);
            const int steps = std::max(1, static_cast<int>(std::ceil(len / 8.0f)));
            for (int s = 0; s <= steps; ++s) {
                const float t = static_cast<float>(s) / static_cast<float>(steps);
                markCircle(ax + (bx - ax) * t, ay + (by - ay) * t, 14.0f, OccRail);
            }
        }
    }
    {
        const QPolygonF &juPoly = juCampusPolygon();
        const QRectF jr = juPoly.boundingRect();
        const int minX = std::clamp(static_cast<int>(std::floor((jr.left() - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        const int maxX = std::clamp(static_cast<int>(std::floor((jr.right() - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        const int minY = std::clamp(static_cast<int>(std::floor((jr.top() - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        const int maxY = std::clamp(static_cast<int>(std::floor((jr.bottom() - kMaskMin) / kMaskCell)), 0, kMaskDim - 1);
        for (int cy = minY; cy <= maxY; ++cy) {
            for (int cx = minX; cx <= maxX; ++cx) {
                const float mx = kMaskMin + (cx + 0.5f) * kMaskCell;
                const float my = kMaskMin + (cy + 0.5f) * kMaskCell;
                if (juPoly.containsPoint(QPointF(mx, my), Qt::OddEvenFill)) {
                    occ[cy * kMaskDim + cx] |= OccCampus;
                }
            }
        }
    }

    // Exact distance check to nearest drivable road edge (prevents placing anything on actual carriageway)
    auto minRoadClearance = [&](float mx, float my) -> float {
        int minCx = 0, maxCx = 0, minCy = 0, maxCy = 0;
        grid.getCellRange(QRectF(mx - 22.0, my - 22.0, 44.0, 44.0), minCx, maxCx, minCy, maxCy);
        float best = 999.0f;
        for (int cy = minCy; cy <= maxCy; ++cy) {
            for (int cx = minCx; cx <= maxCx; ++cx) {
                for (int ei : grid.roadCells[cy * grid.cols + cx]) {
                    const RoadEdge &e = edges[ei];
                    const float halfW = ElevationSystem::roadWidthForEdge(e) * 0.5f;
                    for (int k = 0; k + 1 < e.points.size(); ++k) {
                        const float d = std::sqrt(distSqPointToSegment(
                            mx, my,
                            static_cast<float>(e.points[k].x()), static_cast<float>(e.points[k].y()),
                            static_cast<float>(e.points[k + 1].x()), static_cast<float>(e.points[k + 1].y())));
                        best = std::min(best, d - halfW);
                    }
                }
            }
        }
        return best;
    };

    // Unique undirected neighbour set per node for true topological dead-end detection
    // (kolkata.json stores both forward and reverse directed edges for two-way streets)
    std::unordered_map<qint64, std::vector<qint64>> nodeNbrs;
    std::unordered_map<qint64, QPointF> nodePos;
    nodePos.reserve(nodes.size());
    for (const GraphNode &gn : nodes) nodePos[gn.id] = gn.pos;
    for (const RoadEdge &e : edges) {
        const QString hw = e.highway.toLower();
        if (hw == "footway" || hw == "path" || hw == "steps" || hw == "cycleway") continue;
        auto addNbr = [&](qint64 u, qint64 v) {
            auto &vec = nodeNbrs[u];
            if (std::find(vec.begin(), vec.end(), v) == vec.end()) vec.push_back(v);
        };
        addNbr(e.fromNode, e.toNode);
        addNbr(e.toNode, e.fromNode);
    }

    std::vector<race::BakedInfillBuilding> infills;
    std::vector<race::BakedWallSegment> walls;
    std::vector<race::BakedWallSegment> deadEnds;
    std::vector<race::BakedSkylineBlock> skyline;
    std::vector<race::BakedTree> trees;
    std::vector<race::BakedLamp> lamps;
    std::vector<race::BakedParkedVehicle> parked;

    uint32_t rng = 0x4B4F4C4Bu;

    // 2. Procedural Infill Buildings, Compound Walls, Trees, Lamps & Parked Vehicles along roads
    for (int ei = 0; ei < edges.size(); ++ei) {
        const RoadEdge &e = edges[ei];
        if (elev.isElevatedOrRampEdge(ei)) continue;
        const QString hw = e.highway.toLower();
        if (hw == "footway" || hw == "path" || hw == "steps" || hw == "cycleway" || hw == "pedestrian") continue;
        if (e.points.size() < 2) continue;

        const float roadW = ElevationSystem::roadWidthForEdge(e);
        const float halfW = roadW * 0.5f;
        const bool isMajor = (e.highwayType == HighwayType::MotorwayTrunk ||
                              e.highwayType == HighwayType::Primary ||
                              e.highwayType == HighwayType::Secondary);
        const bool isResidential = (e.highwayType == HighwayType::Residential ||
                                    e.highwayType == HighwayType::Tertiary);

        float accum = 0.0f;
        for (int k = 0; k + 1 < e.points.size(); ++k) {
            const float ax = static_cast<float>(e.points[k].x());
            const float ay = static_cast<float>(e.points[k].y());
            const float bx = static_cast<float>(e.points[k + 1].x());
            const float by = static_cast<float>(e.points[k + 1].y());
            const float segL = std::hypot(bx - ax, by - ay);
            if (segL < 6.0f) { accum += segL; continue; }

            const float tx = (bx - ax) / segL;
            const float ty = (by - ay) / segL;
            const float nx = -ty;
            const float ny =  tx;
            const float roadYawRad = std::atan2(tx, ty);
            const float roadYawDeg = roadYawRad * kRadToDeg;

            // Sample along road every 18 m
            for (float s = 9.0f; s < segL - 6.0f; s += 18.0f) {
                const float mx = ax + tx * s;
                const float my = ay + ty * s;
                if (std::abs(mx) > 4300.0f || std::abs(my) > 4300.0f) continue;
                const float wx = mx;
                const float wz = -my;
                if (nearGateOrClearanceZone(wx, wz)) continue;

                // Both left (-1) and right (+1) road sides
                for (int side = -1; side <= 1; side += 2) {
                    const float sideF = static_cast<float>(side);

                    // A) Avenue / Roadside Trees
                    if (rand01(rng) < (isMajor ? 0.52f : 0.34f)) {
                        const float trX = mx + nx * sideF * (halfW + 1.85f);
                        const float trY = my + ny * sideF * (halfW + 1.85f);
                        const uint8_t f = queryOcc(trX, trY, 1.5f);
                        if (!(f & (OccBuilding | OccWater | OccRail)) && minRoadClearance(trX, trY) > 1.25f) {
                            trees.push_back({trX, -trY, 0.85f + rand01(rng) * 0.45f});
                        }
                    }

                    // B) Street Lamps (every ~36 m on major/tertiary/residential)
                    if (static_cast<int>((accum + s) / 18.0f) % 2 == (side > 0 ? 0 : 1)) {
                        const float lpX = mx + nx * sideF * (halfW + 1.15f);
                        const float lpY = my + ny * sideF * (halfW + 1.15f);
                        const uint8_t f = queryOcc(lpX, lpY, 1.0f);
                        if (!(f & (OccBuilding | OccWater | OccRail)) && minRoadClearance(lpX, lpY) > 0.75f) {
                            const float faceYaw = std::atan2(-nx * sideF, ny * sideF) * kRadToDeg;
                            lamps.push_back({lpX, -lpY, faceYaw});
                        }
                    }

                    // C) Parked Roadside Vehicles on wider streets (away from corners)
                    if (roadW >= 7.5f && s > 16.0f && s < segL - 16.0f && rand01(rng) < 0.16f) {
                        const float pkX = mx + nx * sideF * (halfW - 1.05f);
                        const float pkY = my + ny * sideF * (halfW - 1.05f);
                        const uint8_t f = queryOcc(pkX, pkY, 1.5f);
                        if (!(f & (OccBuilding | OccWater | OccRail | OccCampus))) {
                            const float rKind = rand01(rng);
                            const uint8_t knd = (rKind < 0.38f) ? 0 : ((rKind < 0.65f) ? 1 : ((rKind < 0.85f) ? 2 : 3));
                            parked.push_back({pkX, -pkY, roadYawDeg + (side > 0 ? 0.0f : 180.0f), knd});
                        }
                    }

                    // D) Procedural Infill Residential / Shop Buildings & Compound Walls
                    if (isResidential || isMajor) {
                        const float bCenterDist = halfW + 10.5f;
                        const float bxC = mx + nx * sideF * bCenterDist;
                        const float byC = my + ny * sideF * bCenterDist;
                        const uint8_t f = queryOcc(bxC, byC, 6.5f);
                        if (!(f & (OccBuilding | OccWater | OccRail | OccCampus | OccPark)) &&
                            minRoadClearance(bxC, byC) > 6.8f) {
                            const float hwB = 3.6f + rand01(rng) * 2.2f;
                            const float hdB = 3.2f + rand01(rng) * 1.7f;

                            // Verify ALL 4 rotated corners of the building clear EVERY road & footpath (>= 2.6 m)
                            const float cYaw = std::cos(roadYawRad);
                            const float sYaw = std::sin(roadYawRad);
                            bool cornersClear = true;
                            for (int ci = 0; ci < 4; ++ci) {
                                const float lx = (ci & 1) ? hwB : -hwB;
                                const float ly = (ci & 2) ? hdB : -hdB;
                                const float cxP = bxC + cYaw * lx - sYaw * ly;
                                const float cyP = byC + sYaw * lx + cYaw * ly;
                                if (minRoadClearance(cxP, cyP) < 2.6f ||
                                    (queryOcc(cxP, cyP, 1.0f) & (OccWater | OccRail | OccCampus))) {
                                    cornersClear = false;
                                    break;
                                }
                            }
                            if (!cornersClear) continue;

                            const uint8_t sty = isMajor ? ((rand01(rng) < 0.55f) ? 2 : 1)
                                                        : ((rand01(rng) < 0.25f) ? 2 : 0);
                            const float htB = (sty == 1) ? (9.5f + rand01(rng) * 5.0f)
                                                         : (4.2f + rand01(rng) * 4.2f);
                            const uint8_t colIdx = static_cast<uint8_t>(hashU32(rng) % 6u);
                            infills.push_back({bxC, -byC, hwB, hdB, htB, -roadYawRad, sty, colIdx, {0, 0}});
                            markCircle(bxC, byC, std::max(hwB, hdB) + 1.8f, OccBuilding);

                            // Compound boundary wall fronting the plot (leaving a 3m gate gap occasionally)
                            if (rand01(rng) < 0.72f) {
                                const float wallDist = halfW + 3.8f;
                                const float wx0 = mx + nx * sideF * wallDist - tx * 6.0f;
                                const float wy0 = my + ny * sideF * wallDist - ty * 6.0f;
                                const float wx1 = mx + nx * sideF * wallDist + tx * 6.0f;
                                const float wy1 = my + ny * sideF * wallDist + ty * 6.0f;
                                bool wallClear = true;
                                for (int wi = 0; wi <= 4; ++wi) {
                                    const float wt = static_cast<float>(wi) * 0.25f;
                                    if (minRoadClearance(wx0 + (wx1 - wx0) * wt, wy0 + (wy1 - wy0) * wt) < 2.5f) {
                                        wallClear = false;
                                        break;
                                    }
                                }
                                if (wallClear) {
                                    const uint8_t wKind = (rand01(rng) < 0.25f) ? 1 : 0;
                                    walls.push_back({wx0, -wy0, wx1, -wy1, 1.75f, wKind, {0, 0, 0}});
                                }
                            }
                        }
                    }
                }
            }
            accum += segL;
        }
    }

    // 3. Dead-End Barriers for degree-1 terminal road nodes inside playable city
    std::unordered_set<qint64> cappedDeadNodes;
    for (int ei = 0; ei < edges.size(); ++ei) {
        const RoadEdge &e = edges[ei];
        if (elev.isElevatedOrRampEdge(ei) || e.points.size() < 2) continue;
        const QString hw = e.highway.toLower();
        if (hw == "footway" || hw == "path" || hw == "steps" || hw == "cycleway") continue;

        auto checkEndpoint = [&](qint64 nid, QPointF tip, QPointF prev) {
            if (!cappedDeadNodes.insert(nid).second) return;
            auto it = nodeNbrs.find(nid);
            if (it == nodeNbrs.end() || it->second.size() != 1) return;
            const float mx = static_cast<float>(tip.x());
            const float my = static_cast<float>(tip.y());
            if (std::abs(mx) > 4100.0f || std::abs(my) > 4100.0f) return;
            if (nearGateOrClearanceZone(mx, -my)) return;

            // Ensure no unrelated non-incident road runs right past this tip (T-junction gap)
            int minCx = 0, maxCx = 0, minCy = 0, maxCy = 0;
            grid.getCellRange(QRectF(mx - 16, my - 16, 32, 32), minCx, maxCx, minCy, maxCy);
            for (int cy = minCy; cy <= maxCy; ++cy) {
                for (int cx = minCx; cx <= maxCx; ++cx) {
                    for (int oei : grid.roadCells[cy * grid.cols + cx]) {
                        const RoadEdge &oe = edges[oei];
                        if (oe.fromNode == nid || oe.toNode == nid) continue;
                        for (int k = 0; k + 1 < oe.points.size(); ++k) {
                            if (distSqPointToSegment(mx, my,
                                                     static_cast<float>(oe.points[k].x()), static_cast<float>(oe.points[k].y()),
                                                     static_cast<float>(oe.points[k + 1].x()), static_cast<float>(oe.points[k + 1].y())) < 196.0f) {
                                return; // Connects visually near another road
                            }
                        }
                    }
                }
            }

            const float dx = mx - static_cast<float>(prev.x());
            const float dy = my - static_cast<float>(prev.y());
            const float l = std::hypot(dx, dy);
            if (l < 0.5f) return;
            const float nx = -dy / l;
            const float ny =  dx / l;
            const float halfW = ElevationSystem::roadWidthForEdge(e) * 0.52f;
            deadEnds.push_back({mx - nx * halfW, -(my - ny * halfW),
                                mx + nx * halfW, -(my + ny * halfW), 1.4f, 2, {0, 0, 0}});
        };

        checkEndpoint(e.fromNode, e.points.front(), e.points[1]);
        checkEndpoint(e.toNode, e.points.back(), e.points[e.points.size() - 2]);
    }

    // 4. Outer Horizon Skyline Ring (R = 4550 m .. 5350 m)
    for (int a = 0; a < 180; ++a) {
        const float ang = (static_cast<float>(a) / 180.0f) * 2.0f * kPi;
        for (int ring = 0; ring < 2; ++ring) {
            const float r = (ring == 0) ? 4650.0f : 5050.0f;
            const float bx = std::cos(ang + ring * 0.017f) * r;
            const float bz = std::sin(ang + ring * 0.017f) * r;
            const float h = 16.0f + rand01(rng) * 32.0f;
            const float hw = 24.0f + rand01(rng) * 20.0f;
            const float hd = 18.0f + rand01(rng) * 16.0f;
            skyline.push_back({bx, bz, hw, hd, h, ang, static_cast<uint8_t>(a % 6), {0, 0, 0}});
        }
    }

    // 5. Urban Ground Classification Grid (100m cells over [-4400, 4400] -> 88x88)
    constexpr int kGDim = 88;
    constexpr float kGMin = -4400.0f;
    constexpr float kGCell = 100.0f;
    std::vector<uint8_t> groundGrid(kGDim * kGDim, 1); // Default Concrete (1)
    for (int gy = 0; gy < kGDim; ++gy) {
        for (int gx = 0; gx < kGDim; ++gx) {
            const float mx = kGMin + (gx + 0.5f) * kGCell;
            const float my = kGMin + (gy + 0.5f) * kGCell;
            const uint8_t f = queryOcc(mx, -my, 35.0f);
            if (f & OccPark) groundGrid[gy * kGDim + gx] = 6;       // Grass
            else if (f & (OccBuilding | OccRoad)) groundGrid[gy * kGDim + gx] = 1; // Concrete
            else if (std::hypot(mx, my) > 3800.0f) groundGrid[gy * kGDim + gx] = 4; // Dirt outskirts
            else groundGrid[gy * kGDim + gx] = 2; // Urban Paving
        }
    }

    // 6. Write binary output to data/race/kolkata_race_v2.bin
    QString outDir = QDir(QString::fromUtf8(KOLKATA_DATA_DIR)).filePath(QStringLiteral("race"));
    if (outDir.isEmpty()) outDir = QDir::current().filePath(QStringLiteral("data/race"));
    QDir().mkpath(outDir);

    const QString binPath = QDir(outDir).filePath(QStringLiteral("kolkata_race_v2.bin"));
    QFile outFile(binPath);
    if (!outFile.open(QIODevice::WriteOnly)) {
        qCritical() << "[RaceMapBake] Cannot open output file:" << binPath;
        return 1;
    }

    race::BakedFileHeader hdr;
    hdr.infillCount = static_cast<uint32_t>(infills.size());
    hdr.wallCount = static_cast<uint32_t>(walls.size());
    hdr.deadEndCount = static_cast<uint32_t>(deadEnds.size());
    hdr.skylineCount = static_cast<uint32_t>(skyline.size());
    hdr.treeCount = static_cast<uint32_t>(trees.size());
    hdr.lampCount = static_cast<uint32_t>(lamps.size());
    hdr.parkedCount = static_cast<uint32_t>(parked.size());
    hdr.groundGridDim = kGDim;
    hdr.groundGridMin = kGMin;
    hdr.groundGridCell = kGCell;

    outFile.write(reinterpret_cast<const char *>(&hdr), sizeof(hdr));
    if (!infills.empty()) outFile.write(reinterpret_cast<const char *>(infills.data()), infills.size() * sizeof(race::BakedInfillBuilding));
    if (!walls.empty()) outFile.write(reinterpret_cast<const char *>(walls.data()), walls.size() * sizeof(race::BakedWallSegment));
    if (!deadEnds.empty()) outFile.write(reinterpret_cast<const char *>(deadEnds.data()), deadEnds.size() * sizeof(race::BakedWallSegment));
    if (!skyline.empty()) outFile.write(reinterpret_cast<const char *>(skyline.data()), skyline.size() * sizeof(race::BakedSkylineBlock));
    if (!trees.empty()) outFile.write(reinterpret_cast<const char *>(trees.data()), trees.size() * sizeof(race::BakedTree));
    if (!lamps.empty()) outFile.write(reinterpret_cast<const char *>(lamps.data()), lamps.size() * sizeof(race::BakedLamp));
    if (!parked.empty()) outFile.write(reinterpret_cast<const char *>(parked.data()), parked.size() * sizeof(race::BakedParkedVehicle));
    outFile.write(reinterpret_cast<const char *>(groundGrid.data()), groundGrid.size());
    outFile.close();

    QJsonObject stats;
    stats["infillBuildings"] = static_cast<qint64>(infills.size());
    stats["compoundWalls"] = static_cast<qint64>(walls.size());
    stats["deadEndBarriers"] = static_cast<qint64>(deadEnds.size());
    stats["skylineBlocks"] = static_cast<qint64>(skyline.size());
    stats["avenueTrees"] = static_cast<qint64>(trees.size());
    stats["streetLamps"] = static_cast<qint64>(lamps.size());
    stats["parkedVehicles"] = static_cast<qint64>(parked.size());
    stats["bakeTimeMs"] = timer.elapsed();
    QFile statsFile(QDir(outDir).filePath(QStringLiteral("bake_stats.json")));
    if (statsFile.open(QIODevice::WriteOnly)) {
        statsFile.write(QJsonDocument(stats).toJson(QJsonDocument::Indented));
    }

    qInfo() << "[RaceMapBake] Baked" << binPath << "in" << timer.elapsed() << "ms:"
            << "Infills=" << infills.size()
            << "CompoundWalls=" << walls.size()
            << "DeadEnds=" << deadEnds.size()
            << "Skyline=" << skyline.size()
            << "Trees=" << trees.size()
            << "Lamps=" << lamps.size()
            << "Parked=" << parked.size();
    return 0;
}
