#include "RaceCoinManager.h"
#include "ElevationSystem.h"
#include "GeometryBuilders.h"

#include <QJSEngine>
#include <QRectF>
#include <algorithm>
#include <cmath>
#include <random>
#include <unordered_set>

namespace race {

namespace {

constexpr float kPi = 3.14159265358979323846f;

float sweptPointToSegmentDistSq(float cx, float cz, float ax, float az, float bx, float bz, float &outT) {
    const float dx = bx - ax;
    const float dz = bz - az;
    const float lenSq = dx * dx + dz * dz;
    if (lenSq < 1e-6f) {
        outT = 0.0f;
        return (cx - ax) * (cx - ax) + (cz - az) * (cz - az);
    }
    outT = std::clamp(((cx - ax) * dx + (cz - az) * dz) / lenSq, 0.0f, 1.0f);
    const float px = ax + outT * dx;
    const float pz = az + outT * dz;
    return (cx - px) * (cx - px) + (cz - pz) * (cz - pz);
}

} // namespace

RaceCoinManager::RaceCoinManager(QObject *parent)
    : QObject(parent) {
    buildCoinGeometry();
    m_coinInst = new RaceParticleInstancing();
    QJSEngine::setObjectOwnership(m_coinInst, QJSEngine::CppOwnership);
}

RaceCoinManager::~RaceCoinManager() {
    delete m_coinGeo;
    delete m_coinInst;
}

void RaceCoinManager::buildCoinGeometry() {
    MeshData mesh;
    constexpr int kSegs = 14;
    constexpr float kRadius = 0.58f;
    constexpr float kThick = 0.14f;
    const QVector4D goldCol(1.0f, 0.84f, 0.12f, 1.0f);
    const QVector4D rimCol(0.95f, 0.65f, 0.05f, 1.0f);

    // Front & back discs (coin faces along +/- Z)
    auto addDisc = [&](float zSign) {
        const uint32_t centerIdx = static_cast<uint32_t>(mesh.vertices.size());
        const float z = zSign * (kThick * 0.5f);
        mesh.vertices.push_back({0, 0, z, 0, 0, zSign, 0.5f, 0.5f, goldCol.x(), goldCol.y(), goldCol.z(), 1.0f, 0, 0});
        for (int i = 0; i <= kSegs; ++i) {
            const float ang = (static_cast<float>(i) / kSegs) * 2.0f * kPi;
            mesh.vertices.push_back({std::cos(ang) * kRadius, std::sin(ang) * kRadius, z,
                                     0, 0, zSign, 0.5f, 0.5f, goldCol.x(), goldCol.y(), goldCol.z(), 1.0f, 0, 0});
        }
        for (int i = 0; i < kSegs; ++i) {
            if (zSign > 0) {
                mesh.indices.push_back(centerIdx); mesh.indices.push_back(centerIdx + 1 + i); mesh.indices.push_back(centerIdx + 2 + i);
            } else {
                mesh.indices.push_back(centerIdx); mesh.indices.push_back(centerIdx + 2 + i); mesh.indices.push_back(centerIdx + 1 + i);
            }
        }
    };
    addDisc(1.0f);
    addDisc(-1.0f);

    // Cylinder rim
    const uint32_t rimBase = static_cast<uint32_t>(mesh.vertices.size());
    for (int i = 0; i <= kSegs; ++i) {
        const float ang = (static_cast<float>(i) / kSegs) * 2.0f * kPi;
        const float cx = std::cos(ang);
        const float cy = std::sin(ang);
        mesh.vertices.push_back({cx * kRadius, cy * kRadius,  kThick * 0.5f, cx, cy, 0, 0, 0, rimCol.x(), rimCol.y(), rimCol.z(), 1.0f, 0, 0});
        mesh.vertices.push_back({cx * kRadius, cy * kRadius, -kThick * 0.5f, cx, cy, 0, 0, 0, rimCol.x(), rimCol.y(), rimCol.z(), 1.0f, 0, 0});
    }
    for (int i = 0; i < kSegs; ++i) {
        const uint32_t a = rimBase + i * 2;
        mesh.indices.push_back(a); mesh.indices.push_back(a + 1); mesh.indices.push_back(a + 2);
        mesh.indices.push_back(a + 1); mesh.indices.push_back(a + 3); mesh.indices.push_back(a + 2);
    }

    mesh.boundsMin = QVector3D(-8000, -50, -8000);
    mesh.boundsMax = QVector3D(8000, 100, 8000);

    m_coinGeo = new TileGeometry();
    QJSEngine::setObjectOwnership(m_coinGeo, QJSEngine::CppOwnership);
    m_coinGeo->setMeshData(mesh);
}

void RaceCoinManager::clearAll() {
    m_coins.clear();
    m_remaining = 0;
    if (m_coinInst) m_coinInst->setEntries({});
    emit coinsChanged();
}

void RaceCoinManager::generateForRoute(const std::vector<QPointF> &routePoly,
                                       const MapLoader *loader,
                                       const RaceCollisionSystem &collision,
                                       uint32_t seed) {
    m_coins.clear();
    m_animClock = 0.0f;

    if (!loader || routePoly.size() < 2) {
        m_remaining = 0;
        uploadInstances();
        emit coinsChanged();
        return;
    }

    std::mt19937 rng(seed);
    const ElevationSystem &elev = loader->elevationSystem();

    auto tryAddCoin = [&](float wx, float wz, float phaseOffset) {
        // Never place inside buildings, water, compound walls, trees, or parked vehicles
        if (!collision.isPositionSafeForSpawn(wx, wz, 1.05f)) return;
        for (const auto &c : m_coins) {
            if (std::hypot(c.x - wx, c.z - wz) < 7.0f) return;
        }
        const float gy = elev.getSurfaceHeight(wx, wz, 6.5f);
        RaceCoin coin;
        coin.x = wx;
        coin.y = gy + 0.72f;
        coin.z = wz;
        coin.phase = phaseOffset;
        coin.collected = false;
        m_coins.push_back(coin);
    };

    // 1. Place deterministic lines & curve arcs along the main race route (clusters of 4-5 coins every ~75m)
    float totalRouteLen = 0.0f;
    for (size_t i = 0; i + 1 < routePoly.size(); ++i) {
        totalRouteLen += static_cast<float>(std::hypot(routePoly[i + 1].x() - routePoly[i].x(),
                                                       routePoly[i + 1].y() - routePoly[i].y()));
    }

    const int targetMainCoins = std::clamp(static_cast<int>(totalRouteLen / 22.0f), 45, 175);
    const float clusterSpacing = std::max(45.0f, totalRouteLen / std::max(1, targetMainCoins / 4));

    float nextClusterS = 35.0f;
    float accum = 0.0f;
    std::uniform_real_distribution<float> laneDist(-1.45f, 1.45f);

    for (size_t i = 0; i + 1 < routePoly.size() && static_cast<int>(m_coins.size()) < 220; ++i) {
        const QPointF &a = routePoly[i];
        const QPointF &b = routePoly[i + 1];
        const float segL = static_cast<float>(std::hypot(b.x() - a.x(), b.y() - a.y()));
        if (segL < 1.0f) continue;

        const float tx = static_cast<float>((b.x() - a.x()) / segL);
        const float tz = static_cast<float>(-(b.y() - a.y()) / segL);
        const float nx = -tz;
        const float nz =  tx;

        while (nextClusterS <= accum + segL && static_cast<int>(m_coins.size()) < 210) {
            const float laneOffset = laneDist(rng);
            for (int c = 0; c < 4; ++c) {
                const float cs = nextClusterS + c * 10.5f;
                if (cs > accum + segL) break;
                const float t = (cs - accum) / segL;
                const float wx = static_cast<float>(a.x() + (b.x() - a.x()) * t) + nx * laneOffset;
                const float wz = static_cast<float>(-(a.y() + (b.y() - a.y()) * t)) + nz * laneOffset;
                tryAddCoin(wx, wz, static_cast<float>(m_coins.size()) * 0.45f);
            }
            nextClusterS += clusterSpacing;
        }
        accum += segL;
    }

    // 2. Place bonus coins on nearby alternative connected side streets along the corridor (up to ~240 total)
    const MapData &mapData = loader->mapData();
    const auto &edges = mapData.edges();
    const SpatialGrid &grid = mapData.grid();
    std::unordered_set<int> visitedSide;

    for (size_t i = 0; i < routePoly.size() && static_cast<int>(m_coins.size()) < 245; i += 6) {
        const float me = static_cast<float>(routePoly[i].x());
        const float mn = static_cast<float>(routePoly[i].y());
        int minCx = 0, maxCx = 0, minCy = 0, maxCy = 0;
        grid.getCellRange(QRectF(me - 220, mn - 220, 440, 440), minCx, maxCx, minCy, maxCy);
        for (int cy = minCy; cy <= maxCy && static_cast<int>(m_coins.size()) < 245; ++cy) {
            for (int cx = minCx; cx <= maxCx && static_cast<int>(m_coins.size()) < 245; ++cx) {
                for (int ei : grid.roadCells[cy * grid.cols + cx]) {
                    if (!visitedSide.insert(ei).second) continue;
                    const RoadEdge &e = edges[ei];
                    const QString hw = e.highway.toLower();
                    if (hw == "footway" || hw == "path" || hw == "steps" || hw == "cycleway") continue;
                    if (e.points.size() < 2 || e.length < 25.0f) continue;
                    if ((rng() % 5) != 0) continue;

                    const QPointF mid = e.points[e.points.size() / 2];
                    const float wx = static_cast<float>(mid.x());
                    const float wz = static_cast<float>(-mid.y());
                    tryAddCoin(wx, wz, static_cast<float>(m_coins.size()) * 0.6f);
                }
            }
        }
    }

    m_remaining = static_cast<int>(m_coins.size());
    uploadInstances();
    emit coinsChanged();
}

int RaceCoinManager::stepAndCollect(float dt, RaceVehicle &v0, RaceVehicle &v1,
                                    std::vector<RaceFxBurst> &outFx,
                                    bool &outP0Collected, bool &outP1Collected) {
    outP0Collected = false;
    outP1Collected = false;
    m_animClock += dt;
    if (m_coins.empty()) return 0;

    constexpr float kPickupRadiusSq = 2.45f * 2.45f;
    int collectedNow = 0;

    for (RaceCoin &coin : m_coins) {
        if (coin.collected) continue;

        float t0 = 2.0f, t1 = 2.0f;
        bool hit0 = false, hit1 = false;

        if (std::abs(v0.m_y - (coin.y - 0.72f)) < 2.2f) {
            if (sweptPointToSegmentDistSq(coin.x, coin.z, v0.m_prevX, v0.m_prevZ, v0.m_x, v0.m_z, t0) <= kPickupRadiusSq) {
                hit0 = true;
            }
        }
        if (std::abs(v1.m_y - (coin.y - 0.72f)) < 2.2f) {
            if (sweptPointToSegmentDistSq(coin.x, coin.z, v1.m_prevX, v1.m_prevZ, v1.m_x, v1.m_z, t1) <= kPickupRadiusSq) {
                hit1 = true;
            }
        }

        if (!hit0 && !hit1) continue;

        // Deterministic earliest time-of-impact resolution if both cars touch in same frame
        RaceVehicle *winner = nullptr;
        if (hit0 && hit1) {
            winner = (t0 <= t1) ? &v0 : &v1;
        } else {
            winner = hit0 ? &v0 : &v1;
        }

        coin.collected = true;
        m_remaining = std::max(0, m_remaining - 1);
        collectedNow++;

        winner->m_coins += 1;
        winner->m_coinsCollected += 1;
        winner->showStatusBanner(QStringLiteral("+1 COIN"), QStringLiteral("#FACC15"), 0.85f);
        if (winner->m_playerIndex == 0) outP0Collected = true;
        else outP1Collected = true;

        // Collection golden sparkle burst
        for (int s = 0; s < 5; ++s) {
            const float ang = (static_cast<float>(s) / 5.0f) * 2.0f * kPi;
            outFx.push_back({RaceFxBurst::Spark, coin.x, coin.y + 0.2f, coin.z,
                             std::cos(ang) * 3.5f, 3.2f, std::sin(ang) * 3.5f, 0.0f, 0.5f, 0.9f});
        }
    }

    uploadInstances();
    if (collectedNow > 0) {
        emit coinsChanged();
    }
    return collectedNow;
}

void RaceCoinManager::uploadInstances() {
    std::vector<QQuick3DInstancing::InstanceTableEntry> entries;
    entries.reserve(m_remaining);
    const QColor gold(255, 212, 36, 255);

    for (const RaceCoin &c : m_coins) {
        if (c.collected) continue;
        const float bobY = c.y + 0.14f * std::sin(m_animClock * 3.6f + c.phase);
        const float spinDeg = std::fmod(m_animClock * 165.0f + c.phase * 57.3f, 360.0f);
        entries.push_back(RaceParticleInstancing::makeEntry(
            QVector3D(c.x, bobY, c.z), QVector3D(1.0f, 1.0f, 1.0f), QVector3D(0.0f, spinDeg, 0.0f), gold));
    }
    m_coinInst->setEntries(entries);
}

} // namespace race
