#include "CollisionDebugGeometry.h"
#include "VehicleController.h"
#include <QByteArray>
#include <cmath>

CollisionDebugGeometry::CollisionDebugGeometry(QQuick3DObject *parent)
    : QQuick3DGeometry(parent) {
}

void CollisionDebugGeometry::addLine(std::vector<LineVertex> &verts,
                                     float x0, float y0, float z0,
                                     float x1, float y1, float z1,
                                     float r, float g, float b, float a) {
    verts.push_back({x0, y0, z0, r, g, b, a});
    verts.push_back({x1, y1, z1, r, g, b, a});
}

void CollisionDebugGeometry::addCircle(std::vector<LineVertex> &verts,
                                       float cx, float cy, float cz, float radius, int segments,
                                       float r, float g, float b, float a) {
    constexpr float kTwoPi = 6.2831853f;
    for (int i = 0; i < segments; ++i) {
        float a0 = (static_cast<float>(i) / segments) * kTwoPi;
        float a1 = (static_cast<float>(i + 1) / segments) * kTwoPi;
        float x0 = cx + radius * std::cos(a0);
        float z0 = cz + radius * std::sin(a0);
        float x1 = cx + radius * std::cos(a1);
        float z1 = cz + radius * std::sin(a1);
        addLine(verts, x0, cy, z0, x1, cy, z1, r, g, b, a);
    }
}

void CollisionDebugGeometry::addBox(std::vector<LineVertex> &verts,
                                    float minX, float maxX, float minZ, float maxZ, float y,
                                    float r, float g, float b, float a) {
    addLine(verts, minX, y, minZ, maxX, y, minZ, r, g, b, a);
    addLine(verts, maxX, y, minZ, maxX, y, maxZ, r, g, b, a);
    addLine(verts, maxX, y, maxZ, minX, y, maxZ, r, g, b, a);
    addLine(verts, minX, y, maxZ, minX, y, minZ, r, g, b, a);
}

void CollisionDebugGeometry::updateDebugMesh(VehicleController *ctrl) {
    if (!ctrl) return;

    std::vector<LineVertex> verts;
    verts.reserve(2048);

    // Retrieve collision debug lines from VehicleController
    const auto debugLines = ctrl->collisionDebugLines(80.0f);
    for (const auto &dl : debugLines) {
        addLine(verts,
                dl.p0.x(), dl.p0.y(), dl.p0.z(),
                dl.p1.x(), dl.p1.y(), dl.p1.z(),
                dl.col.x(), dl.col.y(), dl.col.z(), 1.0f);
    }

    clear();
    if (verts.empty()) {
        update();
        return;
    }

    QByteArray vBytes(reinterpret_cast<const char *>(verts.data()),
                      static_cast<int>(verts.size() * sizeof(LineVertex)));

    setVertexData(vBytes);
    setStride(sizeof(LineVertex));
    setPrimitiveType(QQuick3DGeometry::PrimitiveType::Lines);

    addAttribute(QQuick3DGeometry::Attribute::PositionSemantic, 0,
                 QQuick3DGeometry::Attribute::F32Type);
    addAttribute(QQuick3DGeometry::Attribute::ColorSemantic, 3 * sizeof(float),
                 QQuick3DGeometry::Attribute::F32Type);

    QVector3D bMin(ctrl->posX() - 90.0f, -5.0f, ctrl->posZ() - 90.0f);
    QVector3D bMax(ctrl->posX() + 90.0f, 20.0f, ctrl->posZ() + 90.0f);
    setBounds(bMin, bMax);

    update();
}

