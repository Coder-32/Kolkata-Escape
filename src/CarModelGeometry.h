#pragma once

#include "GeometryBuilders.h"
#include "TileBuilder.h"
#include <QColor>
#include <QObject>
#include <QQuick3DGeometry>

class CarPartGeometry : public QQuick3DGeometry {
    Q_OBJECT
public:
    explicit CarPartGeometry(QQuick3DObject *parent = nullptr);
    void setMeshData(const MeshData &mesh);
};

class CarModel : public QObject {
    Q_OBJECT

    Q_PROPERTY(QColor bodyColor READ bodyColor WRITE setBodyColor NOTIFY bodyColorChanged)
    Q_PROPERTY(QQuick3DGeometry *frontPanelGeo READ frontPanelGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *rearPanelGeo READ rearPanelGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *leftPanelGeo READ leftPanelGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *rightPanelGeo READ rightPanelGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *chassisRoofGeo READ chassisRoofGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *glassGeo READ glassGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *headlightsGeo READ headlightsGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *brakeLightsGeo READ brakeLightsGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *wheelGeo READ wheelGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *wheelLeftGeo READ wheelLeftGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *wheelRightGeo READ wheelRightGeo CONSTANT)

public:
    explicit CarModel(QObject *parent = nullptr);

    QColor bodyColor() const { return m_bodyColor; }
    void setBodyColor(const QColor &col) {
        if (m_bodyColor != col) {
            m_bodyColor = col;
            buildAllMeshes();
            emit bodyColorChanged();
        }
    }

    QQuick3DGeometry *frontPanelGeo() const { return m_frontGeo; }
    QQuick3DGeometry *rearPanelGeo() const { return m_rearGeo; }
    QQuick3DGeometry *leftPanelGeo() const { return m_leftGeo; }
    QQuick3DGeometry *rightPanelGeo() const { return m_rightGeo; }
    QQuick3DGeometry *chassisRoofGeo() const { return m_chassisRoofGeo; }
    QQuick3DGeometry *glassGeo() const { return m_glassGeo; }
    QQuick3DGeometry *headlightsGeo() const { return m_headlightsGeo; }
    QQuick3DGeometry *brakeLightsGeo() const { return m_brakeLightsGeo; }
    QQuick3DGeometry *wheelGeo() const { return m_wheelRightGeo; }
    QQuick3DGeometry *wheelLeftGeo() const { return m_wheelLeftGeo; }
    QQuick3DGeometry *wheelRightGeo() const { return m_wheelRightGeo; }

    void buildAllMeshes();

signals:
    void bodyColorChanged();

private:
    void buildFrontPanel();
    void buildRearPanel();
    void buildSidePanels();
    void buildChassisRoof();
    void buildGlass();
    void buildLights();
    void buildWheels();

    QColor m_bodyColor{QColor("#E62222")};

    CarPartGeometry *m_frontGeo = nullptr;
    CarPartGeometry *m_rearGeo = nullptr;
    CarPartGeometry *m_leftGeo = nullptr;
    CarPartGeometry *m_rightGeo = nullptr;
    CarPartGeometry *m_chassisRoofGeo = nullptr;
    CarPartGeometry *m_glassGeo = nullptr;
    CarPartGeometry *m_headlightsGeo = nullptr;
    CarPartGeometry *m_brakeLightsGeo = nullptr;
    CarPartGeometry *m_wheelLeftGeo = nullptr;
    CarPartGeometry *m_wheelRightGeo = nullptr;
};

