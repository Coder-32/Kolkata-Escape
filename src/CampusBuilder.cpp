#include "CampusBuilder.h"
#include "MapLoader.h"
#include "earcut.hpp"

#include <QColor>
#include <QDebug>
#include <QJSEngine>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace {

constexpr float kPi = 3.14159265358979323846f;

struct LinCol {
    float r, g, b;
};

float srgbToLin(float c) {
    return (c <= 0.04045f) ? (c / 12.92f) : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

LinCol hexLin(const char *hex, float mul = 1.0f) {
    QColor c(hex);
    return {srgbToLin(static_cast<float>(c.redF())) * mul,
            srgbToLin(static_cast<float>(c.greenF())) * mul,
            srgbToLin(static_cast<float>(c.blueF())) * mul};
}

double ringSignedArea(const QPolygonF &ring) {
    const int n = ring.size();
    if (n < 3) return 0.0;
    double a = 0.0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        a += (ring[j].x() * ring[i].y()) - (ring[i].x() * ring[j].y());
    }
    return 0.5 * a;
}

template <int NumSubsets>
class CampusMeshBuilder {
public:
    void addTri(int slot, uint32_t i0, uint32_t i1, uint32_t i2) {
        m_buckets[slot].push_back(i0);
        m_buckets[slot].push_back(i1);
        m_buckets[slot].push_back(i2);
        for (uint32_t vi : {i0, i1, i2}) {
            const auto &v = m_mesh.vertices[vi];
            if (!m_subHas[slot]) {
                m_subMin[slot] = QVector3D(v.x, v.y, v.z);
                m_subMax[slot] = m_subMin[slot];
                m_subHas[slot] = true;
            } else {
                m_subMin[slot].setX(std::min(m_subMin[slot].x(), v.x));
                m_subMin[slot].setY(std::min(m_subMin[slot].y(), v.y));
                m_subMin[slot].setZ(std::min(m_subMin[slot].z(), v.z));
                m_subMax[slot].setX(std::max(m_subMax[slot].x(), v.x));
                m_subMax[slot].setY(std::max(m_subMax[slot].y(), v.y));
                m_subMax[slot].setZ(std::max(m_subMax[slot].z(), v.z));
            }
        }
    }

    void addQuad(int slot,
                 const VertexPNColor &v0, const VertexPNColor &v1,
                 const VertexPNColor &v2, const VertexPNColor &v3) {
        const uint32_t base = static_cast<uint32_t>(m_mesh.vertices.size());
        m_mesh.addVertex(v0);
        m_mesh.addVertex(v1);
        m_mesh.addVertex(v2);
        m_mesh.addVertex(v3);

        const float ax = v1.x - v0.x, ay = v1.y - v0.y, az = v1.z - v0.z;
        const float bx = v2.x - v0.x, by = v2.y - v0.y, bz = v2.z - v0.z;
        const float cx = ay * bz - az * by;
        const float cy = az * bx - ax * bz;
        const float cz = ax * by - ay * bx;
        if (cx * v0.nx + cy * v0.ny + cz * v0.nz >= 0.0f) {
            addTri(slot, base + 0, base + 1, base + 2);
            addTri(slot, base + 0, base + 2, base + 3);
        } else {
            addTri(slot, base + 0, base + 2, base + 1);
            addTri(slot, base + 0, base + 3, base + 2);
        }
    }

    // World oriented box at map (mx, my), elevation y0..y0+h, angle deg around Y
    void addBoxMap(int slot, float mx, float y0, float my,
                   float w, float h, float d, const LinCol &col, float yawDeg = 0.0f, float uvScale = 2.0f) {
        const float rad = yawDeg * kPi / 180.0f;
        const float c = std::cos(rad), s = std::sin(rad);
        const float hx = w * 0.5f, hz = d * 0.5f, y1 = y0 + h;
        const float wx = mx, wz = -my;

        auto pt = [&](float lx, float ly, float lz, float &ox, float &oy, float &oz) {
            ox = wx + lx * c + lz * s;
            oy = ly;
            oz = wz - lx * s + lz * c;
        };
        auto nrm = [&](float lx, float ly, float lz, float &nx, float &ny, float &nz) {
            nx = lx * c + lz * s;
            ny = ly;
            nz = -lx * s + lz * c;
        };
        auto face = [&](float x0, float yA, float z0,
                        float x1, float yB, float z1,
                        float x2, float yC, float z2,
                        float x3, float yD, float z3,
                        float fnx, float fny, float fnz, float shade, float uw, float vh) {
            float p0x, p0y, p0z, p1x, p1y, p1z, p2x, p2y, p2z, p3x, p3y, p3z, nx, ny, nz;
            pt(x0, yA, z0, p0x, p0y, p0z);
            pt(x1, yB, z1, p1x, p1y, p1z);
            pt(x2, yC, z2, p2x, p2y, p2z);
            pt(x3, yD, z3, p3x, p3y, p3z);
            nrm(fnx, fny, fnz, nx, ny, nz);
            const float r = col.r * shade, g = col.g * shade, b = col.b * shade;
            addQuad(slot,
                    {p0x, p0y, p0z, nx, ny, nz, 0,  0,  r, g, b, 1},
                    {p1x, p1y, p1z, nx, ny, nz, uw, 0,  r, g, b, 1},
                    {p2x, p2y, p2z, nx, ny, nz, uw, vh, r, g, b, 1},
                    {p3x, p3y, p3z, nx, ny, nz, 0,  vh, r, g, b, 1});
        };

        const float uW = w / uvScale, uD = d / uvScale, uH = h / uvScale;
        face(-hx, y1,  hz,  hx, y1,  hz,  hx, y1, -hz, -hx, y1, -hz,  0,  1,  0, 1.00f, uW, uD);
        face(-hx, y0,  hz,  hx, y0,  hz,  hx, y1,  hz, -hx, y1,  hz,  0,  0,  1, 0.95f, uW, uH);
        face( hx, y0, -hz, -hx, y0, -hz, -hx, y1, -hz,  hx, y1, -hz,  0,  0, -1, 0.90f, uW, uH);
        face( hx, y0,  hz,  hx, y0, -hz,  hx, y1, -hz,  hx, y1,  hz,  1,  0,  0, 0.93f, uD, uH);
        face(-hx, y0, -hz, -hx, y0,  hz, -hx, y1,  hz, -hx, y1, -hz, -1,  0,  0, 0.93f, uD, uH);
    }

    // Flat rectangular patch aligned in map (x, y) coords with rotation yawDeg around center
    void addRectPatchMap(int slot, float cx, float cy, float w, float h, float elevY,
                         const LinCol &col, float yawDeg = 0.0f, float uvScale = 4.0f) {
        const float rad = yawDeg * kPi / 180.0f;
        const float cr = std::cos(rad), sr = std::sin(rad);
        const float hw = w * 0.5f, hh = h * 0.5f;
        auto mpt = [&](float lx, float ly) -> QPointF {
            return {cx + lx * cr - ly * sr, cy + lx * sr + ly * cr};
        };
        const QPointF p0 = mpt(-hw, -hh);
        const QPointF p1 = mpt( hw, -hh);
        const QPointF p2 = mpt( hw,  hh);
        const QPointF p3 = mpt(-hw,  hh);
        const float uW = w / uvScale, vH = h / uvScale;
        addQuad(slot,
                {static_cast<float>(p0.x()), elevY, static_cast<float>(-p0.y()), 0, 1, 0, 0,  0,  col.r, col.g, col.b, 1},
                {static_cast<float>(p1.x()), elevY, static_cast<float>(-p1.y()), 0, 1, 0, uW, 0,  col.r, col.g, col.b, 1},
                {static_cast<float>(p2.x()), elevY, static_cast<float>(-p2.y()), 0, 1, 0, uW, vH, col.r, col.g, col.b, 1},
                {static_cast<float>(p3.x()), elevY, static_cast<float>(-p3.y()), 0, 1, 0, 0,  vH, col.r, col.g, col.b, 1});
    }

    void addCylinderMap(int slot, float mx, float y0, float my,
                        float radBot, float radTop, float h, int sides, const LinCol &col) {
        const float y1 = y0 + h;
        const float wx = mx, wz = -my;
        for (int i = 0; i < sides; ++i) {
            const float a0 = (2.0f * kPi * i) / sides;
            const float a1 = (2.0f * kPi * (i + 1)) / sides;
            const float c0 = std::cos(a0), s0 = std::sin(a0);
            const float c1 = std::cos(a1), s1 = std::sin(a1);
            const float am = 0.5f * (a0 + a1);
            const float nx = std::cos(am), nz = std::sin(am);
            addQuad(slot,
                    {wx + radBot * c0, y0, wz + radBot * s0, nx, 0, nz, 0, 0, col.r * 0.92f, col.g * 0.92f, col.b * 0.92f, 1},
                    {wx + radBot * c1, y0, wz + radBot * s1, nx, 0, nz, 1, 0, col.r * 0.92f, col.g * 0.92f, col.b * 0.92f, 1},
                    {wx + radTop * c1, y1, wz + radTop * s1, nx, 0, nz, 1, 1, col.r, col.g, col.b, 1},
                    {wx + radTop * c0, y1, wz + radTop * s0, nx, 0, nz, 0, 1, col.r, col.g, col.b, 1});
        }
        const uint32_t centerIdx = static_cast<uint32_t>(m_mesh.vertices.size());
        m_mesh.addVertex({wx, y1, wz, 0, 1, 0, 0.5f, 0.5f, col.r, col.g, col.b, 1});
        for (int i = 0; i <= sides; ++i) {
            const float a = (2.0f * kPi * i) / sides;
            m_mesh.addVertex({wx + radTop * std::cos(a), y1, wz - radTop * std::sin(a), 0, 1, 0,
                              0.5f, 0.5f, col.r, col.g, col.b, 1});
        }
        for (int i = 0; i < sides; ++i) {
            addTri(slot, centerIdx, centerIdx + 1 + i, centerIdx + 2 + i);
        }
    }

    // Ribbon segment in map coords with round junction discs
    void addRibbonMap(int slot, float ax, float ay, float bx, float by,
                      float yElev, float halfW, const LinCol &col, bool addCaps,
                      float uvScale = 2.0f, int capSegs = 8) {
        const float dx = bx - ax, dy = by - ay;
        const float len = std::hypot(dx, dy);
        if (len < 0.05f) return;
        const float dirX = dx / len, dirZ = -dy / len;
        const float px = -dirZ * halfW, pz = dirX * halfW;
        const float uLen = len / uvScale, vH = halfW / uvScale;
        const float ax3 = ax, az3 = -ay, bx3 = bx, bz3 = -by;

        addQuad(slot,
                {ax3 - px, yElev, az3 - pz, 0, 1, 0, 0,    -vH, col.r, col.g, col.b, 1},
                {ax3 + px, yElev, az3 + pz, 0, 1, 0, 0,     vH, col.r, col.g, col.b, 1},
                {bx3 + px, yElev, bz3 + pz, 0, 1, 0, uLen,  vH, col.r, col.g, col.b, 1},
                {bx3 - px, yElev, bz3 - pz, 0, 1, 0, uLen, -vH, col.r, col.g, col.b, 1});

        if (addCaps) {
            const float capY = yElev - 0.0002f;
            auto addDisc = [&](float cx, float cz) {
                const uint32_t cIdx = static_cast<uint32_t>(m_mesh.vertices.size());
                m_mesh.addVertex({cx, capY, cz, 0, 1, 0, cx / uvScale, -cz / uvScale, col.r, col.g, col.b, 1});
                for (int i = 0; i <= capSegs; ++i) {
                    const float a = (2.0f * kPi * i) / capSegs;
                    const float vx = cx + halfW * std::cos(a);
                    const float vz = cz - halfW * std::sin(a);
                    m_mesh.addVertex({vx, capY, vz, 0, 1, 0, vx / uvScale, -vz / uvScale, col.r, col.g, col.b, 1});
                }
                for (int i = 0; i < capSegs; ++i) {
                    addTri(slot, cIdx, cIdx + 1 + i, cIdx + 2 + i);
                }
            };
            addDisc(ax3, az3);
            addDisc(bx3, bz3);
        }
    }

    // Wall/trim quad along segment (ax, ay) -> (bx, by) with outward horizontal normal (nx, nz)
    void addWallQuadMap(int slot, float ax, float ay, float bx, float by,
                        float y0, float y1, float nx, float nz,
                        const LinCol &col, float u0 = 0.0f, float u1 = 1.0f, float v0 = 0.0f, float v1 = 1.0f) {
        addQuad(slot,
                {ax, y0, -ay, nx, 0, nz, u0, v0, col.r, col.g, col.b, 1},
                {bx, y0, -by, nx, 0, nz, u1, v0, col.r, col.g, col.b, 1},
                {bx, y1, -by, nx, 0, nz, u1, v1, col.r, col.g, col.b, 1},
                {ax, y1, -ay, nx, 0, nz, u0, v1, col.r, col.g, col.b, 1});
    }

    // Wall-mounted / pedestal crisp signboard from landmarks_signage.png (12 rows)
    // Outward normal in map space = (outX, outY) -> 3D (outX, 0, -outY)
    void addSignBoardMap(int slot, float cx, float cy, float y0,
                         float width, float height, float outX, float outY, int rowIdx) {
        const float L = std::hypot(outX, outY);
        if (L < 1e-4f) return;
        const float nx = outX / L, ny = outY / L;
        // Right tangent in map coords when viewer faces outward normal (Up x N_3d -> map (-ny, nx)):
        const float rx = -ny, ry = nx;
        const float hw = width * 0.5f;
        const float ax = cx - rx * hw, ay = cy - ry * hw;
        const float bx = cx + rx * hw, by = cy + ry * hw;

        constexpr float kRowH = 1.0f / 12.0f;
        const float vTop = 1.0f - static_cast<float>(rowIdx) * kRowH - 0.004f;
        const float vBot = 1.0f - static_cast<float>(rowIdx + 1) * kRowH + 0.004f;

        addQuad(slot,
                {ax, y0,          -ay, nx, 0, -ny, 0.01f, vBot, 1, 1, 1, 1},
                {bx, y0,          -by, nx, 0, -ny, 0.99f, vBot, 1, 1, 1, 1},
                {bx, y0 + height, -by, nx, 0, -ny, 0.99f, vTop, 1, 1, 1, 1},
                {ax, y0 + height, -ay, nx, 0, -ny, 0.01f, vTop, 1, 1, 1, 1});
    }

    // Triangulated horizontal polygon slab/roof from 2D ring (points oriented CCW in map XY)
    void addPolygonCap(int slot, const std::vector<std::array<double, 2>> &ccwRing,
                       float elevY, const LinCol &col, float uvScale = 6.0f) {
        if (ccwRing.size() < 3) return;
        std::vector<std::vector<std::array<double, 2>>> ecPoly{ccwRing};
        const uint32_t base = static_cast<uint32_t>(m_mesh.vertices.size());
        for (const auto &p : ccwRing) {
            const float x = static_cast<float>(p[0]);
            const float y = static_cast<float>(p[1]);
            m_mesh.addVertex({x, elevY, -y, 0, 1, 0, x / uvScale, y / uvScale, col.r, col.g, col.b, 1});
        }
        const std::vector<uint32_t> triIdx = mapbox::earcut<uint32_t>(ecPoly);
        for (size_t i = 0; i + 2 < triIdx.size(); i += 3) {
            uint32_t i0 = triIdx[i], i1 = triIdx[i + 1], i2 = triIdx[i + 2];
            const auto &p0 = ccwRing[i0];
            const auto &p1 = ccwRing[i1];
            const auto &p2 = ccwRing[i2];
            const double crossY = (p1[0] - p0[0]) * (p2[1] - p0[1]) - (p1[1] - p0[1]) * (p2[0] - p0[0]);
            if (crossY < 0.0) std::swap(i1, i2);
            addTri(slot, base + i0, base + i1, base + i2);
        }
    }

    MeshData finalize() {
        if (m_mesh.vertices.empty()) return m_mesh;
        m_mesh.subsets.resize(NumSubsets);
        for (int s = 0; s < NumSubsets; ++s) {
            const uint32_t offset = static_cast<uint32_t>(m_mesh.indices.size());
            if (m_buckets[s].empty()) {
                m_mesh.indices.push_back(0);
                m_mesh.indices.push_back(0);
                m_mesh.indices.push_back(0);
                const auto &v0 = m_mesh.vertices[0];
                const QVector3D p(v0.x, v0.y, v0.z);
                m_mesh.subsets[s] = {offset, 3, p, p};
            } else {
                m_mesh.indices.insert(m_mesh.indices.end(), m_buckets[s].begin(), m_buckets[s].end());
                m_mesh.subsets[s] = {offset, static_cast<uint32_t>(m_buckets[s].size()), m_subMin[s], m_subMax[s]};
            }
        }
        m_mesh.finalizeBounds();
        return std::move(m_mesh);
    }

private:
    MeshData m_mesh;
    std::array<std::vector<uint32_t>, NumSubsets> m_buckets;
    std::array<QVector3D, NumSubsets> m_subMin;
    std::array<QVector3D, NumSubsets> m_subMax;
    std::array<bool, NumSubsets> m_subHas{};
};

std::vector<std::array<double, 2>> toCleanCCWRing(const QPolygonF &ring) {
    std::vector<std::array<double, 2>> pts;
    pts.reserve(ring.size());
    for (const QPointF &p : ring) {
        if (!pts.empty() && std::hypot(pts.back()[0] - p.x(), pts.back()[1] - p.y()) < 0.05) {
            continue;
        }
        pts.push_back({p.x(), p.y()});
    }
    if (pts.size() > 1 && std::hypot(pts.front()[0] - pts.back()[0], pts.front()[1] - pts.back()[1]) < 0.05) {
        pts.pop_back();
    }
    if (pts.size() >= 3) {
        double area = 0.0;
        for (size_t i = 0, j = pts.size() - 1; i < pts.size(); j = i++) {
            area += pts[j][0] * pts[i][1] - pts[i][0] * pts[j][1];
        }
        if (area < 0.0) std::reverse(pts.begin(), pts.end());
    }
    return pts;
}

enum class CampusHeroKind {
    AurobindoBhavan,
    PrayuktiTower,
    ComputerScienceWing,
    ElectricalEngBlock,
    HighTensionAnnex,
    ChemicalEngDept
};

struct HeroSpec {
    CampusHeroKind kind;
    int floors;
    float floorH;
    float groundFloorH;
    LinCol wallMain;
    LinCol wallTrim;
    LinCol plinth;
    LinCol chhajja;
    LinCol windowGlass;
    LinCol windowFrame;
    LinCol pilaster;
    LinCol parapet;
    int roofSlot; // 2=terracotta, 3=concrete
    LinCol roofTint;
    float bayPitch;
    int signRow; // -1 if none
};

HeroSpec specForHero(CampusHeroKind kind) {
    switch (kind) {
    case CampusHeroKind::AurobindoBhavan:
        return {kind, 3, 3.85f, 4.5f,
                hexLin("#e3d8bf"), hexLin("#b46c4c"), hexLin("#947f6e"), hexLin("#d1c4a8"),
                hexLin("#1c2b33"), hexLin("#d8ccb2"), hexLin("#ebe1ca"), hexLin("#cfc3a7"),
                3, hexLin("#cac3b2"), 4.6f, 8};
    case CampusHeroKind::PrayuktiTower:
        return {kind, 6, 3.45f, 4.4f,
                hexLin("#cfd4d8"), hexLin("#536778"), hexLin("#697078"), hexLin("#bfc6cd"),
                hexLin("#204968"), hexLin("#9aa4ae"), hexLin("#dde2e6"), hexLin("#aeb6be"),
                3, hexLin("#babfb8"), 4.2f, 9};
    case CampusHeroKind::ComputerScienceWing:
        return {kind, 4, 3.45f, 4.1f,
                hexLin("#d9d6cc"), hexLin("#7c8791"), hexLin("#7a7d80"), hexLin("#c4c1b7"),
                hexLin("#233b4f"), hexLin("#a9aeb3"), hexLin("#e5e2d9"), hexLin("#b4b2a9"),
                3, hexLin("#c2c0b6"), 4.4f, -1};
    case CampusHeroKind::ElectricalEngBlock:
        return {kind, 3, 3.70f, 4.3f,
                hexLin("#a45946"), hexLin("#ddd2bd"), hexLin("#7a4a3d"), hexLin("#d2c7b1"),
                hexLin("#222c33"), hexLin("#cfc4ae"), hexLin("#d6cab2"), hexLin("#c8bba1"),
                2, hexLin("#9f5544"), 4.8f, 10};
    case CampusHeroKind::HighTensionAnnex:
        return {kind, 2, 4.20f, 4.8f,
                hexLin("#9b513f"), hexLin("#d8ceb9"), hexLin("#704439"), hexLin("#cfc4ad"),
                hexLin("#263038"), hexLin("#c2b8a3"), hexLin("#d1c5ae"), hexLin("#bfae93"),
                2, hexLin("#8e4a3b"), 4.5f, -1};
    case CampusHeroKind::ChemicalEngDept:
        return {kind, 3, 3.65f, 4.2f,
                hexLin("#dbd1bc"), hexLin("#a35744"), hexLin("#8b6352"), hexLin("#cabfa8"),
                hexLin("#20303a"), hexLin("#d6ccb7"), hexLin("#e4dbc7"), hexLin("#b5735c"),
                2, hexLin("#9d5443"), 4.6f, 11};
    }
    return {};
}

void buildHeroBuildingFromPolygon(CampusMeshBuilder<4> &mb,
                                    const Building &bld,
                                    const QPointF &centroid,
                                    CampusHeroKind kind) {
    if (bld.rings.isEmpty()) return;
    const auto ccw = toCleanCCWRing(bld.rings[0]);
    if (ccw.size() < 3) return;

    const HeroSpec s = specForHero(kind);
    const float totalH = s.groundFloorH + static_cast<float>(s.floors - 1) * s.floorH;
    const size_t n = ccw.size();

    // Find edge best facing the courtyard/street entrance for grand portico & signboard:
    // - Aurobindo Bhavan: faces north (+Y outward normal toward central green/road) OR south
    // - Prayukti Tower: faces west/south (-X, -Y outward toward Gate 2 driveway)
    // - Electrical Eng Block: faces west (-X toward Gate 1 / 8B) or north (+Y toward Aurobindo)
    // - Chemical Eng Dept: faces west (-X toward central lawn / Aurobindo)
    int bestSignEdge = -1;
    double bestSignScore = -1e9;
    QPointF signDirTarget(0.0, 1.0);
    if (kind == CampusHeroKind::AurobindoBhavan)         signDirTarget = QPointF(-0.34, 0.94);
    else if (kind == CampusHeroKind::PrayuktiTower)      signDirTarget = QPointF(0.94, 0.33);
    else if (kind == CampusHeroKind::ComputerScienceWing) signDirTarget = QPointF(-0.95, -0.32);
    else if (kind == CampusHeroKind::ElectricalEngBlock) signDirTarget = QPointF(-0.93, -0.36);
    else if (kind == CampusHeroKind::ChemicalEngDept)    signDirTarget = QPointF(-0.94, -0.35);

    for (size_t i = 0; i < n; ++i) {
        const auto &a = ccw[i];
        const auto &b = ccw[(i + 1) % n];
        const float dx = static_cast<float>(b[0] - a[0]);
        const float dy = static_cast<float>(b[1] - a[1]);
        const float len = std::hypot(dx, dy);
        if (len < 8.5f) continue;
        // CCW outer ring -> outward normal in map coords is (dy/len, -dx/len)
        const float outX = dy / len;
        const float outY = -dx / len;
        const float align = outX * static_cast<float>(signDirTarget.x()) +
                            outY * static_cast<float>(signDirTarget.y());
        const double score = align * 20.0 + std::min(len, 28.0f) * 0.45;
        if (score > bestSignScore) {
            bestSignScore = score;
            bestSignEdge = static_cast<int>(i);
        }
    }

    // Extrude articulated facade along every real OSM footprint edge
    for (size_t i = 0; i < n; ++i) {
        const auto &a = ccw[i];
        const auto &b = ccw[(i + 1) % n];
        const float ax = static_cast<float>(a[0]), ay = static_cast<float>(a[1]);
        const float bx = static_cast<float>(b[0]), by = static_cast<float>(b[1]);
        const float dx = bx - ax, dy = by - ay;
        const float len = std::hypot(dx, dy);
        if (len < 0.25f) continue;

        const float ux = dx / len, uy = dy / len;
        // Outward normal in 3D: (nx, 0, nz) where map outward is (uy, -ux) -> 3D (uy, 0, ux)
        const float nx = uy, nz = ux;
        const float outX = uy, outY = -ux;

        // 1. Continuous masonry base plinth + sill band
        const float pOut = 0.14f;
        mb.addWallQuadMap(0, ax + outX * pOut, ay + outY * pOut,
                             bx + outX * pOut, by + outY * pOut,
                             -0.06f, 0.85f, nx, nz, s.plinth);
        mb.addWallQuadMap(0, ax, ay, bx, by, 0.85f, totalH, nx, nz, s.wallMain, 0, len / 3.0f, 0, totalH / 3.0f);

        // Plinth top cap ledge
        mb.addQuad(0,
                   {ax, 0.85f, -ay, 0, 1, 0, 0, 0, s.wallTrim.r, s.wallTrim.g, s.wallTrim.b, 1},
                   {ax + outX * pOut, 0.85f, -(ay + outY * pOut), 0, 1, 0, 0, 1, s.wallTrim.r, s.wallTrim.g, s.wallTrim.b, 1},
                   {bx + outX * pOut, 0.85f, -(by + outY * pOut), 0, 1, 0, 1, 1, s.wallTrim.r, s.wallTrim.g, s.wallTrim.b, 1},
                   {bx, 0.85f, -by, 0, 1, 0, 1, 0, s.wallTrim.r, s.wallTrim.g, s.wallTrim.b, 1});

        // 2. Floor belt courses / cantilevered concrete chhajjas at every floor slab
        float yCursor = s.groundFloorH;
        for (int fl = 0; fl < s.floors; ++fl) {
            const float bandY = (fl == 0) ? s.groundFloorH : (s.groundFloorH + static_cast<float>(fl) * s.floorH);
            const bool isCornice = (fl == s.floors - 1);
            const float proj = isCornice ? 0.42f : 0.24f;
            const float bandTh = isCornice ? 0.34f : 0.20f;
            const LinCol &bCol = isCornice ? s.wallTrim : s.chhajja;

            const float eAx = ax + outX * proj, eAy = ay + outY * proj;
            const float eBx = bx + outX * proj, eBy = by + outY * proj;
            mb.addWallQuadMap(0, eAx, eAy, eBx, eBy, bandY - bandTh, bandY, nx, nz, bCol);
            // Underside soffit of belt/chhajja
            mb.addQuad(0,
                       {eAx, bandY - bandTh, -eAy, 0, -1, 0, 0, 0, bCol.r * 0.72f, bCol.g * 0.72f, bCol.b * 0.72f, 1},
                       {ax,  bandY - bandTh, -ay,  0, -1, 0, 0, 1, bCol.r * 0.72f, bCol.g * 0.72f, bCol.b * 0.72f, 1},
                       {bx,  bandY - bandTh, -by,  0, -1, 0, 1, 1, bCol.r * 0.72f, bCol.g * 0.72f, bCol.b * 0.72f, 1},
                       {eBx, bandY - bandTh, -eBy, 0, -1, 0, 1, 0, bCol.r * 0.72f, bCol.g * 0.72f, bCol.b * 0.72f, 1});
            // Top weather edge of belt
            mb.addQuad(0,
                       {ax,  bandY, -ay,  0, 1, 0, 0, 0, bCol.r * 1.04f, bCol.g * 1.04f, bCol.b * 1.04f, 1},
                       {eAx, bandY, -eAy, 0, 1, 0, 0, 1, bCol.r * 1.04f, bCol.g * 1.04f, bCol.b * 1.04f, 1},
                       {eBx, bandY, -eBy, 0, 1, 0, 1, 1, bCol.r * 1.04f, bCol.g * 1.04f, bCol.b * 1.04f, 1},
                       {bx,  bandY, -by,  0, 1, 0, 1, 0, bCol.r * 1.04f, bCol.g * 1.04f, bCol.b * 1.04f, 1});
            yCursor = bandY;
        }
        (void)yCursor;

        // 3. Rooftop parapet rim
        const float paraH = 0.88f;
        const float paraOut = 0.12f;
        mb.addWallQuadMap(0, ax + outX * paraOut, ay + outY * paraOut,
                             bx + outX * paraOut, by + outY * paraOut,
                             totalH, totalH + paraH, nx, nz, s.parapet);
        mb.addWallQuadMap(0, bx, by, ax, ay, totalH, totalH + paraH, -nx, -nz, s.wallTrim);
        mb.addQuad(0,
                   {ax, totalH + paraH, -ay, 0, 1, 0, 0, 0, s.parapet.r * 1.03f, s.parapet.g * 1.03f, s.parapet.b * 1.03f, 1},
                   {ax + outX * paraOut, totalH + paraH, -(ay + outY * paraOut), 0, 1, 0, 0, 1, s.parapet.r * 1.03f, s.parapet.g * 1.03f, s.parapet.b * 1.03f, 1},
                   {bx + outX * paraOut, totalH + paraH, -(by + outY * paraOut), 0, 1, 0, 1, 1, s.parapet.r * 1.03f, s.parapet.g * 1.03f, s.parapet.b * 1.03f, 1},
                   {bx, totalH + paraH, -by, 0, 1, 0, 1, 0, s.parapet.r * 1.03f, s.parapet.g * 1.03f, s.parapet.b * 1.03f, 1});

        // 4. Bay pilasters, deep windows, and sunshade hoods on edges >= 4.2 m
        if (len >= 4.2f) {
            const int numBays = std::max(1, static_cast<int>(std::floor((len - 0.8f) / s.bayPitch)));
            const float step = len / static_cast<float>(numBays);
            const float wallAngleDeg = std::atan2(dy, dx) * 180.0f / kPi;

            // Projecting vertical corner & bay pilasters (give genuine relief & shadow!)
            for (int p = 0; p <= numBays; ++p) {
                const float t = (static_cast<float>(p) * step);
                const float px = ax + ux * t + outX * 0.09f;
                const float py = ay + uy * t + outY * 0.09f;
                const float pilW = (p == 0 || p == numBays) ? 0.56f : 0.36f;
                mb.addBoxMap(0, px, 0.85f, py, pilW, totalH - 0.85f, 0.22f, s.pilaster, wallAngleDeg);
            }

            // Per-floor recessed window bays + chhajja sunshades
            for (int fl = 0; fl < s.floors; ++fl) {
                const float fBot = (fl == 0) ? 0.85f : (s.groundFloorH + static_cast<float>(fl - 1) * s.floorH);
                const float fH = (fl == 0) ? (s.groundFloorH - 0.85f) : s.floorH;
                const float winY0 = fBot + (fl == 0 ? 0.55f : 0.65f);
                const float winH = (kind == CampusHeroKind::PrayuktiTower)
                                   ? (fH - 1.05f)
                                   : std::min(1.85f, fH - 1.15f);
                const float winW = (kind == CampusHeroKind::PrayuktiTower)
                                   ? (step - 0.55f)
                                   : std::min(2.35f, step * 0.62f);

                for (int bIdx = 0; bIdx < numBays; ++bIdx) {
                    const float mid = (static_cast<float>(bIdx) + 0.5f) * step;
                    const float mx = ax + ux * mid + outX * 0.05f;
                    const float my = ay + uy * mid + outY * 0.05f;

                    // Outer window casing frame + glazing
                    mb.addBoxMap(0, mx, winY0 - 0.06f, my, winW + 0.22f, winH + 0.12f, 0.12f, s.windowFrame, wallAngleDeg);
                    mb.addBoxMap(0, mx + outX * 0.03f, winY0, my + outY * 0.03f, winW, winH, 0.09f, s.windowGlass, wallAngleDeg);

                    // Window mullions (vertical divider bar on wide bays)
                    if (winW >= 1.5f) {
                        mb.addBoxMap(0, mx + outX * 0.07f, winY0, my + outY * 0.07f, 0.09f, winH, 0.08f, s.windowFrame, wallAngleDeg);
                    }

                    // Individual chhajja sunshade over window on heritage buildings
                    if (kind != CampusHeroKind::PrayuktiTower) {
                        mb.addBoxMap(0, mx + outX * 0.22f, winY0 + winH + 0.04f, my + outY * 0.22f,
                                     winW + 0.42f, 0.13f, 0.44f, s.chhajja, wallAngleDeg);
                    }
                }
            }
        }

        // 5. Grand Portico Porch & Signboard on main entrance facade
        if (static_cast<int>(i) == bestSignEdge) {
            const float mx = 0.5f * (ax + bx), my = 0.5f * (ay + by);
            const float wallAngleDeg = std::atan2(dy, dx) * 180.0f / kPi;
            const float portW = std::min(16.0f, len * 0.58f);
            const float portD = (kind == CampusHeroKind::AurobindoBhavan) ? 4.4f : 3.4f;
            const float portCx = mx + outX * (portD * 0.5f);
            const float portCy = my + outY * (portD * 0.5f);

            // Stepped granite entrance stairs & plinth terrace
            mb.addBoxMap(0, portCx, -0.04f, portCy, portW + 1.6f, 0.36f, portD + 1.4f, s.plinth, wallAngleDeg);
            mb.addBoxMap(0, portCx, 0.32f, portCy, portW + 0.6f, 0.36f, portD + 0.6f, s.wallTrim, wallAngleDeg);

            // Portico columns supporting overhanging terrace slab / canopy
            const int cols = (portW >= 11.0f) ? 4 : 2;
            for (int cIdx = 0; cIdx < cols; ++cIdx) {
                const float frac = (cols == 1) ? 0.0f : (-0.5f + static_cast<float>(cIdx) / static_cast<float>(cols - 1));
                const float tx = frac * (portW - 1.2f);
                const float colMx = mx + ux * tx + outX * (portD - 0.55f);
                const float colMy = my + uy * tx + outY * (portD - 0.55f);
                if (kind == CampusHeroKind::PrayuktiTower) {
                    mb.addBoxMap(0, colMx, 0.68f, colMy, 0.52f, s.groundFloorH - 0.68f, 0.52f, s.pilaster, wallAngleDeg);
                } else {
                    mb.addCylinderMap(0, colMx, 0.68f, colMy, 0.30f, 0.25f, s.groundFloorH - 0.68f, 10, s.pilaster);
                    mb.addBoxMap(0, colMx, s.groundFloorH - 0.22f, colMy, 0.72f, 0.22f, 0.72f, s.wallTrim, wallAngleDeg);
                }
            }

            // Portico canopy / balcony slab
            const float canopyY = s.groundFloorH;
            mb.addBoxMap(0, portCx, canopyY, portCy, portW + 0.8f, 0.48f, portD + 0.4f, s.wallTrim, wallAngleDeg);
            // Portico balustrade railing on upper level
            mb.addBoxMap(0, portCx, canopyY + 0.48f, portCy, portW + 0.5f, 0.85f, portD + 0.1f, s.chhajja, wallAngleDeg);

            // Classical roof pediment medallion on Aurobindo Bhavan above portico
            if (kind == CampusHeroKind::AurobindoBhavan) {
                const float gableX = mx + outX * 0.45f;
                const float gableY = my + outY * 0.45f;
                mb.addBoxMap(0, gableX, totalH + paraH, gableY, 10.5f, 1.85f, 0.90f, s.pilaster, wallAngleDeg);
                mb.addBoxMap(0, gableX, totalH + paraH + 1.85f, gableY, 6.2f, 0.95f, 0.95f, s.wallTrim, wallAngleDeg);
                mb.addBoxMap(0, gableX + outX * 0.50f, totalH + paraH + 1.10f, gableY + outY * 0.50f,
                             1.15f, 1.15f, 0.18f, hexLin("#c49a38"), wallAngleDeg);
            }

            // Crisp architectural department/building signboard mounted proudly on portico fascia!
            if (s.signRow >= 0) {
                const float sbX = mx + outX * (portD + 0.28f);
                const float sbY = my + outY * (portD + 0.28f);
                const float signW = std::min(7.2f, portW * 0.68f);
                mb.addSignBoardMap(1, sbX, sbY, canopyY + 0.30f, signW, 1.12f, outX, outY, s.signRow);
            }
        }
    }

    // 6. Roof cap at exact OSM polygon using earcut
    mb.addPolygonCap(s.roofSlot, ccw, totalH + 0.04f, s.roofTint, 6.0f);

    // 7. Rooftop stairhead / lift penthouse or Northlight engineering skylight monitors
    // Only emit when centroid lies inside the actual roof polygon (avoids floating boxes in L/U courtyards)
    if (bld.rings[0].containsPoint(centroid, Qt::OddEvenFill)) {
        const float cx = static_cast<float>(centroid.x());
        const float cy = static_cast<float>(centroid.y());
        if (kind == CampusHeroKind::ElectricalEngBlock || kind == CampusHeroKind::HighTensionAnnex ||
            kind == CampusHeroKind::ChemicalEngDept) {
            mb.addBoxMap(0, cx, totalH + 0.04f, cy, 10.5f, 1.45f, 4.2f, s.wallTrim, 19.0f);
            mb.addBoxMap(s.roofSlot, cx, totalH + 1.49f, cy, 11.1f, 0.35f, 4.8f, s.roofTint, 19.0f);
        } else if (kind == CampusHeroKind::PrayuktiTower) {
            mb.addBoxMap(0, cx, totalH + 0.04f, cy, 9.0f, 2.8f, 7.5f, s.wallMain, 19.0f);
            mb.addBoxMap(3, cx, totalH + 2.84f, cy, 9.3f, 0.30f, 7.8f, s.roofTint, 19.0f);
        } else {
            mb.addBoxMap(0, cx, totalH + 0.04f, cy, 7.0f, 2.1f, 5.2f, s.pilaster, 19.0f);
        }
    }
}

bool nearAnyGateGap(float px, float py) {
    // Gate 1 (8B corner), Gate 2 (Prayukti/Aurobindo), Gate 3 (Main), Gate 4 (North Arts), Side Gate
    static const std::array<std::pair<float, float>, 5> kGaps = {{
        {-44.3f, -114.6f},
        {-74.7f,   29.5f},
        {-119.5f, 174.2f},
        {-195.8f, 348.9f},
        {-218.8f, 374.6f}
    }};
    for (const auto &g : kGaps) {
        if (std::hypot(px - g.first, py - g.second) < 9.5f) {
            return true;
        }
    }
    return false;
}

} // namespace

const QPolygonF &CampusBuilder::campusPolygon() {
    // Exact 50-vertex polygon of OSM way/119068217 ("Jadavpur University Main campus")
    // converted to project metres (ORIGIN_LAT=22.4967, ORIGIN_LON=88.3714).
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
        // Note final return segment back from (-174.8, 738.7) -> (-158.6, 702.2): add (-174.8, 738.7)
        p.reserve(52);
        for (const auto &pt : pts) {
            p.append(QPointF(pt.first, pt.second));
        }
        p.append(QPointF(-174.8, 738.7));
        return p;
    }();
    return kPoly;
}

bool CampusBuilder::isInsideCampus(const QPointF &mapPos) {
    return campusPolygon().containsPoint(mapPos, Qt::OddEvenFill);
}

bool CampusBuilder::isHeroCampusBuilding(const Building &bld, const QPointF &centroid) {
    if (!isInsideCampus(centroid)) return false;
    const QString nm = bld.name.toLower();
    if (nm.contains("aurobindo bhavan")) return true;
    if (nm.contains("doeacc")) return true;
    if (nm.contains("computer science")) return true;
    if (nm.contains("chemical engineering")) return true;
    // Electrical Engineering Dept & High Tension Lab polygon (way/119067747: vAvg ~(3.2,-44.8), area ~(17.0,-42.8))
    if (std::hypot(centroid.x() - 3.2, centroid.y() + 44.8) < 10.0 ||
        std::hypot(centroid.x() - 17.0, centroid.y() + 42.8) < 10.0) return true;
    // HT Lab / Substation Annex facing Gate 1 / 8B (vAvg ~(-46.2,-61.0))
    if (std::hypot(centroid.x() + 46.2, centroid.y() + 61.0) < 9.0 ||
        std::hypot(centroid.x() + 42.9, centroid.y() + 67.6) < 9.0) return true;
    return false;
}

CampusBuilder::CampusBuilder(QObject *parent)
    : QObject(parent) {
}

CampusBuilder::~CampusBuilder() {
    delete m_groundGeo;
    delete m_buildingsGeo;
}

void CampusBuilder::build(const MapLoader &loader) {
    CampusMeshBuilder<3> groundMb;   // 0=asphalt/roads, 1=park/turf/ground, 2=detail/walls/lamps/pavilion
    CampusMeshBuilder<4> bldMb;      // 0=detail/plaster/brick, 1=signage, 2=roofTerracotta, 3=roofConcrete

    // =========================================================================
    // 1. CAMPUS PERIMETER MASONRY WALL + IRON GRILLE (along OSM way/119068217)
    // =========================================================================
    const QPolygonF &boundary = campusPolygon();
    const LinCol brickWall = hexLin("#964e3d");
    const LinCol creamCoping = hexLin("#dcd2be");
    const LinCol ironGrille = hexLin("#2a2e33");
    const int nBound = boundary.size();

    // Inset west frontage segments along Raja S.C. Mullick Rd slightly east (+7.2m) so wall sits
    // cleanly along east kerb of Raja SC Mullick Rd without crossing asphalt lanes!
    auto adjustedPerimeterPt = [&](int idx) -> QPointF {
        QPointF p = boundary[idx];
        // Boundary vertices along west Raja SC Mullick Rd frontage: indices 9..30
        if (idx >= 9 && idx <= 29) {
            p.setX(p.x() + 7.2);
            p.setY(p.y() + 1.8);
        } else if (idx == 30) {
            p.setX(p.x() + 5.5);
        }
        return p;
    };

    for (int i = 0; i < nBound; ++i) {
        const QPointF p0 = adjustedPerimeterPt(i);
        const QPointF p1 = adjustedPerimeterPt((i + 1) % nBound);
        const float dx = static_cast<float>(p1.x() - p0.x());
        const float dy = static_cast<float>(p1.y() - p0.y());
        const float segLen = std::hypot(dx, dy);
        if (segLen < 1.5f) continue;

        const float yawDeg = std::atan2(dy, dx) * 180.0f / kPi;
        const int steps = std::max(1, static_cast<int>(std::ceil(segLen / 8.5f)));
        const float spanLen = segLen / static_cast<float>(steps);

        for (int s = 0; s < steps; ++s) {
            const float tMid = (static_cast<float>(s) + 0.5f) / static_cast<float>(steps);
            const float mx = static_cast<float>(p0.x()) + dx * tMid;
            const float my = static_cast<float>(p0.y()) + dy * tMid;
            if (nearAnyGateGap(mx, my)) continue;

            // Brick lower masonry wall + cream stone coping + iron railing top bar + masonry pillar piers
            groundMb.addBoxMap(2, mx, -0.05f, my, spanLen - 0.15f, 1.68f, 0.36f, brickWall, yawDeg);
            groundMb.addBoxMap(2, mx,  1.63f, my, spanLen - 0.10f, 0.16f, 0.46f, creamCoping, yawDeg);
            groundMb.addBoxMap(2, mx,  1.79f, my, spanLen - 0.25f, 0.65f, 0.08f, ironGrille, yawDeg);

            const float tPier = static_cast<float>(s) / static_cast<float>(steps);
            const float px = static_cast<float>(p0.x()) + dx * tPier;
            const float py = static_cast<float>(p0.y()) + dy * tPier;
            if (!nearAnyGateGap(px, py)) {
                groundMb.addBoxMap(2, px, -0.05f, py, 0.52f, 2.58f, 0.54f, creamCoping, yawDeg);
            }
        }
    }

    // =========================================================================
    // 2. CAMPUS INTERNAL PAVED ROAD & WALKWAY NETWORK (Asphalt + Kerb Stones)
    // =========================================================================
    const LinCol roadCol = hexLin("#ffffff");      // matches buildRoadMesh asphalt vertex tint
    const LinCol plazaCol = hexLin("#9e9485");     // warm paved stone plaza
    const LinCol kerbStone = hexLin("#bdb6a7");

    auto emitDriveway = [&](const std::vector<QPointF> &pts, float halfW, int slot = 0, const LinCol &col = hexLin("#ffffff"), float yElev = 0.032f) {
        for (size_t i = 0; i + 1 < pts.size(); ++i) {
            groundMb.addRibbonMap(slot,
                                  static_cast<float>(pts[i].x()), static_cast<float>(pts[i].y()),
                                  static_cast<float>(pts[i + 1].x()), static_cast<float>(pts[i + 1].y()),
                                  yElev, halfW, col, true, 2.0f, 8);
        }
    };

    // Gate 1 Driveway (Opposite 8B -> past Electrical Eng / HT Lab -> Aurobindo South & Central Spine)
    emitDriveway({{-52.0, -116.5}, {-44.3, -114.6}, {-30.0, -104.0}, {16.0, -86.5}, {58.0, -68.0}, {58.0, -34.0}}, 3.2f);
    // Gate 1 -> Gate 2 West Spine behind HT/Civil/CS
    emitDriveway({{-30.0, -104.0}, {-24.0, -76.0}, {-28.0, -34.0}, {-66.0, -24.0}, {-69.0, 29.5}}, 2.6f);
    // Gate 2 Grand Avenue -> Prayukti/CS Courtyard -> North of Aahar Canteen -> Chemical Eng Dept
    emitDriveway({{-82.0, 29.0}, {-74.7, 29.5}, {-64.0, 29.5}, {-58.0, 49.0}, {42.0, 52.0}, {44.0, 32.0}, {139.0, 32.0}, {141.0, 24.0}}, 3.2f);
    // Chemical Engineering East & North Loop
    emitDriveway({{138.0, -40.0}, {138.0, -10.0}, {140.0, 32.0}}, 2.4f);
    emitDriveway({{140.0, 32.0}, {146.0, 82.0}, {142.0, 145.0}}, 2.6f);
    // Central Campus Spine (EE Courtyard -> Prayukti/Aurobindo -> Central Ground -> Triguna Sen -> Library -> Arts/Geology)
    emitDriveway({{58.0, -34.0}, {44.0, 32.0}, {44.0, 152.0}, {48.0, 205.0}, {38.0, 265.0}, {32.0, 340.0}, {15.0, 415.0}}, 3.0f);
    // Gate 3 Central Avenue -> Indoor Stadium / Triguna Sen Auditorium / Central Library
    emitDriveway({{-127.0, 174.0}, {-119.5, 174.2}, {-94.0, 178.0}, {-32.0, 162.0}, {48.0, 162.0}}, 3.3f);
    // Central Library & Auditorium Promenade
    emitDriveway({{-42.0, 206.0}, {36.0, 206.0}, {82.0, 206.0}}, 2.4f);
    emitDriveway({{-70.0, 252.0}, {-22.0, 252.0}, {38.0, 252.0}}, 2.3f);
    // Gate 4 Avenue -> English / AC Canteen / North Arts Quad
    emitDriveway({{-203.0, 348.5}, {-195.8, 348.9}, {-145.0, 345.0}, {-68.0, 342.0}, {28.0, 340.0}}, 2.9f);
    // South walkway around Aurobindo Bhavan
    emitDriveway({{58.0, -34.0}, {138.0, -40.0}}, 2.3f);
    (void)roadCol;
    (void)kerbStone;

    // Warm paved stone entrance plazas in front of Aurobindo Bhavan, Prayukti Bhavan, Electrical Eng & Triguna Sen
    groundMb.addRectPatchMap(2,  92.0f,  15.0f, 52.0f, 12.0f, 0.036f, plazaCol, 19.0f, 3.0f); // Aurobindo North Plaza
    groundMb.addRectPatchMap(2,  86.0f, -38.0f, 46.0f,  9.5f, 0.036f, plazaCol, 19.0f, 3.0f); // Aurobindo South Courtyard
    groundMb.addRectPatchMap(2, -14.0f, -26.0f, 24.0f, 10.0f, 0.036f, plazaCol, 19.0f, 3.0f); // EE / Prayukti Breezeway Plaza
    groundMb.addRectPatchMap(2,   2.0f, 206.0f, 36.0f, 12.0f, 0.036f, plazaCol, 19.0f, 3.0f); // Library / Triguna Sen Square

    // =========================================================================
    // 3. JADAVPUR UNIVERSITY GROUNDS, CRICKET/FOOTBALL FIELD & CAMPUS LAWNS
    // =========================================================================
    const LinCol turfDark = hexLin("#4b6335");
    const LinCol turfMid = hexLin("#556e3c");
    const LinCol turfLight = hexLin("#607944");
    const LinCol clayTrack = hexLin("#946249");
    const LinCol pitchClay = hexLin("#b49c74");
    const LinCol lineWhite = hexLin("#dfe2d6");

    // 3a. JU Central Sports Ground (Cricket & Football Field at E 54..136, N 52..156, zero overlaps!)
    groundMb.addRectPatchMap(1, 95.0f, 104.0f, 82.0f, 104.0f, 0.018f, clayTrack, 0.0f, 8.0f); // Running track oval apron
    // Striped mowed outfield grass
    for (int st = 0; st < 8; ++st) {
        const float sy = 60.0f + (static_cast<float>(st) + 0.5f) * 11.0f;
        const LinCol &stripeCol = (st % 2 == 0) ? turfDark : turfMid;
        groundMb.addRectPatchMap(1, 95.0f, sy, 74.0f, 11.0f, 0.022f, stripeCol, 0.0f, 6.0f);
    }
    // 22-yard cricket pitch strip & white markings
    groundMb.addRectPatchMap(1, 95.0f, 104.0f, 3.4f, 22.0f, 0.025f, pitchClay, 0.0f, 4.0f);
    groundMb.addRectPatchMap(1, 95.0f, 113.5f, 3.6f, 0.20f, 0.027f, lineWhite, 0.0f, 1.0f);
    groundMb.addRectPatchMap(1, 95.0f,  94.5f, 3.6f, 0.20f, 0.027f, lineWhite, 0.0f, 1.0f);
    // White football touchlines & halfway line
    groundMb.addRectPatchMap(1, 95.0f,  62.0f, 70.0f, 0.22f, 0.026f, lineWhite, 0.0f, 1.0f);
    groundMb.addRectPatchMap(1, 95.0f, 146.0f, 70.0f, 0.22f, 0.026f, lineWhite, 0.0f, 1.0f);
    groundMb.addRectPatchMap(1, 60.0f, 104.0f, 0.22f, 84.0f, 0.026f, lineWhite, 0.0f, 1.0f);
    groundMb.addRectPatchMap(1, 130.0f, 104.0f, 0.22f, 84.0f, 0.026f, lineWhite, 0.0f, 1.0f);

    // Sports Ground Pavilion Bleachers & Cricket Sightscreens (detail subset 2)
    groundMb.addBoxMap(2, 54.0f, 0.0f, 104.0f, 3.8f, 1.4f, 22.0f, hexLin("#c4beb2"), 0.0f);
    groundMb.addBoxMap(2, 53.0f, 1.4f, 104.0f, 2.6f, 1.2f, 22.0f, hexLin("#945040"), 0.0f);
    groundMb.addBoxMap(2, 52.2f, 2.6f, 104.0f, 4.6f, 0.28f, 23.0f, hexLin("#5e6b78"), 0.0f);
    // North & south cricket sightscreens
    groundMb.addBoxMap(2, 95.0f, 0.0f, 152.0f, 6.2f, 3.2f, 0.35f, hexLin("#e4e2da"), 0.0f);
    groundMb.addBoxMap(2, 95.0f, 0.0f,  56.0f, 6.2f, 3.2f, 0.35f, hexLin("#e4e2da"), 0.0f);

    // 3b. North Green & Pondside Lawns (strictly avoiding Triguna Sen & Pond 119068218)
    groundMb.addRectPatchMap(1,  71.0f, 180.0f, 42.0f, 44.0f, 0.018f, turfMid, 0.0f, 6.0f);
    // Aurobindo Bhavan Front Ornamental Lawn (JU Green / OAT, cleanly between y=34 road & y=52 ground)
    groundMb.addRectPatchMap(1,  88.0f,  42.0f, 74.0f, 14.0f, 0.018f, turfLight, 0.0f, 6.0f);
    // Prayukti Bhavan / Aurobindo Courtyard Garden
    groundMb.addRectPatchMap(1,  35.0f,  26.0f, 14.0f, 46.0f, 0.018f, turfLight, 0.0f, 5.0f);
    // Gate 2 / Civil Eng Lawn border
    groundMb.addRectPatchMap(1, -67.0f,  20.0f, 12.0f, 42.0f, 0.018f, turfMid, 12.0f, 5.0f);
    // Gate 1 / Electrical Eng / HT Lab Forecourt Lawn
    groundMb.addRectPatchMap(1,   6.0f, -92.0f, 42.0f, 16.0f, 0.018f, turfMid, 18.0f, 5.0f);
    groundMb.addRectPatchMap(1, -24.0f, -86.0f, 22.0f, 18.0f, 0.018f, turfDark, 15.0f, 5.0f);
    // Pond 119066535 & Triguna Sen West Green
    groundMb.addRectPatchMap(1, -35.0f, 198.0f, 40.0f, 36.0f, 0.018f, turfMid, 0.0f, 6.0f);
    // Geological Sciences / Pond 119065875 East Green
    groundMb.addRectPatchMap(1, -48.0f, 385.0f, 56.0f, 44.0f, 0.018f, turfDark, 0.0f, 6.0f);

    // Ceremonial University Flagstaff & Memorial Plaza at Aurobindo Forecourt
    groundMb.addBoxMap(2, 86.0f, 0.03f, 22.0f, 4.4f, 0.45f, 4.4f, hexLin("#cfc7b4"), 19.0f);
    groundMb.addBoxMap(2, 86.0f, 0.48f, 22.0f, 2.2f, 0.85f, 2.2f, hexLin("#945040"), 19.0f);
    groundMb.addCylinderMap(2, 86.0f, 1.33f, 22.0f, 0.09f, 0.05f, 11.5f, 8, hexLin("#d8dce0"));

    // Campus boulevard pedestrian lamp posts & park benches along internal avenues
    const std::array<std::pair<float, float>, 20> kCampusLamps = {{
        {-35.0f, -100.0f}, {-8.0f, -88.0f}, {26.0f, -72.0f},
        {-58.0f,   32.0f}, {-28.0f, 42.0f}, {16.0f,  46.0f}, {48.0f, 26.0f}, {92.0f, 26.0f}, {136.0f, 26.0f},
        {48.0f,    76.0f}, {48.0f, 118.0f}, {48.0f, 156.0f}, {48.0f, 196.0f},
        {-100.0f, 174.0f}, {-64.0f, 170.0f}, {-20.0f, 166.0f}, {18.0f, 166.0f},
        {-160.0f, 344.0f}, {-100.0f, 340.0f}, {-40.0f, 340.0f}
    }};
    const LinCol poleCol = hexLin("#2e353d");
    const LinCol lampHead = hexLin("#f7e8bc");
    for (const auto &lp : kCampusLamps) {
        groundMb.addCylinderMap(2, lp.first, 0.0f, lp.second, 0.09f, 0.06f, 4.2f, 6, poleCol);
        groundMb.addBoxMap(2, lp.first, 4.2f, lp.second, 0.48f, 0.16f, 0.48f, lampHead);
    }

    // Teak & stone garden benches overlooking Central Ground & Aurobindo Lawn
    for (float bz : {68.0f, 92.0f, 116.0f, 140.0f}) {
        groundMb.addBoxMap(2, 51.0f, 0.0f, bz, 0.65f, 0.48f, 2.2f, hexLin("#7a5539"));
    }
    for (float bx : {64.0f, 80.0f, 102.0f, 118.0f}) {
        groundMb.addBoxMap(2, bx, 0.0f, 27.0f, 2.2f, 0.48f, 0.65f, hexLin("#7a5539"), 19.0f);
    }

    // =========================================================================
    // 4. HERO CAMPUS BUILDINGS (Exact OSM Polygons from kolkata.json)
    // =========================================================================
    const auto &buildings = loader.mapData().buildings();
    const auto &bInfos = loader.buildingInfos();
    int heroCount = 0;

    for (int i = 0; i < buildings.size(); ++i) {
        const Building &bld = buildings[i];
        const QPointF &c = bInfos[i].centroid;
        if (!isInsideCampus(c)) continue;

        const QString nm = bld.name.toLower();
        if (nm.contains("aurobindo bhavan")) {
            buildHeroBuildingFromPolygon(bldMb, bld, c, CampusHeroKind::AurobindoBhavan);
            heroCount++;
        } else if (nm.contains("doeacc")) {
            buildHeroBuildingFromPolygon(bldMb, bld, c, CampusHeroKind::PrayuktiTower);
            heroCount++;
        } else if (nm.contains("computer science")) {
            buildHeroBuildingFromPolygon(bldMb, bld, c, CampusHeroKind::ComputerScienceWing);
            heroCount++;
        } else if (nm.contains("chemical engineering")) {
            buildHeroBuildingFromPolygon(bldMb, bld, c, CampusHeroKind::ChemicalEngDept);
            heroCount++;
        } else if (std::hypot(c.x() - 3.2, c.y() + 44.8) < 10.0 ||
                   std::hypot(c.x() - 17.0, c.y() + 42.8) < 10.0) {
            buildHeroBuildingFromPolygon(bldMb, bld, c, CampusHeroKind::ElectricalEngBlock);
            heroCount++;
        } else if (std::hypot(c.x() + 46.2, c.y() + 61.0) < 9.0 ||
                   std::hypot(c.x() + 42.9, c.y() + 67.6) < 9.0) {
            buildHeroBuildingFromPolygon(bldMb, bld, c, CampusHeroKind::HighTensionAnnex);
            heroCount++;
        }
    }

    MeshData gMesh = groundMb.finalize();
    MeshData bMesh = bldMb.finalize();
    m_groundTris = gMesh.triangleCount();
    m_buildingsTris = bMesh.triangleCount();

    if (!m_groundGeo) {
        m_groundGeo = new TileGeometry();
        QJSEngine::setObjectOwnership(m_groundGeo, QJSEngine::CppOwnership);
    }
    m_groundGeo->setMeshData(gMesh);

    if (!m_buildingsGeo) {
        m_buildingsGeo = new TileGeometry();
        QJSEngine::setObjectOwnership(m_buildingsGeo, QJSEngine::CppOwnership);
    }
    m_buildingsGeo->setMeshData(bMesh);

    qInfo() << "[CampusBuilder] Built Jadavpur University Campus:" << heroCount << "hero buildings,"
            << m_groundTris << "ground/wall tris," << m_buildingsTris << "building tris";
}
