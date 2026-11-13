#include "CarModelGeometry.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kPi = 3.14159265358979323846f;

inline float srgbLin(float c) {
    return (c <= 0.04045f) ? (c / 12.92f) : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

inline QVector3D linCol(const QColor &col) {
    return QVector3D(srgbLin(col.redF()), srgbLin(col.greenF()), srgbLin(col.blueF()));
}

} // namespace

CarPartGeometry::CarPartGeometry(QQuick3DObject *parent)
    : QQuick3DGeometry(parent) {
}

void CarPartGeometry::setMeshData(const MeshData &mesh) {
    clear();
    if (mesh.isEmpty()) {
        update();
        return;
    }

    QByteArray vBytes(reinterpret_cast<const char *>(mesh.vertices.data()),
                      static_cast<int>(mesh.vertices.size() * sizeof(VertexPNColor)));
    QByteArray iBytes(reinterpret_cast<const char *>(mesh.indices.data()),
                      static_cast<int>(mesh.indices.size() * sizeof(uint32_t)));

    setVertexData(vBytes);
    setIndexData(iBytes);
    setStride(sizeof(VertexPNColor));
    setPrimitiveType(QQuick3DGeometry::PrimitiveType::Triangles);
    setBounds(mesh.boundsMin, mesh.boundsMax);

    addAttribute(QQuick3DGeometry::Attribute::PositionSemantic, 0,
                 QQuick3DGeometry::Attribute::F32Type);
    addAttribute(QQuick3DGeometry::Attribute::NormalSemantic, 3 * sizeof(float),
                 QQuick3DGeometry::Attribute::F32Type);
    addAttribute(QQuick3DGeometry::Attribute::TexCoord0Semantic, 6 * sizeof(float),
                 QQuick3DGeometry::Attribute::F32Type);
    addAttribute(QQuick3DGeometry::Attribute::ColorSemantic, 8 * sizeof(float),
                 QQuick3DGeometry::Attribute::F32Type);
    addAttribute(QQuick3DGeometry::Attribute::TexCoord1Semantic, 12 * sizeof(float),
                 QQuick3DGeometry::Attribute::F32Type);
    addAttribute(QQuick3DGeometry::Attribute::IndexSemantic, 0,
                 QQuick3DGeometry::Attribute::U32Type);

    for (size_t s = 0; s < mesh.subsets.size(); ++s) {
        const auto &sub = mesh.subsets[s];
        addSubset(static_cast<int>(sub.offset), static_cast<int>(sub.count),
                  sub.boundsMin, sub.boundsMax, QString::number(s));
    }

    update();
}

CarModel::CarModel(QObject *parent)
    : QObject(parent) {
    m_frontGeo = new CarPartGeometry();
    m_rearGeo = new CarPartGeometry();
    m_leftGeo = new CarPartGeometry();
    m_rightGeo = new CarPartGeometry();
    m_chassisRoofGeo = new CarPartGeometry();
    m_glassGeo = new CarPartGeometry();
    m_headlightsGeo = new CarPartGeometry();
    m_brakeLightsGeo = new CarPartGeometry();
    m_wheelLeftGeo = new CarPartGeometry();
    m_wheelRightGeo = new CarPartGeometry();

    buildAllMeshes();
}

void CarModel::buildAllMeshes() {
    buildFrontPanel();
    buildRearPanel();
    buildSidePanels();
    buildChassisRoof();
    buildGlass();
    buildLights();
    buildWheels();
}

void CarModel::buildFrontPanel() {
    MeshData mesh;
    // Front panel: Bumper (light grey), nose grille, hood (bright red), and front license plate
    // Subdivided 8x6 grid (>= 6x4)
    constexpr int Nx = 8;
    constexpr int Nz = 6;
    const QVector3D paintCol = linCol(m_bodyColor);
    const QVector3D bumperCol = linCol(QColor("#C8CDD2")); // Light grey bumper
    const QVector3D plateCol = linCol(QColor("#F0F2F5"));  // Front plate quad (white)
    const QVector3D borderCol = linCol(QColor("#181A1D")); // Dark plate border

    uint32_t baseIdx = static_cast<uint32_t>(mesh.vertices.size());
    for (int iz = 0; iz < Nz; ++iz) {
        float fz = static_cast<float>(iz) / (Nz - 1);
        float z = -2.00f + fz * 1.15f; // z in [-2.00, -0.85]

        for (int ix = 0; ix < Nx; ++ix) {
            float fx = static_cast<float>(ix) / (Nx - 1);
            float u = fx * 2.0f - 1.0f; // [-1, 1]
            float x = u * (0.88f - fz * 0.04f);

            float yBumper = 0.15f + 0.28f * (1.0f - u * u); // Ground clearance 0.15 m
            float yHood = 0.88f - 0.05f * (u * u);
            float y = (1.0f - fz) * yBumper + fz * yHood + 0.035f * std::sin(fz * kPi);

            float nx = u * 0.35f;
            float ny = 0.40f + 0.55f * fz;
            float nz = -(0.85f - 0.50f * fz);
            float len = std::sqrt(nx * nx + ny * ny + nz * nz);
            nx /= len; ny /= len; nz /= len;

            // Bumper is light grey for the lower 2 rows (iz <= 1)
            const QVector3D &col = (iz <= 1) ? bumperCol : paintCol;

            VertexPNColor v;
            v.x = x; v.y = y; v.z = z;
            v.nx = nx; v.ny = ny; v.nz = nz;
            v.u = fx; v.v = fz;
            v.r = col.x(); v.g = col.y(); v.b = col.z(); v.a = 1.0f;
            mesh.addVertex(v);
        }
    }

    for (int iz = 0; iz < Nz - 1; ++iz) {
        for (int ix = 0; ix < Nx - 1; ++ix) {
            uint32_t i0 = baseIdx + iz * Nx + ix;
            uint32_t i1 = i0 + 1;
            uint32_t i2 = i0 + Nx;
            uint32_t i3 = i2 + 1;
            mesh.addTriangle(i0, i2, i1);
            mesh.addTriangle(i1, i2, i3);
        }
    }

    // Front Licence Plate Quad on Bumper center
    auto addPlateQuad = [&](const QVector3D &p0, const QVector3D &p1,
                            const QVector3D &p2, const QVector3D &p3, const QVector3D &col) {
        uint32_t idx = static_cast<uint32_t>(mesh.vertices.size());
        QVector3D edge1 = p1 - p0;
        QVector3D edge2 = p2 - p0;
        QVector3D norm = QVector3D::crossProduct(edge1, edge2).normalized();
        auto pushV = [&](const QVector3D &p, float u, float v) {
            VertexPNColor vert;
            vert.x = p.x(); vert.y = p.y(); vert.z = p.z();
            vert.nx = norm.x(); vert.ny = norm.y(); vert.nz = norm.z();
            vert.u = u; vert.v = v;
            vert.r = col.x(); vert.g = col.y(); vert.b = col.z(); vert.a = 1.0f;
            mesh.addVertex(vert);
        };
        pushV(p0, 0, 0); pushV(p1, 1, 0); pushV(p2, 1, 1); pushV(p3, 0, 1);
        mesh.addTriangle(idx, idx + 1, idx + 2);
        mesh.addTriangle(idx, idx + 2, idx + 3);
    };

    // Plate backing / border
    addPlateQuad(QVector3D(-0.25f, 0.22f, -2.01f), QVector3D( 0.25f, 0.22f, -2.01f),
                 QVector3D( 0.25f, 0.35f, -2.01f), QVector3D(-0.25f, 0.35f, -2.01f), borderCol);
    // Plate white face
    addPlateQuad(QVector3D(-0.23f, 0.24f, -2.015f), QVector3D( 0.23f, 0.24f, -2.015f),
                 QVector3D( 0.23f, 0.33f, -2.015f), QVector3D(-0.23f, 0.33f, -2.015f), plateCol);

    mesh.finalizeBounds();
    m_frontGeo->setMeshData(mesh);
}

void CarModel::buildRearPanel() {
    MeshData mesh;
    // Rear panel: Tailgate, hatch curve (bright red), and rear bumper (light grey) + yellow license plate
    // Subdivided 8x6 grid (>= 6x4)
    constexpr int Nx = 8;
    constexpr int Nz = 6;
    const QVector3D paintCol = linCol(m_bodyColor);
    const QVector3D bumperCol = linCol(QColor("#C8CDD2"));    // Light grey rear bumper
    const QVector3D rearPlateCol = linCol(QColor("#FFC400")); // Kolkata amber/yellow plate
    const QVector3D borderCol = linCol(QColor("#181A1D"));

    uint32_t baseIdx = static_cast<uint32_t>(mesh.vertices.size());
    for (int iz = 0; iz < Nz; ++iz) {
        float fz = static_cast<float>(iz) / (Nz - 1);
        float z = 1.25f + fz * 0.75f; // z in [1.25, 2.00]

        for (int ix = 0; ix < Nx; ++ix) {
            float fx = static_cast<float>(ix) / (Nx - 1);
            float u = fx * 2.0f - 1.0f;
            float x = u * (0.86f + fz * 0.03f);

            float yHatchTop = 0.94f - 0.04f * (u * u);
            float yBumper = 0.15f + 0.16f * (1.0f - u * u); // Ground clearance 0.15 m
            float y = (1.0f - fz) * yHatchTop + fz * yBumper;

            float nx = u * 0.30f;
            float ny = 0.35f * (1.0f - fz);
            float nz = 0.88f;
            float len = std::sqrt(nx * nx + ny * ny + nz * nz);
            nx /= len; ny /= len; nz /= len;

            // Lower rows (iz >= 4) form the light grey bumper
            const QVector3D &col = (iz >= 4) ? bumperCol : paintCol;

            VertexPNColor v;
            v.x = x; v.y = y; v.z = z;
            v.nx = nx; v.ny = ny; v.nz = nz;
            v.u = fx; v.v = fz;
            v.r = col.x(); v.g = col.y(); v.b = col.z(); v.a = 1.0f;
            mesh.addVertex(v);
        }
    }

    for (int iz = 0; iz < Nz - 1; ++iz) {
        for (int ix = 0; ix < Nx - 1; ++ix) {
            uint32_t i0 = baseIdx + iz * Nx + ix;
            uint32_t i1 = i0 + 1;
            uint32_t i2 = i0 + Nx;
            uint32_t i3 = i2 + 1;
            mesh.addTriangle(i0, i1, i2);
            mesh.addTriangle(i1, i3, i2);
        }
    }

    auto addPlateQuad = [&](const QVector3D &p0, const QVector3D &p1,
                            const QVector3D &p2, const QVector3D &p3, const QVector3D &col) {
        uint32_t idx = static_cast<uint32_t>(mesh.vertices.size());
        QVector3D edge1 = p1 - p0;
        QVector3D edge2 = p2 - p0;
        QVector3D norm = QVector3D::crossProduct(edge1, edge2).normalized();
        auto pushV = [&](const QVector3D &p, float u, float v) {
            VertexPNColor vert;
            vert.x = p.x(); vert.y = p.y(); vert.z = p.z();
            vert.nx = norm.x(); vert.ny = norm.y(); vert.nz = norm.z();
            vert.u = u; vert.v = v;
            vert.r = col.x(); vert.g = col.y(); vert.b = col.z(); vert.a = 1.0f;
            mesh.addVertex(vert);
        };
        pushV(p0, 0, 0); pushV(p1, 1, 0); pushV(p2, 1, 1); pushV(p3, 0, 1);
        mesh.addTriangle(idx, idx + 1, idx + 2);
        mesh.addTriangle(idx, idx + 2, idx + 3);
    };

    // Rear Licence Plate Quad on Bumper center
    addPlateQuad(QVector3D( 0.25f, 0.24f, 2.01f), QVector3D(-0.25f, 0.24f, 2.01f),
                 QVector3D(-0.25f, 0.37f, 2.01f), QVector3D( 0.25f, 0.37f, 2.01f), borderCol);
    addPlateQuad(QVector3D( 0.23f, 0.26f, 2.015f), QVector3D(-0.23f, 0.26f, 2.015f),
                 QVector3D(-0.23f, 0.35f, 2.015f), QVector3D( 0.23f, 0.35f, 2.015f), rearPlateCol);

    mesh.finalizeBounds();
    m_rearGeo->setMeshData(mesh);
}

void CarModel::buildSidePanels() {
    // Left side panel: x = -0.90, grid 10x6 (>= 6x4)
    // Right side panel: x = +0.90, grid 10x6 (>= 6x4)
    constexpr int Nz = 10;
    constexpr int Ny = 6;
    const QVector3D paintCol = linCol(m_bodyColor);

    auto buildSide = [&](CarPartGeometry *geo, float sideSign) {
        MeshData mesh;
        uint32_t baseIdx = static_cast<uint32_t>(mesh.vertices.size());

        for (int iy = 0; iy < Ny; ++iy) {
            float fy = static_cast<float>(iy) / (Ny - 1);
            float y = 0.15f + fy * 0.76f; // y in [0.15, 0.91]

            for (int iz = 0; iz < Nz; ++iz) {
                float fz = static_cast<float>(iz) / (Nz - 1);
                float z = -1.98f + fz * 3.96f; // z in [-1.98, 1.98] (4.0 m total length)

                // Wheel arch cutouts near front (z = -1.2) and rear (z = 1.2)
                float dFrontWheel = std::abs(z - (-1.20f));
                float dRearWheel = std::abs(z - 1.20f);
                float archDist = std::min(dFrontWheel, dRearWheel);
                float archCutout = (archDist < 0.46f) ? std::max(0.0f, (0.46f - archDist) * 0.42f) : 0.0f;
                float curY = y + archCutout * (1.0f - fy);

                // Slight body tumblehome (narrower at top and bottom, width 1.80 m)
                float bodyCurv = 0.025f * (1.0f - std::pow(fy * 2.0f - 1.0f, 2.0f));
                float x = sideSign * (0.88f + bodyCurv);

                float nx = sideSign * 0.95f;
                float ny = (fy - 0.5f) * 0.25f;
                float nz = (fz - 0.5f) * 0.20f;
                float len = std::sqrt(nx * nx + ny * ny + nz * nz);
                nx /= len; ny /= len; nz /= len;

                VertexPNColor v;
                v.x = x; v.y = curY; v.z = z;
                v.nx = nx; v.ny = ny; v.nz = nz;
                v.u = fz; v.v = fy;
                v.r = paintCol.x(); v.g = paintCol.y(); v.b = paintCol.z(); v.a = 1.0f;
                mesh.addVertex(v);
            }
        }

        for (int iy = 0; iy < Ny - 1; ++iy) {
            for (int iz = 0; iz < Nz - 1; ++iz) {
                uint32_t i0 = baseIdx + iy * Nz + iz;
                uint32_t i1 = i0 + 1;
                uint32_t i2 = i0 + Nz;
                uint32_t i3 = i2 + 1;
                if (sideSign < 0.0f) {
                    mesh.addTriangle(i0, i1, i2);
                    mesh.addTriangle(i1, i3, i2);
                } else {
                    mesh.addTriangle(i0, i2, i1);
                    mesh.addTriangle(i1, i2, i3);
                }
            }
        }

        mesh.finalizeBounds();
        geo->setMeshData(mesh);
    };

    buildSide(m_leftGeo, -1.0f);
    buildSide(m_rightGeo, 1.0f);
}

void CarModel::buildChassisRoof() {
    MeshData mesh;
    const QVector3D paintCol = linCol(m_bodyColor);
    const QVector3D chassisCol = linCol(QColor("#1A1D20")); // Dark underbody
    const QVector3D trimCol = linCol(QColor("#25282C"));    // Dark pillars / mirror housing
    const QVector3D mirrorGlassCol = linCol(QColor("#7B8D9E")); // Rear-facing mirror glass

    auto addQuad = [&](const QVector3D &p0, const QVector3D &p1,
                       const QVector3D &p2, const QVector3D &p3,
                       const QVector3D &col) {
        uint32_t idx = static_cast<uint32_t>(mesh.vertices.size());
        QVector3D edge1 = p1 - p0;
        QVector3D edge2 = p2 - p0;
        QVector3D norm = QVector3D::crossProduct(edge1, edge2).normalized();

        auto pushV = [&](const QVector3D &p, float u, float v) {
            VertexPNColor vert;
            vert.x = p.x(); vert.y = p.y(); vert.z = p.z();
            vert.nx = norm.x(); vert.ny = norm.y(); vert.nz = norm.z();
            vert.u = u; vert.v = v;
            vert.r = col.x(); vert.g = col.y(); vert.b = col.z(); vert.a = 1.0f;
            mesh.addVertex(vert);
        };
        pushV(p0, 0, 0); pushV(p1, 1, 0); pushV(p2, 1, 1); pushV(p3, 0, 1);
        mesh.addTriangle(idx, idx + 1, idx + 2);
        mesh.addTriangle(idx, idx + 2, idx + 3);
    };

    // 1. Recessed underbody floor (no dark rectangle near ground)
    addQuad(QVector3D(-0.65f, 0.28f,  1.60f), QVector3D( 0.65f, 0.28f,  1.60f),
            QVector3D( 0.65f, 0.28f, -1.60f), QVector3D(-0.65f, 0.28f, -1.60f), chassisCol);

    // 2. Roof slab at y = 1.45 m (total height 1.45 m)
    addQuad(QVector3D(-0.72f, 1.45f, -0.25f), QVector3D( 0.72f, 1.45f, -0.25f),
            QVector3D( 0.72f, 1.45f,  1.25f), QVector3D(-0.72f, 1.45f,  1.25f), paintCol);

    // 3. A-Pillars (Left & Right)
    addQuad(QVector3D(-0.82f, 0.88f, -0.85f), QVector3D(-0.78f, 0.88f, -0.85f),
            QVector3D(-0.68f, 1.45f, -0.25f), QVector3D(-0.72f, 1.45f, -0.25f), trimCol);
    addQuad(QVector3D( 0.78f, 0.88f, -0.85f), QVector3D( 0.82f, 0.88f, -0.85f),
            QVector3D( 0.72f, 1.45f, -0.25f), QVector3D( 0.68f, 1.45f, -0.25f), trimCol);

    // 4. B-Pillars (Left & Right at z = 0.45)
    addQuad(QVector3D(-0.84f, 0.90f, 0.42f), QVector3D(-0.84f, 0.90f, 0.48f),
            QVector3D(-0.72f, 1.45f, 0.48f), QVector3D(-0.72f, 1.45f, 0.42f), trimCol);
    addQuad(QVector3D( 0.84f, 0.90f, 0.48f), QVector3D( 0.84f, 0.90f, 0.42f),
            QVector3D( 0.72f, 1.45f, 0.42f), QVector3D( 0.72f, 1.45f, 0.48f), trimCol);

    // 5. C-Pillars (Left & Right at z in [1.25, 1.65])
    addQuad(QVector3D(-0.84f, 0.92f, 1.25f), QVector3D(-0.82f, 0.92f, 1.65f),
            QVector3D(-0.70f, 1.45f, 1.25f), QVector3D(-0.72f, 1.45f, 1.25f), paintCol);
    addQuad(QVector3D( 0.82f, 0.92f, 1.65f), QVector3D( 0.84f, 0.92f, 1.25f),
            QVector3D( 0.72f, 1.45f, 1.25f), QVector3D( 0.70f, 1.45f, 1.25f), paintCol);

    // 6. Front Grille insert
    addQuad(QVector3D(-0.55f, 0.32f, -1.99f), QVector3D( 0.55f, 0.32f, -1.99f),
            QVector3D( 0.55f, 0.52f, -1.98f), QVector3D(-0.55f, 0.52f, -1.98f), trimCol);

    // 7. Left Side Mirror
    // Housing box: x in [-1.02, -0.88], y in [0.93, 1.03], z in [-0.74, -0.62]
    addQuad(QVector3D(-1.02f, 1.03f, -0.74f), QVector3D(-0.88f, 1.03f, -0.74f),
            QVector3D(-0.88f, 1.03f, -0.62f), QVector3D(-1.02f, 1.03f, -0.62f), trimCol); // Top
    addQuad(QVector3D(-1.02f, 0.93f, -0.74f), QVector3D(-1.02f, 1.03f, -0.74f),
            QVector3D(-0.88f, 1.03f, -0.74f), QVector3D(-0.88f, 0.93f, -0.74f), trimCol); // Front
    addQuad(QVector3D(-1.02f, 0.93f, -0.62f), QVector3D(-0.88f, 0.93f, -0.62f),
            QVector3D(-0.88f, 1.03f, -0.62f), QVector3D(-1.02f, 1.03f, -0.62f), mirrorGlassCol); // Rear (glass!)

    // 8. Right Side Mirror
    // Housing box: x in [0.88, 1.02], y in [0.93, 1.03], z in [-0.74, -0.62]
    addQuad(QVector3D( 0.88f, 1.03f, -0.74f), QVector3D( 1.02f, 1.03f, -0.74f),
            QVector3D( 1.02f, 1.03f, -0.62f), QVector3D( 0.88f, 1.03f, -0.62f), trimCol); // Top
    addQuad(QVector3D( 0.88f, 0.93f, -0.74f), QVector3D( 0.88f, 1.03f, -0.74f),
            QVector3D( 1.02f, 1.03f, -0.74f), QVector3D( 1.02f, 0.93f, -0.74f), trimCol); // Front
    addQuad(QVector3D( 1.02f, 0.93f, -0.62f), QVector3D( 0.88f, 0.93f, -0.62f),
            QVector3D( 0.88f, 1.03f, -0.62f), QVector3D( 1.02f, 1.03f, -0.62f), mirrorGlassCol); // Rear (glass!)

    mesh.finalizeBounds();
    m_chassisRoofGeo->setMeshData(mesh);
}

void CarModel::buildGlass() {
    MeshData mesh;
    const QVector3D glassCol = linCol(QColor("#1A2530")); // Tinted automotive glass

    auto addQuad = [&](const QVector3D &p0, const QVector3D &p1,
                       const QVector3D &p2, const QVector3D &p3) {
        uint32_t idx = static_cast<uint32_t>(mesh.vertices.size());
        QVector3D edge1 = p1 - p0;
        QVector3D edge2 = p2 - p0;
        QVector3D norm = QVector3D::crossProduct(edge1, edge2).normalized();

        auto pushV = [&](const QVector3D &p, float u, float v) {
            VertexPNColor vert;
            vert.x = p.x(); vert.y = p.y(); vert.z = p.z();
            vert.nx = norm.x(); vert.ny = norm.y(); vert.nz = norm.z();
            vert.u = u; vert.v = v;
            vert.r = glassCol.x(); vert.g = glassCol.y(); vert.b = glassCol.z(); vert.a = 0.85f;
            mesh.addVertex(vert);
        };
        pushV(p0, 0, 0); pushV(p1, 1, 0); pushV(p2, 1, 1); pushV(p3, 0, 1);
        mesh.addTriangle(idx, idx + 1, idx + 2);
        mesh.addTriangle(idx, idx + 2, idx + 3);
    };

    // Windshield (front)
    addQuad(QVector3D(-0.76f, 0.89f, -0.84f), QVector3D( 0.76f, 0.89f, -0.84f),
            QVector3D( 0.68f, 1.44f, -0.26f), QVector3D(-0.68f, 1.44f, -0.26f));

    // Rear hatch window
    addQuad(QVector3D( 0.68f, 1.44f,  1.24f), QVector3D(-0.68f, 1.44f,  1.24f),
            QVector3D(-0.76f, 0.95f,  1.68f), QVector3D( 0.76f, 0.95f,  1.68f));

    // Left side windows (Front and Rear door glass)
    addQuad(QVector3D(-0.80f, 0.91f, -0.76f), QVector3D(-0.80f, 0.91f,  0.40f),
            QVector3D(-0.70f, 1.44f,  0.40f), QVector3D(-0.70f, 1.44f, -0.24f));
    addQuad(QVector3D(-0.80f, 0.91f,  0.50f), QVector3D(-0.80f, 0.91f,  1.20f),
            QVector3D(-0.70f, 1.44f,  1.20f), QVector3D(-0.70f, 1.44f,  0.50f));

    // Right side windows (Front and Rear door glass)
    addQuad(QVector3D( 0.80f, 0.91f,  0.40f), QVector3D( 0.80f, 0.91f, -0.76f),
            QVector3D( 0.70f, 1.44f, -0.24f), QVector3D( 0.70f, 1.44f,  0.40f));
    addQuad(QVector3D( 0.80f, 0.91f,  1.20f), QVector3D( 0.80f, 0.91f,  0.50f),
            QVector3D( 0.70f, 1.44f,  0.50f), QVector3D( 0.70f, 1.44f,  1.20f));

    mesh.finalizeBounds();
    m_glassGeo->setMeshData(mesh);
}

void CarModel::buildLights() {
    auto addQuad = [](MeshData &mesh, const QVector3D &p0, const QVector3D &p1,
                      const QVector3D &p2, const QVector3D &p3, const QVector3D &col) {
        uint32_t idx = static_cast<uint32_t>(mesh.vertices.size());
        QVector3D edge1 = p1 - p0;
        QVector3D edge2 = p2 - p0;
        QVector3D norm = QVector3D::crossProduct(edge1, edge2).normalized();

        auto pushV = [&](const QVector3D &p, float u, float v) {
            VertexPNColor vert;
            vert.x = p.x(); vert.y = p.y(); vert.z = p.z();
            vert.nx = norm.x(); vert.ny = norm.y(); vert.nz = norm.z();
            vert.u = u; vert.v = v;
            vert.r = col.x(); vert.g = col.y(); vert.b = col.z(); vert.a = 1.0f;
            mesh.addVertex(vert);
        };
        pushV(p0, 0, 0); pushV(p1, 1, 0); pushV(p2, 1, 1); pushV(p3, 0, 1);
        mesh.addTriangle(idx, idx + 1, idx + 2);
        mesh.addTriangle(idx, idx + 2, idx + 3);
    };

    // Headlights (warm white / xenon)
    {
        MeshData headMesh;
        const QVector3D headCol = linCol(QColor("#FFFFFF"));
        // Left headlight
        addQuad(headMesh, QVector3D(-0.78f, 0.58f, -1.98f), QVector3D(-0.58f, 0.58f, -1.99f),
                          QVector3D(-0.58f, 0.70f, -1.97f), QVector3D(-0.78f, 0.70f, -1.95f), headCol);
        // Right headlight
        addQuad(headMesh, QVector3D( 0.58f, 0.58f, -1.99f), QVector3D( 0.78f, 0.58f, -1.98f),
                          QVector3D( 0.78f, 0.70f, -1.95f), QVector3D( 0.58f, 0.70f, -1.97f), headCol);
        headMesh.finalizeBounds();
        m_headlightsGeo->setMeshData(headMesh);
    }

    // Brake lights (vibrant red)
    {
        MeshData brakeMesh;
        const QVector3D brakeCol = linCol(QColor("#FF1717"));
        // Left taillight
        addQuad(brakeMesh, QVector3D(-0.58f, 0.68f, 1.99f), QVector3D(-0.78f, 0.68f, 1.98f),
                           QVector3D(-0.78f, 0.80f, 1.96f), QVector3D(-0.58f, 0.80f, 1.98f), brakeCol);
        // Right taillight
        addQuad(brakeMesh, QVector3D( 0.78f, 0.68f, 1.98f), QVector3D( 0.58f, 0.68f, 1.99f),
                           QVector3D( 0.58f, 0.80f, 1.98f), QVector3D( 0.78f, 0.80f, 1.96f), brakeCol);
        brakeMesh.finalizeBounds();
        m_brakeLightsGeo->setMeshData(brakeMesh);
    }
}

void CarModel::buildWheels() {
    constexpr int kSlices = 32; // Smooth cylinder circle (32 slices)
    constexpr float kRadius = 0.31f; // 0.62 m diameter
    constexpr float kRimRadius = 0.21f;
    constexpr float kHalfWidth = 0.11f; // 0.22 m total width

    const QVector3D tireCol = linCol(QColor("#18191B"));  // Black rubber tyre
    const QVector3D rimCol  = linCol(QColor("#C8CDD0"));  // Silver alloy rim
    const QVector3D hubCol  = linCol(QColor("#3A3D42"));  // Hub & brake disc

    auto buildOneWheel = [&](CarPartGeometry *geo, float outerFaceSign) {
        MeshData mesh;

        // Outer face is at outerFaceSign * kHalfWidth
        const float xOuter = outerFaceSign * kHalfWidth;
        const float xInner = -outerFaceSign * kHalfWidth;
        const float normOuter = outerFaceSign;
        const float normInner = -outerFaceSign;

        auto pushV = [&](float x, float y, float z, float nx, float ny, float nz, const QVector3D &col) {
            VertexPNColor v;
            v.x = x; v.y = y; v.z = z;
            v.nx = nx; v.ny = ny; v.nz = nz;
            v.u = 0.0f; v.v = 0.0f;
            v.r = col.x(); v.g = col.y(); v.b = col.z(); v.a = 1.0f;
            mesh.addVertex(v);
        };

        // 1. Tread cylinder (facing along X axis)
        for (int i = 0; i < kSlices; ++i) {
            float a0 = (static_cast<float>(i) / kSlices) * 2.0f * kPi;
            float a1 = (static_cast<float>(i + 1) / kSlices) * 2.0f * kPi;
            float y0 = kRadius * std::cos(a0), z0 = kRadius * std::sin(a0);
            float y1 = kRadius * std::cos(a1), z1 = kRadius * std::sin(a1);

            uint32_t bIdx = static_cast<uint32_t>(mesh.vertices.size());
            pushV(-kHalfWidth, y0, z0, 0.0f, std::cos(a0), std::sin(a0), tireCol);
            pushV( kHalfWidth, y0, z0, 0.0f, std::cos(a0), std::sin(a0), tireCol);
            pushV( kHalfWidth, y1, z1, 0.0f, std::cos(a1), std::sin(a1), tireCol);
            pushV(-kHalfWidth, y1, z1, 0.0f, std::cos(a1), std::sin(a1), tireCol);
            if (outerFaceSign > 0.0f) {
                mesh.addTriangle(bIdx, bIdx + 1, bIdx + 2);
                mesh.addTriangle(bIdx, bIdx + 2, bIdx + 3);
            } else {
                mesh.addTriangle(bIdx, bIdx + 2, bIdx + 1);
                mesh.addTriangle(bIdx, bIdx + 3, bIdx + 2);
            }

            // 2. Outer Sidewall & Silver Alloy Rim
            uint32_t sIdx = static_cast<uint32_t>(mesh.vertices.size());
            float ry0 = kRimRadius * std::cos(a0), rz0 = kRimRadius * std::sin(a0);
            float ry1 = kRimRadius * std::cos(a1), rz1 = kRimRadius * std::sin(a1);

            pushV(xOuter, ry0, rz0, normOuter, 0.0f, 0.0f, tireCol);
            pushV(xOuter, y0, z0, normOuter, 0.0f, 0.0f, tireCol);
            pushV(xOuter, y1, z1, normOuter, 0.0f, 0.0f, tireCol);
            pushV(xOuter, ry1, rz1, normOuter, 0.0f, 0.0f, tireCol);
            if (outerFaceSign > 0.0f) {
                mesh.addTriangle(sIdx, sIdx + 1, sIdx + 2);
                mesh.addTriangle(sIdx, sIdx + 2, sIdx + 3);
            } else {
                mesh.addTriangle(sIdx, sIdx + 2, sIdx + 1);
                mesh.addTriangle(sIdx, sIdx + 3, sIdx + 2);
            }

            // Silver alloy rim disc with dark hub
            uint32_t rIdx = static_cast<uint32_t>(mesh.vertices.size());
            pushV(xOuter * 0.85f, 0.0f, 0.0f, normOuter, 0.0f, 0.0f, hubCol);
            pushV(xOuter * 0.95f, ry0, rz0, normOuter, 0.0f, 0.0f, (i % 4 == 0) ? rimCol : hubCol);
            pushV(xOuter * 0.95f, ry1, rz1, normOuter, 0.0f, 0.0f, (i % 4 == 0) ? rimCol : hubCol);
            if (outerFaceSign > 0.0f) {
                mesh.addTriangle(rIdx, rIdx + 1, rIdx + 2);
            } else {
                mesh.addTriangle(rIdx, rIdx + 2, rIdx + 1);
            }

            // 3. Inner face (back of wheel facing vehicle underside)
            uint32_t bWallIdx = static_cast<uint32_t>(mesh.vertices.size());
            pushV(xInner, 0.0f, 0.0f, normInner, 0.0f, 0.0f, tireCol);
            pushV(xInner, y0, z0, normInner, 0.0f, 0.0f, tireCol);
            pushV(xInner, y1, z1, normInner, 0.0f, 0.0f, tireCol);
            if (outerFaceSign > 0.0f) {
                mesh.addTriangle(bWallIdx, bWallIdx + 2, bWallIdx + 1);
            } else {
                mesh.addTriangle(bWallIdx, bWallIdx + 1, bWallIdx + 2);
            }
        }

        mesh.finalizeBounds();
        geo->setMeshData(mesh);
    };

    buildOneWheel(m_wheelLeftGeo, -1.0f);  // Left wheel has rim on -X face
    buildOneWheel(m_wheelRightGeo, 1.0f);  // Right wheel has rim on +X face
}

