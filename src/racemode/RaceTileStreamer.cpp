#include "RaceTileStreamer.h"

#include <QJSEngine>
#include <QMetaObject>
#include <QPointer>
#include <QRunnable>
#include <QThreadPool>
#include <algorithm>
#include <cmath>

namespace race {

namespace {

class RaceTileWorker : public QRunnable {
public:
    RaceTileWorker(QPointer<RaceTileStreamer> streamer,
                   const MapLoader *loader,
                   const RaceTrackProvider *trackProvider,
                   const TileContent *content)
        : m_streamer(streamer), m_loader(loader), m_trackProvider(trackProvider), m_content(content) {
        setAutoDelete(true);
    }

    static void appendOrientedBox(MeshData &mesh, float cx, float yBase, float cz,
                                float hw, float hd, float height, float yawRad,
                                float cr, float cg, float cb) {
        const float c = std::cos(yawRad);
        const float s = std::sin(yawRad);
        const float xLocal[4] = { hw, -hw, -hw,  hw};
        const float zLocal[4] = { hd,  hd, -hd, -hd};
        float wx[4], wz[4];
        for (int i = 0; i < 4; ++i) {
            wx[i] = cx + c * xLocal[i] - s * zLocal[i];
            wz[i] = cz + s * xLocal[i] + c * zLocal[i];
        }
        const float yTop = yBase + height;

        // 4 vertical walls
        for (int e = 0; e < 4; ++e) {
            const int ne = (e + 1) % 4;
            const float dx = wx[ne] - wx[e];
            const float dz = wz[ne] - wz[e];
            const float len = std::max(0.01f, std::hypot(dx, dz));
            const float nx = dz / len;
            const float nz = -dx / len;
            const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
            const float wallMul = 0.88f;
            mesh.addVertex({wx[e],  yBase, wz[e],  nx, 0, nz, 0.0f, 0.0f, cr * wallMul, cg * wallMul, cb * wallMul, 1.0f, 0.0f, 0.0f});
            mesh.addVertex({wx[ne], yBase, wz[ne], nx, 0, nz, 1.0f, 0.0f, cr * wallMul, cg * wallMul, cb * wallMul, 1.0f, 0.0f, 0.0f});
            mesh.addVertex({wx[ne], yTop,  wz[ne], nx, 0, nz, 1.0f, 1.0f, cr, cg, cb, 1.0f, 0.0f, 0.0f});
            mesh.addVertex({wx[e],  yTop,  wz[e],  nx, 0, nz, 0.0f, 1.0f, cr, cg, cb, 1.0f, 0.0f, 0.0f});
            mesh.addTriangle(base + 0, base + 1, base + 2);
            mesh.addTriangle(base + 0, base + 2, base + 3);
        }

        // Flat terrace roof
        const uint32_t rBase = static_cast<uint32_t>(mesh.vertices.size());
        for (int i = 0; i < 4; ++i) {
            mesh.addVertex({wx[i], yTop, wz[i], 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, cr * 0.72f, cg * 0.72f, cb * 0.72f, 1.0f, 0.0f, 0.0f});
        }
        mesh.addTriangle(rBase + 0, rBase + 1, rBase + 2);
        mesh.addTriangle(rBase + 0, rBase + 2, rBase + 3);
    }

    static void appendWallRibbon(MeshData &mesh, float x0, float z0, float x1, float z1,
                                 float height, float halfThick, float cr, float cg, float cb) {
        const float dx = x1 - x0;
        const float dz = z1 - z0;
        const float len = std::hypot(dx, dz);
        if (len < 0.2f) return;
        const float yaw = std::atan2(dz, dx);
        appendOrientedBox(mesh, (x0 + x1) * 0.5f, 0.0f, (z0 + z1) * 0.5f,
                          len * 0.5f, halfThick, height, yaw, cr, cg, cb);
    }

    void run() override {
        if (!m_streamer || !m_loader || !m_content) return;

        QElapsedTimer timer;
        timer.start();

        TileBuildResult res;
        res.key = m_content->key;

        const MapData &data = m_loader->mapData();
        const ElevationSystem &elev = m_loader->elevationSystem();
        const auto &bInfos = m_loader->buildingInfos();
        const auto &nodeDegrees = m_loader->nodeDegrees();

        if (!m_content->roadSegments.empty()) {
            res.roads = GeometryBuilders::buildRoadMesh(data, elev, *m_content);
            res.footpaths = GeometryBuilders::buildFootpathMesh(data, elev, nodeDegrees, *m_content);
            res.roadMarkings = GeometryBuilders::buildRoadMarkingMesh(data, elev, *m_content);
        }
        if (!m_content->elevatedSegs.empty()) {
            GeometryBuilders::FlyoverTileMeshes fm = GeometryBuilders::buildFlyoverMeshes(data, elev, *m_content);
            res.flyoverRoads = std::move(fm.roadSurface);
            res.flyoverMarkings = std::move(fm.laneMarkings);
            res.flyoverStructs = std::move(fm.structures);
        }
        if (!m_content->buildingIndices.empty()) {
            res.buildings = GeometryBuilders::buildBuildingMesh(data, bInfos, *m_content);
        }

        // Merge baked Kolkata infill buildings, compound walls & dead-end barriers in this tile
        if (m_trackProvider && m_trackProvider->isLoaded()) {
            const float minX = static_cast<float>(m_content->key.tx) * TILE_SIZE;
            const float maxX = minX + TILE_SIZE;
            const float maxZ = -static_cast<float>(m_content->key.ty) * TILE_SIZE;
            const float minZ = maxZ - TILE_SIZE;
            const float tileCx = (minX + maxX) * 0.5f;
            const float tileCz = (minZ + maxZ) * 0.5f;
            const float qRad = TILE_SIZE * 0.55f;

            static const float kKolkataPal[6][3] = {
                {0.82f, 0.72f, 0.58f}, // Yellow-ochre plaster
                {0.78f, 0.76f, 0.72f}, // Weathered off-white lime
                {0.68f, 0.42f, 0.34f}, // Terracotta red brick
                {0.66f, 0.69f, 0.68f}, // Cement grey
                {0.79f, 0.65f, 0.52f}, // Warm sandstone
                {0.58f, 0.68f, 0.64f}  // Old shutters pastel green
            };

            std::vector<int> ids;
            ids.reserve(128);
            bool appendedExtra = false;

            m_trackProvider->queryInfills(tileCx, tileCz, qRad, ids);
            const auto &infills = m_trackProvider->infills();
            for (int idx : ids) {
                const auto &b = infills[idx];
                if (b.x < minX || b.x >= maxX || b.z < minZ || b.z >= maxZ) continue;
                const float *c = kKolkataPal[b.colorIdx % 6];
                appendOrientedBox(res.flyoverStructs, b.x, 0.0f, b.z, b.halfW, b.halfD, b.height, b.yawRad, c[0], c[1], c[2]);
                appendedExtra = true;
            }

            m_trackProvider->queryWalls(tileCx, tileCz, qRad, ids);
            const auto &walls = m_trackProvider->walls();
            for (int idx : ids) {
                const auto &w = walls[idx];
                const float mx = (w.x0 + w.x1) * 0.5f;
                const float mz = (w.z0 + w.z1) * 0.5f;
                if (mx < minX || mx >= maxX || mz < minZ || mz >= maxZ) continue;
                const bool brick = (w.kind == 1);
                appendWallRibbon(res.flyoverStructs, w.x0, w.z0, w.x1, w.z1, w.height, 0.16f,
                                 brick ? 0.62f : 0.74f, brick ? 0.36f : 0.72f, brick ? 0.30f : 0.68f);
                appendedExtra = true;
            }

            m_trackProvider->queryDeadEnds(tileCx, tileCz, qRad, ids);
            const auto &deadEnds = m_trackProvider->deadEnds();
            for (int idx : ids) {
                const auto &d = deadEnds[idx];
                const float mx = (d.x0 + d.x1) * 0.5f;
                const float mz = (d.z0 + d.z1) * 0.5f;
                if (mx < minX || mx >= maxX || mz < minZ || mz >= maxZ) continue;
                // High-contrast orange/red roadblock barrier + white top stripe
                appendWallRibbon(res.flyoverStructs, d.x0, d.z0, d.x1, d.z1, 1.15f, 0.24f, 0.86f, 0.24f, 0.18f);
                appendWallRibbon(res.flyoverStructs, d.x0, d.z0, d.x1, d.z1, 0.32f, 0.26f, 0.94f, 0.94f, 0.92f);
                appendedExtra = true;
            }

            if (appendedExtra) {
                res.flyoverStructs.finalizeBounds();
            }
        }
        if (!m_content->waterPolyIndices.empty() || !m_content->clippedWaterTris.empty() ||
            !m_content->waterLineSegments.empty()) {
            res.water = GeometryBuilders::buildWaterMesh(data, *m_content);
        }
        if (!m_content->parkIndices.empty() || !m_content->clippedParkTris.empty()) {
            res.parks = GeometryBuilders::buildParkMesh(data, *m_content);
        }
        if (!m_content->railSegments.empty()) {
            res.railways = GeometryBuilders::buildRailwayMesh(data, *m_content);
        }
        if (!m_content->treeIndices.empty()) {
            const auto &trees = data.trees();
            res.treePoints.reserve(m_content->treeIndices.size());
            for (int idx : m_content->treeIndices) {
                res.treePoints.push_back(trees[idx].pos);
            }
        }

        res.triangleCount = res.roads.triangleCount() + res.footpaths.triangleCount() +
                            res.roadMarkings.triangleCount() + res.flyoverRoads.triangleCount() +
                            res.flyoverMarkings.triangleCount() + res.flyoverStructs.triangleCount() +
                            res.buildings.triangleCount() + res.water.triangleCount() +
                            res.parks.triangleCount() + res.railways.triangleCount() +
                            static_cast<int>(res.treePoints.size()) * 204;
        res.buildTimeMs = timer.elapsed();

        if (m_streamer) {
            QMetaObject::invokeMethod(m_streamer.data(), "onTileBuilt",
                                      Qt::QueuedConnection,
                                      Q_ARG(TileBuildResult, std::move(res)));
        }
    }

private:
    QPointer<RaceTileStreamer> m_streamer;
    const MapLoader *m_loader;
    const RaceTrackProvider *m_trackProvider;
    const TileContent *m_content;
};

} // namespace

RaceTileStreamer::RaceTileStreamer(const MapLoader *loader, QObject *parent)
    : QObject(parent), m_loader(loader), m_tileModel(new TileModel(this)) {
    qRegisterMetaType<TileBuildResult>("TileBuildResult");

    m_groundGeo = new TileGeometry();
    QJSEngine::setObjectOwnership(m_groundGeo, QJSEngine::CppOwnership);
    if (m_loader) {
        m_groundGeo->setMeshData(GeometryBuilders::buildGroundMesh(m_loader->mapData().totalBounds()));
    }

    m_treeUnitGeo = new TileGeometry();
    QJSEngine::setObjectOwnership(m_treeUnitGeo, QJSEngine::CppOwnership);
    m_treeUnitGeo->setMeshData(GeometryBuilders::buildTreeUnitMesh());
    m_treeUnitGeo->setBounds(QVector3D(-8000.0f, -10.0f, -8000.0f),
                             QVector3D(8000.0f, 100.0f, 8000.0f));
    m_treeUnitGeo->update();
}

RaceTileStreamer::~RaceTileStreamer() {
    QThreadPool::globalInstance()->waitForDone();
    delete m_groundGeo;
    delete m_treeUnitGeo;
}

float RaceTileStreamer::distanceToTile(const TileKey &key, float x, float z) const {
    const float minX = static_cast<float>(key.tx) * TILE_SIZE;
    const float maxX = minX + TILE_SIZE;
    const float maxZ = -static_cast<float>(key.ty) * TILE_SIZE;
    const float minZ = maxZ - TILE_SIZE;

    float dx = 0.0f;
    if (x < minX) dx = minX - x;
    else if (x > maxX) dx = x - maxX;

    float dz = 0.0f;
    if (z < minZ) dz = minZ - z;
    else if (z > maxZ) dz = z - maxZ;

    return std::sqrt(dx * dx + dz * dz);
}

void RaceTileStreamer::updateSingleFocus(float x, float z, float showRadius, float unloadRadius, float shadowRadius) {
    updateDualFocus(x, z, x, z, showRadius, unloadRadius, shadowRadius);
}

void RaceTileStreamer::updateDualFocus(float p1X, float p1Z, float p2X, float p2Z,
                                       float showRadius, float unloadRadius, float shadowRadius) {
    if (!m_loader) return;

    m_p1X = p1X; m_p1Z = p1Z;
    m_p2X = p2X; m_p2Z = p2Z;
    m_showRadius = showRadius;
    m_unloadRadius = unloadRadius;
    m_shadowRadius = shadowRadius;

    // 1. Update existing tiles against union distance min(distP1, distP2)
    for (int row = m_tileModel->count() - 1; row >= 0; --row) {
        const TileEntry *e = m_tileModel->entryAt(row);
        const float d1 = distanceToTile(e->key, p1X, p1Z);
        const float d2 = distanceToTile(e->key, p2X, p2Z);
        const float dMin = std::min(d1, d2);
        if (dMin > m_unloadRadius) {
            m_tileModel->removeTileAt(row);
        } else {
            m_tileModel->setTileVisibility(row, dMin <= m_showRadius, dMin <= m_shadowRadius);
        }
    }

    // 2. Collect missing tiles within showRadius of either focus point
    m_pendingQueue.clear();
    QSet<TileKey> queued;
    const int rangeTiles = static_cast<int>(std::ceil(m_showRadius / TILE_SIZE)) + 1;

    auto collectAround = [&](float fx, float fz) {
        const TileKey center = MapLoader::worldToTile(fx, -fz);
        for (int dy = -rangeTiles; dy <= rangeTiles; ++dy) {
            for (int dx = -rangeTiles; dx <= rangeTiles; ++dx) {
                const TileKey key{center.tx + dx, center.ty + dy};
                if (queued.contains(key)) continue;
                const float dMin = std::min(distanceToTile(key, p1X, p1Z), distanceToTile(key, p2X, p2Z));
                if (dMin > m_showRadius) continue;
                if (m_tileModel->findRow(key) >= 0 || m_inFlightKeys.contains(key)) continue;

                const TileContent *content = m_loader->tileContent(key);
                if (!content || content->isEmpty()) continue;

                queued.insert(key);
                m_pendingQueue.push_back({key, dMin, content});
            }
        }
    };

    collectAround(p1X, p1Z);
    if (std::hypot(p2X - p1X, p2Z - p1Z) > 100.0f) {
        collectAround(p2X, p2Z);
    }

    std::sort(m_pendingQueue.begin(), m_pendingQueue.end(),
              [](const PendingTile &a, const PendingTile &b) { return a.dist < b.dist; });

    if (!m_initialLoadingDone && m_initialExpected == 0 && !m_pendingQueue.empty()) {
        m_initialExpected = static_cast<int>(m_pendingQueue.size());
    }
    if (!m_initialLoadingDone && m_pendingQueue.empty() && m_inFlightKeys.isEmpty()) {
        m_initialLoadingDone = true;
        m_loadingProgress = 1.0f;
        emit loadingStateChanged();
    }

    pumpBuilds();
    recomputeStats();
}

void RaceTileStreamer::pumpBuilds() {
    constexpr int kMaxInFlight = 4;
    while (!m_pendingQueue.empty() && m_inFlightKeys.size() < kMaxInFlight) {
        const PendingTile item = m_pendingQueue.front();
        m_pendingQueue.erase(m_pendingQueue.begin());
        if (m_inFlightKeys.contains(item.key) || m_tileModel->findRow(item.key) >= 0) continue;

        m_inFlightKeys.insert(item.key);
        auto *worker = new RaceTileWorker(this, m_loader, m_trackProvider, item.content);
        QThreadPool::globalInstance()->start(worker);
    }
}

void RaceTileStreamer::onTileBuilt(TileBuildResult result) {
    m_inFlightKeys.remove(result.key);

    const float dMin = std::min(distanceToTile(result.key, m_p1X, m_p1Z),
                                distanceToTile(result.key, m_p2X, m_p2Z));
    if (dMin > m_unloadRadius) {
        pumpBuilds();
        return;
    }

    auto entry = std::make_unique<TileEntry>();
    entry->key = result.key;
    entry->visible = (dMin <= m_showRadius);
    entry->castShadow = (dMin <= m_shadowRadius);
    entry->triangleCount = result.triangleCount;
    entry->treeCount = static_cast<int>(result.treePoints.size());

    auto makeGeo = [](const MeshData &md, bool &flag) -> TileGeometry * {
        if (md.isEmpty()) {
            flag = false;
            return nullptr;
        }
        flag = true;
        auto *g = new TileGeometry();
        QJSEngine::setObjectOwnership(g, QJSEngine::CppOwnership);
        g->setMeshData(md);
        return g;
    };

    entry->roadGeo = makeGeo(result.roads, entry->hasRoads);
    entry->footpathGeo = makeGeo(result.footpaths, entry->hasFootpaths);
    entry->markingGeo = makeGeo(result.roadMarkings, entry->hasMarkings);
    entry->buildingGeo = makeGeo(result.buildings, entry->hasBuildings);
    entry->waterGeo = makeGeo(result.water, entry->hasWater);
    entry->parkGeo = makeGeo(result.parks, entry->hasParks);
    entry->railwayGeo = makeGeo(result.railways, entry->hasRailways);
    entry->flyoverRoadGeo = makeGeo(result.flyoverRoads, entry->hasFlyoverRoads);
    entry->flyoverMarkingGeo = makeGeo(result.flyoverMarkings, entry->hasFlyoverMarkings);
    entry->flyoverStructGeo = makeGeo(result.flyoverStructs, entry->hasFlyoverStructs);

    if (!result.treePoints.empty()) {
        entry->hasTrees = true;
        entry->treeInstancing = new TreeInstancing();
        QJSEngine::setObjectOwnership(entry->treeInstancing, QJSEngine::CppOwnership);
        entry->treeInstancing->setTrees(result.treePoints);
    }

    const int existingRow = m_tileModel->findRow(result.key);
    if (existingRow >= 0) {
        m_tileModel->replaceTileAt(existingRow, std::move(entry));
    } else {
        m_tileModel->addTile(std::move(entry));
    }

    m_tilesBuiltCount++;

    if (!m_initialLoadingDone && m_initialExpected > 0) {
        m_loadingProgress = std::min(1.0f, static_cast<float>(m_tilesBuiltCount) / static_cast<float>(m_initialExpected));
        if (m_pendingQueue.empty() && m_inFlightKeys.isEmpty()) {
            m_initialLoadingDone = true;
            m_loadingProgress = 1.0f;
        }
        emit loadingStateChanged();
    }

    pumpBuilds();
    recomputeStats();
}

void RaceTileStreamer::clearAllTiles() {
    m_pendingQueue.clear();
    m_inFlightKeys.clear();
    for (int row = m_tileModel->count() - 1; row >= 0; --row) {
        m_tileModel->removeTileAt(row);
    }
    m_tilesBuiltCount = 0;
    m_initialExpected = 0;
    m_initialLoadingDone = false;
    m_loadingProgress = 0.0f;
    recomputeStats();
    emit loadingStateChanged();
}

void RaceTileStreamer::recomputeStats() {
    int vis = 0;
    qint64 tris = 0;
    for (int i = 0; i < m_tileModel->count(); ++i) {
        const TileEntry *e = m_tileModel->entryAt(i);
        if (e && e->visible) {
            vis++;
            tris += e->triangleCount;
        }
    }
    m_visibleTileCount = vis;
    m_totalTriangles = tris;
    emit statsChanged();
}

} // namespace race
