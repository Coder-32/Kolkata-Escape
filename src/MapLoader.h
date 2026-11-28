#pragma once

#include "ElevationSystem.h"
#include "LandmarkAudit.h"
#include "MapData.h"
#include <QColor>
#include <QHash>
#include <QPointF>
#include <QString>
#include <QVariantList>
#include <array>
#include <cstdint>
#include <utility>
#include <vector>

inline constexpr float TILE_SIZE = 500.0f;

struct TileKey {
    int tx = 0;
    int ty = 0;

    bool operator==(const TileKey &other) const {
        return tx == other.tx && ty == other.ty;
    }
};

inline size_t qHash(const TileKey &k, size_t seed = 0) {
    return qHash(static_cast<quint64>(static_cast<uint32_t>(k.tx)) << 32 |
                     static_cast<quint64>(static_cast<uint32_t>(k.ty)),
                 seed);
}

struct BuildingInfo {
    uint64_t idHash = 0;
    float height = 7.2f;
    float area = 80.0f;
    int floors = 2;
    QColor wallColor;
    QColor roofTint;
    int wallMatSlot = 0;      // legacy/palette index
    int roofMatSlot = 6;      // 6 roof_concrete, 7 roof_terracotta
    int facadeVariant = 0;    // 0..15 in 4x4 facade atlas
    float windowOffset = 0.0f;
    float windowPitch = 6.0f; // horizontal bay spacing in metres (4.8 .. 7.4 m)
    float roofHeightOffset = 0.0f;
    bool hasSetbackTopFloor = false;
    bool hasParapet = true;
    bool hasWaterTank = false;
    bool hasStairHead = false;
    bool hasClutter = false;
    QPointF centroid;
};

struct ClippedTri2D {
    float x0, y0;
    float x1, y1;
    float x2, y2;
};

struct TileContent {
    TileKey key;
    std::vector<int> buildingIndices;
    std::vector<std::pair<int, int>> roadSegments;      // (edgeIndex, segmentIndex)
    std::vector<std::pair<int, int>> railSegments;      // (railIndex, segmentIndex)
    std::vector<std::pair<int, int>> waterLineSegments; // (waterLineIndex, segmentIndex)
    std::vector<int> waterPolyIndices;
    std::vector<int> parkIndices;
    std::vector<ClippedTri2D> clippedWaterTris;
    std::vector<ClippedTri2D> clippedParkTris;
    std::vector<int> treeIndices;
    std::vector<int> signalIndices;
    std::vector<std::pair<int, int>> elevatedSegs; // (edgeIndex, sampleIdx) in ElevationSystem

    bool isEmpty() const {
        return buildingIndices.empty() && roadSegments.empty() && railSegments.empty() &&
               waterLineSegments.empty() && waterPolyIndices.empty() && parkIndices.empty() &&
               clippedWaterTris.empty() && clippedParkTris.empty() && treeIndices.empty() &&
               signalIndices.empty() && elevatedSegs.empty();
    }
};

struct BuildingExclusionZone {
    float x = 0.0f;
    float y = 0.0f;
    float radius = 0.0f;
};

struct LandmarkPointEx {
    LandmarkPoint point;
    float roofY = 10.0f;
};

class MapLoader {
public:
    bool load();

    const MapData &mapData() const { return m_mapData; }
    const ElevationSystem &elevationSystem() const { return m_elevation; }
    ElevationSystem &elevationSystem() { return m_elevation; }
    const LandmarkAudit &landmarkAudit() const { return m_landmarkAudit; }
    LandmarkAudit &landmarkAudit() { return m_landmarkAudit; }
    const std::vector<BuildingInfo> &buildingInfos() const { return m_buildingInfos; }
    const QHash<qint64, int> &nodeDegrees() const { return m_nodeDegrees; }
    const std::vector<bool> &suppressedBuildings() const { return m_suppressedBuildings; }
    int railRemovedBuildingsCount() const { return m_railRemovedBuildingsCount; }
    const TileContent *tileContent(const TileKey &key) const;
    std::vector<TileKey> allTileKeys() const;

    QVariantList nearbyLandmarks(float camWorldX, float camWorldY, float camWorldZ,
                                 float yawDeg, float pitchDeg,
                                 float viewWidth, float viewHeight,
                                 float maxDistanceMeters = 300.0f) const;

    static TileKey worldToTile(float mapX, float mapY);

private:
    void loadManualLandmarkExclusions();
    void precomputeBuildings();
    void precomputeLandmarkHeights();
    void bucketFeaturesIntoTiles();

    MapData m_mapData;
    ElevationSystem m_elevation;
    LandmarkAudit m_landmarkAudit;
    std::vector<BuildingInfo> m_buildingInfos;
    std::vector<bool> m_suppressedBuildings;
    int m_railRemovedBuildingsCount = 0;
    std::vector<BuildingExclusionZone> m_exclusions;
    std::vector<LandmarkPointEx> m_allLandmarksEx;
    QHash<qint64, int> m_nodeDegrees;
    QHash<TileKey, TileContent> m_tiles;
};

