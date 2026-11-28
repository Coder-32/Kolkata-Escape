#include "StreetFurniture.h"
#include "RailwaySystem.h"

#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QImage>
#include <QJSEngine>
#include <QPainter>
#include <QUrl>
#include <algorithm>
#include <cmath>

#ifndef KOLKATA_CACHE_DIR
#define KOLKATA_CACHE_DIR "cache"
#endif

namespace {

constexpr float kPi = 3.14159265358979323846f;

struct LinC {
    float r, g, b;
};

float toLin(float c) {
    return (c <= 0.04045f) ? (c / 12.92f) : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

LinC hexLinC(const char *hex) {
    QColor c(hex);
    return {toLin(static_cast<float>(c.redF())),
            toLin(static_cast<float>(c.greenF())),
            toLin(static_cast<float>(c.blueF()))};
}

void addBox(MeshData &mesh, float cx, float y0, float cz, float w, float h, float d, const LinC &col,
            float u0 = 0.0f, float u1 = 1.0f, float v0 = 0.0f, float v1 = 1.0f) {
    const float hx = w * 0.5f, hz = d * 0.5f, y1 = y0 + h;
    auto quad = [&](float x0, float ya, float z0, float x1, float yb, float z1,
                    float x2, float yc, float z2, float x3, float yd, float z3,
                    float nx, float ny, float nz, float s) {
        const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
        const float r = col.r * s, g = col.g * s, b = col.b * s;
        mesh.addVertex({x0, ya, z0, nx, ny, nz, u0, v0, r, g, b, 1});
        mesh.addVertex({x1, yb, z1, nx, ny, nz, u1, v0, r, g, b, 1});
        mesh.addVertex({x2, yc, z2, nx, ny, nz, u1, v1, r, g, b, 1});
        mesh.addVertex({x3, yd, z3, nx, ny, nz, u0, v1, r, g, b, 1});
        mesh.addTriangle(base + 0, base + 1, base + 2);
        mesh.addTriangle(base + 0, base + 2, base + 3);
    };
    quad(cx - hx, y1, cz + hz, cx + hx, y1, cz + hz, cx + hx, y1, cz - hz, cx - hx, y1, cz - hz,  0,  1,  0, 1.00f);
    quad(cx - hx, y0, cz + hz, cx + hx, y0, cz + hz, cx + hx, y1, cz + hz, cx - hx, y1, cz + hz,  0,  0,  1, 0.94f);
    quad(cx + hx, y0, cz - hz, cx - hx, y0, cz - hz, cx - hx, y1, cz - hz, cx + hx, y1, cz - hz,  0,  0, -1, 0.94f);
    quad(cx + hx, y0, cz + hz, cx + hx, y0, cz - hz, cx + hx, y1, cz - hz, cx + hx, y1, cz + hz,  1,  0,  0, 0.90f);
    quad(cx - hx, y0, cz - hz, cx - hx, y0, cz + hz, cx - hx, y1, cz + hz, cx - hx, y1, cz - hz, -1,  0,  0, 0.90f);
}

void addCyl(MeshData &mesh, float cx, float y0, float cz, float rBot, float rTop, float h, int sides, const LinC &col) {
    const float y1 = y0 + h;
    for (int i = 0; i < sides; ++i) {
        const float a0 = (2.0f * kPi * i) / sides;
        const float a1 = (2.0f * kPi * (i + 1)) / sides;
        const float am = 0.5f * (a0 + a1);
        const float c0 = std::cos(a0), s0 = -std::sin(a0);
        const float c1 = std::cos(a1), s1 = -std::sin(a1);
        const float nx = std::cos(am), nz = -std::sin(am);
        const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
        mesh.addVertex({cx + rBot * c0, y0, cz + rBot * s0, nx, 0, nz, 0, 0, col.r * 0.92f, col.g * 0.92f, col.b * 0.92f, 1});
        mesh.addVertex({cx + rBot * c1, y0, cz + rBot * s1, nx, 0, nz, 1, 0, col.r * 0.92f, col.g * 0.92f, col.b * 0.92f, 1});
        mesh.addVertex({cx + rTop * c1, y1, cz + rTop * s1, nx, 0, nz, 1, 1, col.r, col.g, col.b, 1});
        mesh.addVertex({cx + rTop * c0, y1, cz + rTop * s0, nx, 0, nz, 0, 1, col.r, col.g, col.b, 1});
        mesh.addTriangle(base + 0, base + 1, base + 2);
        mesh.addTriangle(base + 0, base + 2, base + 3);
    }
    const uint32_t ctr = static_cast<uint32_t>(mesh.vertices.size());
    mesh.addVertex({cx, y1, cz, 0, 1, 0, 0.5f, 0.5f, col.r, col.g, col.b, 1});
    for (int i = 0; i <= sides; ++i) {
        const float a = (2.0f * kPi * i) / sides;
        mesh.addVertex({cx + rTop * std::cos(a), y1, cz - rTop * std::sin(a), 0, 1, 0, 0.5f, 0.5f, col.r, col.g, col.b, 1});
    }
    for (int i = 0; i < sides; ++i) {
        mesh.addTriangle(ctr, ctr + 1 + i, ctr + 2 + i);
    }
}

TileGeometry *makePropGeometry(const MeshData &mesh) {
    auto *g = new TileGeometry();
    QJSEngine::setObjectOwnership(g, QJSEngine::CppOwnership);
    g->setMeshData(mesh);
    g->setBounds(QVector3D(-8000.0f, -50.0f, -8000.0f), QVector3D(8000.0f, 200.0f, 8000.0f));
    g->update();
    return g;
}

float roadWidth(const RoadEdge &edge) {
    if (edge.lanes > 0) return static_cast<float>(edge.lanes) * 3.3f;
    switch (edge.highwayType) {
    case HighwayType::MotorwayTrunk: return 14.0f;
    case HighwayType::Primary:       return 12.0f;
    case HighwayType::Secondary:     return 9.0f;
    case HighwayType::Tertiary:      return 7.0f;
    case HighwayType::Residential:   return 5.0f;
    default:                         return (edge.highway == "unclassified") ? 5.0f : 3.0f;
    }
}

float ptSegDistSq(float px, float py, float ax, float ay, float bx, float by) {
    const float dx = bx - ax, dy = by - ay;
    const float lSq = dx * dx + dy * dy;
    if (lSq < 1e-8f) {
        return (px - ax) * (px - ax) + (py - ay) * (py - ay);
    }
    const float t = std::clamp(((px - ax) * dx + (py - ay) * dy) / lSq, 0.0f, 1.0f);
    const float ex = px - (ax + t * dx), ey = py - (ay + t * dy);
    return ex * ex + ey * ey;
}

} // namespace

PropInstancing::PropInstancing(QQuick3DObject *parent)
    : QQuick3DInstancing(parent) {
}

void PropInstancing::setInstances(const std::vector<PropInstanceSpec> &specs) {
    m_count = static_cast<int>(specs.size());
    m_buffer.resize(m_count * sizeof(InstanceTableEntry));

    QVector3D bMin(1e9f, -10.0f, 1e9f);
    QVector3D bMax(-1e9f, 100.0f, -1e9f);

    auto *entries = reinterpret_cast<InstanceTableEntry *>(m_buffer.data());
    for (int i = 0; i < m_count; ++i) {
        const auto &s = specs[i];
        entries[i] = calculateTableEntry(s.pos, s.scale, s.euler, s.color);
        bMin.setX(std::min(bMin.x(), s.pos.x() - 10.0f));
        bMin.setZ(std::min(bMin.z(), s.pos.z() - 10.0f));
        bMax.setX(std::max(bMax.x(), s.pos.x() + 10.0f));
        bMax.setZ(std::max(bMax.z(), s.pos.z() + 10.0f));
    }
    if (m_count > 0) {
        setShadowBoundsMinimum(bMin);
        setShadowBoundsMaximum(bMax);
    }
    markDirty();
}

QByteArray PropInstancing::getInstanceBuffer(int *instanceCount) {
    if (instanceCount) *instanceCount = m_count;
    return m_buffer;
}

StreetFurniture::StreetFurniture(const MapLoader *loader, QObject *parent)
    : QObject(parent), m_loader(loader) {
}

StreetFurniture::~StreetFurniture() {
    delete m_lampGeo;
    delete m_wireGeo;
    delete m_signalGeo;
    delete m_busShelterGeo;
    delete m_stallGeo;
    delete m_umbrellaGeo;
    for (auto *g : m_hoardingGeos) delete g;

    delete m_lampInst;
    delete m_wireInst;
    delete m_signalInst;
    delete m_busShelterInst;
    delete m_stallInst;
    delete m_umbrellaInst;
    delete m_streetTreeInst;
    for (auto *inst : m_hoardingInsts) delete inst;
}

void StreetFurniture::ensureHoardingTexture() {
    QString cacheRoot = QString::fromUtf8(KOLKATA_CACHE_DIR);
    QDir rootDir(cacheRoot);
    if (!rootDir.exists()) rootDir.mkpath(".");
    QDir dir(rootDir.filePath("textures/partB"));
    if (!dir.exists()) dir.mkpath(".");

    const QString outFile = dir.filePath("rooftop_hoardings.png");
    const QString stamp = dir.filePath(".hoardings_v1");
    m_hoardingTexUrl = QUrl::fromLocalFile(outFile).toString();
    if (QFileInfo::exists(outFile) && QFileInfo::exists(stamp)) return;

    QImage img(512, 512, QImage::Format_RGBA8888);
    img.fill(QColor("#2c3038"));
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    struct AdPanel {
        QColor bg, accent, fg;
        QString title, sub;
    };
    const AdPanel ads[4] = {
        {QColor("#8c2d2a"), QColor("#d9b35b"), QColor("#fff7e6"), "BENGAL HANDLOOM HOUSE", "FINE COTTON & TANT SARIS"},
        {QColor("#1f4d7a"), QColor("#64a7e3"), QColor("#ffffff"), "EASTERN ELECTRONICS", "HOME APPLIANCES & AUDIO"},
        {QColor("#2b5e3f"), QColor("#c9ad53"), QColor("#f7f4e8"), "KOLKATA TEA ESTATE", "DARJEELING & DOOARS BLEND"},
        {QColor("#4f386b"), QColor("#e39f49"), QColor("#faf6ff"), "METRO COACHING CENTRE", "SCIENCE • COMMERCE • ENGG"}
    };

    for (int i = 0; i < 4; ++i) {
        const int col = i % 2;
        const int row = i / 2;
        const int x = col * 256 + 6;
        const int y = row * 256 + 6;
        const int w = 244, h = 244;

        p.fillRect(x, y, w, h, ads[i].bg);
        p.fillRect(x, y + 168, w, 76, ads[i].accent);
        p.setPen(QPen(QColor("#e8ecf0"), 5));
        p.drawRect(x + 2, y + 2, w - 4, h - 4);

        p.setPen(ads[i].fg);
        p.setFont(QFont("SansSerif", 19, QFont::Bold));
        p.drawText(QRect(x + 14, y + 24, w - 28, 120), Qt::AlignCenter | Qt::TextWordWrap, ads[i].title);

        p.setPen(QColor("#1a1c20"));
        p.setFont(QFont("SansSerif", 11, QFont::DemiBold));
        p.drawText(QRect(x + 10, y + 178, w - 20, 56), Qt::AlignCenter | Qt::TextWordWrap, ads[i].sub);
    }
    p.end();
    img.save(outFile, "PNG");
    QFile sf(stamp);
    if (sf.open(QIODevice::WriteOnly)) sf.write("ok");
}

void StreetFurniture::buildUnitMeshes() {
    // 1. Street lamp post (6.5 m tall gooseneck, base at y=0, arm reaching toward +X road edge)
    {
        MeshData m;
        const LinC poleCol = hexLinC("#4a5159");
        const LinC lampHeadCol = hexLinC("#343940");
        const LinC glowCol = hexLinC("#ffe4a8");
        addCyl(m, 0, 0, 0, 0.13f, 0.08f, 6.4f, 6, poleCol);
        addBox(m, 0.65f, 6.22f, 0, 1.4f, 0.10f, 0.10f, poleCol);
        addBox(m, 1.32f, 6.14f, 0, 0.56f, 0.16f, 0.28f, lampHeadCol);
        addBox(m, 1.32f, 6.10f, 0, 0.44f, 0.05f, 0.22f, glowCol);
        m.finalizeBounds();
        m_trisLamp = m.triangleCount();
        m_lampGeo = makePropGeometry(m);
    }

    // 2. Overhead wire (unit 1 m length centered along +Z, thickness 0.045 m)
    {
        MeshData m;
        const LinC cableCol = hexLinC("#1d1f23");
        addBox(m, 0, -0.02f, 0, 0.045f, 0.045f, 1.0f, cableCol);
        m.finalizeBounds();
        m_trisWire = m.triangleCount();
        m_wireGeo = makePropGeometry(m);
    }

    // 3. Traffic signal head (5.6 m gantry pole + cantilevered arm + 3-aspect head)
    {
        MeshData m;
        const LinC blackSteel = hexLinC("#222529");
        const LinC bandYellow = hexLinC("#d9ab32");
        addCyl(m, 0, 0, 0, 0.14f, 0.11f, 5.4f, 6, blackSteel);
        addBox(m, 0, 0.8f, 0, 0.30f, 0.9f, 0.30f, bandYellow);
        addBox(m, 1.3f, 5.20f, 0, 2.8f, 0.14f, 0.14f, blackSteel);
        // Signal housing box facing +Z & -Z
        addBox(m, 2.25f, 4.35f, 0, 0.46f, 1.15f, 0.34f, blackSteel);
        addBox(m, 2.25f, 5.18f, 0.19f, 0.20f, 0.20f, 0.04f, hexLinC("#e03828"));
        addBox(m, 2.25f, 4.86f, 0.19f, 0.20f, 0.20f, 0.04f, hexLinC("#eba82d"));
        addBox(m, 2.25f, 4.54f, 0.19f, 0.20f, 0.20f, 0.04f, hexLinC("#30c25c"));
        m.finalizeBounds();
        m_trisSignal = m.triangleCount();
        m_signalGeo = makePropGeometry(m);
    }

    // 4. Bus stop shelter (3.6 m wide along Z, 1.4 m deep along X, open facing -X road)
    {
        MeshData m;
        const LinC steelCol = hexLinC("#4c5661");
        const LinC blueRoof = hexLinC("#275d94");
        const LinC backPanel = hexLinC("#d9d6cc");
        const LinC benchCol = hexLinC("#855a3b");
        addBox(m, 0.6f, 0, -1.55f, 0.12f, 2.55f, 0.12f, steelCol);
        addBox(m, 0.6f, 0,  1.55f, 0.12f, 2.55f, 0.12f, steelCol);
        addBox(m, 0.62f, 0.35f, 0, 0.08f, 1.95f, 3.0f, backPanel);
        addBox(m, 0.05f, 2.52f, 0, 1.65f, 0.14f, 3.65f, blueRoof);
        addBox(m, 0.30f, 0.45f, 0, 0.48f, 0.10f, 2.5f, benchCol);
        addBox(m, 0.30f, 0, -0.95f, 0.12f, 0.45f, 0.12f, steelCol);
        addBox(m, 0.30f, 0,  0.95f, 0.12f, 0.45f, 0.12f, steelCol);
        m.finalizeBounds();
        m_trisBusShelter = m.triangleCount();
        m_busShelterGeo = makePropGeometry(m);
    }

    // 5. Hawker stall (wooden roadside stall with crates & canvas top)
    {
        MeshData m;
        const LinC wood = hexLinC("#855c3c");
        const LinC crateA = hexLinC("#ba8447");
        const LinC crateB = hexLinC("#4e7d45");
        const LinC tarp = hexLinC("#3e6b8c");
        addBox(m, 0, 0, 0, 1.85f, 0.85f, 1.15f, wood);
        addBox(m, -0.42f, 0.85f, 0, 0.62f, 0.36f, 0.52f, crateA);
        addBox(m,  0.38f, 0.85f, 0, 0.65f, 0.30f, 0.56f, crateB);
        for (float px : {-0.85f, 0.85f}) {
            for (float pz : {-0.50f, 0.50f}) {
                addBox(m, px, 0.85f, pz, 0.07f, 1.35f, 0.07f, wood);
            }
        }
        addBox(m, 0, 2.18f, 0, 2.15f, 0.10f, 1.45f, tarp);
        m.finalizeBounds();
        m_trisStall = m.triangleCount();
        m_stallGeo = makePropGeometry(m);
    }

    // 6. Bazaar umbrella (pole + 6-sided canopy cone, white base tinted per instance)
    {
        MeshData m;
        const LinC poleCol = hexLinC("#45484d");
        const LinC whiteCloth = {0.95f, 0.95f, 0.95f};
        addCyl(m, 0, 0, 0, 0.05f, 0.04f, 2.35f, 5, poleCol);
        constexpr int sides = 6;
        constexpr float rad = 1.45f;
        const uint32_t apex = static_cast<uint32_t>(m.vertices.size());
        m.addVertex({0, 2.78f, 0, 0, 1, 0, 0.5f, 0.5f, whiteCloth.r, whiteCloth.g, whiteCloth.b, 1});
        for (int i = 0; i <= sides; ++i) {
            const float a = (2.0f * kPi * i) / sides;
            const float nx = std::cos(a), nz = -std::sin(a);
            const float shade = (i % 2 == 0) ? 1.0f : 0.78f;
            m.addVertex({nx * rad, 2.16f, nz * rad, nx * 0.6f, 0.8f, nz * 0.6f, 0, 0,
                         whiteCloth.r * shade, whiteCloth.g * shade, whiteCloth.b * shade, 1});
        }
        for (int i = 0; i < sides; ++i) {
            m.addTriangle(apex, apex + 1 + i, apex + 2 + i);
        }
        m.finalizeBounds();
        m_trisUmbrella = m.triangleCount();
        m_umbrellaGeo = makePropGeometry(m);
    }

    // 7. Rooftop hoarding frames (4 quadrant UV variants mapped onto rooftop_hoardings.png)
    for (int q = 0; q < 4; ++q) {
        MeshData m;
        const LinC white = {1, 1, 1};
        const LinC steel = hexLinC("#545960");
        const int col = q % 2;
        const int row = q / 2;
        const float u0 = col * 0.5f + 0.01f;
        const float u1 = (col + 1) * 0.5f - 0.01f;
        const float vTop = 1.0f - row * 0.5f - 0.01f;
        const float vBot = 1.0f - (row + 1) * 0.5f + 0.01f;

        // Steel frame legs
        addBox(m, -2.6f, 0, 0, 0.18f, 4.4f, 0.18f, steel, 0.0f, 0.02f, 0.0f, 0.02f);
        addBox(m,  2.6f, 0, 0, 0.18f, 4.4f, 0.18f, steel, 0.0f, 0.02f, 0.0f, 0.02f);
        addBox(m,  0.0f, 1.3f, 0, 5.4f, 0.16f, 0.14f, steel, 0.0f, 0.02f, 0.0f, 0.02f);

        // Front & back double-sided billboard faces
        const uint32_t fBase = static_cast<uint32_t>(m.vertices.size());
        m.addVertex({-3.6f, 1.4f,  0.12f, 0, 0, 1, u0, vBot, white.r, white.g, white.b, 1});
        m.addVertex({ 3.6f, 1.4f,  0.12f, 0, 0, 1, u1, vBot, white.r, white.g, white.b, 1});
        m.addVertex({ 3.6f, 4.5f,  0.12f, 0, 0, 1, u1, vTop, white.r, white.g, white.b, 1});
        m.addVertex({-3.6f, 4.5f,  0.12f, 0, 0, 1, u0, vTop, white.r, white.g, white.b, 1});
        m.addTriangle(fBase + 0, fBase + 1, fBase + 2);
        m.addTriangle(fBase + 0, fBase + 2, fBase + 3);

        const uint32_t bBase = static_cast<uint32_t>(m.vertices.size());
        m.addVertex({ 3.6f, 1.4f, -0.12f, 0, 0, -1, u0, vBot, white.r, white.g, white.b, 1});
        m.addVertex({-3.6f, 1.4f, -0.12f, 0, 0, -1, u1, vBot, white.r, white.g, white.b, 1});
        m.addVertex({-3.6f, 4.5f, -0.12f, 0, 0, -1, u1, vTop, white.r, white.g, white.b, 1});
        m.addVertex({ 3.6f, 4.5f, -0.12f, 0, 0, -1, u0, vTop, white.r, white.g, white.b, 1});
        m.addTriangle(bBase + 0, bBase + 1, bBase + 2);
        m.addTriangle(bBase + 0, bBase + 2, bBase + 3);

        m.finalizeBounds();
        m_trisHoarding = m.triangleCount();
        m_hoardingGeos[q] = makePropGeometry(m);
    }
}

void StreetFurniture::generateCityPlacements() {
    if (!m_loader) return;
    QElapsedTimer timer;
    timer.start();

    const MapData &data = m_loader->mapData();
    const ElevationSystem &elev = m_loader->elevationSystem();
    const auto &edges = data.edges();
    const auto &buildings = data.buildings();
    const auto &bInfos = m_loader->buildingInfos();
    const auto &suppressed = m_loader->suppressedBuildings();
    const auto &grid = data.grid();

    const auto &waters = data.waterPolys();
    const auto &rails = data.railways();

    // Spatial distance checks against nearest buildings, crossing roads, water & railway tracks
    int railSiteSkippedProps = 0;
    auto isClearOfWaterAndRail = [&](float px, float py, float railClear) -> bool {
        if (RailwaySystem::isPointInJadavpurSite(px, py)) {
            ++railSiteSkippedProps;
            return false;
        }
        const float effectiveRailClear = std::max(railClear, 12.0f);
        QRectF rq(px - effectiveRailClear - 4.0f, py - effectiveRailClear - 4.0f,
                  (effectiveRailClear + 4.0f) * 2.0f, (effectiveRailClear + 4.0f) * 2.0f);
        int minCx, maxCx, minCy, maxCy;
        grid.getCellRange(rq, minCx, maxCx, minCy, maxCy);
        for (int cy = minCy; cy <= maxCy; ++cy) {
            for (int cx = minCx; cx <= maxCx; ++cx) {
                const int cellIdx = cy * grid.cols + cx;
                for (int wi : grid.waterPolyCells[cellIdx]) {
                    const auto &wp = waters[wi];
                    if (!wp.rings.isEmpty() && wp.bounds.contains(px, py)) {
                        if (wp.rings[0].containsPoint(QPointF(px, py), Qt::OddEvenFill)) {
                            return false;
                        }
                    }
                }
                for (int rli : grid.railwayCells[cellIdx]) {
                    const auto &rl = rails[rli];
                    if (rl.kind == "subway" || !rl.bounds.adjusted(-effectiveRailClear, -effectiveRailClear, effectiveRailClear, effectiveRailClear).contains(px, py)) {
                        continue;
                    }
                    const float rc = (rl.kind == "tram") ? railClear : effectiveRailClear;
                    const float rcSq = rc * rc;
                    for (int k = 0; k + 1 < rl.points.size(); ++k) {
                        if (ptSegDistSq(px, py,
                                        static_cast<float>(rl.points[k].x()), static_cast<float>(rl.points[k].y()),
                                        static_cast<float>(rl.points[k + 1].x()), static_cast<float>(rl.points[k + 1].y())) < rcSq) {
                            ++railSiteSkippedProps;
                            return false;
                        }
                    }
                }
            }
        }
        return true;
    };

    auto clearanceToBuildingsAndRoads = [&](float px, float py, int selfEdgeIdx,
                                            float &outBldDist, float &outRoadClear) {
        outBldDist = 1e6f;
        outRoadClear = 1e6f;
        QRectF qRect(px - 20.0f, py - 20.0f, 40.0f, 40.0f);
        int minCx, maxCx, minCy, maxCy;
        grid.getCellRange(qRect, minCx, maxCx, minCy, maxCy);

        for (int cy = minCy; cy <= maxCy; ++cy) {
            for (int cx = minCx; cx <= maxCx; ++cx) {
                const int cellIdx = cy * grid.cols + cx;
                for (int bi : grid.buildingCells[cellIdx]) {
                    const Building &bld = buildings[bi];
                    if (bld.rings.isEmpty() || !bld.bounds.adjusted(-12, -12, 12, 12).contains(px, py)) continue;
                    const QPolygonF &outer = bld.rings[0];
                    if (outer.containsPoint(QPointF(px, py), Qt::OddEvenFill)) {
                        outBldDist = 0.0f;
                        break;
                    }
                    const int n = outer.size();
                    for (int k = 0; k < n; ++k) {
                        const float d = std::sqrt(ptSegDistSq(
                            px, py,
                            static_cast<float>(outer[k].x()), static_cast<float>(outer[k].y()),
                            static_cast<float>(outer[(k + 1) % n].x()), static_cast<float>(outer[(k + 1) % n].y())));
                        outBldDist = std::min(outBldDist, d);
                    }
                }
                for (int ri : grid.roadCells[cellIdx]) {
                    if (ri == selfEdgeIdx) continue;
                    const RoadEdge &re = edges[ri];
                    if (re.bridge || re.tunnel || !re.bounds.adjusted(-16, -16, 16, 16).contains(px, py)) continue;
                    const float otherHw = roadWidth(re) * 0.5f;
                    const auto &pts = re.points;
                    for (int s = 0; s + 1 < pts.size(); ++s) {
                        const float d = std::sqrt(ptSegDistSq(
                            px, py,
                            static_cast<float>(pts[s].x()), static_cast<float>(pts[s].y()),
                            static_cast<float>(pts[s + 1].x()), static_cast<float>(pts[s + 1].y())));
                        outRoadClear = std::min(outRoadClear, d - otherHw);
                    }
                }
            }
        }
    };

    // 1. Lamp posts (every 30 m on primary/secondary & flyovers), overhead wires between lamps, and street trees (10..14 m)
    for (int ei = 0; ei < edges.size(); ++ei) {
        const RoadEdge &edge = edges[ei];
        if (edge.tunnel) continue;
        const bool isElevEdge = elev.isElevatedOrRampEdge(ei);
        const ElevationSystem::WayProfile *wpElev = elev.profileForEdge(ei);
        if (isElevEdge && wpElev && wpElev->skipMesh) continue;
        if (!isElevEdge && edge.bridge) continue;
        if (edge.highwayType != HighwayType::Primary &&
            edge.highwayType != HighwayType::Secondary &&
            !isElevEdge) continue;
        if (edge.points.size() < 2) continue;

        const float hw = roadWidth(edge) * 0.5f;
        const float targetFw = (edge.highwayType == HighwayType::Primary) ? 2.4f : 2.1f;

        // Walk polyline cumulatively
        std::vector<float> cum(edge.points.size(), 0.0f);
        for (int i = 1; i < edge.points.size(); ++i) {
            cum[i] = cum[i - 1] + static_cast<float>(std::hypot(
                edge.points[i].x() - edge.points[i - 1].x(),
                edge.points[i].y() - edge.points[i - 1].y()));
        }
        const float totalLen = cum.back();
        if (totalLen < 12.0f) continue;

        auto sampleAt = [&](float dist, float &ox, float &oy, float &ux, float &uy) {
            dist = std::clamp(dist, 0.0f, totalLen);
            for (int i = 0; i + 1 < edge.points.size(); ++i) {
                if (dist <= cum[i + 1] || i + 2 == edge.points.size()) {
                    const float segL = std::max(1e-4f, cum[i + 1] - cum[i]);
                    const float t = (dist - cum[i]) / segL;
                    const float ax = static_cast<float>(edge.points[i].x());
                    const float ay = static_cast<float>(edge.points[i].y());
                    const float bx = static_cast<float>(edge.points[i + 1].x());
                    const float by = static_cast<float>(edge.points[i + 1].y());
                    ox = ax + t * (bx - ax);
                    oy = ay + t * (by - ay);
                    ux = (bx - ax) / segL;
                    uy = (by - ay) / segL;
                    return;
                }
            }
        };

        // Lamp posts every 30 m (starting ~8 m in, skipping endpoints near busy junctions)
        QVector<QVector3D> leftPoles;
        QVector<QVector3D> rightPoles;
        int lampStepIdx = 0;
        for (float d = 10.0f; d <= totalLen - 8.0f; d += 30.0f, ++lampStepIdx) {
            float cx, cy, ux, uy;
            sampleAt(d, cx, cy, ux, uy);
            const int side = ((lampStepIdx % 2) == 0) ? 1 : -1;
            const float px = -uy * static_cast<float>(side);
            const float py = ux * static_cast<float>(side);
            const float lampOff = isElevEdge ? (hw + 0.50f) : (hw + 0.35f);
            const float lx = cx + px * lampOff;
            const float ly = cy + py * lampOff;

            float lampBaseY = 0.0f;
            if (isElevEdge) {
                lampBaseY = elev.edgeHeightAt(ei, d);
                if (lampBaseY < 0.35f) continue; // Near flush ground join, ground curb handles it
                if (wpElev && !wpElev->samples.empty()) {
                    bool hasWall = true;
                    for (size_t sk = 0; sk + 1 < wpElev->samples.size(); ++sk) {
                        if (d <= wpElev->samples[sk + 1].s || sk + 2 == wpElev->samples.size()) {
                            // Map side > 0 matches left normal (-uy, ux) in sample frame
                            hasWall = (side > 0) ? wpElev->samples[sk].leftParapet : wpElev->samples[sk].rightParapet;
                            break;
                        }
                    }
                    if (!hasWall) continue; // Never place lamp post inside a Y-junction / deck merge
                }
            } else {
                if (elev.isNearRampFootprint(lx, ly, 1.5f)) continue;
                float bDist = 0, rClear = 0;
                clearanceToBuildingsAndRoads(lx, ly, ei, bDist, rClear);
                if (bDist < 0.8f || rClear < 0.8f || !isClearOfWaterAndRail(lx, ly, 3.0f)) continue;
            }

            // Orient gooseneck arm inward toward road centerline: local +X = (-px, -py) in map -> (-px, 0, py) in 3D
            const float armInX = -px;
            const float armInZ = py;
            const float yawDeg = std::atan2(-armInZ, armInX) * 180.0f / kPi;

            PropInstanceSpec spec;
            spec.pos = QVector3D(lx, lampBaseY, -ly);
            spec.euler = QVector3D(0.0f, yawDeg, 0.0f);
            m_allLamps.push_back(spec);

            const QVector3D wireNode(lx, lampBaseY + 6.18f, -ly);
            if (side > 0) leftPoles.push_back(wireNode);
            else rightPoles.push_back(wireNode);
        }

        // Overhead wires along lanes between consecutive poles (also span across/along when consecutive on same side)
        auto linkWireList = [&](const QVector<QVector3D> &poles) {
            for (int k = 0; k + 1 < poles.size(); ++k) {
                const QVector3D &a = poles[k];
                const QVector3D &b = poles[k + 1];
                const QVector3D diff = b - a;
                const float len = diff.length();
                if (len < 10.0f || len > 72.0f) continue;

                const float horizLen = std::max(0.1f, std::hypot(diff.x(), diff.z()));
                const float yawDeg = std::atan2(diff.x(), diff.z()) * 180.0f / kPi;
                const float pitchDeg = -std::atan2(diff.y(), horizLen) * 180.0f / kPi;
                PropInstanceSpec wire;
                wire.pos = (a + b) * 0.5f;
                wire.scale = QVector3D(1.0f, 1.0f, len);
                wire.euler = QVector3D(pitchDeg, yawDeg, 0.0f);
                m_allWires.push_back(wire);
            }
        };
        linkWireList(leftPoles);
        linkWireList(rightPoles);

        // Street trees along footpath (10..14 m deterministic spacing, building >= 3.0 m away, never on carriageway)
        if (!isElevEdge) {
            const float startOff = 5.0f + static_cast<float>(ei % 5);
            for (int side : {1, -1}) {
                float d = startOff + (side < 0 ? 4.5f : 0.0f);
                while (d <= totalLen - 6.0f) {
                    const uint32_t h = static_cast<uint32_t>(ei) * 2654435761u ^ static_cast<uint32_t>(d * 10.0f) * 2246822519u;
                    const float step = 10.0f + static_cast<float>(h % 5u); // 10..14 m

                    float cx, cy, ux, uy;
                    sampleAt(d, cx, cy, ux, uy);
                    const float px = -uy * static_cast<float>(side);
                    const float py = ux * static_cast<float>(side);
                    const float treeOff = hw + std::min(targetFw - 0.35f, 1.25f);
                    const float tx = cx + px * treeOff;
                    const float ty = cy + py * treeOff;

                    float bDist = 0, rClear = 0;
                    clearanceToBuildingsAndRoads(tx, ty, ei, bDist, rClear);
                    // Must have footpath room outside carriageway, NO building within 3.0 m, and clear of water/rail/ramps
                    if (bDist >= 3.0f && rClear >= 1.6f && isClearOfWaterAndRail(tx, ty, 3.8f) &&
                        !elev.isNearRampFootprint(tx, ty, 1.8f)) {
                        // Check no duplicate natural/street tree too close (< 6 m)
                        bool nearOther = false;
                        QRectF tq(tx - 6.0f, ty - 6.0f, 12.0f, 12.0f);
                        int tMinX, tMaxX, tMinY, tMaxY;
                        grid.getCellRange(tq, tMinX, tMaxX, tMinY, tMaxY);
                        for (int cyy = tMinY; cyy <= tMaxY && !nearOther; ++cyy) {
                            for (int cxx = tMinX; cxx <= tMaxX && !nearOther; ++cxx) {
                                for (int ti : grid.treeCells[cyy * grid.cols + cxx]) {
                                    const QPointF &tp = data.trees()[ti].pos;
                                    if (std::hypot(tp.x() - tx, tp.y() - ty) < 5.5) {
                                        nearOther = true;
                                        break;
                                    }
                                }
                            }
                        }
                        if (!nearOther) {
                            m_allStreetTrees.emplace_back(tx, ty);
                        }
                    }
                    d += step;
                }
            }
        }
    }

    // Helper: orient point furniture item relative to nearest primary/secondary/tertiary road
    auto snapToNearestRoad = [&](float px, float py, float offsetFromCenterRatio,
                                 float extraOutsideCurb, bool &ok,
                                 QVector3D &outPos, float &outYawDeg) {
        ok = false;
        float bestDist = 1e6f;
        int bestEdge = -1;
        float bestNx = 0, bestNy = 1, bestUx = 1, bestUy = 0;
        float bestCx = px, bestCy = py;

        QRectF qRect(px - 28.0f, py - 28.0f, 56.0f, 56.0f);
        int minCx, maxCx, minCy, maxCy;
        grid.getCellRange(qRect, minCx, maxCx, minCy, maxCy);

        for (int cy = minCy; cy <= maxCy; ++cy) {
            for (int cx = minCx; cx <= maxCx; ++cx) {
                for (int ri : grid.roadCells[cy * grid.cols + cx]) {
                    const RoadEdge &re = edges[ri];
                    if (re.highwayType == HighwayType::Other) continue;
                    const auto &pts = re.points;
                    for (int s = 0; s + 1 < pts.size(); ++s) {
                        const float ax = static_cast<float>(pts[s].x());
                        const float ay = static_cast<float>(pts[s].y());
                        const float bx = static_cast<float>(pts[s + 1].x());
                        const float by = static_cast<float>(pts[s + 1].y());
                        const float dx = bx - ax, dy = by - ay;
                        const float lSq = dx * dx + dy * dy;
                        if (lSq < 1e-4f) continue;
                        const float t = std::clamp(((px - ax) * dx + (py - ay) * dy) / lSq, 0.0f, 1.0f);
                        const float cxp = ax + t * dx, cyp = ay + t * dy;
                        const float dist = std::hypot(px - cxp, py - cyp);
                        if (dist < bestDist) {
                            bestDist = dist;
                            bestEdge = ri;
                            const float segL = std::sqrt(lSq);
                            bestUx = dx / segL;
                            bestUy = dy / segL;
                            // Side vector toward original point
                            const float vx = px - cxp, vy = py - cyp;
                            const float rx = -bestUy, ry = bestUx;
                            const float sideSign = (vx * rx + vy * ry >= 0.0f) ? 1.0f : -1.0f;
                            bestNx = rx * sideSign;
                            bestNy = ry * sideSign;
                            bestCx = cxp;
                            bestCy = cyp;
                        }
                    }
                }
            }
        }
        if (bestEdge < 0) return;

        const float hw = roadWidth(edges[bestEdge]) * 0.5f;
        const float distOut = hw * offsetFromCenterRatio + extraOutsideCurb;
        const float wx = bestCx + bestNx * distOut;
        const float wy = bestCy + bestNy * distOut;
        // Arm/front points along +X -> (-bestNx, 0, bestNy)
        outPos = QVector3D(wx, 0.02f, -wy);
        outYawDeg = std::atan2(-bestNy, -bestNx) * 180.0f / kPi;
        ok = true;
    };

    // 2. Traffic signals (at 25 real OSM traffic_signals nodes)
    for (const auto &sig : data.trafficSignals()) {
        bool ok = false;
        QVector3D pos;
        float yaw = 0.0f;
        snapToNearestRoad(static_cast<float>(sig.pos.x()), static_cast<float>(sig.pos.y()),
                          1.0f, 0.35f, ok, pos, yaw);
        if (!ok) {
            pos = QVector3D(static_cast<float>(sig.pos.x()), 0.02f, static_cast<float>(-sig.pos.y()));
        }
        m_allSignals.push_back({pos, QVector3D(1, 1, 1), QVector3D(0, yaw, 0), QColor(255, 255, 255)});
    }

    // 3. Bus stop shelters (at 135 real OSM bus_stops nodes; open side is -X so rotate by +180 deg)
    for (const auto &bs : data.busStops()) {
        bool ok = false;
        QVector3D pos;
        float yaw = 0.0f;
        if (elev.isNearRampFootprint(static_cast<float>(bs.pos.x()), static_cast<float>(bs.pos.y()), 2.0f)) continue;
        snapToNearestRoad(static_cast<float>(bs.pos.x()), static_cast<float>(bs.pos.y()),
                          1.0f, 0.95f, ok, pos, yaw);
        if (!ok) {
            pos = QVector3D(static_cast<float>(bs.pos.x()), 0.15f, static_cast<float>(-bs.pos.y()));
        } else {
            pos.setY(0.16f); // sits right on footpath height
            yaw += 180.0f;
        }
        m_allBusShelters.push_back({pos, QVector3D(1, 1, 1), QVector3D(0, yaw, 0), QColor(255, 255, 255)});
    }

    // 4. Rooftop hoardings on taller (>= 4 floor) buildings along primary/secondary roads
    for (int bi = 0; bi < buildings.size(); ++bi) {
        if (bi < static_cast<int>(suppressed.size()) && suppressed[bi]) continue;
        const BuildingInfo &info = bInfos[bi];
        if (info.floors < 4 || info.area < 75.0f) continue;
        if ((info.idHash % 5u) != 0u) continue;

        const float bx = static_cast<float>(info.centroid.x());
        const float by = static_cast<float>(info.centroid.y());

        QRectF rq(bx - 35.0f, by - 35.0f, 70.0f, 70.0f);
        int minCx, maxCx, minCy, maxCy;
        grid.getCellRange(rq, minCx, maxCx, minCy, maxCy);

        bool nearMain = false;
        float roadNx = 0.0f, roadNy = 1.0f;
        for (int cy = minCy; cy <= maxCy && !nearMain; ++cy) {
            for (int cx = minCx; cx <= maxCx && !nearMain; ++cx) {
                for (int ri : grid.roadCells[cy * grid.cols + cx]) {
                    const RoadEdge &re = edges[ri];
                    if (re.highwayType != HighwayType::Primary && re.highwayType != HighwayType::Secondary) continue;
                    const auto &pts = re.points;
                    for (int s = 0; s + 1 < pts.size(); ++s) {
                        const float ax = static_cast<float>(pts[s].x()), ay = static_cast<float>(pts[s].y());
                        const float cx2 = static_cast<float>(pts[s + 1].x()), cy2 = static_cast<float>(pts[s + 1].y());
                        const float d = std::sqrt(ptSegDistSq(bx, by, ax, ay, cx2, cy2));
                        if (d < 34.0f) {
                            const float sl = std::max(1e-4f, std::hypot(cx2 - ax, cy2 - ay));
                            roadNx = -(cy2 - ay) / sl;
                            roadNy = (cx2 - ax) / sl;
                            nearMain = true;
                            break;
                        }
                    }
                    if (nearMain) break;
                }
            }
        }
        if (!nearMain) continue;

        const float yawDeg = std::atan2(roadNx, -roadNy) * 180.0f / kPi;
        const int quadSlot = static_cast<int>((info.idHash >> 9) % 4u);
        PropInstanceSpec hs;
        hs.pos = QVector3D(bx, info.height, -by);
        hs.euler = QVector3D(0.0f, yawDeg, 0.0f);
        m_allHoardings[quadSlot].push_back(hs);
    }

    // 5. Hawker stalls and colourful bazaar umbrellas near 8B terminal, Jadavpur station, Gariahat crossing & major crossings
    static const QColor kUmbrellaPalette[5] = {
        QColor("#c74234"), // crimson red
        QColor("#2c68a3"), // cobalt blue
        QColor("#d99c26"), // marigold yellow
        QColor("#387d4a"), // emerald green
        QColor("#d1652a")  // burnt orange
    };

    auto placeHawkerCluster = [&](float cx, float cy, float radius, int count, uint32_t seed) {
        for (int k = 0; k < count; ++k) {
            const uint32_t h = seed * 2654435761u + static_cast<uint32_t>(k) * 747796405u;
            const float ang = (2.0f * kPi * static_cast<float>(h & 0xFFu)) / 255.0f;
            const float rad = radius * (0.28f + 0.72f * static_cast<float>((h >> 8) & 0xFFu) / 255.0f);
            const float wx = cx + std::cos(ang) * rad;
            const float wy = cy + std::sin(ang) * rad;

            float bDist = 0, rClear = 0;
            clearanceToBuildingsAndRoads(wx, wy, -1, bDist, rClear);
            if (bDist < 1.2f || rClear < 1.2f || !isClearOfWaterAndRail(wx, wy, 5.2f) ||
                elev.isNearRampFootprint(wx, wy, 1.8f)) continue;
            // Also keep hawkers outside Jadavpur Station platforms/tracks box
            if (std::hypot(wx - 372.0f, wy - (-179.7f)) < 26.0f) continue;

            const float yawDeg = static_cast<float>((h >> 16) % 360u);
            m_allStalls.push_back({QVector3D(wx, 0.04f, -wy), QVector3D(1, 1, 1), QVector3D(0, yawDeg, 0), QColor(255, 255, 255)});
            if ((k % 2) == 0 || (h % 3u) != 0u) {
                m_allUmbrellas.push_back({QVector3D(wx + 0.6f, 0.04f, -wy + 0.4f),
                                          QVector3D(1, 1, 1),
                                          QVector3D((h % 5u) * 2.0f - 4.0f, yawDeg + 15.0f, 0.0f),
                                          kUmbrellaPalette[h % 5u]});
            }
        }
    };

    // High-density bazaar pockets matching real Kolkata hubs
    placeHawkerCluster(-86.1f, -114.9f, 34.0f, 22, 8001u);  // Jadavpur 8B terminal & market
    placeHawkerCluster(-126.0f, 138.0f, 22.0f, 8,  8002u);  // Near JU Gate 3 sidewalk edge
    placeHawkerCluster(356.0f, -172.0f, 28.0f, 16, 8003u);  // Jadavpur station approach
    placeHawkerCluster(-588.9f, 3068.6f, 44.0f, 32, 8004u); // Gariahat Crossing hawker market

    // Smaller clusters near busy bus stops & traffic signals
    for (int i = 0; i < data.trafficSignals().size(); ++i) {
        const QPointF &p = data.trafficSignals()[i].pos;
        placeHawkerCluster(static_cast<float>(p.x()), static_cast<float>(p.y()), 24.0f, 7, 9000u + i);
    }
    for (int i = 0; i < data.busStops().size(); i += 3) {
        const QPointF &p = data.busStops()[i].pos;
        placeHawkerCluster(static_cast<float>(p.x()), static_cast<float>(p.y()), 16.0f, 4, 9500u + i);
    }

    // Clear zone around car spawn point and Gate 3 driveway:
    // Remove every stall, umbrella, bus shelter, tree, lamp, and prop within 25 m of spawn
    // and within 6.0 m along the Gate 3 entrance driveway from (-138.4, -174.0) to (-94.0, -178.0)
    auto inSpawnClearZone = [](float x, float z) {
        if (std::hypot(x - (-138.4f), z - (-174.0f)) < 25.0f) return true;
        // Check distance to Gate 3 driveway segment
        const float ax = -138.4f, az = -174.0f;
        const float bx = -94.0f,  bz = -178.0f;
        const float abx = bx - ax, abz = bz - az;
        const float apx = x - ax,  apz = z - az;
        const float lenSq = abx * abx + abz * abz;
        if (lenSq > 0.001f) {
            const float t = std::max(0.0f, std::min(1.0f, (apx * abx + apz * abz) / lenSq));
            const float projX = ax + t * abx;
            const float projZ = az + t * abz;
            if (std::hypot(x - projX, z - projZ) < 6.0f) return true;
        }
        return false;
    };
    auto purgeClearZone = [&](std::vector<PropInstanceSpec> &vec) {
        vec.erase(std::remove_if(vec.begin(), vec.end(), [&](const PropInstanceSpec &s) {
            return inSpawnClearZone(s.pos.x(), s.pos.z());
        }), vec.end());
    };
    purgeClearZone(m_allLamps);
    purgeClearZone(m_allWires);
    purgeClearZone(m_allSignals);
    purgeClearZone(m_allBusShelters);
    purgeClearZone(m_allStalls);
    purgeClearZone(m_allUmbrellas);
    for (int q = 0; q < 4; ++q) {
        purgeClearZone(m_allHoardings[q]);
    }
    m_allStreetTrees.erase(std::remove_if(m_allStreetTrees.begin(), m_allStreetTrees.end(), [&](const QPointF &tp) {
        return inSpawnClearZone(static_cast<float>(tp.x()), static_cast<float>(-tp.y()));
    }), m_allStreetTrees.end());

    qInfo() << "[StreetFurniture] Citywide placements generated in" << timer.elapsed() << "ms:"
            << "lamps=" << m_allLamps.size()
            << "wires=" << m_allWires.size()
            << "signals=" << m_allSignals.size()
            << "busStops=" << m_allBusShelters.size()
            << "stalls=" << m_allStalls.size()
            << "umbrellas=" << m_allUmbrellas.size()
            << "streetTrees=" << m_allStreetTrees.size()
            << "| railSiteSkippedProps=" << railSiteSkippedProps;
}

void StreetFurniture::initialize() {
    ensureHoardingTexture();
    buildUnitMeshes();

    m_lampInst = new PropInstancing();
    m_wireInst = new PropInstancing();
    m_signalInst = new PropInstancing();
    m_busShelterInst = new PropInstancing();
    m_stallInst = new PropInstancing();
    m_umbrellaInst = new PropInstancing();
    m_streetTreeInst = new TreeInstancing();
    for (int i = 0; i < 4; ++i) m_hoardingInsts[i] = new PropInstancing();

    QJSEngine::setObjectOwnership(m_lampInst, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(m_wireInst, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(m_signalInst, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(m_busShelterInst, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(m_stallInst, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(m_umbrellaInst, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(m_streetTreeInst, QJSEngine::CppOwnership);
    for (auto *inst : m_hoardingInsts) QJSEngine::setObjectOwnership(inst, QJSEngine::CppOwnership);

    generateCityPlacements();
}

void StreetFurniture::updateCamera(float camX, float camY, float camZ) {
    const float dx = camX - m_lastUpdateX;
    const float dy = camY - m_lastUpdateY;
    const float dz = camZ - m_lastUpdateZ;
    if (!m_forceUpdate && dx * dx + dy * dy + dz * dz < 1.0f) return; // update every 1 m of camera travel
    m_forceUpdate = false;
    m_lastUpdateX = camX;
    m_lastUpdateY = camY;
    m_lastUpdateZ = camZ;

    auto filterProps = [&](const std::vector<PropInstanceSpec> &src, float maxRad, PropInstancing *dst, bool checkNearFade = false) -> int {
        const float rSq = maxRad * maxRad;
        std::vector<PropInstanceSpec> vis;
        vis.reserve(128);
        for (const auto &s : src) {
            const float vx = s.pos.x() - camX;
            const float vy = s.pos.y() - camY;
            const float vz = s.pos.z() - camZ;
            const float d2DSq = vx * vx + vz * vz;
            if (d2DSq <= rSq) {
                // If any object is within 1.5 m of camera, fade/cull it out
                if (checkNearFade) {
                    const float d3DSq = d2DSq + vy * vy;
                    if (d3DSq < 1.5f * 1.5f) {
                        continue;
                    }
                }
                vis.push_back(s);
            }
        }
        dst->setInstances(vis);
        return static_cast<int>(vis.size());
    };

    m_visLamps = filterProps(m_allLamps, 580.0f, m_lampInst);
    m_visWires = filterProps(m_allWires, 480.0f, m_wireInst);
    m_visSignals = filterProps(m_allSignals, 800.0f, m_signalInst);
    m_visBusShelters = filterProps(m_allBusShelters, 800.0f, m_busShelterInst);
    m_visStalls = filterProps(m_allStalls, 480.0f, m_stallInst, true);
    m_visUmbrellas = filterProps(m_allUmbrellas, 480.0f, m_umbrellaInst, true);

    m_visHoardings = 0;
    for (int q = 0; q < 4; ++q) {
        m_visHoardings += filterProps(m_allHoardings[q], 950.0f, m_hoardingInsts[q]);
    }

    // Street trees within 620 m (keeps visible streets lined cleanly at 60+ FPS with soft shadows)
    std::vector<QPointF> visTrees;
    visTrees.reserve(256);
    constexpr float kTreeRadSq = 620.0f * 620.0f;
    for (const QPointF &tp : m_allStreetTrees) {
        const float vx = static_cast<float>(tp.x()) - camX;
        const float vz = static_cast<float>(-tp.y()) - camZ;
        const float d2DSq = vx * vx + vz * vz;
        if (d2DSq <= kTreeRadSq) {
            // Near fade: tree crown spans y in [1.5, 6.0], if camera is within 1.5m, cull
            if (d2DSq < 1.5f * 1.5f && camY >= 1.0f && camY <= 6.5f) {
                continue;
            }
            visTrees.push_back(tp);
        }
    }
    m_streetTreeInst->setTrees(visTrees);
    m_visStreetTrees = static_cast<int>(visTrees.size());

    m_totalTriangles =
        m_visLamps * m_trisLamp +
        m_visWires * m_trisWire +
        m_visSignals * m_trisSignal +
        m_visBusShelters * m_trisBusShelter +
        m_visStalls * m_trisStall +
        m_visUmbrellas * m_trisUmbrella +
        m_visHoardings * m_trisHoarding +
        m_visStreetTrees * 204;

    emit countsChanged();
}

bool StreetFurniture::hitLampPost(float wx, float wz, float speedKmh, float dirX, float dirZ) {
    int bestIdx = -1;
    float bestDistSq = 2.25f; // within 1.5 m
    for (int i = 0; i < static_cast<int>(m_allLamps.size()); ++i) {
        const float dx = m_allLamps[i].pos.x() - wx;
        const float dz = m_allLamps[i].pos.z() - wz;
        const float d2 = dx * dx + dz * dz;
        if (d2 < bestDistSq) {
            bestDistSq = d2;
            bestIdx = i;
        }
    }
    if (bestIdx < 0) return false;

    for (const auto &existing : m_fallingLamps) {
        if (existing.lampIdx == bestIdx && existing.targetAngle > 45.0f) {
            return true; // Already fallen
        }
    }

    FallingLampAnim anim;
    anim.lampIdx = bestIdx;
    const float dLen = std::hypot(dirX, dirZ);
    anim.dirX = (dLen > 1e-4f) ? (dirX / dLen) : 0.0f;
    anim.dirZ = (dLen > 1e-4f) ? (dirZ / dLen) : 1.0f;
    // < 40 km/h dents/tilts (~10 deg); >= 60 km/h bends & falls (~84 deg); 40..60 bends (~32 deg)
    if (speedKmh >= 60.0f) {
        anim.targetAngle = 84.0f;
    } else if (speedKmh >= 40.0f) {
        anim.targetAngle = 32.0f;
    } else {
        anim.targetAngle = 10.0f;
    }
    m_fallingLamps.push_back(anim);
    m_forceUpdate = true;
    return true;
}

bool StreetFurniture::hitBreakableProp(float wx, float wz, float vx, float vz, QColor *outColor) {
    auto launchProp = [&](std::vector<PropInstanceSpec> &vec, bool isUmbrella) -> bool {
        int bestIdx = -1;
        float bestDistSq = 2.4f;
        for (int i = 0; i < static_cast<int>(vec.size()); ++i) {
            const float dx = vec[i].pos.x() - wx;
            const float dz = vec[i].pos.z() - wz;
            const float d2 = dx * dx + dz * dz;
            if (d2 < bestDistSq) {
                bestDistSq = d2;
                bestIdx = i;
            }
        }
        if (bestIdx < 0) return false;
        for (const auto &fp : m_flyingProps) {
            if (fp.isUmbrella == isUmbrella && fp.propIdx == bestIdx) return false; // Already flying
        }

        if (outColor) *outColor = vec[bestIdx].color;
        FlyingPropAnim anim;
        anim.isUmbrella = isUmbrella;
        anim.propIdx = bestIdx;
        anim.baseY = vec[bestIdx].pos.y();
        anim.vx = vx * 0.75f + (isUmbrella ? 2.5f : -2.0f);
        anim.vy = isUmbrella ? 6.5f : 5.2f;
        anim.vz = vz * 0.75f + (isUmbrella ? -2.0f : 2.5f);
        anim.vrx = 220.0f;
        anim.vry = 310.0f;
        anim.vrz = 180.0f;
        m_flyingProps.push_back(anim);
        m_forceUpdate = true;
        return true;
    };

    if (launchProp(m_allUmbrellas, true)) return true;
    if (launchProp(m_allStalls, false)) return true;
    return false;
}

void StreetFurniture::tick(float dt) {
    if (dt <= 0.0f || (m_fallingLamps.empty() && m_flyingProps.empty())) return;
    const float clampedDt = std::min(dt, 0.05f);
    bool changed = false;

    for (auto &fl : m_fallingLamps) {
        if (fl.done || fl.lampIdx < 0 || fl.lampIdx >= static_cast<int>(m_allLamps.size())) continue;
        fl.progress = std::min(1.0f, fl.progress + clampedDt / 0.55f);
        const float eased = fl.progress * fl.progress * (3.0f - 2.0f * fl.progress);
        const float ang = fl.targetAngle * eased;
        // Tilt lamp post along impact direction (Euler X/Z tilt)
        m_allLamps[fl.lampIdx].euler.setX(ang * fl.dirZ);
        m_allLamps[fl.lampIdx].euler.setZ(-ang * fl.dirX);
        if (fl.progress >= 1.0f) fl.done = true;
        changed = true;
    }

    for (auto &fp : m_flyingProps) {
        if (fp.done) continue;
        auto &vec = fp.isUmbrella ? m_allUmbrellas : m_allStalls;
        if (fp.propIdx < 0 || fp.propIdx >= static_cast<int>(vec.size())) {
            fp.done = true;
            continue;
        }
        PropInstanceSpec &spec = vec[fp.propIdx];
        fp.age += clampedDt;
        fp.vy -= 14.0f * clampedDt;
        spec.pos.setX(spec.pos.x() + fp.vx * clampedDt);
        spec.pos.setY(spec.pos.y() + fp.vy * clampedDt);
        spec.pos.setZ(spec.pos.z() + fp.vz * clampedDt);
        if (spec.pos.y() < fp.baseY) {
            spec.pos.setY(fp.baseY);
            if (fp.vy < -1.0f) {
                fp.vy = -fp.vy * 0.35f;
                fp.vx *= 0.68f;
                fp.vz *= 0.68f;
            } else {
                fp.vy = 0.0f;
                fp.vx *= 0.78f;
                fp.vz *= 0.78f;
            }
        }
        spec.euler.setX(spec.euler.x() + fp.vrx * clampedDt);
        spec.euler.setY(spec.euler.y() + fp.vry * clampedDt);
        spec.euler.setZ(spec.euler.z() + fp.vrz * clampedDt);
        if (fp.age > 2.2f) {
            fp.done = true;
        }
        changed = true;
    }

    if (changed) {
        m_forceUpdate = true;
    }
}
