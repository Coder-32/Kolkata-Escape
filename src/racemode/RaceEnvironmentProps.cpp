#include "RaceEnvironmentProps.h"
#include "GeometryBuilders.h"

#include <QJSEngine>
#include <algorithm>
#include <cmath>

namespace race {

namespace {

inline float smoothstep01(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

QColor parkedColorForKind(uint8_t kind, size_t idx) {
    // 0 = Ambassador Yellow Taxi, 1 = City Car, 2 = SUV, 3 = Blue-Yellow Auto
    switch (kind) {
    case 0: return QColor(244, 194, 36);
    case 2: return (idx % 2 == 0) ? QColor(232, 236, 240) : QColor(62, 74, 92);
    case 3: return QColor(28, 128, 86);
    default: {
        static const QColor kPalette[4] = {
            QColor(220, 224, 228), QColor(186, 48, 42),
            QColor(46, 98, 168),   QColor(156, 162, 168)
        };
        return kPalette[idx % 4];
    }
    }
}

void appendUnitBox(MeshData &mesh, float cx, float cy, float cz,
                   float hx, float hy, float hz,
                   float r, float g, float b) {
    const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
    struct Face { float nx, ny, nz; float v[4][3]; };
    const Face faces[6] = {
        { 0,  1,  0, {{-hx,  hy,  hz}, { hx,  hy,  hz}, { hx,  hy, -hz}, {-hx,  hy, -hz}}},
        { 0, -1,  0, {{-hx, -hy, -hz}, { hx, -hy, -hz}, { hx, -hy,  hz}, {-hx, -hy,  hz}}},
        { 0,  0,  1, {{-hx, -hy,  hz}, { hx, -hy,  hz}, { hx,  hy,  hz}, {-hx,  hy,  hz}}},
        { 0,  0, -1, {{ hx, -hy, -hz}, {-hx, -hy, -hz}, {-hx,  hy, -hz}, { hx,  hy, -hz}}},
        { 1,  0,  0, {{ hx, -hy,  hz}, { hx, -hy, -hz}, { hx,  hy, -hz}, { hx,  hy,  hz}}},
        {-1,  0,  0, {{-hx, -hy, -hz}, {-hx, -hy,  hz}, {-hx,  hy,  hz}, {-hx,  hy, -hz}}}
    };
    for (int f = 0; f < 6; ++f) {
        const uint32_t fBase = static_cast<uint32_t>(mesh.vertices.size());
        const float shade = (f == 0) ? 1.0f : (f == 1 ? 0.45f : 0.85f);
        for (int k = 0; k < 4; ++k) {
            VertexPNColor vert;
            vert.x = cx + faces[f].v[k][0];
            vert.y = cy + faces[f].v[k][1];
            vert.z = cz + faces[f].v[k][2];
            vert.nx = faces[f].nx;
            vert.ny = faces[f].ny;
            vert.nz = faces[f].nz;
            vert.r = r * shade;
            vert.g = g * shade;
            vert.b = b * shade;
            vert.a = 1.0f;
            mesh.addVertex(vert);
        }
        mesh.addTriangle(fBase + 0, fBase + 1, fBase + 2);
        mesh.addTriangle(fBase + 0, fBase + 2, fBase + 3);
    }
    Q_UNUSED(base);
}

} // namespace

RaceEnvironmentProps::RaceEnvironmentProps(QObject *parent)
    : QObject(parent) {
    m_treeInst = new PropInstancing();
    m_lampInst = new PropInstancing();
    m_parkedInst = new PropInstancing();
    QJSEngine::setObjectOwnership(m_treeInst, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(m_lampInst, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(m_parkedInst, QJSEngine::CppOwnership);

    buildParkedGeometry();
}

RaceEnvironmentProps::~RaceEnvironmentProps() {
    delete m_treeInst;
    delete m_lampInst;
    delete m_parkedInst;
    delete m_parkedGeo;
}

void RaceEnvironmentProps::buildParkedGeometry() {
    MeshData mesh;
    // Lower body silhouette (centered around X=0, Y=0..1.45, Z=0)
    appendUnitBox(mesh, 0.0f, 0.56f, 0.0f, 0.88f, 0.36f, 2.02f, 0.92f, 0.92f, 0.94f);
    // Cabin greenhouse
    appendUnitBox(mesh, 0.0f, 1.14f, -0.10f, 0.74f, 0.25f, 1.02f, 0.22f, 0.25f, 0.30f);
    // Four dark wheels
    appendUnitBox(mesh, -0.82f, 0.28f,  1.24f, 0.14f, 0.28f, 0.32f, 0.10f, 0.10f, 0.11f);
    appendUnitBox(mesh,  0.82f, 0.28f,  1.24f, 0.14f, 0.28f, 0.32f, 0.10f, 0.10f, 0.11f);
    appendUnitBox(mesh, -0.82f, 0.28f, -1.24f, 0.14f, 0.28f, 0.32f, 0.10f, 0.10f, 0.11f);
    appendUnitBox(mesh,  0.82f, 0.28f, -1.24f, 0.14f, 0.28f, 0.32f, 0.10f, 0.10f, 0.11f);
    mesh.finalizeBounds();

    m_parkedGeo = new TileGeometry();
    QJSEngine::setObjectOwnership(m_parkedGeo, QJSEngine::CppOwnership);
    m_parkedGeo->setMeshData(mesh);
}

void RaceEnvironmentProps::initialize(const RaceTrackProvider *trackProvider,
                                      const StreetFurniture *furniture,
                                      TileGeometry *sharedTreeGeo) {
    m_trackProvider = trackProvider;
    m_treeGeo = sharedTreeGeo;
    m_lampGeo = furniture ? furniture->lampGeo() : nullptr;

    const int nCells = kGridDim * kGridDim;
    m_treeGrid.assign(nCells, {});
    m_lampGrid.assign(nCells, {});
    m_parkedGrid.assign(nCells, {});

    if (!m_trackProvider || !m_trackProvider->isLoaded()) return;

    auto cellIdx = [&](float x, float z) {
        const int gx = std::clamp(static_cast<int>((x - kGridMin) / kGridCell), 0, kGridDim - 1);
        const int gz = std::clamp(static_cast<int>((z - kGridMin) / kGridCell), 0, kGridDim - 1);
        return gz * kGridDim + gx;
    };

    const auto &trees = m_trackProvider->trees();
    m_treeStamp.assign(trees.size(), 0);
    for (int i = 0; i < static_cast<int>(trees.size()); ++i) {
        m_treeGrid[cellIdx(trees[i].x, trees[i].z)].push_back(i);
    }

    const auto &lamps = m_trackProvider->lamps();
    m_lampStamp.assign(lamps.size(), 0);
    m_lampAnims.assign(lamps.size(), LampAnimState{});
    for (int i = 0; i < static_cast<int>(lamps.size()); ++i) {
        m_lampGrid[cellIdx(lamps[i].x, lamps[i].z)].push_back(i);
    }

    const auto &parked = m_trackProvider->parkedVehicles();
    m_parkedStamp.assign(parked.size(), 0);
    for (int i = 0; i < static_cast<int>(parked.size()); ++i) {
        m_parkedGrid[cellIdx(parked[i].x, parked[i].z)].push_back(i);
    }

    m_lastP1X = m_lastP1Z = m_lastP2X = m_lastP2Z = 1e9f;
}

void RaceEnvironmentProps::hitLampPost(float worldX, float worldZ, float impactSpeedKmh, float dirX, float dirZ) {
    if (!m_trackProvider || m_lampAnims.empty()) return;
    const auto &lamps = m_trackProvider->lamps();

    const int gx = std::clamp(static_cast<int>((worldX - kGridMin) / kGridCell), 0, kGridDim - 1);
    const int gz = std::clamp(static_cast<int>((worldZ - kGridMin) / kGridCell), 0, kGridDim - 1);

    int bestIdx = -1;
    float bestDistSq = 9.0f;
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int nx = gx + dx, nz = gz + dz;
            if (nx < 0 || nx >= kGridDim || nz < 0 || nz >= kGridDim) continue;
            for (int li : m_lampGrid[nz * kGridDim + nx]) {
                const float dSq = (lamps[li].x - worldX) * (lamps[li].x - worldX) +
                                  (lamps[li].z - worldZ) * (lamps[li].z - worldZ);
                if (dSq < bestDistSq) {
                    bestDistSq = dSq;
                    bestIdx = li;
                }
            }
        }
    }
    if (bestIdx < 0 || m_lampAnims[bestIdx].fallen) return;

    const float len = std::hypot(dirX, dirZ);
    const float ndx = (len > 1e-4f) ? (dirX / len) : 0.0f;
    const float ndz = (len > 1e-4f) ? (dirZ / len) : 1.0f;

    float maxAngle = 10.0f;
    if (impactSpeedKmh >= 60.0f) maxAngle = 84.0f;
    else if (impactSpeedKmh >= 40.0f) maxAngle = 32.0f;

    LampAnimState &st = m_lampAnims[bestIdx];
    st.dirX = ndx;
    st.dirZ = ndz;
    st.targetAngleDeg = std::max(st.targetAngleDeg, maxAngle);
    st.progress = 0.0f;
    st.active = true;
    if (impactSpeedKmh >= 60.0f) st.fallen = true;
    m_hasActiveAnims = true;
}

void RaceEnvironmentProps::resetImpacts() {
    std::fill(m_lampAnims.begin(), m_lampAnims.end(), LampAnimState{});
    m_hasActiveAnims = false;
    m_lastP1X = m_lastP1Z = m_lastP2X = m_lastP2Z = 1e9f;
}

void RaceEnvironmentProps::updateDualFocus(float p1X, float p1Z, float p2X, float p2Z, float showRadius, float dt) {
    if (!m_trackProvider || !m_trackProvider->isLoaded()) return;

    // Tick active falling lamp post animations (0.55s smoothstep matching StreetFurniture.cpp)
    bool anyAnimating = false;
    if (m_hasActiveAnims) {
        for (LampAnimState &st : m_lampAnims) {
            if (!st.active) continue;
            st.progress += dt / 0.55f;
            if (st.progress >= 1.0f) {
                st.progress = 1.0f;
                st.active = false;
            } else {
                anyAnimating = true;
            }
            const float eased = smoothstep01(st.progress);
            st.currentAngleDeg = st.targetAngleDeg * eased;
        }
        m_hasActiveAnims = anyAnimating;
    }

    const float moveSq = std::max(
        (p1X - m_lastP1X) * (p1X - m_lastP1X) + (p1Z - m_lastP1Z) * (p1Z - m_lastP1Z),
        (p2X - m_lastP2X) * (p2X - m_lastP2X) + (p2Z - m_lastP2Z) * (p2Z - m_lastP2Z));
    if (moveSq < 16.0f && !anyAnimating) return;

    m_lastP1X = p1X; m_lastP1Z = p1Z;
    m_lastP2X = p2X; m_lastP2Z = p2Z;
    m_frameStamp++;
    if (m_frameStamp == 0) {
        std::fill(m_treeStamp.begin(), m_treeStamp.end(), 0);
        std::fill(m_lampStamp.begin(), m_lampStamp.end(), 0);
        std::fill(m_parkedStamp.begin(), m_parkedStamp.end(), 0);
        m_frameStamp = 1;
    }

    const float propRad = std::clamp(showRadius, 120.0f, 240.0f);
    const float propRadSq = propRad * propRad;
    const float parkedRad = std::clamp(showRadius * 1.15f, 160.0f, 300.0f);
    const float parkedRadSq = parkedRad * parkedRad;

    const auto &trees = m_trackProvider->trees();
    const auto &lamps = m_trackProvider->lamps();
    const auto &parked = m_trackProvider->parkedVehicles();

    std::vector<PropInstanceSpec> treeSpecs;
    std::vector<PropInstanceSpec> lampSpecs;
    std::vector<PropInstanceSpec> parkedSpecs;
    treeSpecs.reserve(600);
    lampSpecs.reserve(600);
    parkedSpecs.reserve(96);

    auto collectAround = [&](float fx, float fz) {
        const int rCells = static_cast<int>(std::ceil(parkedRad / kGridCell));
        const int gx = std::clamp(static_cast<int>((fx - kGridMin) / kGridCell), 0, kGridDim - 1);
        const int gz = std::clamp(static_cast<int>((fz - kGridMin) / kGridCell), 0, kGridDim - 1);

        for (int dz = -rCells; dz <= rCells; ++dz) {
            for (int dx = -rCells; dx <= rCells; ++dx) {
                const int nx = gx + dx, nz = gz + dz;
                if (nx < 0 || nx >= kGridDim || nz < 0 || nz >= kGridDim) continue;
                const int cell = nz * kGridDim + nx;

                if (treeSpecs.size() < 900) {
                    for (int ti : m_treeGrid[cell]) {
                        if (m_treeStamp[ti] == m_frameStamp) continue;
                        const auto &tr = trees[ti];
                        const float dSq = (tr.x - fx) * (tr.x - fx) + (tr.z - fz) * (tr.z - fz);
                        if (dSq <= propRadSq) {
                            m_treeStamp[ti] = m_frameStamp;
                            PropInstanceSpec sp;
                            sp.pos = QVector3D(tr.x, 0.0f, tr.z);
                            sp.scale = QVector3D(tr.scale, tr.scale, tr.scale);
                            sp.euler = QVector3D(0.0f, static_cast<float>((ti * 53) % 360), 0.0f);
                            sp.color = QColor(255, 255, 255);
                            treeSpecs.push_back(sp);
                            if (treeSpecs.size() >= 900) break;
                        }
                    }
                }

                if (lampSpecs.size() < 900) {
                    for (int li : m_lampGrid[cell]) {
                        if (m_lampStamp[li] == m_frameStamp) continue;
                        const auto &lp = lamps[li];
                        const float dSq = (lp.x - fx) * (lp.x - fx) + (lp.z - fz) * (lp.z - fz);
                        if (dSq <= propRadSq) {
                            m_lampStamp[li] = m_frameStamp;
                            PropInstanceSpec sp;
                            sp.pos = QVector3D(lp.x, 0.0f, lp.z);
                            const LampAnimState &st = m_lampAnims[li];
                            sp.euler = QVector3D(st.currentAngleDeg * st.dirZ,
                                                 lp.yawDeg,
                                                 -st.currentAngleDeg * st.dirX);
                            sp.color = QColor(235, 240, 246);
                            lampSpecs.push_back(sp);
                            if (lampSpecs.size() >= 900) break;
                        }
                    }
                }

                if (parkedSpecs.size() < 120) {
                    for (int pi : m_parkedGrid[cell]) {
                        if (m_parkedStamp[pi] == m_frameStamp) continue;
                        const auto &pk = parked[pi];
                        const float dSq = (pk.x - fx) * (pk.x - fx) + (pk.z - fz) * (pk.z - fz);
                        if (dSq <= parkedRadSq) {
                            m_parkedStamp[pi] = m_frameStamp;
                            PropInstanceSpec sp;
                            sp.pos = QVector3D(pk.x, 0.0f, pk.z);
                            const float scW = pk.halfW / 0.88f;
                            const float scL = pk.halfL / 2.02f;
                            sp.scale = QVector3D(scW, (pk.kind == 2 ? 1.15f : 1.0f), scL);
                            sp.euler = QVector3D(0.0f, pk.yawDeg, 0.0f);
                            sp.color = parkedColorForKind(pk.kind, static_cast<size_t>(pi));
                            parkedSpecs.push_back(sp);
                            if (parkedSpecs.size() >= 120) break;
                        }
                    }
                }
            }
        }
    };

    collectAround(p1X, p1Z);
    collectAround(p2X, p2Z);

    m_treeInst->setInstances(treeSpecs);
    m_lampInst->setInstances(lampSpecs);
    m_parkedInst->setInstances(parkedSpecs);

    const int nT = static_cast<int>(treeSpecs.size());
    const int nL = static_cast<int>(lampSpecs.size());
    const int nP = static_cast<int>(parkedSpecs.size());
    if (nT != m_visibleTrees || nL != m_visibleLamps || nP != m_visibleParked) {
        m_visibleTrees = nT;
        m_visibleLamps = nL;
        m_visibleParked = nP;
        emit countsChanged();
    }
}

} // namespace race
