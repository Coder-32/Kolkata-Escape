#pragma once

#include "GeometryBuilders.h"
#include "MapLoader.h"

#include <QAbstractListModel>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QQuick3DGeometry>
#include <QQuick3DInstancing>
#include <QRunnable>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <memory>
#include <vector>

class TileGeometry : public QQuick3DGeometry {
    Q_OBJECT
public:
    explicit TileGeometry(QQuick3DObject *parent = nullptr);
    void setMeshData(const MeshData &mesh);
};

class TreeInstancing : public QQuick3DInstancing {
    Q_OBJECT
public:
    explicit TreeInstancing(QQuick3DObject *parent = nullptr);
    void setTrees(const std::vector<QPointF> &treePoints);
    int instanceCount() const { return m_count; }

protected:
    QByteArray getInstanceBuffer(int *instanceCount) override;

private:
    QByteArray m_instanceData;
    int m_count = 0;
};

struct TileBuildResult {
    TileKey key;
    MeshData roads;
    MeshData footpaths;
    MeshData roadMarkings;
    MeshData buildings;
    MeshData water;
    MeshData parks;
    MeshData railways;
    MeshData flyoverRoads;
    MeshData flyoverMarkings;
    MeshData flyoverStructs;
    std::vector<QPointF> treePoints;
    qint64 buildTimeMs = 0;
    int triangleCount = 0;
};

struct TileEntry {
    TileKey key;
    bool visible = false;
    bool castShadow = false;
    int triangleCount = 0;
    int treeCount = 0;
    TileGeometry *roadGeo = nullptr;
    TileGeometry *footpathGeo = nullptr;
    TileGeometry *markingGeo = nullptr;
    TileGeometry *buildingGeo = nullptr;
    TileGeometry *waterGeo = nullptr;
    TileGeometry *parkGeo = nullptr;
    TileGeometry *railwayGeo = nullptr;
    TileGeometry *flyoverRoadGeo = nullptr;
    TileGeometry *flyoverMarkingGeo = nullptr;
    TileGeometry *flyoverStructGeo = nullptr;
    TreeInstancing *treeInstancing = nullptr;
    bool hasRoads = false;
    bool hasFootpaths = false;
    bool hasMarkings = false;
    bool hasBuildings = false;
    bool hasWater = false;
    bool hasParks = false;
    bool hasRailways = false;
    bool hasFlyoverRoads = false;
    bool hasFlyoverMarkings = false;
    bool hasFlyoverStructs = false;
    bool hasTrees = false;

    ~TileEntry();
};

class TileModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        RoadGeoRole = Qt::UserRole + 1,
        FootpathGeoRole,
        MarkingGeoRole,
        BuildingGeoRole,
        WaterGeoRole,
        ParkGeoRole,
        RailwayGeoRole,
        FlyoverRoadGeoRole,
        FlyoverMarkingGeoRole,
        FlyoverStructGeoRole,
        TreeInstancingRole,
        HasRoadsRole,
        HasFootpathsRole,
        HasMarkingsRole,
        HasBuildingsRole,
        HasWaterRole,
        HasParksRole,
        HasRailwaysRole,
        HasFlyoverRoadsRole,
        HasFlyoverMarkingsRole,
        HasFlyoverStructsRole,
        HasTreesRole,
        TileVisibleRole,
        TileCastShadowRole
    };

    explicit TileModel(QObject *parent = nullptr);
    ~TileModel() override;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void addTile(std::unique_ptr<TileEntry> entry);
    void replaceTileAt(int row, std::unique_ptr<TileEntry> entry);
    void removeTileAt(int row);
    void setTileVisibility(int row, bool vis, bool castShad);

    int findRow(const TileKey &key) const;
    const TileEntry *entryAt(int row) const;
    int count() const { return static_cast<int>(m_entries.size()); }

private:
    std::vector<std::unique_ptr<TileEntry>> m_entries;
};

class TileManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(TileModel* tileModel READ tileModel CONSTANT)
    Q_PROPERTY(TileGeometry* groundGeometry READ groundGeometry CONSTANT)
    Q_PROPERTY(TileGeometry* treeUnitGeometry READ treeUnitGeometry CONSTANT)
    Q_PROPERTY(QVariantList nearbyLandmarks READ nearbyLandmarks NOTIFY nearbyLandmarksChanged)
    Q_PROPERTY(float loadingProgress READ loadingProgress NOTIFY loadingStateChanged)
    Q_PROPERTY(bool initialLoadingDone READ initialLoadingDone NOTIFY loadingStateChanged)
    Q_PROPERTY(int visibleTileCount READ visibleTileCount NOTIFY statsChanged)
    Q_PROPERTY(int tilesBuiltCount READ tilesBuiltCount NOTIFY statsChanged)
    Q_PROPERTY(qint64 totalTriangles READ totalTriangles NOTIFY statsChanged)
    Q_PROPERTY(int visibleTreeCount READ visibleTreeCount NOTIFY statsChanged)
    Q_PROPERTY(QString currentTileText READ currentTileText NOTIFY statsChanged)

public:
    explicit TileManager(MapLoader *loader, QObject *parent = nullptr);
    ~TileManager() override;

    TileModel *tileModel() const { return m_tileModel; }
    TileGeometry *groundGeometry() const { return m_groundGeo; }
    TileGeometry *treeUnitGeometry() const { return m_treeUnitGeo; }
    QVariantList nearbyLandmarks() const { return m_nearbyLandmarks; }
    float loadingProgress() const { return m_loadingProgress; }
    bool initialLoadingDone() const { return m_initialLoadingDone; }
    int visibleTileCount() const { return m_visibleTileCount; }
    int tilesBuiltCount() const { return m_tilesBuiltCount; }
    qint64 totalTriangles() const { return m_totalTriangles; }
    int visibleTreeCount() const { return m_visibleTreeCount; }
    QString currentTileText() const { return m_currentTileText; }

    Q_INVOKABLE void updateCamera(float camX, float camY, float camZ);
    Q_INVOKABLE void updateCameraView(float camX, float camY, float camZ,
                                      float yawDeg, float pitchDeg, float viewW, float viewH,
                                      float shadowRadius = 150.0f);

signals:
    void nearbyLandmarksChanged();
    void loadingStateChanged();
    void statsChanged();

private slots:
    void onTileBuilt(TileBuildResult result);
    void rebuildTilesForEdges(const std::vector<int> &affectedEdges);

private:
    float distanceToTile(const TileKey &key, float camX, float camZ) const;
    void refreshStatsAndVisibility();

    MapLoader *m_loader = nullptr;
    TileModel *m_tileModel = nullptr;
    TileGeometry *m_groundGeo = nullptr;
    TileGeometry *m_treeUnitGeo = nullptr;

    QSet<TileKey> m_inFlight;
    QSet<TileKey> m_initialRequired;
    int m_initialTotal = 0;
    int m_initialCompleted = 0;
    bool m_initialBatchStarted = false;
    bool m_initialLoadingDone = false;
    float m_loadingProgress = 0.0f;
    QElapsedTimer m_initialTimer;

    float m_camX = 0.0f;
    float m_camY = 30.0f;
    float m_camZ = 0.0f;
    float m_shadowRadius = 150.0f;
    float m_lastLandmarkCamX = 1e9f;
    float m_lastLandmarkCamZ = 1e9f;
    float m_lastLandmarkYaw = 1e9f;
    float m_lastLandmarkPitch = 1e9f;
    QVariantList m_nearbyLandmarks;

    int m_visibleTileCount = 0;
    int m_tilesBuiltCount = 0;
    qint64 m_totalTriangles = 0;
    int m_visibleTreeCount = 0;
    QString m_currentTileText = QStringLiteral("(0, 0)");
};
