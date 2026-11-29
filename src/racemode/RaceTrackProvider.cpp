#include "RaceTrackProvider.h"
#include "GeometryBuilders.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace race {

RaceTrackProvider::RaceTrackProvider(QObject *parent)
    : QObject(parent)
    , m_skylineGeo(new TileGeometry()) {
    QJSEngine::setObjectOwnership(m_skylineGeo, QJSEngine::CppOwnership);
}

RaceTrackProvider::~RaceTrackProvider() {
    delete m_skylineGeo;
}

bool RaceTrackProvider::loadBakedData(const QString &binPath) {
    QString path = binPath;
    if (path.isEmpty()) {
        path = QDir(QString::fromUtf8(KOLKATA_DATA_DIR)).filePath(QStringLiteral("race/kolkata_race_v2.bin"));
        if (!QFileInfo::exists(path)) {
            path = QDir::current().filePath(QStringLiteral("data/race/kolkata_race_v2.bin"));
        }
    }

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        qWarning() << "[RaceTrackProvider] Baked race map not found at" << path << "— running OSM fallback.";
        return false;
    }

    BakedFileHeader hdr;
    if (f.read(reinterpret_cast<char *>(&hdr), sizeof(hdr)) != sizeof(hdr) ||
        hdr.magic != kBakeMagic || hdr.version != kBakeVersion) {
        qWarning() << "[RaceTrackProvider] Invalid baked race map header:" << path;
        return false;
    }

    m_infills.resize(hdr.infillCount);
    m_walls.resize(hdr.wallCount);
    m_deadEnds.resize(hdr.deadEndCount);
    m_skyline.resize(hdr.skylineCount);
    m_trees.resize(hdr.treeCount);
    m_lamps.resize(hdr.lampCount);

    std::vector<BakedParkedVehicle> rawParked(hdr.parkedCount);

    if (hdr.infillCount > 0) f.read(reinterpret_cast<char *>(m_infills.data()), hdr.infillCount * sizeof(BakedInfillBuilding));
    if (hdr.wallCount > 0) f.read(reinterpret_cast<char *>(m_walls.data()), hdr.wallCount * sizeof(BakedWallSegment));
    if (hdr.deadEndCount > 0) f.read(reinterpret_cast<char *>(m_deadEnds.data()), hdr.deadEndCount * sizeof(BakedWallSegment));
    if (hdr.skylineCount > 0) f.read(reinterpret_cast<char *>(m_skyline.data()), hdr.skylineCount * sizeof(BakedSkylineBlock));
    if (hdr.treeCount > 0) f.read(reinterpret_cast<char *>(m_trees.data()), hdr.treeCount * sizeof(BakedTree));
    if (hdr.lampCount > 0) f.read(reinterpret_cast<char *>(m_lamps.data()), hdr.lampCount * sizeof(BakedLamp));
    if (hdr.parkedCount > 0) f.read(reinterpret_cast<char *>(rawParked.data()), hdr.parkedCount * sizeof(BakedParkedVehicle));

    m_groundDim = hdr.groundGridDim;
    m_groundMin = hdr.groundGridMin;
    m_groundCell = hdr.groundGridCell;
    if (m_groundDim > 0) {
        m_groundGrid.resize(m_groundDim * m_groundDim);
        f.read(reinterpret_cast<char *>(m_groundGrid.data()), m_groundGrid.size());
    }

    m_parked.reserve(rawParked.size());
    for (const auto &rp : rawParked) {
        ParkedBox pb;
        pb.x = rp.x;
        pb.z = rp.z;
        pb.yawDeg = rp.yawDeg;
        pb.kind = rp.kind;
        if (rp.kind == 2) { pb.halfL = 1.35f; pb.halfW = 0.68f; }       // Auto-rickshaw
        else if (rp.kind == 3) { pb.halfL = 0.95f; pb.halfW = 0.35f; }  // Two-wheeler
        else { pb.halfL = 2.0f; pb.halfW = 0.88f; }                     // Car / Yellow Taxi
        m_parked.push_back(pb);
    }

    buildSpatialIndices();
    buildSkylineGeometry();
    m_loaded = true;

    qInfo() << "[RaceTrackProvider] Loaded" << path
            << "| Infills:" << m_infills.size()
            << "| Walls:" << m_walls.size()
            << "| DeadEnds:" << m_deadEnds.size()
            << "| Trees:" << m_trees.size()
            << "| Lamps:" << m_lamps.size()
            << "| Parked:" << m_parked.size();
    return true;
}

void RaceTrackProvider::buildSpatialIndices() {
    m_infillGrid.assign(kGridDim * kGridDim, {});
    m_wallGrid.assign(kGridDim * kGridDim, {});
    m_deadEndGrid.assign(kGridDim * kGridDim, {});
    m_parkedGrid.assign(kGridDim * kGridDim, {});

    auto insertBounds = [&](float minX, float maxX, float minZ, float maxZ, int idx, std::vector<std::vector<int>> &grid) {
        const int gx0 = std::clamp(static_cast<int>(std::floor((minX - kGridMin) / kGridCell)), 0, kGridDim - 1);
        const int gx1 = std::clamp(static_cast<int>(std::floor((maxX - kGridMin) / kGridCell)), 0, kGridDim - 1);
        const int gz0 = std::clamp(static_cast<int>(std::floor((minZ - kGridMin) / kGridCell)), 0, kGridDim - 1);
        const int gz1 = std::clamp(static_cast<int>(std::floor((maxZ - kGridMin) / kGridCell)), 0, kGridDim - 1);
        for (int gz = gz0; gz <= gz1; ++gz) {
            for (int gx = gx0; gx <= gx1; ++gx) {
                grid[gz * kGridDim + gx].push_back(idx);
            }
        }
    };

    for (int i = 0; i < static_cast<int>(m_infills.size()); ++i) {
        const auto &b = m_infills[i];
        const float r = std::hypot(b.halfW, b.halfD);
        insertBounds(b.x - r, b.x + r, b.z - r, b.z + r, i, m_infillGrid);
    }
    for (int i = 0; i < static_cast<int>(m_walls.size()); ++i) {
        const auto &w = m_walls[i];
        insertBounds(std::min(w.x0, w.x1), std::max(w.x0, w.x1), std::min(w.z0, w.z1), std::max(w.z0, w.z1), i, m_wallGrid);
    }
    for (int i = 0; i < static_cast<int>(m_deadEnds.size()); ++i) {
        const auto &d = m_deadEnds[i];
        insertBounds(std::min(d.x0, d.x1), std::max(d.x0, d.x1), std::min(d.z0, d.z1), std::max(d.z0, d.z1), i, m_deadEndGrid);
    }
    for (int i = 0; i < static_cast<int>(m_parked.size()); ++i) {
        const auto &p = m_parked[i];
        insertBounds(p.x - 2.5f, p.x + 2.5f, p.z - 2.5f, p.z + 2.5f, i, m_parkedGrid);
    }
}

void RaceTrackProvider::buildSkylineGeometry() {
    MeshData mesh;
    static const QVector4D kCols[6] = {
        {0.58f, 0.62f, 0.68f, 1.0f},
        {0.64f, 0.61f, 0.56f, 1.0f},
        {0.50f, 0.55f, 0.62f, 1.0f},
        {0.68f, 0.65f, 0.60f, 1.0f},
        {0.52f, 0.58f, 0.64f, 1.0f},
        {0.60f, 0.58f, 0.55f, 1.0f}
    };

    for (const auto &sb : m_skyline) {
        const float c = std::cos(sb.yawRad);
        const float s = std::sin(sb.yawRad);
        auto rotPt = [&](float lx, float ly, float lz) -> QVector3D {
            return QVector3D(sb.x + lx * c - lz * s, ly, sb.z + lx * s + lz * c);
        };
        const QVector3D p[8] = {
            rotPt(-sb.halfW, 0, -sb.halfD), rotPt(sb.halfW, 0, -sb.halfD),
            rotPt(sb.halfW, sb.height, -sb.halfD), rotPt(-sb.halfW, sb.height, -sb.halfD),
            rotPt(-sb.halfW, 0, sb.halfD), rotPt(sb.halfW, 0, sb.halfD),
            rotPt(sb.halfW, sb.height, sb.halfD), rotPt(-sb.halfW, sb.height, sb.halfD)
        };
        const int faces[5][4] = { {0,1,2,3}, {5,4,7,6}, {4,0,3,7}, {1,5,6,2}, {3,2,6,7} };
        const QVector4D &col = kCols[sb.colorIdx % 6];
        for (int f = 0; f < 5; ++f) {
            const uint32_t fb = static_cast<uint32_t>(mesh.vertices.size());
            const QVector3D e1 = p[faces[f][1]] - p[faces[f][0]];
            const QVector3D e2 = p[faces[f][2]] - p[faces[f][0]];
            const QVector3D nm = QVector3D::crossProduct(e1, e2).normalized();
            for (int k = 0; k < 4; ++k) {
                const QVector3D &v = p[faces[f][k]];
                mesh.vertices.push_back({v.x(), v.y(), v.z(), nm.x(), nm.y(), nm.z(), 0, 0, col.x(), col.y(), col.z(), 1.0f, 0, 0});
            }
            mesh.indices.push_back(fb + 0); mesh.indices.push_back(fb + 1); mesh.indices.push_back(fb + 2);
            mesh.indices.push_back(fb + 0); mesh.indices.push_back(fb + 2); mesh.indices.push_back(fb + 3);
        }
    }

    mesh.boundsMin = QVector3D(-6500, -10, -6500);
    mesh.boundsMax = QVector3D(6500, 120, 6500);
    m_skylineGeo->setMeshData(mesh);
}

RaceSurface RaceTrackProvider::groundSurfaceAt(float worldX, float worldZ) const {
    if (m_groundDim == 0 || m_groundGrid.empty()) return RaceSurface::Concrete;
    const float mapX = worldX;
    const float mapY = -worldZ;
    const int gx = std::clamp(static_cast<int>(std::floor((mapX - m_groundMin) / m_groundCell)), 0, static_cast<int>(m_groundDim) - 1);
    const int gy = std::clamp(static_cast<int>(std::floor((mapY - m_groundMin) / m_groundCell)), 0, static_cast<int>(m_groundDim) - 1);
    const uint8_t s = m_groundGrid[gy * m_groundDim + gx];
    if (s <= static_cast<uint8_t>(RaceSurface::Water)) return static_cast<RaceSurface>(s);
    return RaceSurface::Concrete;
}

static void queryGridIndices(const std::vector<std::vector<int>> &grid, float gridMin, float gridCell, int gridDim,
                             float worldX, float worldZ, float radius, std::vector<int> &outIndices) {
    outIndices.clear();
    if (grid.empty()) return;
    const int gx0 = std::clamp(static_cast<int>(std::floor((worldX - radius - gridMin) / gridCell)), 0, gridDim - 1);
    const int gx1 = std::clamp(static_cast<int>(std::floor((worldX + radius - gridMin) / gridCell)), 0, gridDim - 1);
    const int gz0 = std::clamp(static_cast<int>(std::floor((worldZ - radius - gridMin) / gridCell)), 0, gridDim - 1);
    const int gz1 = std::clamp(static_cast<int>(std::floor((worldZ + radius - gridMin) / gridCell)), 0, gridDim - 1);
    std::unordered_set<int> seen;
    for (int gz = gz0; gz <= gz1; ++gz) {
        for (int gx = gx0; gx <= gx1; ++gx) {
            for (int idx : grid[gz * gridDim + gx]) {
                if (seen.insert(idx).second) outIndices.push_back(idx);
            }
        }
    }
}

void RaceTrackProvider::queryInfills(float worldX, float worldZ, float radius, std::vector<int> &outIndices) const {
    queryGridIndices(m_infillGrid, kGridMin, kGridCell, kGridDim, worldX, worldZ, radius, outIndices);
}
void RaceTrackProvider::queryWalls(float worldX, float worldZ, float radius, std::vector<int> &outIndices) const {
    queryGridIndices(m_wallGrid, kGridMin, kGridCell, kGridDim, worldX, worldZ, radius, outIndices);
}
void RaceTrackProvider::queryDeadEnds(float worldX, float worldZ, float radius, std::vector<int> &outIndices) const {
    queryGridIndices(m_deadEndGrid, kGridMin, kGridCell, kGridDim, worldX, worldZ, radius, outIndices);
}
void RaceTrackProvider::queryParked(float worldX, float worldZ, float radius, std::vector<int> &outIndices) const {
    queryGridIndices(m_parkedGrid, kGridMin, kGridCell, kGridDim, worldX, worldZ, radius, outIndices);
}

} // namespace race
