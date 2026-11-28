#pragma once

#include "MapLoader.h"
#include <QColor>
#include <QHash>
#include <QRectF>
#include <QVector3D>
#include <cstdint>
#include <vector>

struct VertexPNColor {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float nx = 0.0f, ny = 1.0f, nz = 0.0f;
    float u = 0.0f, v = 0.0f;
    float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
    float u1 = 0.0f;
    float v1 = 0.0f;
};

struct MeshSubset {
    uint32_t offset = 0;
    uint32_t count = 0;
    QVector3D boundsMin{0.0f, 0.0f, 0.0f};
    QVector3D boundsMax{0.0f, 0.0f, 0.0f};
};

struct MeshData {
    std::vector<VertexPNColor> vertices;
    std::vector<uint32_t> indices;
    std::vector<MeshSubset> subsets;
    QVector3D boundsMin{0.0f, 0.0f, 0.0f};
    QVector3D boundsMax{0.0f, 0.0f, 0.0f};
    bool hasBounds = false;

    void addVertex(const VertexPNColor &v);
    void addTriangle(uint32_t i0, uint32_t i1, uint32_t i2);
    void finalizeBounds();
    int triangleCount() const { return static_cast<int>(indices.size() / 3); }
    bool isEmpty() const { return indices.empty(); }
};

namespace GeometryBuilders {

struct FlyoverTileMeshes {
    MeshData roadSurface;
    MeshData laneMarkings;
    MeshData structures;
};

MeshData buildGroundMesh(const QRectF &worldBounds);
MeshData buildRoadMesh(const MapData &data, const ElevationSystem &elevation, const TileContent &tile);
MeshData buildFootpathMesh(const MapData &data, const ElevationSystem &elevation, const QHash<qint64, int> &nodeDegrees, const TileContent &tile);
MeshData buildRoadMarkingMesh(const MapData &data, const ElevationSystem &elevation, const TileContent &tile);
FlyoverTileMeshes buildFlyoverMeshes(const MapData &data, const ElevationSystem &elevation, const TileContent &tile);
MeshData buildBuildingMesh(const MapData &data, const std::vector<BuildingInfo> &infos, const TileContent &tile);
MeshData buildWaterMesh(const MapData &data, const TileContent &tile);
MeshData buildParkMesh(const MapData &data, const TileContent &tile);
MeshData buildRailwayMesh(const MapData &data, const TileContent &tile);
MeshData buildTreeUnitMesh();

} // namespace GeometryBuilders
