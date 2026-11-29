#include "RaceFxManager.h"
#include "GeometryBuilders.h"

#include <QJSEngine>
#include <QQuaternion>
#include <QVector3D>
#include <algorithm>
#include <cmath>

namespace race {

RaceParticleInstancing::RaceParticleInstancing(QQuick3DObject *parent)
    : QQuick3DInstancing(parent) {
}

QQuick3DInstancing::InstanceTableEntry RaceParticleInstancing::makeEntry(
    const QVector3D &pos, const QVector3D &scale, const QVector3D &euler, const QColor &col) {
    return calculateTableEntry(pos, scale, euler, col);
}

void RaceParticleInstancing::setEntries(const std::vector<QQuick3DInstancing::InstanceTableEntry> &entries) {
    m_count = static_cast<int>(entries.size());
    if (m_count > 0) {
        m_buffer.resize(m_count * static_cast<int>(sizeof(InstanceTableEntry)));
        std::memcpy(m_buffer.data(), entries.data(), m_buffer.size());
    } else {
        m_buffer.clear();
    }
    markDirty();
}

QByteArray RaceParticleInstancing::getInstanceBuffer(int *instanceCount) {
    if (instanceCount) *instanceCount = m_count;
    return m_buffer;
}

RaceFxManager::RaceFxManager(QObject *parent)
    : QObject(parent) {
    // Unit quad in XZ plane for skid marks (1m x 1m)
    MeshData quad;
    quad.vertices = {
        {-0.14f, 0.0f, -0.5f, 0, 1, 0, 0, 0, 1, 1, 1, 1, 0, 0},
        { 0.14f, 0.0f, -0.5f, 0, 1, 0, 1, 0, 1, 1, 1, 1, 0, 0},
        { 0.14f, 0.0f,  0.5f, 0, 1, 0, 1, 1, 1, 1, 1, 1, 0, 0},
        {-0.14f, 0.0f,  0.5f, 0, 1, 0, 0, 1, 1, 1, 1, 1, 0, 0}
    };
    quad.indices = {0, 2, 1, 0, 3, 2};
    quad.boundsMin = QVector3D(-8000, -50, -8000);
    quad.boundsMax = QVector3D(8000, 100, 8000);

    m_quadGeo = new TileGeometry();
    QJSEngine::setObjectOwnership(m_quadGeo, QJSEngine::CppOwnership);
    m_quadGeo->setMeshData(quad);

    // Simple low-poly octahedron puff for smoke/sparks/nitro flames
    MeshData puff;
    const QVector3D v[6] = {
        {0, 0.5f, 0}, {0, -0.5f, 0}, {0.5f, 0, 0}, {-0.5f, 0, 0}, {0, 0, 0.5f}, {0, 0, -0.5f}
    };
    for (int i = 0; i < 6; ++i) {
        const QVector3D nm = v[i].normalized();
        puff.vertices.push_back({v[i].x(), v[i].y(), v[i].z(), nm.x(), nm.y(), nm.z(), 0, 0, 1, 1, 1, 1, 0, 0});
    }
    puff.indices = {
        0, 4, 2,  0, 2, 5,  0, 5, 3,  0, 3, 4,
        1, 2, 4,  1, 5, 2,  1, 3, 5,  1, 4, 3
    };
    puff.boundsMin = QVector3D(-8000, -50, -8000);
    puff.boundsMax = QVector3D(8000, 100, 8000);

    m_puffGeo = new TileGeometry();
    QJSEngine::setObjectOwnership(m_puffGeo, QJSEngine::CppOwnership);
    m_puffGeo->setMeshData(puff);

    m_smokeInst = new RaceParticleInstancing();
    m_sparkInst = new RaceParticleInstancing();
    m_nitroInst = new RaceParticleInstancing();
    m_skidInst  = new RaceParticleInstancing();
    QJSEngine::setObjectOwnership(m_smokeInst, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(m_sparkInst, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(m_nitroInst, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(m_skidInst,  QJSEngine::CppOwnership);
}

RaceFxManager::~RaceFxManager() {
    delete m_quadGeo;
    delete m_puffGeo;
    delete m_smokeInst;
    delete m_sparkInst;
    delete m_nitroInst;
    delete m_skidInst;
}

void RaceFxManager::clearAll() {
    m_smokes.clear();
    m_sparks.clear();
    m_nitros.clear();
    m_skids.clear();
    m_smokeInst->setEntries({});
    m_sparkInst->setEntries({});
    m_nitroInst->setEntries({});
    m_skidInst->setEntries({});
}

void RaceFxManager::pushBursts(const std::vector<RaceFxBurst> &bursts) {
    for (const auto &b : bursts) {
        Particle p;
        p.x = b.x; p.y = b.y; p.z = b.z;
        p.vx = b.vx; p.vy = b.vy; p.vz = b.vz;
        p.yawDeg = b.yawDeg;

        if (b.kind == RaceFxBurst::Smoke) {
            if (m_smokes.size() >= 180) m_smokes.erase(m_smokes.begin());
            p.life = 0.75f;
            p.scale = 0.45f * b.intensity + 0.25f;
            p.color = QColor(225, 228, 232, 160);
            m_smokes.push_back(p);
        } else if (b.kind == RaceFxBurst::Spark) {
            if (m_sparks.size() >= 140) m_sparks.erase(m_sparks.begin());
            p.life = 0.35f;
            p.scale = 0.14f;
            p.color = QColor(255, 200, 70, 255);
            m_sparks.push_back(p);
        } else if (b.kind == RaceFxBurst::NitroFlame) {
            if (m_nitros.size() >= 120) m_nitros.erase(m_nitros.begin());
            p.life = 0.18f;
            p.scale = 0.34f;
            p.color = QColor(45, 205, 255, 230);
            m_nitros.push_back(p);
        } else if (b.kind == RaceFxBurst::Skid) {
            if (m_skids.size() >= 420) m_skids.erase(m_skids.begin());
            p.life = 9.0f;
            p.scale = b.length;
            p.color = QColor(20, 22, 24, 180);
            m_skids.push_back(p);
        }
    }
}

void RaceFxManager::tick(float dt) {
    auto stepList = [&](std::vector<Particle> &list, float gravity) {
        for (int i = static_cast<int>(list.size()) - 1; i >= 0; --i) {
            Particle &p = list[i];
            p.age += dt;
            if (p.age >= p.life) {
                list.erase(list.begin() + i);
                continue;
            }
            p.vy -= gravity * dt;
            p.x += p.vx * dt;
            p.y += p.vy * dt;
            p.z += p.vz * dt;
        }
    };

    stepList(m_smokes, -0.8f);
    stepList(m_sparks, 12.0f);
    stepList(m_nitros, 0.0f);
    stepList(m_skids, 0.0f);

    uploadInstancing(m_smokeInst, m_smokes, false, false);
    uploadInstancing(m_sparkInst, m_sparks, false, true);
    uploadInstancing(m_nitroInst, m_nitros, false, false);
    uploadInstancing(m_skidInst,  m_skids,  true,  false);
}

void RaceFxManager::uploadInstancing(RaceParticleInstancing *inst, const std::vector<Particle> &list,
                                     bool isSkid, bool isSpark) {
    std::vector<QQuick3DInstancing::InstanceTableEntry> entries;
    entries.reserve(list.size());
    for (const Particle &p : list) {
        const float t = std::clamp(p.age / p.life, 0.0f, 1.0f);
        const float alpha = 1.0f - t;
        const float sc = isSkid ? p.scale : (isSpark ? p.scale * (1.0f - t * 0.6f) : p.scale * (1.0f + t * 1.4f));

        const QVector3D scaleVec = isSkid
                                       ? QVector3D(1.0f, 1.0f, sc)
                                       : QVector3D(sc, sc, sc);
        const QQuaternion rot = QQuaternion::fromEulerAngles(0.0f, -p.yawDeg, 0.0f);
        const QColor c(p.color.red(), p.color.green(), p.color.blue(),
                       static_cast<int>(p.color.alpha() * alpha));

        entries.push_back(RaceParticleInstancing::makeEntry(
            QVector3D(p.x, p.y, p.z), scaleVec, QVector3D(0.0f, -p.yawDeg, 0.0f), c));
    }
    inst->setEntries(entries);
}

} // namespace race
