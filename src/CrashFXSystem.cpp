#include "CrashFXSystem.h"

#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QJSEngine>
#include <QPainter>
#include <QPen>
#include <QUrl>
#include <algorithm>
#include <cmath>

#ifndef KOLKATA_CACHE_DIR
#define KOLKATA_CACHE_DIR "cache"
#endif

namespace {

constexpr int kMaxParticles = 420;
constexpr int kMaxSkids = 220;
constexpr float kPi = 3.14159265358979323846f;

TileGeometry *makeUnitCubeGeo() {
    MeshData m;
    // Unit cube [-0.5, 0.5]^3 with neutral white vertex color so instance color tints cleanly
    auto quad = [&](float x0, float y0, float z0,
                    float x1, float y1, float z1,
                    float x2, float y2, float z2,
                    float x3, float y3, float z3,
                    float nx, float ny, float nz) {
        const uint32_t base = static_cast<uint32_t>(m.vertices.size());
        m.addVertex({x0, y0, z0, nx, ny, nz, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f});
        m.addVertex({x1, y1, z1, nx, ny, nz, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f});
        m.addVertex({x2, y2, z2, nx, ny, nz, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f});
        m.addVertex({x3, y3, z3, nx, ny, nz, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f});
        m.addTriangle(base + 0, base + 1, base + 2);
        m.addTriangle(base + 0, base + 2, base + 3);
    };
    quad(-0.5f,  0.5f,  0.5f,  0.5f,  0.5f,  0.5f,  0.5f,  0.5f, -0.5f, -0.5f,  0.5f, -0.5f,  0,  1,  0);
    quad(-0.5f, -0.5f, -0.5f,  0.5f, -0.5f, -0.5f,  0.5f, -0.5f,  0.5f, -0.5f, -0.5f,  0.5f,  0, -1,  0);
    quad(-0.5f, -0.5f,  0.5f,  0.5f, -0.5f,  0.5f,  0.5f,  0.5f,  0.5f, -0.5f,  0.5f,  0.5f,  0,  0,  1);
    quad( 0.5f, -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, -0.5f,  0.5f, -0.5f,  0.5f,  0.5f, -0.5f,  0,  0, -1);
    quad( 0.5f, -0.5f,  0.5f,  0.5f, -0.5f, -0.5f,  0.5f,  0.5f, -0.5f,  0.5f,  0.5f,  0.5f,  1,  0,  0);
    quad(-0.5f, -0.5f, -0.5f, -0.5f, -0.5f,  0.5f, -0.5f,  0.5f,  0.5f, -0.5f,  0.5f, -0.5f, -1,  0,  0);
    m.finalizeBounds();

    auto *g = new TileGeometry();
    QJSEngine::setObjectOwnership(g, QJSEngine::CppOwnership);
    g->setMeshData(m);
    g->setBounds(QVector3D(-8000.0f, -50.0f, -8000.0f), QVector3D(8000.0f, 300.0f, 8000.0f));
    g->update();
    return g;
}

TileGeometry *makeIrregularShardGeo() {
    MeshData m;
    auto addTri = [&](const QVector3D &a, const QVector3D &b, const QVector3D &c, float shade) {
        QVector3D n = QVector3D::crossProduct(b - a, c - a);
        if (n.lengthSquared() < 1e-8f) n = QVector3D(0, 1, 0);
        else n.normalize();
        const uint32_t base = static_cast<uint32_t>(m.vertices.size());
        m.addVertex({a.x(), a.y(), a.z(), n.x(), n.y(), n.z(), 0.0f, 0.0f, shade, shade, shade, 1.0f});
        m.addVertex({b.x(), b.y(), b.z(), n.x(), n.y(), n.z(), 1.0f, 0.0f, shade, shade, shade, 1.0f});
        m.addVertex({c.x(), c.y(), c.z(), n.x(), n.y(), n.z(), 0.5f, 1.0f, shade, shade, shade, 1.0f});
        m.addTriangle(base, base + 1, base + 2);
    };
    const QVector3D top(0.12f, 0.65f, -0.05f);
    const QVector3D bot(-0.07f, -0.50f, 0.08f);
    const QVector3D ring[5] = {
        { 0.52f,  0.09f,  0.16f},
        { 0.11f, -0.13f,  0.55f},
        {-0.50f,  0.15f,  0.07f},
        {-0.20f, -0.07f, -0.48f},
        { 0.34f,  0.11f, -0.34f}
    };
    for (int i = 0; i < 5; ++i) {
        addTri(ring[i], ring[(i + 1) % 5], top, 0.92f);
        addTri(ring[(i + 1) % 5], ring[i], bot, 0.72f);
    }
    m.finalizeBounds();
    auto *g = new TileGeometry();
    QJSEngine::setObjectOwnership(g, QJSEngine::CppOwnership);
    g->setMeshData(m);
    g->setBounds(QVector3D(-8000.0f, -50.0f, -8000.0f), QVector3D(8000.0f, 300.0f, 8000.0f));
    g->update();
    return g;
}

TileGeometry *makeBillboardQuadGeo() {
    MeshData m;
    m.addVertex({-0.5f, -0.5f, 0.0f, 0, 0, 1, 0.0f, 0.0f, 1, 1, 1, 1});
    m.addVertex({ 0.5f, -0.5f, 0.0f, 0, 0, 1, 1.0f, 0.0f, 1, 1, 1, 1});
    m.addVertex({ 0.5f,  0.5f, 0.0f, 0, 0, 1, 1.0f, 1.0f, 1, 1, 1, 1});
    m.addVertex({-0.5f,  0.5f, 0.0f, 0, 0, 1, 0.0f, 1.0f, 1, 1, 1, 1});
    m.addTriangle(0, 1, 2);
    m.addTriangle(0, 2, 3);
    m.finalizeBounds();
    auto *g = new TileGeometry();
    QJSEngine::setObjectOwnership(g, QJSEngine::CppOwnership);
    g->setMeshData(m);
    g->setBounds(QVector3D(-8000.0f, -50.0f, -8000.0f), QVector3D(8000.0f, 300.0f, 8000.0f));
    g->update();
    return g;
}

} // namespace

CrashFXSystem::CrashFXSystem(QObject *parent)
    : QObject(parent) {
    m_particles.resize(kMaxParticles);
    m_skids.resize(kMaxSkids);
    m_debrisBatch.reserve(220);
    m_sparkBatch.reserve(140);
    m_smokeBatch.reserve(140);
    m_skidBatch.reserve(kMaxSkids);
}

void CrashFXSystem::initialize() {
    ensureCrackTexture();
    m_cubeGeo = makeUnitCubeGeo();
    m_shardGeo = makeIrregularShardGeo();
    m_quadGeo = makeBillboardQuadGeo();

    m_debrisInst = new PropInstancing();
    m_sparkInst = new PropInstancing();
    m_smokeInst = new PropInstancing();
    m_skidInst = new PropInstancing();

    QJSEngine::setObjectOwnership(m_debrisInst, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(m_sparkInst, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(m_smokeInst, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(m_skidInst, QJSEngine::CppOwnership);
}

float CrashFXSystem::randRange(float lo, float hi) {
    m_rng ^= m_rng << 13;
    m_rng ^= m_rng >> 17;
    m_rng ^= m_rng << 5;
    const float u = static_cast<float>(m_rng & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
    return lo + (hi - lo) * u;
}

void CrashFXSystem::ensureCrackTexture() {
    const QString dirPath = QStringLiteral(KOLKATA_CACHE_DIR "/textures");
    QDir().mkpath(dirPath);
    const QString texPath = dirPath + QStringLiteral("/windscreen_crack_v2.png");

    if (!QFileInfo::exists(texPath)) {
        constexpr int W = 512;
        constexpr int H = 256;
        QImage img(W, H, QImage::Format_ARGB32);
        img.fill(Qt::transparent);

        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);

        // Two starburst impact centres (driver-side right-hand-drive & passenger-side)
        auto drawStarburst = [&](float cx, float cy, int spokes, float maxRad, uint32_t seed) {
            uint32_t rng = seed;
            auto rf = [&](float lo, float hi) {
                rng ^= rng << 13;
                rng ^= rng >> 17;
                rng ^= rng << 5;
                float u = static_cast<float>(rng & 0xFFFFu) / 65536.0f;
                return lo + (hi - lo) * u;
            };

            // High-contrast refractive impact core (dark outline + icy white center)
            p.setPen(QPen(QColor(15, 23, 42, 220), 5.0));
            p.drawEllipse(QPointF(cx, cy), 5.0, 5.0);
            p.setPen(QPen(QColor(235, 248, 255, 245), 2.5));
            p.drawEllipse(QPointF(cx, cy), 4.0, 4.0);

            std::vector<QPointF> ringPts[4];
            const float ringRads[4] = {maxRad * 0.16f, maxRad * 0.36f, maxRad * 0.62f, maxRad * 0.92f};

            for (int i = 0; i < spokes; ++i) {
                const float baseAng = (2.0f * kPi * i) / spokes + rf(-0.14f, 0.14f);
                const float len = maxRad * rf(0.65f, 1.15f);
                QPointF prev(cx, cy);
                for (int s = 1; s <= 4; ++s) {
                    const float frac = static_cast<float>(s) / 4.0f;
                    const float ang = baseAng + rf(-0.16f, 0.16f);
                    const float r = std::min(len, ringRads[s - 1] * rf(0.86f, 1.12f));
                    QPointF pt(cx + std::cos(ang) * r, cy + std::sin(ang) * r * 0.72f);
                    // Dark refractive fracture core + bright specular edge (visible in daylight & night)
                    p.setPen(QPen(QColor(18, 26, 38, static_cast<int>(220 - frac * 70)),
                                  std::max(1.6, 3.8 - frac * 1.4)));
                    p.drawLine(prev, pt);
                    p.setPen(QPen(QColor(235, 248, 255, static_cast<int>(235 - frac * 80)),
                                  std::max(0.9, 1.9 - frac * 0.7)));
                    p.drawLine(prev + QPointF(0.7, 0.7), pt + QPointF(0.7, 0.7));
                    ringPts[s - 1].push_back(pt);
                    prev = pt;
                }
            }

            // Concentric spiderweb fracture arcs
            for (int rIdx = 0; rIdx < 3; ++rIdx) {
                const auto &pts = ringPts[rIdx];
                if (pts.size() < 3) continue;
                for (size_t i = 0; i < pts.size(); ++i) {
                    if (rf(0.0f, 1.0f) < 0.88f) {
                        p.setPen(QPen(QColor(18, 26, 38, 195 - rIdx * 35), 2.4 - rIdx * 0.4));
                        p.drawLine(pts[i], pts[(i + 1) % pts.size()]);
                        p.setPen(QPen(QColor(230, 245, 255, 200 - rIdx * 35), 1.1 - rIdx * 0.2));
                        p.drawLine(pts[i] + QPointF(0.6, 0.6), pts[(i + 1) % pts.size()] + QPointF(0.6, 0.6));
                    }
                }
            }
        };

        drawStarburst(W * 0.65f, H * 0.50f, 16, 175.0f, 0x13572468u);
        drawStarburst(W * 0.34f, H * 0.56f, 10, 95.0f,  0x24681357u);
        p.end();
        img.save(texPath);
    }

    m_crackTexUrl = QUrl::fromLocalFile(QFileInfo(texPath).absoluteFilePath()).toString();
}

void CrashFXSystem::spawnParticle(const Particle &p) {
    m_particles[m_particleCursor] = p;
    m_particles[m_particleCursor].active = true;
    m_particleCursor = (m_particleCursor + 1) % kMaxParticles;
}

void CrashFXSystem::clearAll() {
    for (auto &p : m_particles) p.active = false;
    for (auto &s : m_skids) s.active = false;
    m_debrisBatch.clear();
    m_sparkBatch.clear();
    m_smokeBatch.clear();
    m_skidBatch.clear();
    if (m_debrisInst) m_debrisInst->setInstances(m_debrisBatch);
    if (m_sparkInst) m_sparkInst->setInstances(m_sparkBatch);
    if (m_smokeInst) m_smokeInst->setInstances(m_smokeBatch);
    if (m_skidInst) m_skidInst->setInstances(m_skidBatch);
    m_activeParticles = 0;
    m_activeSkids = 0;
    emit countsChanged();
}

void CrashFXSystem::emitBuildingHit(float x, float y, float z, float nx, float nz, float intensity) {
    const int chips = static_cast<int>(std::clamp(10.0f + intensity * 22.0f, 8.0f, 32.0f));
    for (int i = 0; i < chips; ++i) {
        Particle p;
        p.kind = 0;
        p.x = x + randRange(-0.4f, 0.4f);
        p.y = y + randRange(0.25f, 1.15f);
        p.z = z + randRange(-0.4f, 0.4f);
        const float spd = randRange(2.5f, 8.0f) * (0.5f + intensity);
        p.vx = nx * spd + randRange(-3.0f, 3.0f);
        p.vy = randRange(2.0f, 7.5f) * (0.5f + intensity);
        p.vz = nz * spd + randRange(-3.0f, 3.0f);
        p.vrx = randRange(-360.0f, 360.0f);
        p.vry = randRange(-360.0f, 360.0f);
        p.vrz = randRange(-360.0f, 360.0f);
        const float sz = randRange(0.08f, 0.22f);
        p.sx = sz; p.sy = sz * randRange(0.5f, 1.0f); p.sz = sz;
        p.maxAge = randRange(0.9f, 1.8f);
        p.gravity = 15.0f;
        p.bounce = 0.35f;
        p.baseY = std::max(0.03f, y);
        // Brick & plaster chips
        p.color = (i % 3 == 0) ? QColor("#D8CFC4") : ((i % 2 == 0) ? QColor("#B85A40") : QColor("#9C4832"));
        spawnParticle(p);
    }

    // Dust puffs
    const int puffs = static_cast<int>(std::clamp(5.0f + intensity * 9.0f, 4.0f, 14.0f));
    for (int i = 0; i < puffs; ++i) {
        Particle p;
        p.kind = 2;
        p.x = x + randRange(-0.6f, 0.6f);
        p.y = y + randRange(0.3f, 1.2f);
        p.z = z + randRange(-0.6f, 0.6f);
        p.vx = nx * randRange(0.8f, 3.0f) + randRange(-1.5f, 1.5f);
        p.vy = randRange(0.8f, 2.5f);
        p.vz = nz * randRange(0.8f, 3.0f) + randRange(-1.5f, 1.5f);
        p.sx = p.sy = p.sz = randRange(0.26f, 0.48f);
        p.vrx = randRange(-60.0f, 60.0f);
        p.vry = randRange(-60.0f, 60.0f);
        p.vrz = randRange(-60.0f, 60.0f);
        p.maxAge = randRange(0.75f, 1.35f);
        p.gravity = -0.7f; // rises gently
        p.bounce = 0.0f;
        p.baseY = y;
        p.color = QColor(198, 188, 174, 115);
        spawnParticle(p);
    }
}

void CrashFXSystem::emitWallScrape(float x, float y, float z, float nx, float nz, float speedKmh) {
    const int sparks = (speedKmh > 45.0f) ? 5 : 3;
    for (int i = 0; i < sparks; ++i) {
        Particle p;
        p.kind = 1;
        p.x = x + randRange(-0.15f, 0.15f);
        p.y = y + randRange(0.35f, 0.85f);
        p.z = z + randRange(-0.15f, 0.15f);
        p.vx = nx * randRange(1.5f, 4.5f) + randRange(-2.5f, 2.5f);
        p.vy = randRange(1.2f, 4.8f);
        p.vz = nz * randRange(1.5f, 4.5f) + randRange(-2.5f, 2.5f);
        p.sx = 0.05f; p.sy = 0.05f; p.sz = 0.18f;
        p.maxAge = randRange(0.18f, 0.36f);
        p.gravity = 14.0f;
        p.bounce = 0.5f;
        p.baseY = std::max(0.03f, y);
        p.color = (i % 2 == 0) ? QColor("#FFE066") : QColor("#FF9F1C");
        spawnParticle(p);
    }
}

void CrashFXSystem::emitTreeHit(float x, float y, float z, float intensity) {
    // Falling leaves & twigs + bark chips
    const int count = static_cast<int>(std::clamp(16.0f + intensity * 20.0f, 14.0f, 36.0f));
    for (int i = 0; i < count; ++i) {
        Particle p;
        p.kind = 0;
        const bool isLeaf = (i % 3 != 0);
        p.x = x + randRange(-1.4f, 1.4f);
        p.y = y + (isLeaf ? randRange(2.4f, 4.6f) : randRange(0.6f, 1.6f));
        p.z = z + randRange(-1.4f, 1.4f);
        p.vx = randRange(-2.8f, 2.8f);
        p.vy = isLeaf ? randRange(-0.5f, 1.5f) : randRange(1.5f, 4.5f);
        p.vz = randRange(-2.8f, 2.8f);
        p.vrx = randRange(-240.0f, 240.0f);
        p.vry = randRange(-240.0f, 240.0f);
        p.vrz = randRange(-240.0f, 240.0f);
        if (isLeaf) {
            p.sx = 0.16f; p.sy = 0.03f; p.sz = 0.12f;
            p.gravity = 2.4f; // Leaves flutter slowly
            p.bounce = 0.05f;
            p.maxAge = randRange(1.4f, 2.4f);
            p.color = (i % 2 == 0) ? QColor("#3F7D20") : QColor("#65A30D");
        } else {
            p.sx = 0.08f; p.sy = 0.06f; p.sz = 0.22f; // Twig / bark chip
            p.gravity = 14.0f;
            p.bounce = 0.30f;
            p.maxAge = randRange(1.0f, 1.7f);
            p.color = QColor("#6B4423");
        }
        p.baseY = std::max(0.03f, y);
        spawnParticle(p);
    }
}

void CrashFXSystem::emitLampHit(float x, float y, float z, float intensity, bool sheared) {
    const int sparks = sheared ? 18 : 8;
    for (int i = 0; i < sparks; ++i) {
        Particle p;
        p.kind = 1;
        p.x = x + randRange(-0.2f, 0.2f);
        p.y = y + randRange(0.4f, 1.4f);
        p.z = z + randRange(-0.2f, 0.2f);
        p.vx = randRange(-5.5f, 5.5f) * (0.6f + intensity);
        p.vy = randRange(2.0f, 7.0f);
        p.vz = randRange(-5.5f, 5.5f) * (0.6f + intensity);
        p.sx = 0.06f; p.sy = 0.06f; p.sz = 0.22f;
        p.maxAge = randRange(0.25f, 0.55f);
        p.gravity = 16.0f;
        p.bounce = 0.55f;
        p.baseY = std::max(0.03f, y);
        p.color = (i % 2 == 0) ? QColor("#FFF3B0") : QColor("#FFAA00");
        spawnParticle(p);
    }
}

void CrashFXSystem::emitTrafficHit(float x, float y, float z, float intensity) {
    // Metal sparks
    const int sparks = static_cast<int>(std::clamp(8.0f + intensity * 12.0f, 6.0f, 18.0f));
    for (int i = 0; i < sparks; ++i) {
        Particle p;
        p.kind = 1;
        p.x = x; p.y = y + 0.65f; p.z = z;
        p.vx = randRange(-5.0f, 5.0f);
        p.vy = randRange(2.0f, 6.0f);
        p.vz = randRange(-5.0f, 5.0f);
        p.sx = 0.05f; p.sy = 0.05f; p.sz = 0.18f;
        p.maxAge = randRange(0.22f, 0.45f);
        p.gravity = 15.0f;
        p.bounce = 0.5f;
        p.baseY = std::max(0.03f, y);
        p.color = QColor("#FFD166");
        spawnParticle(p);
    }
    // Bumper / metal / trim pieces
    const int bits = static_cast<int>(std::clamp(4.0f + intensity * 8.0f, 4.0f, 12.0f));
    for (int i = 0; i < bits; ++i) {
        Particle p;
        p.kind = 0;
        p.x = x + randRange(-0.5f, 0.5f);
        p.y = y + 0.45f;
        p.z = z + randRange(-0.5f, 0.5f);
        p.vx = randRange(-4.5f, 4.5f);
        p.vy = randRange(2.5f, 6.5f);
        p.vz = randRange(-4.5f, 4.5f);
        p.vrx = randRange(-360.0f, 360.0f);
        p.vry = randRange(-360.0f, 360.0f);
        p.vrz = randRange(-360.0f, 360.0f);
        p.sx = randRange(0.14f, 0.34f);
        p.sy = 0.08f;
        p.sz = randRange(0.10f, 0.20f);
        p.maxAge = randRange(1.2f, 2.0f);
        p.gravity = 15.0f;
        p.bounce = 0.35f;
        p.baseY = std::max(0.03f, y);
        p.color = (i % 2 == 0) ? QColor("#CBD5E1") : QColor("#1E293B");
        spawnParticle(p);
    }
    emitGlassShatter(x, y + 0.9f, z, 10);
}

void CrashFXSystem::emitPropShatter(float x, float y, float z, float vx, float vz, const QColor &tint) {
    for (int i = 0; i < 12; ++i) {
        Particle p;
        p.kind = 0;
        p.x = x + randRange(-0.4f, 0.4f);
        p.y = y + randRange(0.2f, 1.0f);
        p.z = z + randRange(-0.4f, 0.4f);
        p.vx = vx * randRange(0.35f, 0.85f) + randRange(-3.5f, 3.5f);
        p.vy = randRange(3.0f, 7.5f);
        p.vz = vz * randRange(0.35f, 0.85f) + randRange(-3.5f, 3.5f);
        p.vrx = randRange(-400.0f, 400.0f);
        p.vry = randRange(-400.0f, 400.0f);
        p.vrz = randRange(-400.0f, 400.0f);
        p.sx = randRange(0.12f, 0.32f);
        p.sy = randRange(0.08f, 0.22f);
        p.sz = randRange(0.12f, 0.32f);
        p.maxAge = randRange(1.2f, 2.0f);
        p.gravity = 14.0f;
        p.bounce = 0.42f;
        p.baseY = std::max(0.03f, y);
        p.color = (i % 3 == 0) ? QColor("#A67C52") : tint;
        spawnParticle(p);
    }
}

void CrashFXSystem::emitGlassShatter(float x, float y, float z, int count) {
    for (int i = 0; i < count; ++i) {
        Particle p;
        p.kind = 0;
        p.x = x + randRange(-0.5f, 0.5f);
        p.y = y + randRange(-0.2f, 0.3f);
        p.z = z + randRange(-0.5f, 0.5f);
        p.vx = randRange(-4.0f, 4.0f);
        p.vy = randRange(1.2f, 4.5f);
        p.vz = randRange(-4.0f, 4.0f);
        p.vrx = randRange(-420.0f, 420.0f);
        p.vry = randRange(-420.0f, 420.0f);
        p.vrz = randRange(-420.0f, 420.0f);
        p.sx = 0.09f; p.sy = 0.02f; p.sz = 0.09f;
        p.maxAge = randRange(0.8f, 1.5f);
        p.gravity = 15.0f;
        p.bounce = 0.3f;
        p.baseY = std::max(0.03f, y - 0.8f);
        p.color = QColor("#B8E8FF");
        spawnParticle(p);
    }
}

void CrashFXSystem::emitEngineSmoke(float x, float y, float z, bool withFire) {
    Particle p;
    p.kind = 2;
    p.x = x + randRange(-0.22f, 0.22f);
    p.y = y + 0.12f;
    p.z = z + randRange(-0.22f, 0.22f);
    p.vx = randRange(-0.6f, 0.6f);
    p.vy = randRange(1.8f, 3.6f);
    p.vz = randRange(-0.6f, 0.6f);
    p.sx = p.sy = p.sz = withFire ? randRange(0.28f, 0.52f) : randRange(0.35f, 0.65f);
    p.maxAge = withFire ? randRange(0.35f, 0.65f) : randRange(0.75f, 1.25f);
    p.gravity = -1.2f;
    p.bounce = 0.0f;
    p.baseY = y;
    p.color = withFire
                  ? (((m_rng & 1u) == 0u) ? QColor(255, 102, 24, 230) : QColor(255, 200, 48, 220))
                  : QColor(58, 63, 72, 185);
    spawnParticle(p);
}

void CrashFXSystem::emitTyreSmoke(float x, float y, float z, float intensity) {
    Particle p;
    p.kind = 2;
    p.x = x + randRange(-0.18f, 0.18f);
    p.y = y + 0.10f;
    p.z = z + randRange(-0.18f, 0.18f);
    p.vx = randRange(-0.8f, 0.8f);
    p.vy = randRange(0.6f, 1.6f) * (0.5f + intensity);
    p.vz = randRange(-0.8f, 0.8f);
    p.sx = p.sy = p.sz = randRange(0.32f, 0.62f);
    p.maxAge = randRange(0.55f, 1.0f);
    p.gravity = -0.5f;
    p.bounce = 0.0f;
    p.baseY = y;
    p.color = QColor(220, 224, 230, 145);
    spawnParticle(p);
}

void CrashFXSystem::addSkidMark(float x, float y, float z, float yawDeg, float lengthM, float alpha) {
    SkidDecal &s = m_skids[m_skidCursor];
    s.active = true;
    s.x = x;
    s.y = y + 0.03f;
    s.z = z;
    s.yawDeg = yawDeg;
    s.lengthM = std::max(0.35f, lengthM);
    s.age = 0.0f;
    s.maxAge = 12.0f;
    s.baseAlpha = std::clamp(alpha, 0.2f, 0.85f);
    m_skidCursor = (m_skidCursor + 1) % kMaxSkids;
}

void CrashFXSystem::tick(float dt) {
    if (dt <= 0.0f) return;
    const float clampedDt = std::min(dt, 0.05f);

    m_debrisBatch.clear();
    m_sparkBatch.clear();
    m_smokeBatch.clear();
    m_skidBatch.clear();

    int aliveP = 0;
    for (Particle &p : m_particles) {
        if (!p.active) continue;
        p.age += clampedDt;
        if (p.age >= p.maxAge) {
            p.active = false;
            continue;
        }
        p.vy -= p.gravity * clampedDt;
        p.x += p.vx * clampedDt;
        p.y += p.vy * clampedDt;
        p.z += p.vz * clampedDt;

        if (p.bounce > 0.0f && p.y < p.baseY) {
            p.y = p.baseY;
            if (p.vy < -0.6f) {
                p.vy = -p.vy * p.bounce;
                p.vx *= 0.72f;
                p.vz *= 0.72f;
            } else {
                p.vy = 0.0f;
                p.vx *= 0.80f;
                p.vz *= 0.80f;
            }
        }

        p.rx += p.vrx * clampedDt;
        p.ry += p.vry * clampedDt;
        p.rz += p.vrz * clampedDt;

        const float lifeFrac = p.age / p.maxAge;
        const float shrink = (p.kind == 2) ? (1.0f + lifeFrac * 1.15f) : (1.0f - std::max(0.0f, lifeFrac - 0.65f) * 2.5f);
        const int alpha = static_cast<int>(p.color.alpha() * (1.0f - lifeFrac * lifeFrac));

        PropInstanceSpec spec;
        spec.pos = QVector3D(p.x, p.y, p.z);
        spec.scale = QVector3D(p.sx * shrink, p.sy * shrink, p.sz * shrink);
        spec.euler = QVector3D(p.rx, p.ry, p.rz);
        spec.color = QColor(p.color.red(), p.color.green(), p.color.blue(), std::clamp(alpha, 0, 255));

        if (p.kind == 0) m_debrisBatch.push_back(spec);
        else if (p.kind == 1) m_sparkBatch.push_back(spec);
        else m_smokeBatch.push_back(spec);
        ++aliveP;
    }

    int aliveS = 0;
    for (SkidDecal &s : m_skids) {
        if (!s.active) continue;
        s.age += clampedDt;
        if (s.age >= s.maxAge) {
            s.active = false;
            continue;
        }
        const float fade = 1.0f - (s.age / s.maxAge);
        PropInstanceSpec spec;
        spec.pos = QVector3D(s.x, s.y, s.z);
        spec.scale = QVector3D(0.24f, 0.015f, s.lengthM);
        spec.euler = QVector3D(0.0f, -s.yawDeg, 0.0f);
        spec.color = QColor(22, 24, 28, static_cast<int>(255.0f * s.baseAlpha * fade));
        m_skidBatch.push_back(spec);
        ++aliveS;
    }

    if (m_debrisInst) m_debrisInst->setInstances(m_debrisBatch);
    if (m_sparkInst) m_sparkInst->setInstances(m_sparkBatch);
    if (m_smokeInst) m_smokeInst->setInstances(m_smokeBatch);
    if (m_skidInst) m_skidInst->setInstances(m_skidBatch);

    if (aliveP != m_activeParticles || aliveS != m_activeSkids) {
        m_activeParticles = aliveP;
        m_activeSkids = aliveS;
        emit countsChanged();
    }
}
