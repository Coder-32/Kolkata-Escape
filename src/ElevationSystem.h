#pragma once

#include "MapData.h"
#include <QObject>
#include <QPointF>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector3D>
#include <vector>

class ElevationSystem : public QObject {
    Q_OBJECT

public:
    struct ProfileSample {
        float s = 0.0f;
        float mapX = 0.0f;
        float mapY = 0.0f;
        float height = 0.0f;
        float halfWidth = 4.5f;
        bool leftParapet = true;
        bool rightParapet = true;
    };

    struct WayProfile {
        int edgeIndex = -1;
        int twinEdgeIndex = -1;
        int componentId = -1;
        int layer = 0;
        float deckHeight = 0.0f;
        float totalLength = 0.0f;
        float halfWidth = 4.5f;
        bool isBridge = false;
        bool isRamp = false;
        bool isRailOverbridge = false;
        bool skipMesh = false; // True on exact reverse duplicate twin edge
        std::vector<ProfileSample> samples;
    };

    struct ParapetSegment {
        float x0 = 0.0f, z0 = 0.0f; // 3D world coords
        float x1 = 0.0f, z1 = 0.0f;
        float y0 = 0.0f, y1 = 0.0f; // Deck base Y at endpoints
        int edgeIndex = -1;
        float sMid = 0.0f;
    };

    struct OpenGap {
        int wayId = -1;
        float startS = 0.0f;
        float endS = 0.0f;
    };

    struct SurfaceInfo {
        float height = 0.0f;
        int layer = 0;
        int wayId = -1;
        float s = 0.0f;
        bool isBridge = false;
        bool isRamp = false;
        bool inOpenGap = false;
        QString surfaceType = QStringLiteral("Ground");
    };

    struct FlyoverChainInfo {
        int componentId = -1;
        QString name;
        float deckHeight = 6.5f;
        float peakHeight = 6.5f;
        bool isRailOverbridge = false;
        std::vector<int> bridgeEdges;
        int primaryEntryEdge = -1;
        float entryWorldX = 0.0f;
        float entryWorldZ = 0.0f;
        float entryYawDeg = 0.0f;
        int testBridgeEdge = -1;
        float testStartX = 0.0f;
        float testStartZ = 0.0f;
        float testStartYawDeg = 0.0f;
    };

    explicit ElevationSystem(QObject *parent = nullptr);

    void initialize(const MapData &mapData);

    // Core surface & elevation queries
    float getSurfaceHeight(float worldX, float worldZ, float currentY, SurfaceInfo *outInfo = nullptr) const;
    Q_INVOKABLE float getSurfaceHeightQml(float worldX, float worldZ, float currentY) const;
    float edgeHeightAt(int edgeIndex, float s) const;
    bool isElevatedOrRampEdge(int edgeIndex) const;
    bool isInGap(int edgeIndex, float s) const;
    bool isClearForPier(float mapX, float mapY, float clearance = 4.2f) const;
    bool isNearRampFootprint(float mapX, float mapY, float extraPad = 1.5f) const;
    bool buildingIntersectsFlyover(const Building &bld, const QPointF &centroid) const;

    // Parapet & collision queries
    void queryParapets(float worldX, float worldZ, float radius,
                       std::vector<ParapetSegment> &outSegments) const;

    // Minimap hooks
    Q_INVOKABLE int getLayerAt(float x, float z) const;
    Q_INVOKABLE QVariantList flyoverOutlines() const;

    // Dynamic gap API (e.g. F3 / story events)
    Q_INVOKABLE void openGap(int wayId, float start, float end);
    Q_INVOKABLE void clearGaps();
    Q_INVOKABLE int openTestGapNearCar(float worldX, float worldZ, float currentY, float gapLength = 20.0f);

    // Debug / F13 & PgUp queries
    Q_INVOKABLE QVariantMap nearestRoadProfile(float worldX, float worldZ, float currentY) const;
    Q_INVOKABLE QVariantMap nearestFlyoverEntry(float worldX, float worldZ) const;

    const std::vector<WayProfile> &profiles() const { return m_profiles; }
    const WayProfile *profileForEdge(int edgeIndex) const;
    const std::vector<FlyoverChainInfo> &flyoverChains() const { return m_chains; }
    const std::vector<OpenGap> &openGaps() const { return m_openGaps; }

    static float roadWidthForEdge(const RoadEdge &edge);

signals:
    void gapsChanged(const std::vector<int> &affectedEdges);

private:
    struct SegRef {
        int edgeIndex = -1;
        int sampleIdx = 0; // Index into WayProfile::samples
    };

    bool checkComponentCrossesRailway(const std::vector<int> &compEdges) const;
    void buildWayProfileSamples(int edgeIndex, const std::vector<float> &vertexHeights);
    void buildSpatialGrids();

    const MapData *m_mapData = nullptr;
    std::vector<WayProfile> m_profiles; // Indexed by edgeIndex (non-elevated edges have default empty samples)
    std::vector<bool> m_isElevated;     // True if edge is flyover bridge or approach ramp
    std::vector<int> m_twinEdge;        // Reverse twin edge index or -1
    std::vector<FlyoverChainInfo> m_chains;
    std::vector<ParapetSegment> m_parapets;
    std::vector<OpenGap> m_openGaps;

    // 50 m 2D spatial grids covering [-6000, 6000]
    static constexpr float kGridMin = -6000.0f;
    static constexpr float kGridCell = 50.0f;
    static constexpr int kGridDim = 240;
    std::vector<std::vector<SegRef>> m_elevGrid;
    std::vector<std::vector<int>> m_parapetGrid;
};
