#pragma once

#include "RaceTrackProvider.h"
#include "TileBuilder.h"
#include <QElapsedTimer>
#include <QObject>
#include <QSet>
#include <QString>
#include <vector>

namespace race {

class RaceTileStreamer : public QObject {
    Q_OBJECT

    Q_PROPERTY(TileModel* tileModel READ tileModel CONSTANT)
    Q_PROPERTY(TileGeometry* groundGeometry READ groundGeometry CONSTANT)
    Q_PROPERTY(TileGeometry* treeUnitGeometry READ treeUnitGeometry CONSTANT)
    Q_PROPERTY(int visibleTileCount READ visibleTileCount NOTIFY statsChanged)
    Q_PROPERTY(int tilesBuiltCount READ tilesBuiltCount NOTIFY statsChanged)
    Q_PROPERTY(qint64 totalTriangles READ totalTriangles NOTIFY statsChanged)
    Q_PROPERTY(bool initialLoadingDone READ initialLoadingDone NOTIFY loadingStateChanged)
    Q_PROPERTY(float loadingProgress READ loadingProgress NOTIFY loadingStateChanged)

public:
    explicit RaceTileStreamer(const MapLoader *loader, QObject *parent = nullptr);
    ~RaceTileStreamer() override;

    void setTrackProvider(const RaceTrackProvider *trackProvider) { m_trackProvider = trackProvider; }

    TileModel *tileModel() const { return m_tileModel; }
    TileGeometry *groundGeometry() const { return m_groundGeo; }
    TileGeometry *treeUnitGeometry() const { return m_treeUnitGeo; }

    int visibleTileCount() const { return m_visibleTileCount; }
    int tilesBuiltCount() const { return m_tilesBuiltCount; }
    qint64 totalTriangles() const { return m_totalTriangles; }
    bool initialLoadingDone() const { return m_initialLoadingDone; }
    float loadingProgress() const { return m_loadingProgress; }

    // Multi-focus streaming: streams union of tiles around Focus 1 (P1) and Focus 2 (P2)
    void updateDualFocus(float p1X, float p1Z, float p2X, float p2Z,
                         float showRadius, float unloadRadius, float shadowRadius);

    // Single-focus streaming (e.g., during Countdown or Camera Preview)
    void updateSingleFocus(float x, float z, float showRadius, float unloadRadius, float shadowRadius);

    void clearAllTiles();

public slots:
    void onTileBuilt(TileBuildResult result);

signals:
    void statsChanged();
    void loadingStateChanged();

private:
    float distanceToTile(const TileKey &key, float x, float z) const;
    void pumpBuilds();
    void recomputeStats();

    const MapLoader *m_loader = nullptr;
    const RaceTrackProvider *m_trackProvider = nullptr;
    TileModel *m_tileModel = nullptr;
    TileGeometry *m_groundGeo = nullptr;
    TileGeometry *m_treeUnitGeo = nullptr;

    struct PendingTile {
        TileKey key;
        float dist = 0.0f;
        const TileContent *content = nullptr;
    };

    QSet<TileKey> m_inFlightKeys;
    std::vector<PendingTile> m_pendingQueue;

    float m_p1X = 0.0f, m_p1Z = 0.0f;
    float m_p2X = 0.0f, m_p2Z = 0.0f;
    float m_showRadius = 1050.0f;
    float m_unloadRadius = 1450.0f;
    float m_shadowRadius = 55.0f;

    int m_visibleTileCount = 0;
    int m_tilesBuiltCount = 0;
    qint64 m_totalTriangles = 0;
    int m_initialExpected = 0;
    bool m_initialLoadingDone = false;
    float m_loadingProgress = 0.0f;
};

} // namespace race
