#include "DamageStateSystem.h"
#include "GameManager.h"
#include "MissionSystem.h"
#include "VfxSystem.h"

#include <QJSEngine>
#include <algorithm>
#include <cmath>

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr int kMaxDamageSites = 120;
constexpr int kMaxVisibleFires = 12;

void addTri(MeshData &m, const QVector3D &a, const QVector3D &b, const QVector3D &c,
            float r, float g, float bl, const QVector2D &uva = {0, 0},
            const QVector2D &uvb = {1, 0}, const QVector2D &uvc = {0.5f, 1}) {
    QVector3D n = QVector3D::crossProduct(b - a, c - a);
    if (n.lengthSquared() < 1e-8f) n = QVector3D(0, 1, 0);
    else n.normalize();
    const uint32_t base = static_cast<uint32_t>(m.vertices.size());
    m.addVertex({a.x(), a.y(), a.z(), n.x(), n.y(), n.z(), uva.x(), uva.y(), r, g, bl, 1.0f});
    m.addVertex({b.x(), b.y(), b.z(), n.x(), n.y(), n.z(), uvb.x(), uvb.y(), r, g, bl, 1.0f});
    m.addVertex({c.x(), c.y(), c.z(), n.x(), n.y(), n.z(), uvc.x(), uvc.y(), r, g, bl, 1.0f});
    m.addTriangle(base, base + 1, base + 2);
}

TileGeometry *finalizeDmgGeo(MeshData &m) {
    m.finalizeBounds();
    auto *g = new TileGeometry();
    QJSEngine::setObjectOwnership(g, QJSEngine::CppOwnership);
    g->setMeshData(m);
    g->setBounds(QVector3D(-6500.0f, -20.0f, -6500.0f), QVector3D(6500.0f, 120.0f, 6500.0f));
    g->update();
    return g;
}

TileGeometry *makeWreckGeo() {
    MeshData m;
    // Deformed charred car shell (sloped hood, crushed cabin, no cubes)
    const float cr = 0.14f, cg = 0.13f, cb = 0.12f;
    const QVector3D fl(-0.82f, 0.10f, 1.95f), fr(0.82f, 0.10f, 1.95f);
    const QVector3D ml(-0.86f, 0.72f, 0.85f), mr(0.86f, 0.72f, 0.85f);
    const QVector3D rl(-0.84f, 1.18f, -0.35f), rr(0.84f, 1.18f, -0.35f);
    const QVector3D bl(-0.80f, 0.45f, -1.85f), br(0.80f, 0.45f, -1.85f);
    addTri(m, fl, fr, mr, cr, cg, cb); addTri(m, fl, mr, ml, cr, cg, cb);
    addTri(m, ml, mr, rr, cr * 1.1f, cg * 1.1f, cb * 1.1f); addTri(m, ml, rr, rl, cr * 1.1f, cg * 1.1f, cb * 1.1f);
    addTri(m, rl, rr, br, cr * 0.9f, cg * 0.9f, cb * 0.9f); addTri(m, rl, br, bl, cr * 0.9f, cg * 0.9f, cb * 0.9f);
    addTri(m, fl, ml, rl, cr * 0.8f, cg * 0.8f, cb * 0.8f); addTri(m, fl, rl, bl, cr * 0.8f, cg * 0.8f, cb * 0.8f);
    addTri(m, fr, rr, mr, cr * 0.8f, cg * 0.8f, cb * 0.8f); addTri(m, fr, br, rr, cr * 0.8f, cg * 0.8f, cb * 0.8f);
    return finalizeDmgGeo(m);
}

TileGeometry *makeIrregularRubbleGeo() {
    MeshData m;
    const QVector3D top(0.18f, 0.62f, -0.08f);
    const QVector3D bot(0.0f, 0.0f, 0.0f);
    const QVector3D ring[5] = {
        { 0.95f, 0.05f,  0.25f},
        { 0.25f, 0.05f,  0.88f},
        {-0.85f, 0.05f,  0.18f},
        {-0.35f, 0.05f, -0.82f},
        { 0.55f, 0.05f, -0.60f}
    };
    for (int i = 0; i < 5; ++i) {
        addTri(m, ring[i], ring[(i + 1) % 5], top, 0.36f, 0.33f, 0.30f);
        addTri(m, ring[(i + 1) % 5], ring[i], bot, 0.25f, 0.23f, 0.21f);
    }
    return finalizeDmgGeo(m);
}

} // namespace

DamageStateSystem::DamageStateSystem(const MapLoader *loader, QObject *parent)
    : QObject(parent), m_loader(loader) {
    m_craterBatch.reserve(kMaxDamageSites);
    m_wreckBatch.reserve(kMaxDamageSites);
    m_rubbleBatch.reserve(kMaxDamageSites);
    m_facadeBatch.reserve(kMaxDamageSites);
}

void DamageStateSystem::initialize(GameManager *gm, MissionSystem *missions, VfxSystem *vfx) {
    m_gm = gm;
    m_missions = missions;
    m_vfx = vfx;

    buildGeometries();
    m_craterInst = new PropInstancing();
    m_wreckInst = new PropInstancing();
    m_rubbleInst = new PropInstancing();
    m_facadeDmgInst = new PropInstancing();
    for (auto *p : {m_craterInst, m_wreckInst, m_rubbleInst, m_facadeDmgInst}) {
        QJSEngine::setObjectOwnership(p, QJSEngine::CppOwnership);
    }
    generateDeterministicSites();
}

void DamageStateSystem::buildGeometries() {
    {
        MeshData m;
        addTri(m, {-0.5f, 0,  0.5f}, { 0.5f, 0,  0.5f}, { 0.5f, 0, -0.5f}, 1, 1, 1, {0, 0}, {1, 0}, {1, 1});
        addTri(m, {-0.5f, 0,  0.5f}, { 0.5f, 0, -0.5f}, {-0.5f, 0, -0.5f}, 1, 1, 1, {0, 0}, {1, 1}, {0, 1});
        m_craterGeo = finalizeDmgGeo(m);
    }
    {
        MeshData m;
        addTri(m, {-0.5f, -0.5f, 0}, { 0.5f, -0.5f, 0}, { 0.5f,  0.5f, 0}, 1, 1, 1, {0, 0}, {1, 0}, {1, 1});
        addTri(m, {-0.5f, -0.5f, 0}, { 0.5f,  0.5f, 0}, {-0.5f,  0.5f, 0}, 1, 1, 1, {0, 0}, {1, 1}, {0, 1});
        m_facadeDmgGeo = finalizeDmgGeo(m);
    }
    m_wreckGeo = makeWreckGeo();
    m_rubbleGeo = makeIrregularRubbleGeo();
}

void DamageStateSystem::generateDeterministicSites() {
    m_sites.clear();
    if (!m_loader) return;

    const auto &edges = m_loader->mapData().edges();
    uint32_t rng = m_seed;
    auto rf = [&](float lo, float hi) {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return lo + (hi - lo) * (static_cast<float>(rng & 0x00FFFFFFu) / static_cast<float>(0x01000000u));
    };

    for (int ei = 0; ei < edges.size() && static_cast<int>(m_sites.size()) < kMaxDamageSites; ei += 11) {
        const RoadEdge &e = edges[ei];
        if (e.points.size() < 2) continue;
        if (e.highway != QLatin1String("primary") && e.highway != QLatin1String("secondary") && e.highway != QLatin1String("tertiary")) {
            continue;
        }
        const QPointF &p0 = e.points[0];
        const QPointF &p1 = e.points[1];
        const float mx = static_cast<float>(0.5 * (p0.x() + p1.x()));
        const float my = static_cast<float>(0.5 * (p0.y() + p1.y()));
        const float wz = -my;

        // Keep JU shelter yard calm & clean
        if (mx >= -125.0f && mx <= 15.0f && wz >= -245.0f && wz <= -135.0f) continue;

        const float dx = static_cast<float>(p1.x() - p0.x());
        const float dz = static_cast<float>(-(p1.y() - p0.y()));
        const float l = std::max(1.0f, std::hypot(dx, dz));
        const float nx = -dz / l, nz = dx / l;
        // Place rubble/wrecks on road shoulder (6.5 m off centreline) so main route stays passable
        const float side = (m_sites.size() % 2 == 0) ? 1.0f : -1.0f;

        DamageSite s;
        s.pos = QVector3D(mx + nx * side * 6.5f, 0.03f, wz + nz * side * 6.5f);
        s.yawDeg = std::atan2(dx, dz) * 180.0f / kPi;
        s.scale = rf(0.85f, 1.45f);
        s.hasCrater = true;
        s.hasWreck = (m_sites.size() % 3 == 0);
        s.hasFacade = (m_sites.size() % 2 == 0);
        s.hasFire = (m_sites.size() % 4 == 0);
        m_sites.push_back(s);
    }
}

int DamageStateSystem::targetCountForAct(int act) const {
    if (act < 0) return 0;
    if (act == 0) return 10;
    if (act == 1) return 30;
    if (act == 2) return 60;
    if (act == 3) return 90;
    return 120;
}

void DamageStateSystem::setActLevel(int actLevel) {
    const int clamped = std::clamp(actLevel, -1, 4);
    if (m_actLevel != clamped) {
        m_actLevel = clamped;
        m_activeSiteCount = std::min(static_cast<int>(m_sites.size()), targetCountForAct(m_actLevel));
        m_lodTimer = 0.0f;
        emit damageChanged();
    }
}

QJsonObject DamageStateSystem::toJson() const {
    QJsonObject o;
    o[QStringLiteral("actLevel")] = m_actLevel;
    o[QStringLiteral("siteCount")] = m_activeSiteCount;
    o[QStringLiteral("seed")] = static_cast<qint64>(m_seed);
    return o;
}

void DamageStateSystem::fromJson(const QJsonObject &obj) {
    m_seed = static_cast<uint32_t>(obj.value(QStringLiteral("seed")).toInteger(0xDA4A6E01u));
    generateDeterministicSites();
    setActLevel(obj.value(QStringLiteral("actLevel")).toInt(0));
}

void DamageStateSystem::tick(float dt, const QVector3D &camPos) {
    if (dt <= 0.0f) return;

    int targetAct = -1;
    if (m_gm && m_gm->state() == GameManager::Playing) {
        if (m_missions) {
            const QString act = m_missions->actName().toUpper();
            if (act.contains(QLatin1String("4"))) targetAct = 4;
            else if (act.contains(QLatin1String("3"))) targetAct = 3;
            else if (act.contains(QLatin1String("2"))) targetAct = 2;
            else if (act.contains(QLatin1String("1"))) targetAct = 1;
            else targetAct = 0;
        } else {
            targetAct = 0;
        }
    }
    setActLevel(targetAct);

    m_lodTimer -= dt;
    if (m_lodTimer > 0.0f) return;
    m_lodTimer = 0.35f; // Update LOD batches at ~3 Hz for rock-solid 60+ FPS

    m_craterBatch.clear();
    m_wreckBatch.clear();
    m_rubbleBatch.clear();
    m_facadeBatch.clear();

    const int count = m_activeSiteCount;
    int firesSpawned = 0;

    for (int i = 0; i < count; ++i) {
        DamageSite &s = m_sites[i];
        const float dSq = (s.pos - camPos).lengthSquared();
        if (dSq > 900.0f * 900.0f) continue;

        if (s.hasCrater) {
            PropInstanceSpec cr;
            cr.pos = s.pos;
            cr.scale = QVector3D(6.5f * s.scale, 1.0f, 6.5f * s.scale);
            cr.euler = QVector3D(0.0f, s.yawDeg, 0.0f);
            cr.color = QColor(30, 26, 24, 220);
            m_craterBatch.push_back(cr);
        }

        PropInstanceSpec rb;
        rb.pos = s.pos + QVector3D(1.4f, 0.0f, 0.8f);
        rb.scale = QVector3D(1.5f * s.scale, 1.1f * s.scale, 1.4f * s.scale);
        rb.euler = QVector3D(0.0f, s.yawDeg + 25.0f, 0.0f);
        m_rubbleBatch.push_back(rb);

        if (s.hasWreck) {
            PropInstanceSpec wk;
            wk.pos = s.pos;
            wk.scale = QVector3D(1.0f, 1.0f, 1.0f);
            wk.euler = QVector3D(0.0f, s.yawDeg + 18.0f, 4.0f);
            m_wreckBatch.push_back(wk);
        }

        if (s.hasFacade) {
            PropInstanceSpec fd;
            fd.pos = s.pos + QVector3D(0.0f, 3.2f, 0.0f);
            fd.scale = QVector3D(4.6f * s.scale, 3.8f * s.scale, 1.0f);
            fd.euler = QVector3D(0.0f, s.yawDeg + 90.0f, 0.0f);
            m_facadeBatch.push_back(fd);
        }

        if (s.hasFire && firesSpawned < kMaxVisibleFires && dSq < 480.0f * 480.0f && m_vfx) {
            ++firesSpawned;
            if (s.fireTimer <= 0.0f) {
                s.fireTimer = 5.5f;
                m_vfx->spawnFire(s.pos + QVector3D(0.0f, 0.5f, 0.0f), 1.0f, 4.5f);
                m_vfx->spawnSmoke(s.pos + QVector3D(0.0f, 1.6f, 0.0f), 1.2f, 5.5f);
            } else {
                s.fireTimer -= 0.35f;
            }
        }
    }

    m_visibleFireCount = firesSpawned;
    m_craterInst->setInstances(m_craterBatch);
    m_wreckInst->setInstances(m_wreckBatch);
    m_rubbleInst->setInstances(m_rubbleBatch);
    m_facadeDmgInst->setInstances(m_facadeBatch);
}
