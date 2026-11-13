#pragma once

#include <QQuick3DGeometry>
#include <QVector3D>
#include <vector>

class VehicleController;

class CollisionDebugGeometry : public QQuick3DGeometry {
    Q_OBJECT

public:
    explicit CollisionDebugGeometry(QQuick3DObject *parent = nullptr);

    Q_INVOKABLE void updateDebugMesh(VehicleController *ctrl);

private:
    struct LineVertex {
        float x, y, z;
        float r, g, b, a;
    };

    void addLine(std::vector<LineVertex> &verts,
                 float x0, float y0, float z0,
                 float x1, float y1, float z1,
                 float r, float g, float b, float a = 1.0f);

    void addCircle(std::vector<LineVertex> &verts,
                   float cx, float cy, float cz, float radius, int segments,
                   float r, float g, float b, float a = 1.0f);

    void addBox(std::vector<LineVertex> &verts,
                float minX, float maxX, float minZ, float maxZ, float y,
                float r, float g, float b, float a = 1.0f);
};

