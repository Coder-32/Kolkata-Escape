#pragma once

#include "TileBuilder.h"
#include <QObject>
#include <QPointF>
#include <QPolygonF>
#include <QString>

class MapLoader;

class CampusBuilder : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuick3DGeometry *groundGeometry READ groundGeometry CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *buildingsGeometry READ buildingsGeometry CONSTANT)
    Q_PROPERTY(int groundTriangleCount READ groundTriangleCount CONSTANT)
    Q_PROPERTY(int buildingsTriangleCount READ buildingsTriangleCount CONSTANT)

public:
    explicit CampusBuilder(QObject *parent = nullptr);
    ~CampusBuilder() override;

    void build(const MapLoader &loader);

    QQuick3DGeometry *groundGeometry() const { return m_groundGeo; }
    QQuick3DGeometry *buildingsGeometry() const { return m_buildingsGeo; }
    int groundTriangleCount() const { return m_groundTris; }
    int buildingsTriangleCount() const { return m_buildingsTris; }

    // Exact OSM Jadavpur University Main Campus boundary (way/119068217) in world metres
    static const QPolygonF &campusPolygon();
    static bool isInsideCampus(const QPointF &mapPos);
    static bool isHeroCampusBuilding(const Building &bld, const QPointF &centroid);

private:
    TileGeometry *m_groundGeo = nullptr;
    TileGeometry *m_buildingsGeo = nullptr;
    int m_groundTris = 0;
    int m_buildingsTris = 0;
};

