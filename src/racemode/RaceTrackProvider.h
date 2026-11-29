#pragma once

#include "RaceBakeFormat.h"
#include "RaceSurfaceLookup.h"
#include "TileBuilder.h"

#include <QObject>
#include <QPointF>
#include <QString>
#include <vector>

namespace race {

struct ParkedBox {
    float x = 0.0f;
    float z = 0.0f;
    float yawDeg = 0.0f;
    float halfL = 2.0f;
    float halfW = 0.9f;
    uint8_t kind = 0;
};

class RaceTrackProvider : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool loaded READ isLoaded CONSTANT)
    Q_PROPERTY(QQuick3DGeometry* skylineGeometry READ skylineGeometry CONSTANT)

public:
    explicit RaceTrackProvider(QObject *parent = nullptr);
    ~RaceTrackProvider() override;

    bool loadBakedData(const QString &binPath = QString());
    bool isLoaded() const { return m_loaded; }

    const std::vector<BakedInfillBuilding> &infills() const { return m_infills; }
    const std::vector<BakedWallSegment> &walls() const { return m_walls; }
    const std::vector<BakedWallSegment> &deadEnds() const { return m_deadEnds; }
    const std::vector<BakedTree> &trees() const { return m_trees; }
    const std::vector<BakedLamp> &lamps() const { return m_lamps; }
    const std::vector<ParkedBox> &parkedVehicles() const { return m_parked; }

    QQuick3DGeometry *skylineGeometry() const { return m_skylineGeo; }

    RaceSurface groundSurfaceAt(float worldX, float worldZ) const;

    // Fast 50m spatial queries for collision & per-tile mesh merging
    void queryInfills(float worldX, float worldZ, float radius, std::vector<int> &outIndices) const;
    void queryWalls(float worldX, float worldZ, float radius, std::vector<int> &outIndices) const;
    void queryDeadEnds(float worldX, float worldZ, float radius, std::vector<int> &outIndices) const;
    void queryParked(float worldX, float worldZ, float radius, std::vector<int> &outIndices) const;

private:
    void buildSpatialIndices();
    void buildSkylineGeometry();

    bool m_loaded = false;
    std::vector<BakedInfillBuilding> m_infills;
    std::vector<BakedWallSegment> m_walls;
    std::vector<BakedWallSegment> m_deadEnds;
    std::vector<BakedSkylineBlock> m_skyline;
    std::vector<BakedTree> m_trees;
    std::vector<BakedLamp> m_lamps;
    std::vector<ParkedBox> m_parked;

    uint32_t m_groundDim = 0;
    float m_groundMin = -4400.0f;
    float m_groundCell = 100.0f;
    std::vector<uint8_t> m_groundGrid;

    // 50 m spatial grid covering [-5000, 5000] -> 200 x 200
    static constexpr float kGridMin = -5000.0f;
    static constexpr float kGridCell = 50.0f;
    static constexpr int kGridDim = 200;
    std::vector<std::vector<int>> m_infillGrid;
    std::vector<std::vector<int>> m_wallGrid;
    std::vector<std::vector<int>> m_deadEndGrid;
    std::vector<std::vector<int>> m_parkedGrid;

    TileGeometry *m_skylineGeo = nullptr;
};

} // namespace race
