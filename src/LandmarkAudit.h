#pragma once

#include "ElevationSystem.h"
#include "MapData.h"
#include <QObject>
#include <QPointF>
#include <QPolygonF>
#include <QQuick3DGeometry>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <vector>

class TileGeometry;

class LandmarkAudit : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuick3DGeometry *buildingsGeometry READ buildingsGeometry CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *signageGeometry READ signageGeometry CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *beaconsGeometry READ beaconsGeometry CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *debugOutlineGeometry READ debugOutlineGeometry CONSTANT)
    Q_PROPERTY(QString signageBaseUrl READ signageBaseUrl CONSTANT)
    Q_PROPERTY(int galleryCount READ galleryCount CONSTANT)
    Q_PROPERTY(int galleryIndex READ galleryIndex WRITE setGalleryIndex NOTIFY galleryChanged)
    Q_PROPERTY(QVariantMap currentGalleryInfo READ currentGalleryInfo NOTIFY galleryChanged)
    Q_PROPERTY(QString activePickupName READ activePickupName NOTIFY pickupStateChanged)
    Q_PROPERTY(float activePickupProgress READ activePickupProgress NOTIFY pickupStateChanged)
    Q_PROPERTY(int triangleCount READ triangleCount CONSTANT)

public:
    struct PickupZone {
        QString id;
        QString name;
        float eastM = 0.0f;
        float northM = 0.0f;
        float radius = 15.0f;
        int roadEdgeIndex = -1;
        QString roadName;
        float distFromEntranceM = 0.0f;
        bool isApproximate = false;
    };

    struct AuditedLocation {
        QString id;
        QString queryName;
        QString displayName;
        QString bengaliName;
        bool found = false;
        QString howFound;
        QString osmId;
        QPointF center; // (east_m, north_m)
        float totalAreaSqm = 0.0f;
        int floors = 0;
        QString style;
        int nearestRoadEdge = -1;
        QString nearestRoadName;
        float nearestRoadDistM = 0.0f;
        bool overlapsRoad = false;
        bool inside5Km = true;
        bool isApproximate = false;
        bool buildPlaceholder = false;
        bool boardAndPickupOnly = false;
        bool hasCampusHeroModel = false;
        QString status = QStringLiteral("OK"); // OK / WARN / FAIL
        QString warnReason;

        std::vector<int> clusterBuildingIndices;
        int mainBuildingIndex = -1;
        QPointF drivewayStart;
        QPointF drivewayEnd;
        bool hasDriveway = false;
        PickupZone pickup;
        int signRowIndex = -1;
        float facingYawDeg = 0.0f;
    };

    explicit LandmarkAudit(QObject *parent = nullptr);
    ~LandmarkAudit() override;

    // Audit data & compute building cluster suppression BEFORE tile precompute
    void auditAndRepair(const MapData &mapData, const ElevationSystem &elevation);
    // Build procedural 3D landmark clusters, nameboards, pickup beacons, and debug lines
    void buildVisuals(const MapData &mapData);

    bool isBuildingInRepairedCluster(int buildingIndex) const;
    const std::vector<AuditedLocation> &locations() const { return m_locations; }

    QQuick3DGeometry *buildingsGeometry() const;
    QQuick3DGeometry *signageGeometry() const;
    QQuick3DGeometry *beaconsGeometry() const;
    QQuick3DGeometry *debugOutlineGeometry() const;
    QString signageBaseUrl() const { return m_signageBaseUrl; }
    int triangleCount() const { return m_triangleCount; }

    // Gallery (F4 + N/P)
    int galleryCount() const { return static_cast<int>(m_locations.size()); }
    int galleryIndex() const { return m_galleryIndex; }
    void setGalleryIndex(int idx);
    Q_INVOKABLE void nextGalleryLocation();
    Q_INVOKABLE void prevGalleryLocation();
    QVariantMap currentGalleryInfo() const;

    // Minimap & Mission Pickup Zone API
    Q_INVOKABLE QVariantList pickupZones() const;
    Q_INVOKABLE QVariantList minimapMarkers() const;
    Q_INVOKABLE void updatePlayerTrigger(float worldX, float worldY, float worldZ, float speedKmh, float dt);
    QString activePickupName() const { return m_activePickupName; }
    float activePickupProgress() const { return m_activePickupProgress; }

signals:
    void galleryChanged();
    void pickupStateChanged();

private:
    struct ManualOverride {
        QString name;
        bool hasEast = false;
        bool hasNorth = false;
        float eastM = 0.0f;
        float northM = 0.0f;
        QString style;
        int floors = 0;
        bool hasPickupEast = false;
        bool hasPickupNorth = false;
        float pickupEastM = 0.0f;
        float pickupNorthM = 0.0f;
        QString notes;
    };

    void loadManualFiles();
    void ensureSignageTexture();
    void updateDebugOutlines(const MapData &mapData);

    std::vector<AuditedLocation> m_locations;
    std::vector<ManualOverride> m_manualOverrides;
    std::vector<bool> m_clusterBuildingMask;
    const MapData *m_mapDataRef = nullptr;

    TileGeometry *m_buildingsGeo = nullptr;
    TileGeometry *m_signageGeo = nullptr;
    TileGeometry *m_beaconsGeo = nullptr;
    TileGeometry *m_debugGeo = nullptr;
    QString m_signageBaseUrl;
    int m_triangleCount = 0;

    int m_galleryIndex = 0;
    QString m_activePickupName;
    float m_activePickupProgress = 0.0f;
    float m_triggerDwell = 0.0f;
    int m_triggerLastZone = -1;
};
