#include "Minimap.h"
#include "MissionSystem.h"
#include "TileBuilder.h"
#include "TrafficSystem.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QUrl>
#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <unordered_set>

#ifndef KOLKATA_DATA_DIR
#define KOLKATA_DATA_DIR ""
#endif
#ifndef KOLKATA_CACHE_DIR
#define KOLKATA_CACHE_DIR ""
#endif

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kMapMinCoord = -4800.0f;
constexpr float kMapWorldSpan = 9600.0f;
constexpr float kChevronLookaheadM = 150.0f;
constexpr float kChevronSpacingM = 7.5f;
constexpr float kOffRouteThresholdM = 25.0f;
constexpr float kMaxNetworkSpeedMs = 26.0f; // A* admissible heuristic divisor (~93 km/h)

const int kZoomImgPixels[4] = {1024, 1536, 2048, 3072};
const float kZoomHalfMeters[4] = {1200.0f, 600.0f, 300.0f, 150.0f};

QString resolveDataFile(const QString &fileName) {
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString candidates[] = {
        QStringLiteral(KOLKATA_DATA_DIR) + QLatin1Char('/') + fileName,
        QDir::currentPath() + QStringLiteral("/data/") + fileName,
        appDir + QStringLiteral("/data/") + fileName,
        appDir + QStringLiteral("/../../data/") + fileName,
        appDir + QStringLiteral("/../../../data/") + fileName
    };
    for (const QString &c : candidates) {
        if (!c.isEmpty() && QFileInfo::exists(c)) return c;
    }
    return QString();
}

QString resolveCacheDir() {
    const QString candidates[] = {
        QStringLiteral(KOLKATA_CACHE_DIR),
        QDir::currentPath() + QStringLiteral("/cache"),
        QCoreApplication::applicationDirPath() + QStringLiteral("/cache")
    };
    for (const QString &c : candidates) {
        if (!c.isEmpty() && QDir(c).exists()) return QDir(c).absolutePath();
    }
    QDir().mkpath(QDir::currentPath() + QStringLiteral("/cache"));
    return QDir(QDir::currentPath() + QStringLiteral("/cache")).absolutePath();
}

bool isEdgeDrivable(const RoadEdge &e) {
    if (e.points.size() < 2) return false;
    const QString hw = e.highway.trimmed().toLower();
    if (hw == QLatin1String("footway") || hw == QLatin1String("cycleway") ||
        hw == QLatin1String("pedestrian") || hw == QLatin1String("steps") ||
        hw == QLatin1String("path") || hw == QLatin1String("track") ||
        hw == QLatin1String("corridor")) {
        return false;
    }
    return true;
}

float pointToSegDistSq(float px, float py, float ax, float ay, float bx, float by,
                       float &outT, QPointF &outProj) {
    const float dx = bx - ax;
    const float dy = by - ay;
    const float lenSq = dx * dx + dy * dy;
    if (lenSq < 1e-6f) {
        outT = 0.0f;
        outProj = QPointF(ax, ay);
        return (px - ax) * (px - ax) + (py - ay) * (py - ay);
    }
    outT = std::clamp(((px - ax) * dx + (py - ay) * dy) / lenSq, 0.0f, 1.0f);
    outProj = QPointF(ax + outT * dx, ay + outT * dy);
    const float rx = px - static_cast<float>(outProj.x());
    const float ry = py - static_cast<float>(outProj.y());
    return rx * rx + ry * ry;
}

float wrapDeg180(float deg) {
    while (deg > 180.0f) deg -= 360.0f;
    while (deg < -180.0f) deg += 360.0f;
    return deg;
}

QString cardinalFromHeading(float hdgDeg) {
    float a = std::fmod(hdgDeg, 360.0f);
    if (a < 0.0f) a += 360.0f;
    static const char *kDirs[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    const int idx = static_cast<int>(std::floor((a + 22.5f) / 45.0f)) & 7;
    return QString::fromLatin1(kDirs[idx]);
}

void pushQuad(MeshData &m, const VertexPNColor &a, const VertexPNColor &b,
              const VertexPNColor &c, const VertexPNColor &d) {
    const uint32_t base = static_cast<uint32_t>(m.vertices.size());
    m.vertices.push_back(a);
    m.vertices.push_back(b);
    m.vertices.push_back(c);
    m.vertices.push_back(d);
    m.indices.push_back(base + 0);
    m.indices.push_back(base + 1);
    m.indices.push_back(base + 2);
    m.indices.push_back(base + 0);
    m.indices.push_back(base + 2);
    m.indices.push_back(base + 3);
}

} // namespace

Minimap::Minimap(QObject *parent)
    : QObject(parent)
    , m_chevronsGeo(new TileGeometry())
    , m_beaconGeo(new TileGeometry()) {
}

Minimap::~Minimap() {
    delete m_chevronsGeo;
    delete m_beaconGeo;
}

QQuick3DGeometry *Minimap::chevronsGeometry() const { return m_chevronsGeo; }
QQuick3DGeometry *Minimap::beaconGeometry() const { return m_beaconGeo; }

float Minimap::viewHalfMeters() const {
    return kZoomHalfMeters[std::clamp(m_zoomLevel, 0, 3)];
}

QString Minimap::currentBaseMapUrl() const {
    return m_baseMapUrls[std::clamp(m_zoomLevel, 0, 3)];
}

QString Minimap::overviewBaseMapUrl() const {
    return !m_baseMapUrls[1].isEmpty() ? m_baseMapUrls[1] : m_baseMapUrls[0];
}

float Minimap::edgeSpeedLimitMs(const RoadEdge &e) {
    if (!e.maxspeed.isEmpty()) {
        bool ok = false;
        const int kmh = e.maxspeed.toInt(&ok);
        if (ok && kmh >= 15 && kmh <= 120) {
            return static_cast<float>(kmh) / 3.6f;
        }
    }
    switch (e.highwayType) {
    case HighwayType::MotorwayTrunk: return 80.0f / 3.6f;
    case HighwayType::Primary:       return 58.0f / 3.6f;
    case HighwayType::Secondary:     return 44.0f / 3.6f;
    case HighwayType::Tertiary:      return 34.0f / 3.6f;
    case HighwayType::Residential:   return 24.0f / 3.6f;
    case HighwayType::Other:
    default:                         return 18.0f / 3.6f;
    }
}

QString Minimap::markerColorForType(const QString &type) {
    if (type == QLatin1String("mission") || type == QLatin1String("pickup")) return QStringLiteral("#FFC824");
    if (type == QLatin1String("shelter")) return QStringLiteral("#24EA72");
    if (type == QLatin1String("hospital")) return QStringLiteral("#38BDF8");
    if (type == QLatin1String("danger") || type == QLatin1String("anchor")) return QStringLiteral("#FA2E24");
    if (type == QLatin1String("enemy")) return QStringLiteral("#FF3B8B");
    if (type == QLatin1String("exit")) return QStringLiteral("#A855F7");
    if (type == QLatin1String("custom")) return QStringLiteral("#00F0D4");
    return QStringLiteral("#F2F5FF");
}

void Minimap::initialize(const MapData &mapData,
                         const ElevationSystem &elevation,
                         const LandmarkAudit *audit,
                         MissionSystem *missionSys,
                         const TrafficSystem *traffic) {
    m_mapData = &mapData;
    m_elevation = &elevation;
    m_missionSys = missionSys;
    m_traffic = traffic;

    ensureCachedBaseMaps();
    buildWeightedGraph();
    loadDestinations(audit);

    if (m_missionSys) {
        auto syncMissionBlocked = [this]() {
            if (!m_missionSys) return;
            const auto &blk = m_missionSys->activeBlockedEdgeSet();
            QVariantList ids;
            for (int e : blk) ids.push_back(e);
            setBlockedEdges(ids);
        };
        syncMissionBlocked();
        connect(m_missionSys, &MissionSystem::missionChanged, this, [this, syncMissionBlocked]() {
            syncMissionBlocked();
            if (!m_customDestinationActive && m_hasActiveRoute) {
                setObjective(QString());
            }
        });
        cancelRoute(); // Do not draw leftover test route / chevrons in MainMenu or ExploreMap!
    }

    qInfo() << "[Minimap] Initialized 4 zoom base maps, weighted road graph ("
            << m_nodePos.size() << "nodes)," << m_destinations.size() << "destinations.";
    emit viewChanged();
}

void Minimap::ensureCachedBaseMaps() {
    const QString cacheDir = resolveCacheDir();
    const QString stampPath = cacheDir + QStringLiteral("/minimap_v2.stamp");
    bool allExist = QFileInfo::exists(stampPath);
    for (int z = 0; z < 4; ++z) {
        const QString p = cacheDir + QStringLiteral("/minimap_z%1.png").arg(z);
        m_baseMapUrls[z] = QUrl::fromLocalFile(p).toString();
        if (!QFileInfo::exists(p) || QFileInfo(p).size() < 2048) {
            allExist = false;
        }
    }
    if (allExist) {
        qInfo() << "[Minimap] Loaded cached 4-zoom base maps from" << cacheDir;
        return;
    }

    for (int z = 0; z < 4; ++z) {
        const QString p = cacheDir + QStringLiteral("/minimap_z%1.png").arg(z);
        renderBaseMapZoom(z, kZoomImgPixels[z], p);
    }
    QFile sf(stampPath);
    if (sf.open(QIODevice::WriteOnly)) {
        sf.write("minimap_v2\n");
    }
    qInfo() << "[Minimap] Pre-rendered & cached 4-zoom QPainter base maps to" << cacheDir;
}

void Minimap::renderBaseMapZoom(int zoomIdx, int pixelSize, const QString &outPath) {
    if (!m_mapData) return;

    QImage img(pixelSize, pixelSize, QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor("#0D1524"));

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    const float scale = static_cast<float>(pixelSize) / kMapWorldSpan;
    auto toPx = [scale](const QPointF &pt) -> QPointF {
        return QPointF((pt.x() - kMapMinCoord) * scale,
                       (kMapWorldSpan - (pt.y() - kMapMinCoord)) * scale);
    };

    // 1. Parks
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#163628"));
    for (const Park &pk : m_mapData->parks()) {
        if (pk.rings.isEmpty()) continue;
        QPolygonF poly;
        poly.reserve(pk.rings[0].size());
        for (const QPointF &pt : pk.rings[0]) poly.push_back(toPx(pt));
        p.drawPolygon(poly);
    }

    // 2. Water Bodies & Canals
    p.setBrush(QColor("#123D66"));
    for (const WaterPoly &wp : m_mapData->waterPolys()) {
        if (wp.rings.isEmpty()) continue;
        QPolygonF poly;
        poly.reserve(wp.rings[0].size());
        for (const QPointF &pt : wp.rings[0]) poly.push_back(toPx(pt));
        p.drawPolygon(poly);
    }
    {
        QPen wPen(QColor("#174C7D"), std::max(1.2f, 4.0f * scale), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(wPen);
        p.setBrush(Qt::NoBrush);
        for (const WaterLine &wl : m_mapData->waterLines()) {
            if (wl.points.size() < 2) continue;
            QPolygonF poly;
            for (const QPointF &pt : wl.points) poly.push_back(toPx(pt));
            p.drawPolyline(poly);
        }
        // Station icon at Jadavpur Railway Station (371.7, -179.1)
        const QPointF stPx = toPx(QPointF(371.7, -179.1));
        const float icScale = std::max(0.8f, scale);
        p.save();
        p.translate(stPx);
        p.rotate(-24.0);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#FACC15"));
        p.drawRoundedRect(QRectF(-7.0 * icScale, -12.0 * icScale, 4.0 * icScale, 24.0 * icScale), 1.5, 1.5);
        p.drawRoundedRect(QRectF(3.0 * icScale, -12.0 * icScale, 4.0 * icScale, 24.0 * icScale), 1.5, 1.5);
        p.setBrush(QColor("#0EA5E9"));
        p.drawEllipse(QPointF(0, 0), 4.5 * icScale, 4.5 * icScale);
        p.restore();
    }

    // 3. Buildings (skip tiny sheds at coarsest zoom for clarity)
    const float minBldBoxPx = (zoomIdx == 0) ? 3.5f : ((zoomIdx == 1) ? 2.0f : 1.0f);
    p.setBrush(QColor("#1E2837"));
    p.setPen(QPen(QColor("#2D3B4F"), std::max(0.5f, 0.7f * (pixelSize / 2048.0f))));
    for (const Building &b : m_mapData->buildings()) {
        if (b.rings.isEmpty()) continue;
        if (std::max(b.bounds.width(), b.bounds.height()) * scale < minBldBoxPx) continue;
        QPolygonF poly;
        poly.reserve(b.rings[0].size());
        for (const QPointF &pt : b.rings[0]) poly.push_back(toPx(pt));
        p.drawPolygon(poly);
    }

    // 4. Ground Roads ordered by highway class
    const auto &edges = m_mapData->edges();
    const float widthScale = static_cast<float>(pixelSize) / 2048.0f;
    auto isElevated = [&](int idx) -> bool {
        if (m_elevation && m_elevation->isElevatedOrRampEdge(idx)) return true;
        return edges[idx].bridge || (edges[idx].hasLayer && edges[idx].layer > 0);
    };

    const HighwayType drawOrder[6] = {
        HighwayType::Other, HighwayType::Residential, HighwayType::Tertiary,
        HighwayType::Secondary, HighwayType::Primary, HighwayType::MotorwayTrunk
    };
    const QColor roadCols[6] = {
        QColor("#334155"), QColor("#475569"), QColor("#64748B"),
        QColor("#8FA1B8"), QColor("#C4D1E0"), QColor("#E2E8F0")
    };
    const float roadW[6] = {1.1f, 1.5f, 2.2f, 3.0f, 3.8f, 4.6f};

    p.setBrush(Qt::NoBrush);
    for (int cls = 0; cls < 6; ++cls) {
        QPen rPen(roadCols[cls], std::max(0.8f, roadW[cls] * widthScale), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(rPen);
        for (int i = 0; i < edges.size(); ++i) {
            if (edges[i].highwayType != drawOrder[cls] || isElevated(i)) continue;
            if (edges[i].points.size() < 2) continue;
            QPolygonF poly;
            poly.reserve(edges[i].points.size());
            for (const QPointF &pt : edges[i].points) poly.push_back(toPx(pt));
            p.drawPolyline(poly);
        }
        // Station icon at Jadavpur Railway Station (371.7, -179.1)
        const QPointF stPx = toPx(QPointF(371.7, -179.1));
        const float icScale = std::max(0.8f, scale);
        p.save();
        p.translate(stPx);
        p.rotate(-24.0);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#FACC15"));
        p.drawRoundedRect(QRectF(-7.0 * icScale, -12.0 * icScale, 4.0 * icScale, 24.0 * icScale), 1.5, 1.5);
        p.drawRoundedRect(QRectF(3.0 * icScale, -12.0 * icScale, 4.0 * icScale, 24.0 * icScale), 1.5, 1.5);
        p.setBrush(QColor("#0EA5E9"));
        p.drawEllipse(QPointF(0, 0), 4.5 * icScale, 4.5 * icScale);
        p.restore();
    }

    // 5. Railways
    {
        QPen railPen(QColor("#788699"), std::max(1.0f, 1.8f * widthScale), Qt::DashLine, Qt::FlatCap);
        p.setPen(railPen);
        for (const Railway &rw : m_mapData->railways()) {
            if (rw.points.size() < 2) continue;
            QPolygonF poly;
            for (const QPointF &pt : rw.points) poly.push_back(toPx(pt));
            p.drawPolyline(poly);
        }
        // Station icon at Jadavpur Railway Station (371.7, -179.1)
        const QPointF stPx = toPx(QPointF(371.7, -179.1));
        const float icScale = std::max(0.8f, scale);
        p.save();
        p.translate(stPx);
        p.rotate(-24.0);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#FACC15"));
        p.drawRoundedRect(QRectF(-7.0 * icScale, -12.0 * icScale, 4.0 * icScale, 24.0 * icScale), 1.5, 1.5);
        p.drawRoundedRect(QRectF(3.0 * icScale, -12.0 * icScale, 4.0 * icScale, 24.0 * icScale), 1.5, 1.5);
        p.setBrush(QColor("#0EA5E9"));
        p.drawEllipse(QPointF(0, 0), 4.5 * icScale, 4.5 * icScale);
        p.restore();
    }

    // 6. Flyovers & Ramps drawn ABOVE ground roads with a lighter outer casing outline
    {
        QPen flyOutline(QColor("#FEF08A"), std::max(2.2f, 6.0f * widthScale), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        QPen flyDeck(QColor("#94A3B8"), std::max(1.2f, 3.6f * widthScale), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        for (int pass = 0; pass < 2; ++pass) {
            p.setPen(pass == 0 ? flyOutline : flyDeck);
            for (int i = 0; i < edges.size(); ++i) {
                if (!isElevated(i) || edges[i].points.size() < 2) continue;
                QPolygonF poly;
                poly.reserve(edges[i].points.size());
                for (const QPointF &pt : edges[i].points) poly.push_back(toPx(pt));
                p.drawPolyline(poly);
            }
        }
    }

    p.end();
    img.save(outPath, "PNG");
}

void Minimap::buildWeightedGraph() {
    if (!m_mapData) return;
    const auto &nodes = m_mapData->nodes();
    const auto &edges = m_mapData->edges();

    m_nodePos.resize(nodes.size());
    m_nodeIdToIdx.clear();
    m_nodeIdToIdx.reserve(nodes.size());
    for (int i = 0; i < nodes.size(); ++i) {
        m_nodePos[i] = nodes[i].pos;
        m_nodeIdToIdx[nodes[i].id] = i;
    }

    m_adj.assign(nodes.size(), {});
    m_edgeDrivable.assign(edges.size(), false);
    m_edgeLayer.assign(edges.size(), 0);
    m_edgeBridgeOrRamp.assign(edges.size(), false);
    m_edgeSpeedMs.assign(edges.size(), 10.0f);

    for (int i = 0; i < edges.size(); ++i) {
        const RoadEdge &e = edges[i];
        if (!isEdgeDrivable(e)) continue;
        auto itU = m_nodeIdToIdx.find(e.fromNode);
        auto itV = m_nodeIdToIdx.find(e.toNode);
        if (itU == m_nodeIdToIdx.end() || itV == m_nodeIdToIdx.end()) continue;

        const int u = itU->second;
        const int v = itV->second;
        float len = e.length;
        if (len <= 0.0f) {
            for (int k = 0; k + 1 < e.points.size(); ++k) {
                len += static_cast<float>(std::hypot(e.points[k + 1].x() - e.points[k].x(),
                                                     e.points[k + 1].y() - e.points[k].y()));
            }
        }
        len = std::max(0.5f, len);

        const float spd = edgeSpeedLimitMs(e);
        const bool elev = (m_elevation && m_elevation->isElevatedOrRampEdge(i)) || e.bridge || (e.hasLayer && e.layer > 0);
        const int layer = (e.hasLayer ? e.layer : (elev ? 1 : 0));
        // Slight travel-time bonus for express flyover links when shorter/faster
        const float weightSec = (len / spd) * (elev ? 0.94f : 1.0f);

        m_edgeDrivable[i] = true;
        m_edgeLayer[i] = layer;
        m_edgeBridgeOrRamp[i] = elev;
        m_edgeSpeedMs[i] = spd;

        m_adj[u].push_back({v, i, len, weightSec, spd, true});
        if (!e.oneway) {
            m_adj[v].push_back({u, i, len, weightSec, spd, false});
        }
    }
}

void Minimap::loadDestinations(const LandmarkAudit *audit) {
    m_destinations.clear();
    std::unordered_set<QString> seenNames;

    const QString mmPath = resolveDataFile(QStringLiteral("mission_map.json"));
    if (!mmPath.isEmpty()) {
        QFile f(mmPath);
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
            const QJsonArray arr = root[QStringLiteral("locations")].toArray();
            for (const QJsonValue &v : arr) {
                const QJsonObject o = v.toObject();
                DestinationEntry d;
                d.id = o[QStringLiteral("id")].toString();
                d.name = o[QStringLiteral("name")].toString();
                d.roadName = o[QStringLiteral("groundRoad")].toString();
                d.eastM = static_cast<float>(o[QStringLiteral("east_m")].toDouble());
                d.northM = static_cast<float>(o[QStringLiteral("north_m")].toDouble());
                d.categoryLabel = o[QStringLiteral("ring")].toString();

                if (d.id == QLatin1String("ju_shelter")) d.type = QStringLiteral("shelter");
                else if (d.id.contains(QLatin1String("hospital"))) d.type = QStringLiteral("hospital");
                else if (d.id.startsWith(QLatin1String("anchor_"))) d.type = QStringLiteral("anchor");
                else if (d.id.contains(QLatin1String("exit"))) d.type = QStringLiteral("exit");
                else d.type = QStringLiteral("pickup");

                if (!d.id.isEmpty()) {
                    m_destinations.push_back(d);
                    seenNames.insert(d.name.toLower());

                    MapMarker mm;
                    mm.id = d.id;
                    mm.type = d.type;
                    mm.label = d.name;
                    mm.eastM = d.eastM;
                    mm.northM = d.northM;
                    m_markers[mm.id] = mm;
                }
            }
        }
    }

    // Merge key audited landmarks not already in mission_map (e.g., Bijoygarh State General Hospital, Dhakuria Lake)
    if (audit) {
        for (const auto &al : audit->locations()) {
            const QString key = al.displayName.toLower();
            if (seenNames.find(key) != seenNames.end()) continue;
            DestinationEntry d;
            d.id = QStringLiteral("lm_") + al.id;
            d.name = al.displayName;
            d.eastM = (al.pickup.radius > 0.1f) ? al.pickup.eastM : static_cast<float>(al.center.x());
            d.northM = (al.pickup.radius > 0.1f) ? al.pickup.northM : static_cast<float>(al.center.y());
            d.roadName = al.pickup.roadName.isEmpty() ? al.nearestRoadName : al.pickup.roadName;
            d.categoryLabel = QStringLiteral("Landmark");
            if (key.contains(QLatin1String("hospital"))) d.type = QStringLiteral("hospital");
            else if (key.contains(QLatin1String("exit"))) d.type = QStringLiteral("exit");
            else d.type = QStringLiteral("pickup");

            m_destinations.push_back(d);
            seenNames.insert(key);
            if (m_markers.find(d.id) == m_markers.end()) {
                m_markers[d.id] = {d.id, d.type, d.name, d.eastM, d.northM};
            }
        }
    }

    m_destinationsVariant.clear();
    for (const DestinationEntry &d : m_destinations) {
        QVariantMap m;
        m.insert(QStringLiteral("id"), d.id);
        m.insert(QStringLiteral("name"), d.name);
        m.insert(QStringLiteral("type"), d.type);
        m.insert(QStringLiteral("category"), d.categoryLabel);
        m.insert(QStringLiteral("east_m"), d.eastM);
        m.insert(QStringLiteral("north_m"), d.northM);
        m.insert(QStringLiteral("roadName"), d.roadName);
        m.insert(QStringLiteral("colorHex"), markerColorForType(d.type));
        m_destinationsVariant.push_back(m);
    }
    emit destinationsChanged();
    emit markersChanged();
}

Minimap::RoadSnap Minimap::snapToRoad(float eastM, float northM, int preferredLayer) const {
    RoadSnap best;
    if (!m_mapData) return best;
    const auto &edges = m_mapData->edges();
    const auto &grid = m_mapData->grid();

    int minCx = 0, maxCx = 0, minCy = 0, maxCy = 0;
    grid.getCellRange(QRectF(eastM - 450.0, northM - 450.0, 900.0, 900.0), minCx, maxCx, minCy, maxCy);

    std::unordered_set<int> visited;
    float bestScore = std::numeric_limits<float>::max();

    auto evaluateEdge = [&](int i) {
        if (!m_edgeDrivable[i]) return;
        if (m_blockedEdges.find(i) != m_blockedEdges.end()) return;
        const RoadEdge &e = edges[i];
        auto itU = m_nodeIdToIdx.find(e.fromNode);
        auto itV = m_nodeIdToIdx.find(e.toNode);
        if (itU == m_nodeIdToIdx.end() || itV == m_nodeIdToIdx.end()) return;

        float accum = 0.0f;
        float bestSegSq = std::numeric_limits<float>::max();
        float bestAlong = 0.0f;
        QPointF bestProj;
        for (int k = 0; k + 1 < e.points.size(); ++k) {
            const float ax = static_cast<float>(e.points[k].x());
            const float ay = static_cast<float>(e.points[k].y());
            const float bx = static_cast<float>(e.points[k + 1].x());
            const float by = static_cast<float>(e.points[k + 1].y());
            const float segLen = std::hypot(bx - ax, by - ay);
            float t = 0.0f;
            QPointF proj;
            const float dSq = pointToSegDistSq(eastM, northM, ax, ay, bx, by, t, proj);
            if (dSq < bestSegSq) {
                bestSegSq = dSq;
                bestAlong = accum + t * segLen;
                bestProj = proj;
            }
            accum += segLen;
        }
        // Layer affinity: ground car prefers ground edges (layer 0), flyover car prefers bridge edges (layer > 0)
        const bool edgeElev = m_edgeBridgeOrRamp[i];
        const float layerPenalty = (preferredLayer == 0 && edgeElev)
                                       ? 4500.0f
                                       : ((preferredLayer > 0 && !edgeElev) ? 1800.0f : 0.0f);
        const float score = bestSegSq + layerPenalty;
        if (score < bestScore) {
            bestScore = score;
            best.edgeIndex = i;
            best.nodeU = itU->second;
            best.nodeV = itV->second;
            best.distFromU = bestAlong;
            best.distFromV = std::max(0.0f, accum - bestAlong);
            best.snappedPt = bestProj;
            best.speedMs = m_edgeSpeedMs[i];
            best.oneway = e.oneway;
        }
    };

    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            for (int ei : grid.roadCells[cy * grid.cols + cx]) {
                if (visited.insert(ei).second) evaluateEdge(ei);
            }
        }
    }
    if (best.edgeIndex < 0) {
        for (int i = 0; i < edges.size(); ++i) evaluateEdge(i);
    }
    return best;
}

bool Minimap::computeRouteAStar(float startEast, float startNorth, float startY,
                                float goalEast, float goalNorth, QString *outReason) {
    if (!m_mapData || m_nodePos.empty()) return false;
    const auto &edges = m_mapData->edges();
    const int prefLayer = (startY >= 2.0f) ? 1 : 0;

    const RoadSnap s1 = snapToRoad(startEast, startNorth, prefLayer);
    const RoadSnap s2 = snapToRoad(goalEast, goalNorth, 0);
    if (s1.edgeIndex < 0 || s2.edgeIndex < 0) {
        if (outReason) *outReason = QStringLiteral("No nearby drivable road");
        return false;
    }

    // Build active blocked set including live dynamic ElevationSystem open gaps
    std::unordered_set<int> blocked = m_blockedEdges;
    if (m_elevation) {
        for (const auto &gap : m_elevation->openGaps()) {
            if (gap.wayId >= 0) blocked.insert(gap.wayId);
        }
    }

    const int N = static_cast<int>(m_nodePos.size());
    const int GOAL = N;
    const float gx = static_cast<float>(s2.snappedPt.x());
    const float gy = static_cast<float>(s2.snappedPt.y());

    auto runSearch = [&](bool allowReverseOnewayFallback) -> bool {
        if (s1.edgeIndex == s2.edgeIndex && blocked.find(s1.edgeIndex) == blocked.end() &&
            (!s1.oneway || s2.distFromU >= s1.distFromU || allowReverseOnewayFallback)) {
            m_routePoly.clear();
            m_routeSpans.clear();
            m_routeEdgeSet.clear();
            m_routePoly.push_back(s1.snappedPt);
            m_routePoly.push_back(s2.snappedPt);
            const float segLen = static_cast<float>(std::hypot(s2.snappedPt.x() - s1.snappedPt.x(),
                                                               s2.snappedPt.y() - s1.snappedPt.y()));
            m_routeSpans.push_back({s1.edgeIndex, (s2.distFromU >= s1.distFromU),
                                    0.0f, segLen, m_edgeLayer[s1.edgeIndex],
                                    m_edgeBridgeOrRamp[s1.edgeIndex], edges[s1.edgeIndex].name});
            m_routeEdgeSet.insert(s1.edgeIndex);
            return true;
        }

        std::vector<float> gScore(N + 1, std::numeric_limits<float>::infinity());
        std::vector<int> prevNode(N + 1, -1);
        std::vector<int> prevEdge(N + 1, -1);
        std::vector<bool> prevFwd(N + 1, true);

        struct PQItem {
            float f;
            float g;
            int node;
            bool operator>(const PQItem &o) const { return f > o.f; }
        };
        std::priority_queue<PQItem, std::vector<PQItem>, std::greater<PQItem>> pq;

        auto heuristic = [&](int idx) -> float {
            const float dx = gx - static_cast<float>(m_nodePos[idx].x());
            const float dy = gy - static_cast<float>(m_nodePos[idx].y());
            return std::hypot(dx, dy) / kMaxNetworkSpeedMs;
        };

        // Start along s1 -> nodeV (and s1 -> nodeU if two-way)
        const float wToV = s1.distFromV / std::max(3.0f, s1.speedMs);
        gScore[s1.nodeV] = wToV;
        prevEdge[s1.nodeV] = s1.edgeIndex;
        prevFwd[s1.nodeV] = true;
        pq.push({wToV + heuristic(s1.nodeV), wToV, s1.nodeV});

        if (!s1.oneway || allowReverseOnewayFallback) {
            const float wToU = (s1.distFromU / std::max(3.0f, s1.speedMs)) * (s1.oneway ? 4.0f : 1.0f);
            if (wToU < gScore[s1.nodeU]) {
                gScore[s1.nodeU] = wToU;
                prevEdge[s1.nodeU] = s1.edgeIndex;
                prevFwd[s1.nodeU] = false;
                pq.push({wToU + heuristic(s1.nodeU), wToU, s1.nodeU});
            }
        }

        while (!pq.empty()) {
            const PQItem top = pq.top();
            pq.pop();
            if (top.node == GOAL) {
                // Reconstruct node/edge chain
                std::vector<int> revEdges;
                std::vector<bool> revFwd;
                std::vector<int> revNodes;
                int cur = GOAL;
                while (cur != -1) {
                    revNodes.push_back(cur);
                    revEdges.push_back(prevEdge[cur]);
                    revFwd.push_back(prevFwd[cur]);
                    cur = prevNode[cur];
                }
                std::reverse(revNodes.begin(), revNodes.end());
                std::reverse(revEdges.begin(), revEdges.end());
                std::reverse(revFwd.begin(), revFwd.end());

                m_routePoly.clear();
                m_routeSpans.clear();
                m_routeEdgeSet.clear();
                m_routePoly.push_back(s1.snappedPt);
                float cumS = 0.0f;

                // Append intermediate edges smoothly using full OSM geometry points
                for (size_t i = 0; i < revEdges.size(); ++i) {
                    const int eidx = revEdges[i];
                    if (eidx < 0 || eidx >= edges.size()) continue;
                    const RoadEdge &re = edges[eidx];
                    const bool fwd = revFwd[i];
                    m_routeEdgeSet.insert(eidx);

                    const float spanStartS = cumS;
                    if (i == 0) {
                        // Start partial edge from s1.snappedPt to exit node (nodeV if fwd else nodeU)
                        const QPointF endPt = m_nodePos[fwd ? s1.nodeV : s1.nodeU];
                        const float segD = static_cast<float>(std::hypot(endPt.x() - s1.snappedPt.x(),
                                                                         endPt.y() - s1.snappedPt.y()));
                        if (segD > 0.3f) {
                            m_routePoly.push_back(endPt);
                            cumS += segD;
                        }
                    } else if (i + 1 == revEdges.size()) {
                        // Final partial edge to s2.snappedPt
                        const QPointF &lastPt = m_routePoly.back();
                        const float segD = static_cast<float>(std::hypot(s2.snappedPt.x() - lastPt.x(),
                                                                         s2.snappedPt.y() - lastPt.y()));
                        if (segD > 0.3f) {
                            m_routePoly.push_back(s2.snappedPt);
                            cumS += segD;
                        }
                    } else {
                        const auto &pts = re.points;
                        if (fwd) {
                            for (int k = 1; k < pts.size(); ++k) {
                                const float segD = static_cast<float>(std::hypot(pts[k].x() - m_routePoly.back().x(),
                                                                                 pts[k].y() - m_routePoly.back().y()));
                                if (segD > 0.25f) {
                                    m_routePoly.push_back(pts[k]);
                                    cumS += segD;
                                }
                            }
                        } else {
                            for (int k = pts.size() - 2; k >= 0; --k) {
                                const float segD = static_cast<float>(std::hypot(pts[k].x() - m_routePoly.back().x(),
                                                                                 pts[k].y() - m_routePoly.back().y()));
                                if (segD > 0.25f) {
                                    m_routePoly.push_back(pts[k]);
                                    cumS += segD;
                                }
                            }
                        }
                    }
                    m_routeSpans.push_back({eidx, fwd, spanStartS, cumS,
                                            m_edgeLayer[eidx], m_edgeBridgeOrRamp[eidx], re.name});
                }

                if (m_routePoly.size() < 2) return false;
                return true;
            }
            if (top.g > gScore[top.node]) continue;

            // Direct finish onto goal edge s2
            if (top.node == s2.nodeU && blocked.find(s2.edgeIndex) == blocked.end()) {
                const float ng = top.g + (s2.distFromU / std::max(3.0f, s2.speedMs));
                if (ng < gScore[GOAL]) {
                    gScore[GOAL] = ng;
                    prevNode[GOAL] = top.node;
                    prevEdge[GOAL] = s2.edgeIndex;
                    prevFwd[GOAL] = true;
                    pq.push({ng, ng, GOAL});
                }
            }
            if ((!s2.oneway || allowReverseOnewayFallback) && top.node == s2.nodeV &&
                blocked.find(s2.edgeIndex) == blocked.end()) {
                const float ng = top.g + (s2.distFromV / std::max(3.0f, s2.speedMs)) * (s2.oneway ? 4.0f : 1.0f);
                if (ng < gScore[GOAL]) {
                    gScore[GOAL] = ng;
                    prevNode[GOAL] = top.node;
                    prevEdge[GOAL] = s2.edgeIndex;
                    prevFwd[GOAL] = false;
                    pq.push({ng, ng, GOAL});
                }
            }

            for (const GraphAdj &ae : m_adj[top.node]) {
                if (blocked.find(ae.edgeIndex) != blocked.end()) continue;
                const float ng = top.g + ae.weightSec;
                if (ng < gScore[ae.toNode]) {
                    gScore[ae.toNode] = ng;
                    prevNode[ae.toNode] = top.node;
                    prevEdge[ae.toNode] = ae.edgeIndex;
                    prevFwd[ae.toNode] = ae.forwardDir;
                    pq.push({ng + heuristic(ae.toNode), ng, ae.toNode});
                }
            }
        }
        return false;
    };

    bool ok = runSearch(false);
    if (!ok) ok = runSearch(true);
    if (!ok) {
        if (outReason) *outReason = QStringLiteral("No passable route");
        return false;
    }

    // Build cumulative S, elevation cache, and QVariantList for QML
    m_routeCumS.resize(m_routePoly.size());
    m_routeElevY.resize(m_routePoly.size());
    m_routeVariant.clear();
    m_routeVariant.reserve(static_cast<int>(m_routePoly.size()));

    float accum = 0.0f;
    float trackY = startY;
    for (size_t i = 0; i < m_routePoly.size(); ++i) {
        if (i > 0) {
            accum += static_cast<float>(std::hypot(m_routePoly[i].x() - m_routePoly[i - 1].x(),
                                                   m_routePoly[i].y() - m_routePoly[i - 1].y()));
        }
        m_routeCumS[i] = accum;
        float h = 0.0f;
        if (m_elevation) {
            h = m_elevation->getSurfaceHeight(static_cast<float>(m_routePoly[i].x()),
                                              static_cast<float>(-m_routePoly[i].y()),
                                              trackY + 0.4f);
            trackY = h;
        }
        m_routeElevY[i] = h;
        QVariantMap pt;
        pt.insert(QStringLiteral("east_m"), m_routePoly[i].x());
        pt.insert(QStringLiteral("north_m"), m_routePoly[i].y());
        m_routeVariant.push_back(pt);
    }

    m_totalRouteDistM = accum;
    m_routeStartSnapDistM = static_cast<float>(std::hypot(s1.snappedPt.x() - startEast, s1.snappedPt.y() - startNorth));
    m_rerouteCooldownSec = 1.0f;
    m_hasActiveRoute = true;
    m_externalRouteOverride = false;
    extractTurnManeuvers();
    m_lastChevronS = -1e9f;
    updateNavigationAlongRoute(startEast, startNorth, startY, 0.0f, 0.0f);
    rebuildDestinationBeacon();
    emit routeChanged();
    return true;
}

void Minimap::extractTurnManeuvers() {
    m_maneuvers.clear();
    if (m_routeSpans.empty() || m_routePoly.size() < 2 || m_routeCumS.size() != m_routePoly.size()) return;

    auto pointAtS = [&](float s) -> QPointF {
        s = std::clamp(s, 0.0f, m_totalRouteDistM);
        auto it = std::lower_bound(m_routeCumS.begin(), m_routeCumS.end(), s);
        size_t hi = static_cast<size_t>(std::distance(m_routeCumS.begin(), it));
        if (hi == 0) hi = 1;
        if (hi >= m_routePoly.size()) hi = m_routePoly.size() - 1;
        const size_t lo = hi - 1;
        const float seg = std::max(0.001f, m_routeCumS[hi] - m_routeCumS[lo]);
        const float t = std::clamp((s - m_routeCumS[lo]) / seg, 0.0f, 1.0f);
        return QPointF(m_routePoly[lo].x() + t * (m_routePoly[hi].x() - m_routePoly[lo].x()),
                       m_routePoly[lo].y() + t * (m_routePoly[hi].y() - m_routePoly[lo].y()));
    };

    auto macroBearingDelta = [&](float atS) -> float {
        const QPointF pPrev = pointAtS(atS - 20.0f);
        const QPointF pMid = pointAtS(atS);
        const QPointF pNext = pointAtS(atS + 20.0f);
        const float d1 = std::hypot(static_cast<float>(pMid.x() - pPrev.x()), static_cast<float>(pMid.y() - pPrev.y()));
        const float d2 = std::hypot(static_cast<float>(pNext.x() - pMid.x()), static_cast<float>(pNext.y() - pMid.y()));
        if (d1 < 3.0f || d2 < 3.0f) return 0.0f;
        const float bIn = std::atan2(static_cast<float>(pMid.x() - pPrev.x()), static_cast<float>(pMid.y() - pPrev.y())) * 180.0f / kPi;
        const float bOut = std::atan2(static_cast<float>(pNext.x() - pMid.x()), static_cast<float>(pNext.y() - pMid.y())) * 180.0f / kPi;
        return wrapDeg180(bOut - bIn);
    };

    struct RawTurn {
        float s = 0.0f;
        float dAng = 0.0f;
        bool flyoverEntry = false;
        bool streetChanged = false;
        QString streetName;
    };
    std::vector<RawTurn> raw;

    for (size_t i = 0; i + 1 < m_routeSpans.size(); ++i) {
        const RouteEdgeSpan &cur = m_routeSpans[i];
        const RouteEdgeSpan &nxt = m_routeSpans[i + 1];
        if (cur.endS < 12.0f || cur.endS > m_totalRouteDistM - 8.0f) continue;

        const float dAng = macroBearingDelta(cur.endS);
        const bool fly = (!cur.isBridgeOrRamp && nxt.isBridgeOrRamp);
        const bool nameChg = (!cur.streetName.isEmpty() && !nxt.streetName.isEmpty() &&
                              cur.streetName.compare(nxt.streetName, Qt::CaseInsensitive) != 0);

        if (std::abs(dAng) >= 38.0f || fly || nameChg) {
            RawTurn rt;
            rt.s = cur.endS;
            rt.dAng = dAng;
            rt.flyoverEntry = fly;
            rt.streetChanged = nameChg;
            rt.streetName = nxt.streetName.isEmpty()
                                ? (nxt.isBridgeOrRamp ? QStringLiteral("Flyover Ramp") : QStringLiteral("Main Road"))
                                : nxt.streetName;
            // Cluster / merge opposing micro-bends within 30 m (cancels divided-road S-kinks cleanly)
            if (!raw.empty() && (rt.s - raw.back().s) < 30.0f && !rt.flyoverEntry && !raw.back().flyoverEntry) {
                raw.back().dAng = wrapDeg180(raw.back().dAng + rt.dAng);
                if (!nxt.streetName.isEmpty()) raw.back().streetName = rt.streetName;
                raw.back().streetChanged = raw.back().streetChanged || rt.streetChanged;
            } else {
                raw.push_back(rt);
            }
        }
    }

    for (const RawTurn &rt : raw) {
        if (std::abs(rt.dAng) < 38.0f && !rt.flyoverEntry && !rt.streetChanged) continue;
        TurnManeuver tm;
        tm.atRouteS = rt.s;
        tm.streetName = rt.streetName;
        if (rt.flyoverEntry) {
            tm.arrow = QStringLiteral("↗");
            tm.instruction = QStringLiteral("Take Flyover");
        } else if (rt.dAng >= 125.0f || rt.dAng <= -125.0f) {
            tm.arrow = QStringLiteral("↺");
            tm.instruction = QStringLiteral("U-Turn");
        } else if (rt.dAng >= 52.0f) {
            tm.arrow = QStringLiteral("→");
            tm.instruction = QStringLiteral("Turn Right");
        } else if (rt.dAng >= 38.0f) {
            tm.arrow = QStringLiteral("↗");
            tm.instruction = QStringLiteral("Keep Right");
        } else if (rt.dAng <= -52.0f) {
            tm.arrow = QStringLiteral("←");
            tm.instruction = QStringLiteral("Turn Left");
        } else if (rt.dAng <= -38.0f) {
            tm.arrow = QStringLiteral("↖");
            tm.instruction = QStringLiteral("Keep Left");
        } else {
            tm.arrow = QStringLiteral("↑");
            tm.instruction = QStringLiteral("Continue Onto");
        }
        m_maneuvers.push_back(tm);
    }

    // Final arrival step
    TurnManeuver arr;
    arr.atRouteS = m_totalRouteDistM;
    arr.arrow = QStringLiteral("★");
    arr.instruction = QStringLiteral("Arrive");
    arr.streetName = m_destName;
    m_maneuvers.push_back(arr);
}

void Minimap::updateNavigationAlongRoute(float eastM, float northM, float worldY, float speedKmh, float dt) {
    if (!m_hasActiveRoute || m_routePoly.size() < 2) return;

    if (m_rerouteBannerTimer > 0.0f) {
        m_rerouteBannerTimer = std::max(0.0f, m_rerouteBannerTimer - dt);
        if (m_rerouteBannerTimer <= 0.0f) {
            m_isRerouting = false;
            emit routeChanged();
        }
    }
    if (m_rerouteCooldownSec > 0.0f) {
        m_rerouteCooldownSec = std::max(0.0f, m_rerouteCooldownSec - dt);
    }

    // Find closest projection onto active route polyline
    float bestDistSq = std::numeric_limits<float>::max();
    float progressS = 0.0f;
    size_t bestSeg = 0;
    for (size_t i = 0; i + 1 < m_routePoly.size(); ++i) {
        float t = 0.0f;
        QPointF proj;
        const float dSq = pointToSegDistSq(
            eastM, northM,
            static_cast<float>(m_routePoly[i].x()), static_cast<float>(m_routePoly[i].y()),
            static_cast<float>(m_routePoly[i + 1].x()), static_cast<float>(m_routePoly[i + 1].y()),
            t, proj);
        if (dSq < bestDistSq) {
            bestDistSq = dSq;
            bestSeg = i;
            progressS = m_routeCumS[i] + t * (m_routeCumS[i + 1] - m_routeCumS[i]);
        }
    }
    const float offRouteM = std::sqrt(bestDistSq);

    // Check if any remaining edge ahead became blocked
    bool routeBlockedAhead = false;
    if (!m_externalRouteOverride) {
        for (const RouteEdgeSpan &sp : m_routeSpans) {
            if (sp.endS >= progressS - 5.0f && m_blockedEdges.find(sp.edgeIndex) != m_blockedEdges.end()) {
                routeBlockedAhead = true;
                break;
            }
        }
    }

    // Immediate reroute (<= 1 s) when off route by > 25 m (outside initial off-road snap offset) OR route edge became blocked
    const float effectiveThreshold = kOffRouteThresholdM + ((m_routeStartSnapDistM > 15.0f) ? (m_routeStartSnapDistM - 10.0f) : 0.0f);
    if (!m_externalRouteOverride && (routeBlockedAhead || (offRouteM > effectiveThreshold && m_rerouteCooldownSec <= 0.0f))) {
        m_isRerouting = true;
        m_rerouteBannerTimer = 0.9f;
        m_rerouteCooldownSec = 1.0f;
        qInfo() << "[MinimapGPS] Rerouting... Reason:"
                << (routeBlockedAhead ? "BlockedEdgeOnRoute" : QStringLiteral("OffRoute(%1m)").arg(offRouteM, 0, 'f', 1))
                << "| Target:" << m_destName;
        computeRouteAStar(eastM, northM, worldY, m_destPos.x(), m_destPos.y(), nullptr);
        return;
    }

    m_remainingDistM = std::max(0.0f, m_totalRouteDistM - progressS);
    const float estSpeedMs = std::max(8.5f, std::min(22.0f, speedKmh > 12.0f ? (speedKmh / 3.6f) : 11.1f));
    m_etaSeconds = m_remainingDistM / estSpeedMs;

    // Identify current street name
    QString curStreet;
    for (const RouteEdgeSpan &sp : m_routeSpans) {
        if (progressS >= sp.startS - 2.0f && progressS <= sp.endS + 2.0f) {
            curStreet = sp.streetName;
            break;
        }
    }
    if (curStreet.isEmpty() && bestSeg < m_routePoly.size()) {
        curStreet = m_edgeBridgeOrRamp.empty() ? QStringLiteral("Road") : QStringLiteral("Urban Street");
    }
    m_currentStreetName = curStreet.isEmpty() ? QStringLiteral("Kolkata Street") : curStreet;

    // Find next upcoming turn maneuver
    bool foundNext = false;
    for (const TurnManeuver &tm : m_maneuvers) {
        if (tm.atRouteS >= progressS + 2.0f) {
            m_nextTurnDistM = std::max(0.0f, tm.atRouteS - progressS);
            m_turnArrow = tm.arrow;
            m_turnInstruction = tm.instruction;
            m_nextStreetName = tm.streetName;
            foundNext = true;
            break;
        }
    }
    if (!foundNext) {
        m_nextTurnDistM = m_remainingDistM;
        m_turnArrow = QStringLiteral("★");
        m_turnInstruction = QStringLiteral("Arrive");
        m_nextStreetName = m_destName;
    }

    // Rebuild 150 m glowing 3D chevron strip whenever player advances >= 3.5 m
    if (std::abs(progressS - m_lastChevronS) >= 3.5f) {
        m_lastChevronS = progressS;
        rebuild3DChevrons(progressS, worldY);
    }
}

void Minimap::rebuild3DChevrons(float progressS, float worldY) {
    MeshData mesh;
    if (m_hasActiveRoute && m_routePoly.size() >= 2) {
        const float maxS = std::min(m_totalRouteDistM, progressS + kChevronLookaheadM);
        float trackY = worldY;

        auto sampleAtS = [&](float s, QPointF &outPt, QPointF &outDir, float &outY) -> bool {
            if (s < 0.0f || s > m_totalRouteDistM) return false;
            auto it = std::lower_bound(m_routeCumS.begin(), m_routeCumS.end(), s);
            size_t hi = static_cast<size_t>(std::distance(m_routeCumS.begin(), it));
            if (hi == 0) hi = 1;
            if (hi >= m_routePoly.size()) hi = m_routePoly.size() - 1;
            const size_t lo = hi - 1;
            const float segLen = std::max(0.001f, m_routeCumS[hi] - m_routeCumS[lo]);
            const float t = std::clamp((s - m_routeCumS[lo]) / segLen, 0.0f, 1.0f);
            outPt = QPointF(m_routePoly[lo].x() + t * (m_routePoly[hi].x() - m_routePoly[lo].x()),
                            m_routePoly[lo].y() + t * (m_routePoly[hi].y() - m_routePoly[lo].y()));
            const float dx = static_cast<float>(m_routePoly[hi].x() - m_routePoly[lo].x());
            const float dy = static_cast<float>(m_routePoly[hi].y() - m_routePoly[lo].y());
            const float d = std::max(0.001f, std::hypot(dx, dy));
            outDir = QPointF(dx / d, dy / d);
            outY = m_routeElevY[lo] + t * (m_routeElevY[hi] - m_routeElevY[lo]);
            if (m_elevation) {
                outY = m_elevation->getSurfaceHeight(static_cast<float>(outPt.x()),
                                                     static_cast<float>(-outPt.y()),
                                                     std::max(outY, trackY) + 0.45f);
                trackY = outY;
            }
            return true;
        };

        // Emit crisp double-wing chevron arrows pointing along direction of travel every 7.5 m for next 150 m
        for (float s = progressS + 3.0f; s < maxS - 1.5f; s += kChevronSpacingM) {
            QPointF pt, dir;
            float baseY = 0.0f;
            if (!sampleAtS(s, pt, dir, baseY)) continue;

            const float aheadRatio = (s - progressS) / kChevronLookaheadM;
            const float alpha = std::clamp(0.92f * (1.0f - 0.78f * aheadRatio), 0.14f, 0.92f);
            // Bright cyan-emerald linear RGB (pops over asphalt in sunlight & haze)
            const float r = 0.06f, g = 1.35f, b = 1.25f;

            const float fx = static_cast<float>(dir.x());
            const float fz = static_cast<float>(-dir.y()); // 3D forward: (+E, -N)
            const float rx = -fz;                          // Right perp on XZ plane
            const float rz = fx;
            const float cx = static_cast<float>(pt.x());
            const float cz = static_cast<float>(-pt.y());
            const float y = baseY + 0.18f;

            // Chevron arrow shape (<1.3 m half-width, 1.8 m tip lead, 0.42 m ribbon stroke)
            const float hw = 1.30f;
            const float lead = 1.55f;
            const float thick = 0.50f;

            const float tipX = cx + fx * lead, tipZ = cz + fz * lead;
            const float inTipX = cx + fx * (lead - thick), inTipZ = cz + fz * (lead - thick);
            const float lwOutX = cx - fx * 0.4f - rx * hw, lwOutZ = cz - fz * 0.4f - rz * hw;
            const float lwInX = cx - fx * (0.4f + thick) - rx * (hw - 0.35f), lwInZ = cz - fz * (0.4f + thick) - rz * (hw - 0.35f);
            const float rwOutX = cx - fx * 0.4f + rx * hw, rwOutZ = cz - fz * 0.4f + rz * hw;
            const float rwInX = cx - fx * (0.4f + thick) + rx * (hw - 0.35f), rwInZ = cz - fz * (0.4f + thick) + rz * (hw - 0.35f);

            // Left chevron wing
            pushQuad(mesh,
                     {lwInX, y, lwInZ, 0, 1, 0, 0, 0, r, g, b, alpha, 0, 0},
                     {lwOutX, y, lwOutZ, 0, 1, 0, 0, 1, r, g, b, alpha, 0, 0},
                     {tipX, y, tipZ, 0, 1, 0, 1, 1, r * 1.15f, g * 1.15f, b * 1.15f, alpha, 0, 0},
                     {inTipX, y, inTipZ, 0, 1, 0, 1, 0, r, g, b, alpha, 0, 0});
            // Right chevron wing
            pushQuad(mesh,
                     {inTipX, y, inTipZ, 0, 1, 0, 0, 0, r, g, b, alpha, 0, 0},
                     {tipX, y, tipZ, 0, 1, 0, 0, 1, r * 1.15f, g * 1.15f, b * 1.15f, alpha, 0, 0},
                     {rwOutX, y, rwOutZ, 0, 1, 0, 1, 1, r, g, b, alpha, 0, 0},
                     {rwInX, y, rwInZ, 0, 1, 0, 1, 0, r, g, b, alpha, 0, 0});
        }
    }

    mesh.finalizeBounds();
    m_chevronTriangleCount = mesh.triangleCount();
    m_chevronsGeo->setMeshData(mesh);
    m_chevronsGeo->setBounds(QVector3D(-6000.0f, -5.0f, -6000.0f), QVector3D(6000.0f, 120.0f, 6000.0f));
    m_chevronsGeo->update();
}

void Minimap::rebuildDestinationBeacon() {
    MeshData mesh;
    // Draw destination beacon whenever a custom/manual route or non-empty destination is active
    if (m_hasActiveRoute && m_customDestinationActive) {
        const float wx = static_cast<float>(m_destPos.x());
        const float wz = static_cast<float>(-m_destPos.y());
        const float gy = m_elevation ? m_elevation->getSurfaceHeight(wx, wz, 0.0f) : 0.0f;
        const float y0 = gy + 0.14f;
        const float r = 0.05f, g = 1.45f, b = 1.25f; // Bright cyan-teal pin beacon
        constexpr int kSegs = 24;
        const float radius = 8.0f;
        for (int s = 0; s < kSegs; ++s) {
            const float a0 = (2.0f * kPi * s) / kSegs;
            const float a1 = (2.0f * kPi * (s + 1)) / kSegs;
            const float c0 = std::cos(a0), s0 = std::sin(a0);
            const float c1 = std::cos(a1), s1 = std::sin(a1);
            // Disc ring
            pushQuad(mesh,
                     {wx + (radius * 0.72f) * c0, y0, wz + (radius * 0.72f) * s0, 0, 1, 0, 0, 0, r, g, b, 0.25f, 0, 0},
                     {wx + radius * c0, y0, wz + radius * s0, 0, 1, 0, 1, 0, r, g, b, 0.90f, 0, 0},
                     {wx + radius * c1, y0, wz + radius * s1, 0, 1, 0, 1, 1, r, g, b, 0.90f, 0, 0},
                     {wx + (radius * 0.72f) * c1, y0, wz + (radius * 0.72f) * s1, 0, 1, 0, 0, 1, r, g, b, 0.25f, 0, 0});
            // Vertical 55 m fading destination beacon
            pushQuad(mesh,
                     {wx + 1.25f * c0, y0, wz + 1.25f * s0, c0, 0, s0, 0, 0, r, g, b, 0.48f, 0, 0},
                     {wx + 1.25f * c1, y0, wz + 1.25f * s1, c1, 0, s1, 1, 0, r, g, b, 0.48f, 0, 0},
                     {wx + 0.35f * c1, y0 + 55.0f, wz + 0.35f * s1, c1, 0, s1, 1, 1, r, g, b, 0.0f, 0, 0},
                     {wx + 0.35f * c0, y0 + 55.0f, wz + 0.35f * s0, c0, 0, s0, 0, 1, r, g, b, 0.0f, 0, 0});
        }
    }
    mesh.finalizeBounds();
    m_beaconGeo->setMeshData(mesh);
    m_beaconGeo->setBounds(QVector3D(-6000.0f, -5.0f, -6000.0f), QVector3D(6000.0f, 120.0f, 6000.0f));
    m_beaconGeo->update();
}

void Minimap::update(float worldX, float worldY, float worldZ,
                     float headingDeg, float speedKmh, float dt) {
    m_playerEastM = worldX;
    m_playerNorthM = -worldZ;
    m_playerY = worldY;
    m_headingDeg = headingDeg;
    m_liveSpeedKmh = speedKmh;
    m_compassCardinal = cardinalFromHeading(headingDeg);

    if (m_hasActiveRoute) {
        updateNavigationAlongRoute(m_playerEastM, m_playerNorthM, worldY, speedKmh, dt);
    } else if (m_mapData) {
        // Keep nearest street name updated live even in free-drive (no active route)
        const float moved = static_cast<float>(std::hypot(m_playerEastM - m_lastStreetLookupPos.x(),
                                                          m_playerNorthM - m_lastStreetLookupPos.y()));
        if (moved >= 6.0f || m_currentStreetName.isEmpty()) {
            m_lastStreetLookupPos = QPointF(m_playerEastM, m_playerNorthM);
            const RoadSnap snap = snapToRoad(m_playerEastM, m_playerNorthM, (worldY >= 2.0f) ? 1 : 0);
            if (snap.edgeIndex >= 0 && snap.edgeIndex < m_mapData->edges().size()) {
                const QString &nm = m_mapData->edges()[snap.edgeIndex].name;
                m_currentStreetName = nm.isEmpty() ? QStringLiteral("Kolkata Road") : nm;
            }
        }
    }

    // Refresh live nearby traffic vehicle blips (~5 Hz)
    m_trafficRefreshAccumSec += dt;
    if (m_traffic && m_trafficRefreshAccumSec >= 0.20f) {
        m_trafficRefreshAccumSec = 0.0f;
        QVariantList nextVehicles;
        const int maxV = m_traffic->maxVehicleCount();
        nextVehicles.reserve(48);
        constexpr float kTrafficRadiusSq = 850.0f * 850.0f;
        for (int i = 0; i < maxV && nextVehicles.size() < 48; ++i) {
            const auto &v = m_traffic->vehicleAt(i);
            if (!v.active) continue;
            const float ve = v.x;
            const float vn = -v.z;
            const float de = ve - m_playerEastM;
            const float dn = vn - m_playerNorthM;
            if (de * de + dn * dn > kTrafficRadiusSq) continue;
            QVariantMap vm;
            vm.insert(QStringLiteral("east_m"), ve);
            vm.insert(QStringLiteral("north_m"), vn);
            vm.insert(QStringLiteral("yaw_deg"), v.yawDeg);
            vm.insert(QStringLiteral("kind"), static_cast<int>(v.kind));
            nextVehicles.push_back(vm);
        }
        m_liveVehicles = std::move(nextVehicles);
        emit liveMapChanged();
    }

    // Emit live telemetry smoothly at ~10 Hz when active/moving or immediately when turning
    m_telemetryAccumSec += dt;
    if (m_telemetryAccumSec >= 0.10f ||
        std::abs(m_remainingDistM - m_lastNavEmitDist) >= 1.0f ||
        std::abs(wrapDeg180(m_headingDeg - m_lastHeadingEmit)) >= 0.8f ||
        m_isRerouting) {
        m_telemetryAccumSec = 0.0f;
        m_lastNavEmitDist = m_remainingDistM;
        m_lastHeadingEmit = m_headingDeg;
        emit navChanged();
    }
}

void Minimap::toggleOrientation() {
    m_headingUp = !m_headingUp;
    qInfo() << "[Minimap] Mode switched to" << (m_headingUp ? "HEADING-UP" : "NORTH-UP");
    emit viewChanged();
}

void Minimap::zoomIn() {
    setZoomLevel(m_zoomLevel + 1);
}

void Minimap::zoomOut() {
    setZoomLevel(m_zoomLevel - 1);
}

void Minimap::setZoomLevel(int zoom) {
    const int nz = std::clamp(zoom, 0, 3);
    if (m_zoomLevel != nz) {
        m_zoomLevel = nz;
        emit viewChanged();
    }
}

void Minimap::setHeadingUp(bool headingUp) {
    if (m_headingUp != headingUp) {
        m_headingUp = headingUp;
        emit viewChanged();
    }
}

void Minimap::setDestinationById(const QString &destId) {
    for (const DestinationEntry &d : m_destinations) {
        if (d.id == destId) {
            m_destId = d.id;
            m_destName = d.name;
            m_destPos = QPointF(d.eastM, d.northM);
            m_customDestinationActive = true;
            QString reason;
            if (computeRouteAStar(m_playerEastM, m_playerNorthM, m_playerY, d.eastM, d.northM, &reason)) {
                qInfo() << "[MinimapGPS] Route set to" << d.name << "| Dist:" << QString::number(m_totalRouteDistM, 'f', 1) << "m";
            } else {
                qWarning() << "[MinimapGPS] Failed to route to" << d.name << ":" << reason;
            }
            return;
        }
    }
    qWarning() << "[MinimapGPS] Unknown destination id:" << destId;
}

void Minimap::setCustomDestination(float eastM, float northM, const QString &label) {
    m_destId = QStringLiteral("custom");
    m_destName = label.isEmpty() ? QStringLiteral("Custom Pin") : label;
    m_destPos = QPointF(eastM, northM);
    m_customDestinationActive = true;
    addMarker(QStringLiteral("custom_dest"), QStringLiteral("custom"), eastM, northM, m_destName);
    QString reason;
    if (computeRouteAStar(m_playerEastM, m_playerNorthM, m_playerY, eastM, northM, &reason)) {
        qInfo() << "[MinimapGPS] Custom route to (" << eastM << "," << northM << ") | Dist:"
                << QString::number(m_totalRouteDistM, 'f', 1) << "m";
    }
}

void Minimap::cancelRoute() {
    m_hasActiveRoute = false;
    m_customDestinationActive = false;
    m_externalRouteOverride = false;
    m_isRerouting = false;
    m_destId.clear();
    m_destName.clear();
    m_routePoly.clear();
    m_routeCumS.clear();
    m_routeElevY.clear();
    m_routeSpans.clear();
    m_routeEdgeSet.clear();
    m_maneuvers.clear();
    m_routeVariant.clear();
    m_remainingDistM = 0.0f;
    m_etaSeconds = 0.0f;
    m_nextTurnDistM = 0.0f;
    m_turnArrow = QStringLiteral("↑");
    m_turnInstruction = QStringLiteral("Route Cancelled");
    m_nextStreetName.clear();
    removeMarker(QStringLiteral("custom_dest"));
    rebuild3DChevrons(0.0f, m_playerY);
    rebuildDestinationBeacon();
    qInfo() << "[MinimapGPS] Route cancelled (X).";
    emit routeChanged();
    emit navChanged();
}

void Minimap::addMarker(const QString &id, const QString &type, float eastM, float northM, const QString &label) {
    if (id.isEmpty()) return;
    m_markers[id] = {id, type, label.isEmpty() ? id : label, eastM, northM};
    emit markersChanged();
}

void Minimap::removeMarker(const QString &id) {
    if (m_markers.erase(id) > 0) {
        emit markersChanged();
    }
}

void Minimap::setRouteVisible(bool visible) {
    if (m_routeVisible != visible) {
        m_routeVisible = visible;
        emit routeChanged();
    }
}

void Minimap::setBlockedEdges(const QVariantList &edgeIds) {
    m_blockedEdges.clear();
    for (const QVariant &v : edgeIds) {
        m_blockedEdges.insert(v.toInt());
    }
    if (m_hasActiveRoute && !m_externalRouteOverride) {
        for (int eidx : m_routeEdgeSet) {
            if (m_blockedEdges.find(eidx) != m_blockedEdges.end()) {
                m_isRerouting = true;
                m_rerouteBannerTimer = 0.9f;
                qInfo() << "[MinimapGPS] Rerouting due to blocked edge" << eidx;
                computeRouteAStar(m_playerEastM, m_playerNorthM, m_playerY, m_destPos.x(), m_destPos.y(), nullptr);
                break;
            }
        }
    }
}

void Minimap::setDangerZones(const QVariantList &zones) {
    m_dangerZones = zones;
    emit markersChanged();
}

void Minimap::setRoute(const QVariantList &points) {
    m_routePoly.clear();
    m_routeCumS.clear();
    m_routeElevY.clear();
    m_routeSpans.clear();
    m_routeEdgeSet.clear();
    m_maneuvers.clear();
    m_routeVariant = points;

    float accum = 0.0f;
    for (int i = 0; i < points.size(); ++i) {
        const QVariantMap pm = points[i].toMap();
        const float e = pm.contains(QStringLiteral("east_m")) ? pm.value(QStringLiteral("east_m")).toFloat()
                                                              : pm.value(QStringLiteral("x")).toFloat();
        const float n = pm.contains(QStringLiteral("north_m")) ? pm.value(QStringLiteral("north_m")).toFloat()
                                                               : pm.value(QStringLiteral("y")).toFloat();
        const QPointF pt(e, n);
        if (!m_routePoly.empty()) {
            accum += static_cast<float>(std::hypot(pt.x() - m_routePoly.back().x(), pt.y() - m_routePoly.back().y()));
        }
        m_routePoly.push_back(pt);
        m_routeCumS.push_back(accum);
        m_routeElevY.push_back(m_elevation ? m_elevation->getSurfaceHeight(e, -n, 0.0f) : 0.0f);
    }

    m_totalRouteDistM = accum;
    m_hasActiveRoute = (m_routePoly.size() >= 2);
    m_externalRouteOverride = m_hasActiveRoute;
    if (m_hasActiveRoute) {
        m_destPos = m_routePoly.back();
        if (m_destName.isEmpty()) m_destName = QStringLiteral("Custom Waypoint");
        rebuild3DChevrons(0.0f, m_playerY);
        rebuildDestinationBeacon();
    }
    emit routeChanged();
    emit navChanged();
}

void Minimap::setEnemyBlips(const QVariantList &blips) {
    m_enemyBlips = blips;
    emit markersChanged();
}

void Minimap::setObjective(const QString &id) {
    if (!id.isEmpty()) {
        // Check if id matches any registered destination or marker
        for (const DestinationEntry &d : m_destinations) {
            if (d.id == id) {
                m_destId = d.id;
                m_destName = d.name;
                m_destPos = QPointF(d.eastM, d.northM);
                m_customDestinationActive = false;
                computeRouteAStar(m_playerEastM, m_playerNorthM, m_playerY, d.eastM, d.northM, nullptr);
                return;
            }
        }
        auto it = m_markers.find(id);
        if (it != m_markers.end()) {
            m_destId = id;
            m_destName = it->second.label;
            m_destPos = QPointF(it->second.eastM, it->second.northM);
            m_customDestinationActive = false;
            computeRouteAStar(m_playerEastM, m_playerNorthM, m_playerY, it->second.eastM, it->second.northM, nullptr);
            return;
        }
    }

    // Fallback: track active MissionSystem target cleanly
    if (m_missionSys && !m_missionSys->campaignComplete()) {
        m_destId = m_missionSys->missionId();
        m_destName = m_missionSys->targetName();
        m_destPos = QPointF(m_missionSys->targetEastM(), m_missionSys->targetNorthM());
        m_customDestinationActive = false;
        computeRouteAStar(m_playerEastM, m_playerNorthM, m_playerY,
                          static_cast<float>(m_destPos.x()),
                          static_cast<float>(m_destPos.y()), nullptr);
    }
}

QVariantList Minimap::mapMarkers() const {
    QVariantList out;
    const QString activeMissionTgt = (m_missionSys && !m_missionSys->campaignComplete())
                                         ? m_missionSys->targetName()
                                         : QString();

    for (const auto &kv : m_markers) {
        const MapMarker &mk = kv.second;
        const bool isCurrentDest = (m_hasActiveRoute &&
                                    ((!m_destId.isEmpty() && mk.id == m_destId) || mk.label == m_destName)) ||
                                   (!m_customDestinationActive && !activeMissionTgt.isEmpty() && mk.label == activeMissionTgt);
        const QString effType = isCurrentDest ? QStringLiteral("mission") : mk.type;
        QVariantMap m;
        m.insert(QStringLiteral("id"), mk.id);
        m.insert(QStringLiteral("type"), effType);
        m.insert(QStringLiteral("label"), mk.label);
        m.insert(QStringLiteral("east_m"), mk.eastM);
        m.insert(QStringLiteral("north_m"), mk.northM);
        m.insert(QStringLiteral("colorHex"), markerColorForType(effType));
        m.insert(QStringLiteral("isActive"), isCurrentDest);
        out.push_back(m);
    }
    return out;
}

QVariantMap Minimap::routeDebugSummary() const {
    QVariantMap m;
    int bridgeSpans = 0;
    for (const RouteEdgeSpan &sp : m_routeSpans) {
        if (sp.isBridgeOrRamp) ++bridgeSpans;
    }
    m.insert(QStringLiteral("hasActiveRoute"), m_hasActiveRoute);
    m.insert(QStringLiteral("destId"), m_destId);
    m.insert(QStringLiteral("destName"), m_destName);
    m.insert(QStringLiteral("totalDistM"), m_totalRouteDistM);
    m.insert(QStringLiteral("remainingDistM"), m_remainingDistM);
    m.insert(QStringLiteral("etaSeconds"), m_etaSeconds);
    m.insert(QStringLiteral("points"), static_cast<int>(m_routePoly.size()));
    m.insert(QStringLiteral("maneuvers"), static_cast<int>(m_maneuvers.size()));
    m.insert(QStringLiteral("bridgeSpans"), bridgeSpans);
    m.insert(QStringLiteral("turnArrow"), m_turnArrow);
    m.insert(QStringLiteral("turnInstruction"), m_turnInstruction);
    m.insert(QStringLiteral("nextTurnDistM"), m_nextTurnDistM);
    m.insert(QStringLiteral("nextStreetName"), m_nextStreetName);
    m.insert(QStringLiteral("isRerouting"), m_isRerouting);
    m.insert(QStringLiteral("chevronsTris"), m_chevronTriangleCount);
    return m;
}

int Minimap::edgeOnActiveRoute() const {
    if (m_routeSpans.size() > 2) {
        return m_routeSpans[m_routeSpans.size() / 2].edgeIndex;
    }
    if (!m_routeSpans.empty()) return m_routeSpans.front().edgeIndex;
    return -1;
}
