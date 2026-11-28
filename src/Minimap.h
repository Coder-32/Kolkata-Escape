#pragma once

#include "ElevationSystem.h"
#include "LandmarkAudit.h"
#include "MapData.h"
#include <QObject>
#include <QPointF>
#include <QQuick3DGeometry>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class MissionSystem;
class TileGeometry;
class TrafficSystem;

class Minimap : public QObject {
    Q_OBJECT

    // Base map / view state
    Q_PROPERTY(int zoomLevel READ zoomLevel WRITE setZoomLevel NOTIFY viewChanged)
    Q_PROPERTY(float viewHalfMeters READ viewHalfMeters NOTIFY viewChanged)
    Q_PROPERTY(bool headingUp READ headingUp WRITE setHeadingUp NOTIFY viewChanged)
    Q_PROPERTY(QString currentBaseMapUrl READ currentBaseMapUrl NOTIFY viewChanged)
    Q_PROPERTY(QString overviewBaseMapUrl READ overviewBaseMapUrl CONSTANT)

    // Route & Turn-by-Turn state
    Q_PROPERTY(bool routeVisible READ routeVisible WRITE setRouteVisible NOTIFY routeChanged)
    Q_PROPERTY(bool hasActiveRoute READ hasActiveRoute NOTIFY routeChanged)
    Q_PROPERTY(bool isRerouting READ isRerouting NOTIFY routeChanged)
    Q_PROPERTY(QString destinationId READ destinationId NOTIFY routeChanged)
    Q_PROPERTY(QString destinationName READ destinationName NOTIFY routeChanged)
    Q_PROPERTY(float destinationEastM READ destinationEastM NOTIFY routeChanged)
    Q_PROPERTY(float destinationNorthM READ destinationNorthM NOTIFY routeChanged)
    Q_PROPERTY(float remainingDistM READ remainingDistM NOTIFY navChanged)
    Q_PROPERTY(float etaSeconds READ etaSeconds NOTIFY navChanged)
    Q_PROPERTY(QString turnArrow READ turnArrow NOTIFY navChanged)
    Q_PROPERTY(QString turnInstruction READ turnInstruction NOTIFY navChanged)
    Q_PROPERTY(float nextTurnDistM READ nextTurnDistM NOTIFY navChanged)
    Q_PROPERTY(QString currentStreetName READ currentStreetName NOTIFY navChanged)
    Q_PROPERTY(QString nextStreetName READ nextStreetName NOTIFY navChanged)
    Q_PROPERTY(QString compassCardinal READ compassCardinal NOTIFY navChanged)
    Q_PROPERTY(float headingDeg READ headingDeg NOTIFY navChanged)
    Q_PROPERTY(float liveSpeedKmh READ liveSpeedKmh NOTIFY navChanged)
    Q_PROPERTY(float playerEastM READ playerEastM NOTIFY navChanged)
    Q_PROPERTY(float playerNorthM READ playerNorthM NOTIFY navChanged)

    // 2D overlay data for QML Canvas
    Q_PROPERTY(QVariantList routePoints READ routePoints NOTIFY routeChanged)
    Q_PROPERTY(QVariantList destinations READ destinations NOTIFY destinationsChanged)
    Q_PROPERTY(QVariantList mapMarkers READ mapMarkers NOTIFY markersChanged)
    Q_PROPERTY(QVariantList dangerZones READ dangerZones NOTIFY markersChanged)
    Q_PROPERTY(QVariantList enemyBlips READ enemyBlips NOTIFY markersChanged)
    Q_PROPERTY(QVariantList liveVehicles READ liveVehicles NOTIFY liveMapChanged)

    // 3D world route geometry (150 m glowing road-surface chevrons + destination beacon)
    Q_PROPERTY(QQuick3DGeometry *chevronsGeometry READ chevronsGeometry CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *beaconGeometry READ beaconGeometry CONSTANT)
    Q_PROPERTY(int chevronTriangleCount READ chevronTriangleCount NOTIFY routeChanged)

public:
    explicit Minimap(QObject *parent = nullptr);
    ~Minimap() override;

    void initialize(const MapData &mapData,
                    const ElevationSystem &elevation,
                    const LandmarkAudit *audit = nullptr,
                    MissionSystem *missionSys = nullptr,
                    const TrafficSystem *traffic = nullptr);

    // Live per-frame / throttled update
    Q_INVOKABLE void update(float worldX, float worldY, float worldZ,
                            float headingDeg, float speedKmh, float dt);

    // Zoom & orientation controls
    Q_INVOKABLE void toggleOrientation();
    Q_INVOKABLE void zoomIn();
    Q_INVOKABLE void zoomOut();
    void setZoomLevel(int zoom);
    int zoomLevel() const { return m_zoomLevel; }
    float viewHalfMeters() const;
    void setHeadingUp(bool headingUp);
    bool headingUp() const { return m_headingUp; }
    QString currentBaseMapUrl() const;
    QString overviewBaseMapUrl() const;

    // Destinations & manual/custom routing
    Q_INVOKABLE void setDestinationById(const QString &destId);
    Q_INVOKABLE void setCustomDestination(float eastM, float northM, const QString &label = QStringLiteral("Custom Pin"));
    Q_INVOKABLE void cancelRoute();

    // Overlay API for other systems
    Q_INVOKABLE void addMarker(const QString &id, const QString &type, float eastM, float northM, const QString &label = QString());
    Q_INVOKABLE void removeMarker(const QString &id);
    Q_INVOKABLE void setBlockedEdges(const QVariantList &edgeIds);
    Q_INVOKABLE void setDangerZones(const QVariantList &zones);
    Q_INVOKABLE void setRoute(const QVariantList &points);
    Q_INVOKABLE void setEnemyBlips(const QVariantList &blips);
    Q_INVOKABLE void setObjective(const QString &id);

    // Properties
    bool routeVisible() const { return m_routeVisible; }
    void setRouteVisible(bool visible);
    bool hasActiveRoute() const { return m_hasActiveRoute; }
    bool isRerouting() const { return m_isRerouting; }
    QString destinationId() const { return m_destId; }
    QString destinationName() const { return m_destName; }
    float destinationEastM() const { return m_destPos.x(); }
    float destinationNorthM() const { return m_destPos.y(); }
    float remainingDistM() const { return m_remainingDistM; }
    float etaSeconds() const { return m_etaSeconds; }
    QString turnArrow() const { return m_turnArrow; }
    QString turnInstruction() const { return m_turnInstruction; }
    float nextTurnDistM() const { return m_nextTurnDistM; }
    QString currentStreetName() const { return m_currentStreetName; }
    QString nextStreetName() const { return m_nextStreetName; }
    QString compassCardinal() const { return m_compassCardinal; }
    float headingDeg() const { return m_headingDeg; }
    float liveSpeedKmh() const { return m_liveSpeedKmh; }
    float playerEastM() const { return m_playerEastM; }
    float playerNorthM() const { return m_playerNorthM; }

    QVariantList routePoints() const { return m_routeVariant; }
    QVariantList destinations() const { return m_destinationsVariant; }
    QVariantList mapMarkers() const;
    QVariantList dangerZones() const { return m_dangerZones; }
    QVariantList enemyBlips() const { return m_enemyBlips; }
    QVariantList liveVehicles() const { return m_liveVehicles; }

    QQuick3DGeometry *chevronsGeometry() const;
    QQuick3DGeometry *beaconGeometry() const;
    int chevronTriangleCount() const { return m_chevronTriangleCount; }

    // Diagnostic / Automated Verification API
    Q_INVOKABLE QVariantMap routeDebugSummary() const;
    Q_INVOKABLE int edgeOnActiveRoute() const;

signals:
    void viewChanged();
    void routeChanged();
    void navChanged();
    void destinationsChanged();
    void markersChanged();
    void liveMapChanged();

private:
    struct DestinationEntry {
        QString id;
        QString name;
        QString type; // mission, pickup, shelter, hospital, exit, landmark
        QString categoryLabel;
        float eastM = 0.0f;
        float northM = 0.0f;
        QString roadName;
    };

    struct MapMarker {
        QString id;
        QString type; // mission, pickup, shelter, hospital, danger, enemy, exit, anchor, custom
        QString label;
        float eastM = 0.0f;
        float northM = 0.0f;
    };

    struct GraphAdj {
        int toNode = -1;
        int edgeIndex = -1;
        float lengthM = 0.0f;
        float weightSec = 0.0f;
        float speedMs = 10.0f;
        bool forwardDir = true;
    };

    struct RouteEdgeSpan {
        int edgeIndex = -1;
        bool forwardDir = true;
        float startS = 0.0f;
        float endS = 0.0f;
        int layer = 0;
        bool isBridgeOrRamp = false;
        QString streetName;
    };

    struct TurnManeuver {
        float atRouteS = 0.0f;
        QString arrow;
        QString instruction;
        QString streetName;
    };

    struct RoadSnap {
        int edgeIndex = -1;
        int nodeU = -1;
        int nodeV = -1;
        float distFromU = 0.0f;
        float distFromV = 0.0f;
        float speedMs = 10.0f;
        QPointF snappedPt;
        bool oneway = false;
    };

    void ensureCachedBaseMaps();
    void renderBaseMapZoom(int zoomIdx, int pixelSize, const QString &outPath);
    void buildWeightedGraph();
    void loadDestinations(const LandmarkAudit *audit);

    RoadSnap snapToRoad(float eastM, float northM, int preferredLayer) const;
    bool computeRouteAStar(float startEast, float startNorth, float startY,
                           float goalEast, float goalNorth, QString *outReason = nullptr);
    void extractTurnManeuvers();
    void updateNavigationAlongRoute(float eastM, float northM, float worldY, float speedKmh, float dt);
    void rebuild3DChevrons(float progressS, float worldY);
    void rebuildDestinationBeacon();
    static float edgeSpeedLimitMs(const RoadEdge &e);
    static QString markerColorForType(const QString &type);

    const MapData *m_mapData = nullptr;
    const ElevationSystem *m_elevation = nullptr;
    MissionSystem *m_missionSys = nullptr;
    const TrafficSystem *m_traffic = nullptr;

    QString m_baseMapUrls[4];
    int m_zoomLevel = 2; // Default: city street zoom (300 m half-span)
    bool m_headingUp = false; // Default North-Up so car arrow rotates & tracks vehicle heading visibly

    // Road graph
    std::vector<QPointF> m_nodePos;
    std::unordered_map<qint64, int> m_nodeIdToIdx;
    std::vector<std::vector<GraphAdj>> m_adj;
    std::vector<bool> m_edgeDrivable;
    std::vector<int> m_edgeLayer;
    std::vector<bool> m_edgeBridgeOrRamp;
    std::vector<float> m_edgeSpeedMs;
    std::unordered_set<int> m_blockedEdges;

    // Destinations & Overlays
    std::vector<DestinationEntry> m_destinations;
    QVariantList m_destinationsVariant;
    std::unordered_map<QString, MapMarker> m_markers;
    QVariantList m_dangerZones;
    QVariantList m_enemyBlips;

    // Active route state
    bool m_routeVisible = true;
    bool m_hasActiveRoute = false;
    bool m_customDestinationActive = false;
    bool m_externalRouteOverride = false;
    bool m_isRerouting = false;
    float m_rerouteBannerTimer = 0.0f;
    float m_rerouteCooldownSec = 0.0f;
    float m_routeStartSnapDistM = 0.0f;
    QString m_destId;
    QString m_destName;
    QPointF m_destPos{0.0, 0.0};

    std::vector<QPointF> m_routePoly;
    std::vector<float> m_routeCumS;
    std::vector<float> m_routeElevY;
    std::vector<RouteEdgeSpan> m_routeSpans;
    std::unordered_set<int> m_routeEdgeSet;
    std::vector<TurnManeuver> m_maneuvers;
    QVariantList m_routeVariant;

    float m_totalRouteDistM = 0.0f;
    float m_remainingDistM = 0.0f;
    float m_etaSeconds = 0.0f;
    float m_nextTurnDistM = 0.0f;
    QString m_turnArrow = QStringLiteral("↑");
    QString m_turnInstruction = QStringLiteral("Follow Road");
    QString m_currentStreetName;
    QString m_nextStreetName;
    QString m_compassCardinal = QStringLiteral("N");
    float m_headingDeg = 0.0f;
    float m_playerEastM = -135.0f;
    float m_playerNorthM = 174.0f;
    float m_playerY = 0.0f;
    float m_liveSpeedKmh = 0.0f;
    float m_telemetryAccumSec = 0.0f;
    float m_trafficRefreshAccumSec = 0.0f;
    QPointF m_lastStreetLookupPos{-1e9, -1e9};
    QVariantList m_liveVehicles;

    float m_lastChevronS = -1e9f;
    float m_lastNavEmitDist = -1e9f;
    float m_lastHeadingEmit = -1e9f;

    TileGeometry *m_chevronsGeo = nullptr;
    TileGeometry *m_beaconGeo = nullptr;
    int m_chevronTriangleCount = 0;
};
