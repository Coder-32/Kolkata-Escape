#include "LandmarkBuilder.h"

#include <QColor>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QImage>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPolygonF>
#include <QUrl>
#include <array>
#include <cmath>
#include <vector>

#ifndef KOLKATA_DATA_DIR
#define KOLKATA_DATA_DIR ""
#endif

#ifndef KOLKATA_CACHE_DIR
#define KOLKATA_CACHE_DIR "cache"
#endif

namespace {

constexpr float kPi = 3.14159265358979323846f;

struct LinCol {
    float r, g, b;
};

float srgbToLin(float c) {
    return (c <= 0.04045f) ? (c / 12.92f) : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

LinCol hexLin(const char *hex) {
    QColor c(hex);
    return {srgbToLin(static_cast<float>(c.redF())),
            srgbToLin(static_cast<float>(c.greenF())),
            srgbToLin(static_cast<float>(c.blueF()))};
}

LinCol colLin(const QColor &c) {
    return {srgbToLin(static_cast<float>(c.redF())),
            srgbToLin(static_cast<float>(c.greenF())),
            srgbToLin(static_cast<float>(c.blueF()))};
}

class LandmarkMeshBuilder {
public:
    struct LocalFrame {
        float wx = 0.0f;
        float wz = 0.0f;
        float cosA = 1.0f;
        float sinA = 0.0f;
        float scale = 1.0f;
    };

    void beginLandmark(float mapX, float mapY, float yawDeg, float scale) {
        const float rad = yawDeg * kPi / 180.0f;
        m_frame.wx = mapX;
        m_frame.wz = -mapY;
        m_frame.cosA = std::cos(rad);
        m_frame.sinA = std::sin(rad);
        m_frame.scale = scale;
    }

    void resetGlobalFrame() {
        m_frame = LocalFrame{};
    }

    // Transform local landmark coords (right, up, forward) into world coords
    void toWorld(float lx, float ly, float lz, float &ox, float &oy, float &oz) const {
        const float sx = lx * m_frame.scale;
        const float sy = ly * m_frame.scale;
        const float sz = lz * m_frame.scale;
        ox = m_frame.wx + (sx * m_frame.cosA + sz * m_frame.sinA);
        oy = sy;
        oz = m_frame.wz + (-sx * m_frame.sinA + sz * m_frame.cosA);
    }

    void dirToWorld(float nx, float ny, float nz, float &ox, float &oy, float &oz) const {
        ox = nx * m_frame.cosA + nz * m_frame.sinA;
        oy = ny;
        oz = -nx * m_frame.sinA + nz * m_frame.cosA;
    }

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

    void addQuadWorld(int slot,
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

    void addBoxLocal(int slot, float cx, float y0, float cz,
                     float w, float h, float d, const LinCol &col, float rotLocalDeg = 0.0f) {
        const float hx = w * 0.5f;
        const float hz = d * 0.5f;
        const float y1 = y0 + h;
        const float rr = rotLocalDeg * kPi / 180.0f;
        const float cr = std::cos(rr), sr = std::sin(rr);

        auto pt = [&](float lx, float ly, float lz, float &wx, float &wy, float &wz) {
            const float rx = cx + lx * cr + lz * sr;
            const float rz = cz - lx * sr + lz * cr;
            toWorld(rx, ly, rz, wx, wy, wz);
        };
        auto nrm = [&](float lx, float ly, float lz, float &nx, float &ny, float &nz) {
            const float rx = lx * cr + lz * sr;
            const float rz = -lx * sr + lz * cr;
            dirToWorld(rx, ly, rz, nx, ny, nz);
        };

        auto emitFace = [&](float p0x, float p0y, float p0z,
                            float p1x, float p1y, float p1z,
                            float p2x, float p2y, float p2z,
                            float p3x, float p3y, float p3z,
                            float fnx, float fny, float fnz, float shade) {
            float w0x, w0y, w0z, w1x, w1y, w1z, w2x, w2y, w2z, w3x, w3y, w3z;
            float nx, ny, nz;
            pt(p0x, p0y, p0z, w0x, w0y, w0z);
            pt(p1x, p1y, p1z, w1x, w1y, w1z);
            pt(p2x, p2y, p2z, w2x, w2y, w2z);
            pt(p3x, p3y, p3z, w3x, w3y, w3z);
            nrm(fnx, fny, fnz, nx, ny, nz);
            const float r = col.r * shade, g = col.g * shade, b = col.b * shade;
            addQuadWorld(slot,
                         {w0x, w0y, w0z, nx, ny, nz, 0, 0, r, g, b, 1},
                         {w1x, w1y, w1z, nx, ny, nz, 1, 0, r, g, b, 1},
                         {w2x, w2y, w2z, nx, ny, nz, 1, 1, r, g, b, 1},
                         {w3x, w3y, w3z, nx, ny, nz, 0, 1, r, g, b, 1});
        };

        // Top, Front (+Z), Back (-Z), Right (+X), Left (-X)
        emitFace(-hx, y1,  hz,  hx, y1,  hz,  hx, y1, -hz, -hx, y1, -hz,  0,  1,  0, 1.00f);
        emitFace(-hx, y0,  hz,  hx, y0,  hz,  hx, y1,  hz, -hx, y1,  hz,  0,  0,  1, 0.94f);
        emitFace( hx, y0, -hz, -hx, y0, -hz, -hx, y1, -hz,  hx, y1, -hz,  0,  0, -1, 0.88f);
        emitFace( hx, y0,  hz,  hx, y0, -hz,  hx, y1, -hz,  hx, y1,  hz,  1,  0,  0, 0.92f);
        emitFace(-hx, y0, -hz, -hx, y0,  hz, -hx, y1,  hz, -hx, y1, -hz, -1,  0,  0, 0.92f);
    }

    void addCylinderLocal(int slot, float cx, float y0, float cz,
                          float radBot, float radTop, float h, int sides, const LinCol &col) {
        const float y1 = y0 + h;
        for (int i = 0; i < sides; ++i) {
            const float a0 = (2.0f * kPi * i) / sides;
            const float a1 = (2.0f * kPi * (i + 1)) / sides;
            const float c0 = std::cos(a0), s0 = std::sin(a0);
            const float c1 = std::cos(a1), s1 = std::sin(a1);
            const float am = 0.5f * (a0 + a1);
            float w0x, w0y, w0z, w1x, w1y, w1z, w2x, w2y, w2z, w3x, w3y, w3z;
            float nx, ny, nz;
            toWorld(cx + radBot * c0, y0, cz + radBot * s0, w0x, w0y, w0z);
            toWorld(cx + radBot * c1, y0, cz + radBot * s1, w1x, w1y, w1z);
            toWorld(cx + radTop * c1, y1, cz + radTop * s1, w2x, w2y, w2z);
            toWorld(cx + radTop * c0, y1, cz + radTop * s0, w3x, w3y, w3z);
            dirToWorld(std::cos(am), 0.0f, std::sin(am), nx, ny, nz);
            addQuadWorld(slot,
                         {w0x, w0y, w0z, nx, ny, nz, 0, 0, col.r * 0.92f, col.g * 0.92f, col.b * 0.92f, 1},
                         {w1x, w1y, w1z, nx, ny, nz, 1, 0, col.r * 0.92f, col.g * 0.92f, col.b * 0.92f, 1},
                         {w2x, w2y, w2z, nx, ny, nz, 1, 1, col.r, col.g, col.b, 1},
                         {w3x, w3y, w3z, nx, ny, nz, 0, 1, col.r, col.g, col.b, 1});
        }
        // Cap top
        float wcx, wcy, wcz;
        toWorld(cx, y1, cz, wcx, wcy, wcz);
        const uint32_t centerIdx = static_cast<uint32_t>(m_mesh.vertices.size());
        m_mesh.addVertex({wcx, wcy, wcz, 0, 1, 0, 0.5f, 0.5f, col.r, col.g, col.b, 1});
        for (int i = 0; i <= sides; ++i) {
            const float a = (2.0f * kPi * i) / sides;
            float wx, wy, wz;
            toWorld(cx + radTop * std::cos(a), y1, cz - radTop * std::sin(a), wx, wy, wz);
            m_mesh.addVertex({wx, wy, wz, 0, 1, 0, 0.5f, 0.5f, col.r, col.g, col.b, 1});
        }
        for (int i = 0; i < sides; ++i) {
            addTri(slot, centerIdx, centerIdx + 1 + i, centerIdx + 2 + i);
        }
    }

    void addGableRoofLocal(int slot, float cx, float y0, float cz,
                           float w, float h, float d, const LinCol &col) {
        const float hx = w * 0.5f;
        const float hz = d * 0.5f;
        const float yPeak = y0 + h;

        float lfx, lfy, lfz, rfx, rfy, rfz, lbx, lby, lbz, rbx, rby, rbz, cfx, cfy, cfz, cbx, cby, cbz;
        toWorld(cx - hx, y0, cz + hz, lfx, lfy, lfz);
        toWorld(cx + hx, y0, cz + hz, rfx, rfy, rfz);
        toWorld(cx - hx, y0, cz - hz, lbx, lby, lbz);
        toWorld(cx + hx, y0, cz - hz, rbx, rby, rbz);
        toWorld(cx, yPeak, cz + hz, cfx, cfy, cfz);
        toWorld(cx, yPeak, cz - hz, cbx, cby, cbz);

        const float sn = std::hypot(hx, h);
        float nLx, nLy, nLz, nRx, nRy, nRz;
        dirToWorld(-h / sn, hx / sn, 0, nLx, nLy, nLz);
        dirToWorld( h / sn, hx / sn, 0, nRx, nRy, nRz);
        addQuadWorld(slot,
                     {lfx, lfy, lfz, nLx, nLy, nLz, 0, 0, col.r, col.g, col.b, 1},
                     {cfx, cfy, cfz, nLx, nLy, nLz, 0, 1, col.r * 1.05f, col.g * 1.05f, col.b * 1.05f, 1},
                     {cbx, cby, cbz, nLx, nLy, nLz, 1, 1, col.r * 1.05f, col.g * 1.05f, col.b * 1.05f, 1},
                     {lbx, lby, lbz, nLx, nLy, nLz, 1, 0, col.r, col.g, col.b, 1});
        addQuadWorld(slot,
                     {cfx, cfy, cfz, nRx, nRy, nRz, 0, 1, col.r * 1.05f, col.g * 1.05f, col.b * 1.05f, 1},
                     {rfx, rfy, rfz, nRx, nRy, nRz, 0, 0, col.r * 0.94f, col.g * 0.94f, col.b * 0.94f, 1},
                     {rbx, rby, rbz, nRx, nRy, nRz, 1, 0, col.r * 0.94f, col.g * 0.94f, col.b * 0.94f, 1},
                     {cbx, cby, cbz, nRx, nRy, nRz, 1, 1, col.r * 1.05f, col.g * 1.05f, col.b * 1.05f, 1});
    }

    // Add sloped beam/stair/ramp from (x0,y0,z0) to (x1,y1,z1) with thickness th and width w
    void addBeamLocal(int slot, float x0, float y0, float z0,
                      float x1, float y1, float z1, float w, float th, const LinCol &col) {
        const float dx = x1 - x0, dy = y1 - y0, dz = z1 - z0;
        const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (len < 1e-4f) return;
        const float horiz = std::hypot(dx, dz);
        const float px = (horiz > 1e-4f) ? (-dz / horiz) * (w * 0.5f) : (w * 0.5f);
        const float pz = (horiz > 1e-4f) ? ( dx / horiz) * (w * 0.5f) : 0.0f;

        auto ptW = [&](float lx, float ly, float lz, float &ox, float &oy, float &oz) {
            toWorld(lx, ly, lz, ox, oy, oz);
        };
        float a0x, a0y, a0z, a1x, a1y, a1z, b0x, b0y, b0z, b1x, b1y, b1z;
        float t0x, t0y, t0z, t1x, t1y, t1z, u0x, u0y, u0z, u1x, u1y, u1z;
        ptW(x0 - px, y0,      z0 - pz, a0x, a0y, a0z);
        ptW(x0 + px, y0,      z0 + pz, a1x, a1y, a1z);
        ptW(x1 + px, y1,      z1 + pz, b1x, b1y, b1z);
        ptW(x1 - px, y1,      z1 - pz, b0x, b0y, b0z);
        ptW(x0 - px, y0 + th, z0 - pz, t0x, t0y, t0z);
        ptW(x0 + px, y0 + th, z0 + pz, t1x, t1y, t1z);
        ptW(x1 + px, y1 + th, z1 + pz, u1x, u1y, u1z);
        ptW(x1 - px, y1 + th, z1 - pz, u0x, u0y, u0z);

        float nUpX, nUpY, nUpZ, nSx, nSy, nSz;
        dirToWorld(0, 1, 0, nUpX, nUpY, nUpZ);
        dirToWorld(px, 0, pz, nSx, nSy, nSz);
        addQuadWorld(slot,
                     {t0x, t0y, t0z, nUpX, nUpY, nUpZ, 0, 0, col.r, col.g, col.b, 1},
                     {t1x, t1y, t1z, nUpX, nUpY, nUpZ, 1, 0, col.r, col.g, col.b, 1},
                     {u1x, u1y, u1z, nUpX, nUpY, nUpZ, 1, 1, col.r, col.g, col.b, 1},
                     {u0x, u0y, u0z, nUpX, nUpY, nUpZ, 0, 1, col.r, col.g, col.b, 1});
        addQuadWorld(slot,
                     {a1x, a1y, a1z, nSx, nSy, nSz, 0, 0, col.r * 0.9f, col.g * 0.9f, col.b * 0.9f, 1},
                     {b1x, b1y, b1z, nSx, nSy, nSz, 1, 0, col.r * 0.9f, col.g * 0.9f, col.b * 0.9f, 1},
                     {u1x, u1y, u1z, nSx, nSy, nSz, 1, 1, col.r * 0.9f, col.g * 0.9f, col.b * 0.9f, 1},
                     {t1x, t1y, t1z, nSx, nSy, nSz, 0, 1, col.r * 0.9f, col.g * 0.9f, col.b * 0.9f, 1});
        addQuadWorld(slot,
                     {b0x, b0y, b0z, -nSx, -nSy, -nSz, 0, 0, col.r * 0.9f, col.g * 0.9f, col.b * 0.9f, 1},
                     {a0x, a0y, a0z, -nSx, -nSy, -nSz, 1, 0, col.r * 0.9f, col.g * 0.9f, col.b * 0.9f, 1},
                     {t0x, t0y, t0z, -nSx, -nSy, -nSz, 1, 1, col.r * 0.9f, col.g * 0.9f, col.b * 0.9f, 1},
                     {u0x, u0y, u0z, -nSx, -nSy, -nSz, 0, 1, col.r * 0.9f, col.g * 0.9f, col.b * 0.9f, 1});
    }

    // Textured signboard panel (rowIdx 0..11 in 512x1024 signage sheet)
    void addSignPanelLocal(float cx, float y0, float cz, float width, float height, int rowIdx, bool twoSided = true, float rotLocalDeg = 0.0f) {
        const float hx = width * 0.5f;
        constexpr float kRowH = 1.0f / 12.0f;
        const float vTop = 1.0f - static_cast<float>(rowIdx) * kRowH - 0.004f;
        const float vBot = 1.0f - static_cast<float>(rowIdx + 1) * kRowH + 0.004f;
        const float rr = rotLocalDeg * kPi / 180.0f;
        const float cr = std::cos(rr), sr = std::sin(rr);

        auto xform = [&](float lx, float ly, float lz, float &ox, float &oy, float &oz) {
            toWorld(cx + lx * cr + lz * sr, ly, cz - lx * sr + lz * cr, ox, oy, oz);
        };
        float p0x, p0y, p0z, p1x, p1y, p1z, p2x, p2y, p2z, p3x, p3y, p3z;
        xform(-hx, y0,          0.16f, p0x, p0y, p0z);
        xform( hx, y0,          0.16f, p1x, p1y, p1z);
        xform( hx, y0 + height, 0.16f, p2x, p2y, p2z);
        xform(-hx, y0 + height, 0.16f, p3x, p3y, p3z);
        float nx, ny, nz;
        dirToWorld(sr, 0, cr, nx, ny, nz);
        addQuadWorld(1,
                     {p0x, p0y, p0z, nx, ny, nz, 0.01f, vBot, 1, 1, 1, 1},
                     {p1x, p1y, p1z, nx, ny, nz, 0.99f, vBot, 1, 1, 1, 1},
                     {p2x, p2y, p2z, nx, ny, nz, 0.99f, vTop, 1, 1, 1, 1},
                     {p3x, p3y, p3z, nx, ny, nz, 0.01f, vTop, 1, 1, 1, 1});
        if (twoSided) {
            xform( hx, y0,          -0.16f, p0x, p0y, p0z);
            xform(-hx, y0,          -0.16f, p1x, p1y, p1z);
            xform(-hx, y0 + height, -0.16f, p2x, p2y, p2z);
            xform( hx, y0 + height, -0.16f, p3x, p3y, p3z);
            addQuadWorld(1,
                         {p0x, p0y, p0z, -nx, -ny, -nz, 0.01f, vBot, 1, 1, 1, 1},
                         {p1x, p1y, p1z, -nx, -ny, -nz, 0.99f, vBot, 1, 1, 1, 1},
                         {p2x, p2y, p2z, -nx, -ny, -nz, 0.99f, vTop, 1, 1, 1, 1},
                         {p3x, p3y, p3z, -nx, -ny, -nz, 0.01f, vTop, 1, 1, 1, 1});
        }
    }

    MeshData finalize() {
        if (m_mesh.vertices.empty()) return m_mesh;
        m_mesh.subsets.resize(3);
        for (int s = 0; s < 3; ++s) {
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
    std::array<std::vector<uint32_t>, 3> m_buckets; // 0=structure/paint, 1=signage, 2=asphalt deck
    std::array<QVector3D, 3> m_subMin;
    std::array<QVector3D, 3> m_subMax;
    std::array<bool, 3> m_subHas{};
    LocalFrame m_frame;
};

void buildUniversityGate(LandmarkMeshBuilder &mb, int gateNum) {
    const LinCol brick = hexLin("#995240");
    const LinCol brickDark = hexLin("#7c4031");
    const LinCol cream = hexLin("#e0d7c4");
    const LinCol stoneTrim = hexLin("#c9bea6");
    const LinCol ironDark = hexLin("#292d32");
    const LinCol goldAccent = hexLin("#c79b38");
    const LinCol roofTile = hexLin("#8b4a3d");
    const LinCol paverGrey = hexLin("#949086");
    const LinCol lanternGlow = hexLin("#fff0be");
    const LinCol speedYellow = hexLin("#d8ad2c");
    const LinCol speedBlack = hexLin("#222427");

    // 1. Paved driveway apron bridging from Raja S.C. Mullick Rd sidewalk (-Z = campus, +Z = street)
    mb.addBoxLocal(0, 0.0f, -0.02f, -0.6f, 15.6f, 0.19f, 8.6f, paverGrey);
    // Subtle granite driveway kerb edgings
    mb.addBoxLocal(0, -3.55f, 0.14f, -0.6f, 0.30f, 0.14f, 8.2f, stoneTrim);
    mb.addBoxLocal(0,  3.55f, 0.14f, -0.6f, 0.30f, 0.14f, 8.2f, stoneTrim);

    // Yellow/black speed-breaker bar across main vehicular portal inside gate
    for (int i = -4; i <= 4; ++i) {
        const float sx = static_cast<float>(i) * 0.65f;
        mb.addBoxLocal(0, sx, 0.16f, -2.5f, 0.62f, 0.08f, 0.55f, (i % 2 == 0) ? speedYellow : speedBlack);
    }

    // 2. Four Monumental Stepped Heritage Brick & Cream Piers
    // Inner main piers (-3.15, +3.15), outer wicket piers (-6.15, +6.15)
    for (float px : {-6.15f, -3.15f, 3.15f, 6.15f}) {
        const bool isMain = (std::abs(px) < 4.5f);
        const float baseW = isMain ? 1.65f : 1.32f;
        const float shaftW = isMain ? 1.32f : 1.06f;
        const float shaftH = isMain ? 6.6f : 5.7f;

        // Stepped stone plinth
        mb.addBoxLocal(0, px, 0.0f, 0.0f, baseW, 0.85f, baseW, stoneTrim);
        // Brick lower Dado
        mb.addBoxLocal(0, px, 0.85f, 0.0f, shaftW + 0.10f, 1.55f, shaftW + 0.10f, brickDark);
        // Main fluted/paneled brick-and-cream shaft
        mb.addBoxLocal(0, px, 2.40f, 0.0f, shaftW, shaftH - 2.40f, shaftW, isMain ? cream : brick);
        mb.addBoxLocal(0, px, 2.55f, 0.0f, shaftW + 0.06f, 0.24f, shaftW + 0.06f, cream);
        mb.addBoxLocal(0, px, 4.45f, 0.0f, shaftW + 0.06f, 0.22f, shaftW + 0.06f, stoneTrim);
        // Recessed vertical brick inset panels on main cream piers
        if (isMain) {
            mb.addBoxLocal(0, px, 2.95f, 0.0f, 0.65f, 2.7f, shaftW + 0.04f, brick);
        }
        // Brass heritage gate-number / dedication plaque facing Raja SC Mullick Rd (+Z)
        if (!isMain) {
            mb.addBoxLocal(0, px, 1.85f, (shaftW + 0.12f) * 0.5f, 0.68f, 0.45f, 0.06f, goldAccent);
        }

        // Moulded stone capital & glowing gatepost globe lamp
        const float topY = shaftH;
        mb.addBoxLocal(0, px, topY, 0.0f, baseW + 0.18f, 0.36f, baseW + 0.18f, cream);
        mb.addBoxLocal(0, px, topY + 0.36f, 0.0f, shaftW * 0.72f, 0.26f, shaftW * 0.72f, brickDark);
        mb.addCylinderLocal(0, px, topY + 0.62f, 0.0f, 0.11f, 0.09f, 0.32f, 8, ironDark);
        mb.addCylinderLocal(0, px, topY + 0.94f, 0.0f, 0.28f, 0.24f, 0.34f, 10, lanternGlow);
        mb.addCylinderLocal(0, px, topY + 1.28f, 0.0f, 0.22f, 0.03f, 0.18f, 8, goldAccent);
    }

    // 3. Overhead University Portal Entablature, Stepped Pediment & Illuminated Nameboard
    const bool isGrandPortal = (gateNum == 1 || gateNum == 2 || gateNum == 3);
    // Main horizontal cornice lintel across all 3 bays
    mb.addBoxLocal(0, 0.0f, 5.15f, 0.0f, 13.6f, 0.32f, 1.35f, stoneTrim);
    mb.addBoxLocal(0, 0.0f, 5.47f, 0.0f, 13.4f, 1.15f, 1.12f, cream);
    mb.addBoxLocal(0, 0.0f, 6.62f, 0.0f, 13.8f, 0.28f, 1.32f, brick);

    // Decorative arched soffit ribs under center bay
    mb.addBoxLocal(0, -1.95f, 4.95f, 0.0f, 1.25f, 0.42f, 0.95f, cream);
    mb.addBoxLocal(0,  1.95f, 4.95f, 0.0f, 1.25f, 0.42f, 0.95f, cream);

    // Central raised crown pediment with JU emblem crest
    const float pedW = isGrandPortal ? 7.6f : 6.4f;
    mb.addBoxLocal(0, 0.0f, 6.90f, 0.0f, pedW, 1.05f, 1.25f, cream);
    mb.addGableRoofLocal(0, 0.0f, 7.95f, 0.0f, pedW + 0.45f, isGrandPortal ? 1.25f : 0.90f, 1.45f, brickDark);
    mb.addCylinderLocal(0, 0.0f, 7.95f, 0.64f, 0.42f, 0.42f, 0.12f, 12, goldAccent);

    // Double-sided crisp Gate Nameboard centered on portal (+Z and -Z faces)
    const int signRow = std::clamp(gateNum - 1, 0, 3);
    mb.addSignPanelLocal(0.0f, 5.52f, 0.42f, 6.4f, 1.08f, signRow, true, 0.0f);

    // Wicket overhead decorative iron transom grilles on left & right pedestrian gates
    for (float wx : {-4.65f, 4.65f}) {
        mb.addBoxLocal(0, wx, 4.35f, 0.0f, 2.2f, 0.14f, 0.14f, ironDark);
        for (int k = -2; k <= 2; ++k) {
            mb.addBoxLocal(0, wx + k * 0.42f, 4.35f, 0.0f, 0.06f, 0.80f, 0.06f, ironDark);
        }
    }

    // 4. Open Wrought-Iron Barred Vehicular & Wicket Gate Leaves (hinged inward -Z into campus)
    for (float sx : {-1.0f, 1.0f}) {
        const float hx = sx * 2.48f;
        // Top & bottom frame bars
        mb.addBoxLocal(0, hx, 0.25f, -1.65f, 0.10f, 0.14f, 2.75f, ironDark);
        mb.addBoxLocal(0, hx, 2.65f, -1.65f, 0.10f, 0.14f, 2.75f, goldAccent);
        mb.addBoxLocal(0, hx, 1.45f, -1.65f, 0.08f, 0.10f, 2.75f, ironDark);
        // Vertical pickets (slender real ironwork look)
        for (int p = 0; p < 7; ++p) {
            const float pz = -0.35f - static_cast<float>(p) * 0.42f;
            mb.addBoxLocal(0, hx, 0.25f, pz, 0.07f, 2.65f, 0.07f, ironDark);
            mb.addCylinderLocal(0, hx, 2.90f, pz, 0.05f, 0.01f, 0.20f, 6, goldAccent);
        }
    }

    // 5. Security Boom Barrier (raised red/white arm) + Brick-and-Cream Guard Cabin
    mb.addBoxLocal(0, -2.25f, 0.17f, -2.0f, 0.36f, 0.95f, 0.36f, speedYellow);
    mb.addBeamLocal(0, -2.25f, 0.98f, -2.0f, 1.85f, 3.25f, -2.0f, 0.10f, 0.12f, hexLin("#c92c28"));
    mb.addBeamLocal(0, -0.80f, 1.78f, -2.0f, 0.65f, 2.58f, -2.0f, 0.11f, 0.13f, cream);

    // Guard room just inside right pier
    mb.addBoxLocal(0, 4.75f, 0.12f, -2.65f, 3.0f, 2.95f, 2.65f, cream);
    mb.addBoxLocal(0, 4.75f, 0.12f, -2.65f, 3.10f, 0.72f, 2.75f, brick);
    mb.addBoxLocal(0, 4.75f, 1.75f, -1.30f, 1.85f, 0.95f, 0.10f, hexLin("#24303a"));
    mb.addGableRoofLocal(0, 4.75f, 3.07f, -2.65f, 3.45f, 0.82f, 3.05f, roofTile);

    // 6. Short Perimeter Wall Flare Returns joining seamlessly into CampusGrounds perimeter wall
    for (float side : {-1.0f, 1.0f}) {
        const float bx = side * 7.8f;
        mb.addBoxLocal(0, bx, -0.05f, 0.0f, 2.6f, 1.80f, 0.42f, brick);
        mb.addBoxLocal(0, bx, 1.75f, 0.0f, 2.6f, 0.18f, 0.54f, cream);
        mb.addBoxLocal(0, bx, 1.93f, 0.0f, 2.5f, 0.78f, 0.08f, ironDark);
    }
}

void buildRailwayStation(LandmarkMeshBuilder &mb) {
    const LinCol platformConc = hexLin("#9e9a8f");
    const LinCol platformEdge = hexLin("#d6b446");
    const LinCol shedRoof = hexLin("#5d7080");
    const LinCol steelBlue = hexLin("#365470");
    const LinCol creamWall = hexLin("#ded7c6");
    const LinCol terracotta = hexLin("#9c5243");
    const LinCol rustSteel = hexLin("#686a6e");

    // Two long suburban platforms flanking the dual tracks (local Z along tracks: -40..+40 m)
    for (float px : {-6.2f, 6.2f}) {
        mb.addBoxLocal(0, px, -0.05f, 0.0f, 5.4f, 1.12f, 78.0f, platformConc);
        // Tactile yellow warning edge facing track side
        const float edgeX = px + (px < 0 ? 2.45f : -2.45f);
        mb.addBoxLocal(0, edgeX, 1.06f, 0.0f, 0.42f, 0.05f, 78.0f, platformEdge);

        // Corrugated steel canopy shed (central 46 m section) supported by steel columns
        mb.addGableRoofLocal(0, px, 4.55f, 0.0f, 5.8f, 1.15f, 46.0f, shedRoof);
        for (int z = -20; z <= 20; z += 8) {
            mb.addBoxLocal(0, px - 1.6f, 1.07f, static_cast<float>(z), 0.22f, 3.52f, 0.22f, steelBlue);
            mb.addBoxLocal(0, px + 1.6f, 1.07f, static_cast<float>(z), 0.22f, 3.52f, 0.22f, steelBlue);
        }

        // Benches along platform
        for (float bz : {-16.0f, 0.0f, 16.0f}) {
            mb.addBoxLocal(0, px, 1.07f, bz, 1.1f, 0.48f, 2.6f, hexLin("#7a583f"));
        }

        // Classic Indian Railways yellow "JADAVPUR" nameboards at north & south ends
        for (float sz : {-32.0f, 32.0f}) {
            mb.addBoxLocal(0, px, 1.07f, sz, 0.25f, 2.2f, 2.2f, platformEdge);
            mb.addSignPanelLocal(px, 1.75f, sz, 2.2f, 1.15f, 4, true, 90.0f);
        }
    }

    // West station ticket hall & booking building with masonry plinth & arched/framed ticket windows
    mb.addBoxLocal(0, -11.4f, -0.05f, 4.0f, 5.2f, 4.2f, 18.0f, creamWall);
    mb.addBoxLocal(0, -11.4f, -0.05f, 4.0f, 5.45f, 0.75f, 18.25f, hexLin("#9e9a8f"));
    mb.addBoxLocal(0, -11.4f, 4.15f, 4.0f, 5.8f, 0.35f, 18.8f, terracotta);
    for (float wz : {-1.5f, 2.0f, 5.5f, 9.0f}) {
        mb.addBoxLocal(0, -8.76f, 1.35f, wz, 0.14f, 1.35f, 1.85f, hexLin("#2d3942"));
        mb.addBoxLocal(0, -14.04f, 1.35f, wz, 0.14f, 1.35f, 1.85f, hexLin("#2d3942"));
    }
    mb.addBoxLocal(0, -11.4f, 1.4f, 12.95f, 3.2f, 1.8f, 0.4f, steelBlue);

    // Overhead steel lattice footbridge spanning both tracks (y = 5.8 m clear above rails)
    mb.addBoxLocal(0, 0.0f, 5.85f, -6.0f, 18.2f, 0.35f, 2.8f, rustSteel);
    mb.addBoxLocal(0, 0.0f, 6.20f, -7.35f, 18.2f, 1.10f, 0.14f, steelBlue);
    mb.addBoxLocal(0, 0.0f, 6.20f, -4.65f, 18.2f, 1.10f, 0.14f, steelBlue);
    mb.addBoxLocal(0, -8.5f, 1.05f, -6.0f, 0.45f, 4.9f, 0.45f, rustSteel);
    mb.addBoxLocal(0,  8.5f, 1.05f, -6.0f, 0.45f, 4.9f, 0.45f, rustSteel);
    mb.addBeamLocal(0, -8.5f, 5.85f, -6.0f, -6.4f, 1.10f, -15.5f, 2.2f, 0.30f, rustSteel);
    mb.addBeamLocal(0,  8.5f, 5.85f, -6.0f,  6.4f, 1.10f, -15.5f, 2.2f, 0.30f, rustSteel);

    // Dual trackway railway signal posts at both ends of station
    for (float sigZ : {-38.0f, 38.0f}) {
        const float sx = (sigZ < 0) ? -3.1f : 3.1f;
        mb.addBoxLocal(0, sx, -0.05f, sigZ, 0.24f, 6.8f, 0.24f, rustSteel);
        mb.addBoxLocal(0, sx, 5.4f, sigZ, 0.46f, 1.35f, 0.32f, hexLin("#1d2024"));
        mb.addBoxLocal(0, sx, 6.25f, sigZ + (sigZ < 0 ? 0.18f : -0.18f), 0.22f, 0.22f, 0.06f, hexLin("#d93829"));
        mb.addBoxLocal(0, sx, 5.65f, sigZ + (sigZ < 0 ? 0.18f : -0.18f), 0.22f, 0.22f, 0.06f, hexLin("#38b856"));
    }
}

void buildBusTerminal(LandmarkMeshBuilder &mb) {
    const LinCol apronConc = hexLin("#949188");
    const LinCol shelterBlue = hexLin("#2d5f94");
    const LinCol creamConcrete = hexLin("#dcd6c7");
    const LinCol metalGrey = hexLin("#5d6268");
    const LinCol benchWood = hexLin("#8a5d3b");

    // Concrete bus bay plaza
    mb.addBoxLocal(0, 0.0f, -0.05f, 0.0f, 26.0f, 0.14f, 24.0f, apronConc);

    // Main open-bay passenger waiting concourse shelter + cantilevered roof
    mb.addBoxLocal(0, -6.5f, 0.09f, 0.0f, 6.5f, 0.28f, 20.0f, hexLin("#aba79e"));
    mb.addBoxLocal(0, -5.0f, 3.65f, 0.0f, 7.6f, 0.28f, 20.6f, shelterBlue);
    mb.addBoxLocal(0, -5.0f, 3.93f, 0.0f, 7.4f, 0.18f, 20.4f, creamConcrete);
    for (float z = -8.0f; z <= 8.0f; z += 4.0f) {
        mb.addCylinderLocal(0, -7.2f, 0.35f, z, 0.16f, 0.16f, 3.3f, 8, metalGrey);
        mb.addCylinderLocal(0, -4.0f, 0.35f, z, 0.16f, 0.16f, 3.3f, 8, metalGrey);
    }

    // Inspector & starter booth + sign
    mb.addBoxLocal(0, -8.0f, 0.35f, 6.5f, 3.4f, 2.95f, 4.0f, creamConcrete);
    mb.addBoxLocal(0, -6.28f, 1.5f, 6.5f, 0.12f, 1.0f, 2.2f, hexLin("#2a343d"));
    mb.addSignPanelLocal(-3.2f, 3.95f, 9.2f, 6.2f, 1.15f, 5, true, 90.0f);

    // Waiting benches under shelter
    for (float bz : {-5.5f, -1.5f, 2.0f}) {
        mb.addBoxLocal(0, -6.2f, 0.35f, bz, 0.65f, 0.45f, 2.5f, benchWood);
    }

    // 4 Parked Kolkata Buses in terminal bays
    struct BusSpec { float x, z, rot; const char *bodyHex; const char *roofHex; };
    const BusSpec buses[4] = {
        { 1.5f, -7.0f,  5.0f, "#2a69ab", "#e6eaef"},
        { 2.2f, -1.5f,  2.0f, "#d9a23b", "#8a3c2f"},
        { 2.8f,  4.2f, -4.0f, "#2a69ab", "#e6eaef"},
        { 7.5f, -4.2f, 85.0f, "#942b2d", "#e5e7ea"}
    };
    for (const auto &b : buses) {
        const LinCol body = hexLin(b.bodyHex);
        const LinCol top = hexLin(b.roofHex);
        const LinCol glass = hexLin("#263038");
        const LinCol tire = hexLin("#1d1e20");
        mb.addBoxLocal(0, b.x, 0.42f, b.z, 8.8f, 1.15f, 2.45f, body, b.rot);
        mb.addBoxLocal(0, b.x, 1.57f, b.z, 8.6f, 0.85f, 2.38f, glass, b.rot);
        mb.addBoxLocal(0, b.x, 2.42f, b.z, 8.7f, 0.45f, 2.42f, top, b.rot);
        // Simple wheel blocks
        for (float wx : {-2.7f, 2.7f}) {
            for (float wz : {-1.12f, 1.12f}) {
                const float rr = b.rot * kPi / 180.0f;
                const float ox = b.x + wx * std::cos(rr) + wz * std::sin(rr);
                const float oz = b.z - wx * std::sin(rr) + wz * std::cos(rr);
                mb.addBoxLocal(0, ox, 0.08f, oz, 0.9f, 0.72f, 0.32f, tire, b.rot);
            }
        }
    }
}

void buildLakePromenade(LandmarkMeshBuilder &mb) {
    const LinCol sandstone = hexLin("#bfa78e");
    const LinCol pavement = hexLin("#a6a298");
    const LinCol domeWhite = hexLin("#ebe6da");
    const LinCol domeTer = hexLin("#9e4e40");
    const LinCol wood = hexLin("#7c5338");
    const LinCol lampDark = hexLin("#2a2e33");
    const LinCol globe = hexLin("#fae6a7");

    // Lakeside stepped concrete ghat descending west into Dhakuria Lake
    for (int step = 0; step < 5; ++step) {
        const float sx = -static_cast<float>(step) * 0.75f - 1.5f;
        const float sy = 0.85f - static_cast<float>(step) * 0.22f;
        mb.addBoxLocal(0, sx, -0.08f, 0.0f, 0.80f, sy, 22.0f, sandstone);
    }

    // Main paved east bank walkway (z: -14..+14 m)
    mb.addBoxLocal(0, 2.2f, -0.05f, 0.0f, 6.2f, 0.24f, 28.0f, pavement);

    // Colonial balustrade railing along water edge & south approach
    for (int z = -12; z <= 12; z += 4) {
        if (std::abs(z) < 3) continue; // ghat steps opening
        mb.addBoxLocal(0, -0.7f, 0.18f, static_cast<float>(z), 0.34f, 1.05f, 0.34f, domeWhite);
        if (z < 12 && std::abs(z + 2) >= 3) {
            mb.addBoxLocal(0, -0.7f, 0.85f, static_cast<float>(z + 2), 0.22f, 0.16f, 4.0f, domeWhite);
        }
    }

    // Lakeside pavilion / gazebo overlooking the water
    mb.addBoxLocal(0, 2.5f, 0.18f, -6.5f, 6.4f, 0.35f, 6.4f, sandstone);
    for (float px : {-0.2f, 5.2f}) {
        for (float pz : {-9.2f, -3.8f}) {
            mb.addCylinderLocal(0, px, 0.52f, pz, 0.22f, 0.18f, 3.1f, 8, domeWhite);
        }
    }
    mb.addBoxLocal(0, 2.5f, 3.6f, -6.5f, 6.8f, 0.32f, 6.8f, domeWhite);
    mb.addCylinderLocal(0, 2.5f, 3.92f, -6.5f, 3.4f, 0.25f, 1.45f, 8, domeTer);
    mb.addSignPanelLocal(5.8f, 2.95f, -6.5f, 3.8f, 0.72f, 7, true, 90.0f);

    // Timber rowing jetty jutting out onto Dhakuria Lake
    mb.addBoxLocal(0, -5.2f, 0.15f, 6.5f, 7.2f, 0.22f, 2.6f, wood);
    for (float jx : {-4.5f, -7.8f}) {
        mb.addCylinderLocal(0, jx, -0.25f, 5.4f, 0.14f, 0.14f, 0.65f, 6, hexLin("#3d3a36"));
        mb.addCylinderLocal(0, jx, -0.25f, 7.6f, 0.14f, 0.14f, 0.65f, 6, hexLin("#3d3a36"));
    }

    // Park benches & heritage lamps
    for (float bz : {2.0f, 9.5f}) {
        mb.addBoxLocal(0, 3.4f, 0.18f, bz, 0.7f, 0.5f, 2.4f, wood);
    }
    for (float lz : {-11.0f, -1.5f, 10.5f}) {
        mb.addCylinderLocal(0, -0.4f, 0.18f, lz, 0.10f, 0.07f, 3.6f, 6, lampDark);
        mb.addBoxLocal(0, -0.4f, 3.78f, lz, 0.36f, 0.42f, 0.36f, globe);
    }
}

void buildGariahatCrossingAndFlyover(LandmarkMeshBuilder &mb, const QJsonArray &polyArr) {
    const LinCol blueRoof = hexLin("#235b96");
    const LinCol whiteBox = hexLin("#e3e6ea");
    const LinCol glass = hexLin("#2c3e4c");
    const LinCol gantrySteel = hexLin("#6c737c");
    const LinCol concGrey = hexLin("#a6a39a");
    const LinCol barrierCol = hexLin("#c4c0b4");

    // 1. Gariahat More / Crossing: Kolkata Traffic Police central booth + overhead sign gantry
    mb.addCylinderLocal(0, 0.0f, -0.02f, 0.0f, 3.8f, 3.6f, 0.26f, 12, concGrey);
    mb.addCylinderLocal(0, 0.0f, 0.24f, 0.0f, 1.55f, 1.55f, 1.25f, 6, whiteBox);
    mb.addCylinderLocal(0, 0.0f, 1.49f, 0.0f, 1.45f, 1.45f, 1.20f, 6, glass);
    mb.addCylinderLocal(0, 0.0f, 2.69f, 0.0f, 2.25f, 0.45f, 0.95f, 6, blueRoof);

    // Overhead steel sign gantry across Rash Behari Ave
    mb.addBoxLocal(0, -7.5f, -0.02f, -8.0f, 0.40f, 6.2f, 0.40f, gantrySteel);
    mb.addBoxLocal(0,  7.5f, -0.02f, -8.0f, 0.40f, 6.2f, 0.40f, gantrySteel);
    mb.addBoxLocal(0,  0.0f, 5.85f,  -8.0f, 15.6f, 0.42f, 0.38f, gantrySteel);
    mb.addSignPanelLocal(0.0f, 4.45f, -8.0f, 7.6f, 1.55f, 6, true, 0.0f);

    // 2. Elevated Gariahat Flyover viaduct following exact world polyline
    std::vector<QPointF> pts;
    pts.reserve(polyArr.size());
    for (const QJsonValue &v : polyArr) {
        const QJsonArray pair = v.toArray();
        if (pair.size() >= 2) {
            pts.emplace_back(pair[0].toDouble(), pair[1].toDouble());
        }
    }
    if (pts.size() < 2) return;

    mb.resetGlobalFrame();

    std::vector<float> cumDist(pts.size(), 0.0f);
    for (size_t i = 1; i < pts.size(); ++i) {
        cumDist[i] = cumDist[i - 1] + static_cast<float>(std::hypot(pts[i].x() - pts[i - 1].x(),
                                                                     pts[i].y() - pts[i - 1].y()));
    }
    const float totalLen = std::max(1.0f, cumDist.back());
    const float rampLen = std::min(155.0f, totalLen * 0.25f);
    constexpr float maxDeckY = 6.45f;
    constexpr float deckHalfW = 6.4f;

    auto deckElevAt = [&](float s) -> float {
        const float dEdge = std::min(s, totalLen - s);
        const float t = std::clamp(dEdge / rampLen, 0.0f, 1.0f);
        const float smooth = t * t * (3.0f - 2.0f * t);
        return 0.06f + smooth * maxDeckY;
    };

    float nextPierDist = 45.0f;
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const float ax = static_cast<float>(pts[i].x());
        const float ay = static_cast<float>(pts[i].y());
        const float bx = static_cast<float>(pts[i + 1].x());
        const float by = static_cast<float>(pts[i + 1].y());
        const float segLen = cumDist[i + 1] - cumDist[i];
        if (segLen < 0.5f) continue;

        const float ux = (bx - ax) / segLen;
        const float uy = (by - ay) / segLen;
        const float px = -uy;
        const float pz = -ux; // in 3D, mapY -> -Z so perp(ux, uy) = (-uy, ux) -> world (-uy, -ux)

        const float y0 = deckElevAt(cumDist[i]);
        const float y1 = deckElevAt(cumDist[i + 1]);
        const float u0 = cumDist[i] / 2.0f;
        const float u1 = cumDist[i + 1] / 2.0f;
        const float vSpan = deckHalfW / 2.0f;

        // Top asphalt wearing surface (subset 2 = asphaltMaterial)
        mb.addQuadWorld(2,
                        {ax - px * deckHalfW, y0, -ay - pz * deckHalfW, 0, 1, 0, u0, -vSpan, 1, 1, 1, 1},
                        {ax + px * deckHalfW, y0, -ay + pz * deckHalfW, 0, 1, 0, u0,  vSpan, 1, 1, 1, 1},
                        {bx + px * deckHalfW, y1, -by + pz * deckHalfW, 0, 1, 0, u1,  vSpan, 1, 1, 1, 1},
                        {bx - px * deckHalfW, y1, -by - pz * deckHalfW, 0, 1, 0, u1, -vSpan, 1, 1, 1, 1});

        // Box-girder soffit & side fascias (subset 0 = concGrey)
        const float girderDepth = 1.25f;
        const float innerW = deckHalfW - 0.9f;
        mb.addQuadWorld(0,
                        {ax + px * deckHalfW, y0, -ay + pz * deckHalfW, px, 0, pz, 0, 0, concGrey.r, concGrey.g, concGrey.b, 1},
                        {bx + px * deckHalfW, y1, -by + pz * deckHalfW, px, 0, pz, 1, 0, concGrey.r, concGrey.g, concGrey.b, 1},
                        {bx + px * innerW, y1 - girderDepth, -by + pz * innerW, px, -0.4f, pz, 1, 1, concGrey.r * 0.78f, concGrey.g * 0.78f, concGrey.b * 0.78f, 1},
                        {ax + px * innerW, y0 - girderDepth, -ay + pz * innerW, px, -0.4f, pz, 0, 1, concGrey.r * 0.78f, concGrey.g * 0.78f, concGrey.b * 0.78f, 1});
        mb.addQuadWorld(0,
                        {bx - px * deckHalfW, y1, -by - pz * deckHalfW, -px, 0, -pz, 0, 0, concGrey.r, concGrey.g, concGrey.b, 1},
                        {ax - px * deckHalfW, y0, -ay - pz * deckHalfW, -px, 0, -pz, 1, 0, concGrey.r, concGrey.g, concGrey.b, 1},
                        {ax - px * innerW, y0 - girderDepth, -ay - pz * innerW, -px, -0.4f, -pz, 1, 1, concGrey.r * 0.78f, concGrey.g * 0.78f, concGrey.b * 0.78f, 1},
                        {bx - px * innerW, y1 - girderDepth, -by - pz * innerW, -px, -0.4f, -pz, 0, 1, concGrey.r * 0.78f, concGrey.g * 0.78f, concGrey.b * 0.78f, 1});
        // Soffit underside
        mb.addQuadWorld(0,
                        {bx - px * innerW, y1 - girderDepth, -by - pz * innerW, 0, -1, 0, 0, 0, concGrey.r * 0.65f, concGrey.g * 0.65f, concGrey.b * 0.65f, 1},
                        {bx + px * innerW, y1 - girderDepth, -by + pz * innerW, 0, -1, 0, 1, 0, concGrey.r * 0.65f, concGrey.g * 0.65f, concGrey.b * 0.65f, 1},
                        {ax + px * innerW, y0 - girderDepth, -ay + pz * innerW, 0, -1, 0, 1, 1, concGrey.r * 0.65f, concGrey.g * 0.65f, concGrey.b * 0.65f, 1},
                        {ax - px * innerW, y0 - girderDepth, -ay - pz * innerW, 0, -1, 0, 0, 1, concGrey.r * 0.65f, concGrey.g * 0.65f, concGrey.b * 0.65f, 1});

        // Concrete Jersey crash barriers along both edges
        for (float side : {-1.0f, 1.0f}) {
            const float oW = deckHalfW * side;
            const float iW = (deckHalfW - 0.38f) * side;
            mb.addQuadWorld(0,
                            {ax + px * oW, y0, -ay + pz * oW, px * side, 0, pz * side, 0, 0, barrierCol.r, barrierCol.g, barrierCol.b, 1},
                            {bx + px * oW, y1, -by + pz * oW, px * side, 0, pz * side, 1, 0, barrierCol.r, barrierCol.g, barrierCol.b, 1},
                            {bx + px * oW, y1 + 0.92f, -by + pz * oW, px * side, 0, pz * side, 1, 1, barrierCol.r, barrierCol.g, barrierCol.b, 1},
                            {ax + px * oW, y0 + 0.92f, -ay + pz * oW, px * side, 0, pz * side, 0, 1, barrierCol.r, barrierCol.g, barrierCol.b, 1});
            mb.addQuadWorld(0,
                            {ax + px * iW, y0 + 0.92f, -ay + pz * iW, 0, 1, 0, 0, 0, barrierCol.r, barrierCol.g, barrierCol.b, 1},
                            {ax + px * oW, y0 + 0.92f, -ay + pz * oW, 0, 1, 0, 1, 0, barrierCol.r, barrierCol.g, barrierCol.b, 1},
                            {bx + px * oW, y1 + 0.92f, -by + pz * oW, 0, 1, 0, 1, 1, barrierCol.r, barrierCol.g, barrierCol.b, 1},
                            {bx + px * iW, y1 + 0.92f, -by + pz * iW, 0, 1, 0, 0, 1, barrierCol.r, barrierCol.g, barrierCol.b, 1});
        }

        // Support T-piers every ~32 m on elevated sections
        if (cumDist[i] >= nextPierDist && y0 > 2.4f) {
            const float segAng = std::atan2(-ux, -uy) * 180.0f / kPi;
            mb.beginLandmark(ax, ay, segAng, 1.0f);
            mb.addCylinderLocal(0, 0.0f, -0.10f, 0.0f, 1.05f, 0.95f, y0 - girderDepth + 0.25f, 8, concGrey);
            mb.addBoxLocal(0, 0.0f, y0 - girderDepth - 0.55f, 0.0f, 8.6f, 0.72f, 1.65f, concGrey);
            // Flyover double-arm streetlamp every other pier
            mb.addCylinderLocal(0, 0.0f, y0, 0.0f, 0.09f, 0.06f, 5.2f, 6, gantrySteel);
            mb.addBoxLocal(0, 0.0f, y0 + 5.15f, 0.0f, 3.2f, 0.10f, 0.16f, gantrySteel);
            mb.resetGlobalFrame();
            nextPierDist = cumDist[i] + 34.0f;
        }
    }
}

} // namespace

LandmarkBuilder::LandmarkBuilder(QObject *parent)
    : QObject(parent) {
}

LandmarkBuilder::~LandmarkBuilder() {
    delete m_geo;
}

void LandmarkBuilder::ensureSignageTexture() {
    QString cacheRoot = QString::fromUtf8(KOLKATA_CACHE_DIR);
    QDir rootDir(cacheRoot);
    if (cacheRoot.isEmpty() || !QDir(rootDir.path()).exists()) {
        rootDir.mkpath(".");
    }
    m_signageDir = rootDir.filePath("textures/partB");
    QDir dir(m_signageDir);
    if (!dir.exists()) dir.mkpath(".");

    m_signageBaseUrl = QUrl::fromLocalFile(dir.absolutePath() + "/").toString();

    const QString outFile = dir.filePath("landmarks_signage.png");
    const QString stamp = dir.filePath(".partB_v2");
    if (QFileInfo::exists(outFile) && QFileInfo::exists(stamp)) {
        return;
    }

    // 12 rows x 88 px = 1056 px height (exact 1/12 per row)
    QImage img(512, 1056, QImage::Format_RGBA8888);
    img.fill(Qt::transparent);

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QStringList benFams = QFontDatabase::families(QFontDatabase::Bengali);
    const QString benFam = benFams.isEmpty() ? QString() : benFams.first();

    struct SignRow {
        QColor bg, border, fg;
        QString topText, botText;
        bool useBen;
    };
    const SignRow rows[12] = {
        {QColor("#5b1f1c"), QColor("#d9be78"), QColor("#f5eedb"),
         "JADAVPUR UNIVERSITY", "GATE NO. 1  •  OPP. 8B BUS STAND", false},
        {QColor("#5b1f1c"), QColor("#d9be78"), QColor("#f5eedb"),
         "JADAVPUR UNIVERSITY", "GATE NO. 2  •  PRAYUKTI & AUROBINDO", false},
        {QColor("#5b1f1c"), QColor("#d9be78"), QColor("#f5eedb"),
         "JADAVPUR UNIVERSITY", "GATE NO. 3  •  MAIN CAMPUS GATE", false},
        {QColor("#5b1f1c"), QColor("#d9be78"), QColor("#f5eedb"),
         "JADAVPUR UNIVERSITY", "GATE NO. 4  •  NORTH ARTS GATE", false},
        {QColor("#d9a926"), QColor("#1e2022"), QColor("#141517"),
         "JADAVPUR", benFam.isEmpty() ? "SOUTH SUBURBAN SECTION" : QString::fromUtf8("যাদবপুর  •  SEALDAH SOUTH"), !benFam.isEmpty()},
        {QColor("#1c4d84"), QColor("#e8ecef"), QColor("#ffffff"),
         "JADAVPUR 8B TERMINUS", "CSTC  •  WBTC  •  PRIVATE BUSES", false},
        {QColor("#1e6243"), QColor("#e5e8ec"), QColor("#ffffff"),
         "GARIAHAT MORE  ↑", "RASH BEHARI AVE  ↔  GARIAHAT FLYOVER", false},
        {QColor("#2c4a3e"), QColor("#d8c8a0"), QColor("#f2ead5"),
         "RABINDRA SAROBAR", "DHAKURIA LAKE PROMENADE", false},
        {QColor("#57221d"), QColor("#dfc37e"), QColor("#f7f0dc"),
         "AUROBINDO BHAVAN", "ADMINISTRATIVE BUILDING  •  JU", false},
        {QColor("#183c63"), QColor("#b9cee3"), QColor("#f2f6fa"),
         "PRAYUKTI BHAVAN", "CSE & ETCE  •  TECH COMPLEX", false},
        {QColor("#692a22"), QColor("#dec487"), QColor("#f6efde"),
         "ELECTRICAL ENGINEERING", "DEPT. & HIGH TENSION LAB  •  JU", false},
        {QColor("#4e3322"), QColor("#d9be78"), QColor("#f5eedc"),
         "CHEMICAL ENGINEERING", "DEPARTMENT OF CHEMICAL ENG.  •  JU", false}
    };

    for (int r = 0; r < 12; ++r) {
        const int y = r * 88 + 3;
        const int h = 82;
        p.fillRect(4, y, 504, h, rows[r].bg);
        p.setPen(QPen(rows[r].border, 4));
        p.drawRect(6, y + 2, 500, h - 4);

        p.setPen(rows[r].fg);
        QFont f1("SansSerif", 21, QFont::Bold);
        p.setFont(f1);
        p.drawText(QRect(14, y + 6, 484, 38), Qt::AlignCenter, rows[r].topText);

        QFont f2(rows[r].useBen ? benFam : "SansSerif", 12, QFont::DemiBold);
        p.setFont(f2);
        p.drawText(QRect(14, y + 46, 484, 28), Qt::AlignCenter, rows[r].botText);
    }
    p.end();

    img.save(outFile, "PNG");
    QFile sf(stamp);
    if (sf.open(QIODevice::WriteOnly)) sf.write("ok");
}

void LandmarkBuilder::build() {
    ensureSignageTexture();

    QString path;
    const QString configured = QString::fromUtf8(KOLKATA_DATA_DIR);
    if (!configured.isEmpty()) {
        const QString p = QDir(configured).filePath("landmarks_manual.json");
        if (QFileInfo::exists(p)) path = p;
    }
    if (path.isEmpty()) {
        const QString fallback = QDir::current().filePath("data/landmarks_manual.json");
        if (QFileInfo::exists(fallback)) path = fallback;
    }

    LandmarkMeshBuilder mb;
    m_landmarkCount = 0;

    QFile f(path);
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        const QJsonArray arr = doc.object().value("landmarks").toArray();
        for (const QJsonValue &val : arr) {
            const QJsonObject obj = val.toObject();
            const float lx = static_cast<float>(obj.value("x").toDouble());
            const float ly = static_cast<float>(obj.value("y").toDouble());
            const float yawDeg = static_cast<float>(obj.value("yawDeg").toDouble(0.0));
            const float scale = static_cast<float>(obj.value("scale").toDouble(1.0));
            const QString type = obj.value("type").toString("custom");

            mb.beginLandmark(lx, ly, yawDeg, scale);
            if (type == "university_gate") {
                const int gateNum = obj.value("gateNumber").toInt(3);
                buildUniversityGate(mb, gateNum);
            } else if (type == "railway_station") {
                // Handled by RailwaySystem (parallel to real tracks, no duplicate geometry)
            } else if (type == "bus_terminal") {
                buildBusTerminal(mb);
            } else if (type == "lake_promenade") {
                buildLakePromenade(mb);
            } else if (type == "flyover_crossing") {
                buildGariahatCrossingAndFlyover(mb, obj.value("polyline").toArray());
            }

            // Generic JSON primitives support so user can add landmarks directly via landmarks_manual.json
            mb.beginLandmark(lx, ly, yawDeg, scale);
            const QJsonArray prims = obj.value("primitives").toArray();
            for (const QJsonValue &pv : prims) {
                const QJsonObject po = pv.toObject();
                const QString shape = po.value("shape").toString("box");
                const QJsonArray pos = po.value("pos").toArray();
                const QJsonArray sz = po.value("size").toArray();
                if (pos.size() < 3 || sz.size() < 3) continue;
                const float px = static_cast<float>(pos[0].toDouble());
                const float py = static_cast<float>(pos[1].toDouble());
                const float pz = static_cast<float>(pos[2].toDouble());
                const float w = static_cast<float>(sz[0].toDouble(1.0));
                const float h = static_cast<float>(sz[1].toDouble(1.0));
                const float d = static_cast<float>(sz[2].toDouble(1.0));
                const float rotY = static_cast<float>(po.value("rotY").toDouble(0.0));
                const LinCol col = colLin(QColor(po.value("color").toString("#b8b2a4")));

                if (shape == "cylinder") {
                    mb.addCylinderLocal(0, px, py, pz, w * 0.5f, w * 0.5f, h, 10, col);
                } else if (shape == "gable") {
                    mb.addGableRoofLocal(0, px, py, pz, w, h, d, col);
                } else {
                    mb.addBoxLocal(0, px, py, pz, w, h, d, col, rotY);
                }
            }
            m_landmarkCount++;
        }
    }

    MeshData mesh = mb.finalize();
    m_triangleCount = mesh.triangleCount();

    if (!m_geo) {
        m_geo = new TileGeometry();
        QJSEngine::setObjectOwnership(m_geo, QJSEngine::CppOwnership);
    }
    m_geo->setMeshData(mesh);
    qInfo() << "[LandmarkBuilder] Built" << m_landmarkCount << "manual landmarks |"
            << m_triangleCount << "triangles";
}

