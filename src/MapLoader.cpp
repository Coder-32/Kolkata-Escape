#include "MapLoader.h"
#include "CampusBuilder.h"
#include "RailwaySystem.h"
#include "earcut.hpp"

#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>
#include <algorithm>
#include <cmath>

#ifndef KOLKATA_DATA_DIR
#define KOLKATA_DATA_DIR ""
#endif

namespace {

uint64_t fnv1aHash(const void *data, size_t len, uint64_t seed = 14695981039346656037ULL) {
    const auto *bytes = static_cast<const uint8_t *>(data);
    uint64_t h = seed;
    for (size_t i = 0; i < len; ++i) {
        h ^= bytes[i];
        h *= 1099511628211ULL;
    }
    return h;
}

template <typename T>
void hashAppend(uint64_t &h, const T &val) {
    h = fnv1aHash(&val, sizeof(T), h);
}

double ringSignedArea(const QPolygonF &ring) {
    const int n = ring.size();
    if (n < 3) return 0.0;
    double area2 = 0.0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        area2 += (ring[j].x() * ring[i].y()) - (ring[i].x() * ring[j].y());
    }
    return 0.5 * area2;
}

double pointToSegmentDistSq(double px, double py, double ax, double ay, double bx, double by) {
    const double dx = bx - ax;
    const double dy = by - ay;
    const double lenSq = dx * dx + dy * dy;
    if (lenSq <= 1e-12) {
        const double ex = px - ax;
        const double ey = py - ay;
        return ex * ex + ey * ey;
    }
    double t = ((px - ax) * dx + (py - ay) * dy) / lenSq;
    t = std::clamp(t, 0.0, 1.0);
    const double cx = ax + t * dx;
    const double cy = ay + t * dy;
    const double ex = px - cx;
    const double ey = py - cy;
    return ex * ex + ey * ey;
}

// Sutherland-Hodgman clip of a 2D polygon against an axis-aligned rectangle [minX, maxX] x [minY, maxY]
using Vec2D = std::array<float, 2>;

std::vector<Vec2D> clipEdge(const std::vector<Vec2D> &poly, int edgeSide, float boundary) {
    if (poly.empty()) return {};
    std::vector<Vec2D> out;
    out.reserve(poly.size() + 2);

    auto inside = [&](const Vec2D &p) -> bool {
        switch (edgeSide) {
        case 0: return p[0] >= boundary; // minX
        case 1: return p[0] <= boundary; // maxX
        case 2: return p[1] >= boundary; // minY
        case 3: return p[1] <= boundary; // maxY
        default: return true;
        }
    };

    auto intersect = [&](const Vec2D &a, const Vec2D &b) -> Vec2D {
        const float dx = b[0] - a[0];
        const float dy = b[1] - a[1];
        float t = 0.0f;
        if (edgeSide == 0 || edgeSide == 1) {
            if (std::abs(dx) > 1e-6f) t = (boundary - a[0]) / dx;
            return {boundary, a[1] + t * dy};
        } else {
            if (std::abs(dy) > 1e-6f) t = (boundary - a[1]) / dy;
            return {a[0] + t * dx, boundary};
        }
    };

    Vec2D s = poly.back();
    bool sIn = inside(s);
    for (const Vec2D &e : poly) {
        bool eIn = inside(e);
        if (eIn) {
            if (!sIn) out.push_back(intersect(s, e));
            out.push_back(e);
        } else if (sIn) {
            out.push_back(intersect(s, e));
        }
        s = e;
        sIn = eIn;
    }
    return out;
}

std::vector<Vec2D> clipTriangleToRect(Vec2D a, Vec2D b, Vec2D c, float minX, float maxX, float minY, float maxY) {
    std::vector<Vec2D> poly{a, b, c};
    poly = clipEdge(poly, 0, minX);
    poly = clipEdge(poly, 1, maxX);
    poly = clipEdge(poly, 2, minY);
    poly = clipEdge(poly, 3, maxY);
    return poly;
}

std::vector<std::vector<std::array<double, 2>>> toEarcutRings(const QVector<QPolygonF> &rings) {
    std::vector<std::vector<std::array<double, 2>>> poly;
    poly.reserve(rings.size());
    for (const QPolygonF &ring : rings) {
        std::vector<std::array<double, 2>> pts;
        pts.reserve(ring.size());
        for (const QPointF &p : ring) {
            if (!pts.empty() && std::abs(pts.back()[0] - p.x()) < 1e-6 &&
                std::abs(pts.back()[1] - p.y()) < 1e-6) {
                continue;
            }
            pts.push_back({p.x(), p.y()});
        }
        if (pts.size() > 1 && std::abs(pts.front()[0] - pts.back()[0]) < 1e-6 &&
            std::abs(pts.front()[1] - pts.back()[1]) < 1e-6) {
            pts.pop_back();
        }
        if (pts.size() >= 3) {
            poly.push_back(std::move(pts));
        }
    }
    return poly;
}

} // namespace

TileKey MapLoader::worldToTile(float mapX, float mapY) {
    return {
        static_cast<int>(std::floor(mapX / TILE_SIZE)),
        static_cast<int>(std::floor(mapY / TILE_SIZE))
    };
}

bool MapLoader::load() {
    QElapsedTimer timer;
    timer.start();

    if (!m_mapData.loadData(nullptr)) {
        return false;
    }

    m_elevation.initialize(m_mapData);
    m_landmarkAudit.auditAndRepair(m_mapData, m_elevation);
    loadManualLandmarkExclusions();
    precomputeBuildings();
    precomputeLandmarkHeights();
    bucketFeaturesIntoTiles();

    // Compute road node degrees for junction footpath trimming
    m_nodeDegrees.clear();
    const auto &edges = m_mapData.edges();
    m_nodeDegrees.reserve(m_mapData.nodes().size());
    for (const RoadEdge &e : edges) {
        m_nodeDegrees[e.fromNode] += 1;
        m_nodeDegrees[e.toNode] += 1;
    }

    qInfo() << "MapLoader prepared" << m_buildingInfos.size() << "buildings and"
            << m_tiles.size() << "non-empty 500m tiles in" << timer.elapsed() << "ms";
    return true;
}

void MapLoader::loadManualLandmarkExclusions() {
    m_exclusions.clear();
    m_allLandmarksEx.clear();

    QString path;
    const QString configured = QString::fromUtf8(KOLKATA_DATA_DIR);
    if (!configured.isEmpty()) {
        const QString p = QDir(configured).filePath("landmarks_manual.json");
        if (QFileInfo::exists(p)) path = p;
    }
    if (path.isEmpty()) {
        const QString fallback = QDir::current().filePath("data/landmarks_manual.json");
        if (QFileInfo::exists(fallback)) path = fallback;
    }
    if (path.isEmpty()) return;

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return;

    const auto &existingLms = m_mapData.landmarks();
    const QJsonArray arr = doc.object().value("landmarks").toArray();
    for (const QJsonValue &val : arr) {
        const QJsonObject obj = val.toObject();
        const float lx = static_cast<float>(obj.value("x").toDouble());
        const float ly = static_cast<float>(obj.value("y").toDouble());
        const float rad = static_cast<float>(obj.value("replaceRadius").toDouble(0.0));
        if (rad > 0.1f) {
            m_exclusions.push_back({lx, ly, rad});
        }
        const QString name = obj.value("name").toString().trimmed();
        if (!name.isEmpty()) {
            bool dup = false;
            for (const auto &ex : existingLms) {
                if (std::hypot(ex.pos.x() - lx, ex.pos.y() - ly) < 40.0) {
                    dup = true;
                    break;
                }
            }
            if (!dup) {
                LandmarkPointEx ex;
                ex.point.pos = QPointF(lx, ly);
                ex.point.name = name;
                ex.point.kind = obj.value("type").toString("landmark");
                m_allLandmarksEx.push_back(std::move(ex));
            }
        }
    }
}

void MapLoader::precomputeLandmarkHeights() {
    const auto &existingLms = m_mapData.landmarks();
    for (const LandmarkPoint &lm : existingLms) {
        if (lm.name.trimmed().isEmpty()) continue;
        LandmarkPointEx ex;
        ex.point = lm;
        m_allLandmarksEx.push_back(std::move(ex));
    }

    // Hero Jadavpur University campus labels (added if not already present nearby)
    auto addCampusLabel = [&](const QString &name, const QString &kind, double x, double y, float roofY) {
        for (const auto &cur : m_allLandmarksEx) {
            if (std::hypot(cur.point.pos.x() - x, cur.point.pos.y() - y) < 32.0) {
                return;
            }
        }
        LandmarkPointEx ex;
        ex.point.name = name;
        ex.point.kind = kind;
        ex.point.pos = QPointF(x, y);
        ex.roofY = roofY;
        m_allLandmarksEx.push_back(std::move(ex));
    };
    addCampusLabel("Aurobindo Bhavan", "university", 86.2, -11.1, 14.5f);
    addCampusLabel("Prayukti Bhavan (CSE / ETCE)", "university", 2.5, 34.6, 24.5f);
    addCampusLabel("Chemical Engineering Dept.", "university", 191.8, 10.1, 14.2f);
    addCampusLabel("JU Central Sports Ground", "pitch", 95.0, 104.0, 7.5f);

    const auto &buildings = m_mapData.buildings();
    const auto &grid = m_mapData.grid();

    for (LandmarkPointEx &ex : m_allLandmarksEx) {
        const float lx = static_cast<float>(ex.point.pos.x());
        const float ly = static_cast<float>(ex.point.pos.y());
        QRectF qr(lx - 26.0, ly - 26.0, 52.0, 52.0);
        int minCx, maxCx, minCy, maxCy;
        grid.getCellRange(qr, minCx, maxCx, minCy, maxCy);

        float bestH = -1.0f;
        float bestDistSq = 26.0f * 26.0f;
        bool foundContaining = false;

        for (int cy = minCy; cy <= maxCy; ++cy) {
            for (int cx = minCx; cx <= maxCx; ++cx) {
                for (int bi : grid.buildingCells[cy * grid.cols + cx]) {
                    if (bi < static_cast<int>(m_suppressedBuildings.size()) && m_suppressedBuildings[bi]) continue;
                    const Building &bld = buildings[bi];
                    if (bld.rings.isEmpty() || !bld.bounds.adjusted(-26, -26, 26, 26).contains(lx, ly)) continue;

                    const BuildingInfo &bInfo = m_buildingInfos[bi];
                    if (bld.rings[0].containsPoint(QPointF(lx, ly), Qt::OddEvenFill)) {
                        const float topExtra = (bInfo.hasStairHead || bInfo.hasWaterTank) ? 3.2f : 2.2f;
                        bestH = std::max(bestH, bInfo.height + topExtra);
                        foundContaining = true;
                    } else if (!foundContaining) {
                        const float dx = static_cast<float>(bInfo.centroid.x()) - lx;
                        const float dy = static_cast<float>(bInfo.centroid.y()) - ly;
                        const float dSq = dx * dx + dy * dy;
                        if (dSq < bestDistSq) {
                            bestDistSq = dSq;
                            bestH = bInfo.height + 2.4f;
                        }
                    }
                }
            }
        }

        if (bestH > 0.0f) {
            ex.roofY = bestH;
        } else if (ex.point.kind == "flyover_crossing") {
            ex.roofY = 11.5f;
        } else {
            ex.roofY = 10.5f;
        }
    }
}

void MapLoader::precomputeBuildings() {
    const auto &buildings = m_mapData.buildings();
    const auto &edges = m_mapData.edges();
    const auto &grid = m_mapData.grid();

    // Build major-road-only cell index for fast 40m proximity lookup
    std::vector<std::vector<int>> majorRoadCells(grid.cols * grid.rows);
    for (int i = 0; i < edges.size(); ++i) {
        const auto ht = edges[i].highwayType;
        if (ht == HighwayType::MotorwayTrunk || ht == HighwayType::Primary || ht == HighwayType::Secondary) {
            int minCx, maxCx, minCy, maxCy;
            grid.getCellRange(edges[i].bounds, minCx, maxCx, minCy, maxCy);
            for (int cy = minCy; cy <= maxCy; ++cy) {
                for (int cx = minCx; cx <= maxCx; ++cx) {
                    majorRoadCells[cy * grid.cols + cx].push_back(i);
                }
            }
        }
    }

    // Muted Kolkata wall palette: faded yellow, cream, light blue, pink, grey concrete
    static const QColor kWallPalette[5] = {
        QColor("#d9c888"), // faded yellow
        QColor("#e3dbc7"), // cream
        QColor("#a4bccf"), // light blue
        QColor("#cfa4a2"), // muted pink
        QColor("#b2b3ae")  // grey concrete
    };

    m_buildingInfos.resize(buildings.size());
    m_suppressedBuildings.assign(buildings.size(), false);
    constexpr double kProximityDistSq = 40.0 * 40.0;

    for (int i = 0; i < buildings.size(); ++i) {
        const Building &bld = buildings[i];
        BuildingInfo info;

        // Compute outer ring centroid and total footprint area (outer minus holes)
        double area = 0.0;
        QPointF centroid(0.0, 0.0);
        if (!bld.rings.isEmpty()) {
            const QPolygonF &outer = bld.rings[0];
            area = std::abs(ringSignedArea(outer));
            for (int r = 1; r < bld.rings.size(); ++r) {
                area -= std::abs(ringSignedArea(bld.rings[r]));
            }
            area = std::max(1.0, area);

            const int n = outer.size();
            if (n > 0) {
                double sx = 0.0, sy = 0.0;
                for (const QPointF &p : outer) {
                    sx += p.x();
                    sy += p.y();
                }
                centroid = QPointF(sx / n, sy / n);
            }
        } else {
            centroid = bld.bounds.center();
        }
        info.centroid = centroid;

        // Deterministic hash from building geometry & index
        uint64_t h = 14695981039346656037ULL;
        const int64_t qx = static_cast<int64_t>(std::llround(centroid.x() * 100.0));
        const int64_t qy = static_cast<int64_t>(std::llround(centroid.y() * 100.0));
        const int32_t rc = !bld.rings.isEmpty() ? bld.rings[0].size() : 0;
        const int32_t idx32 = i;
        hashAppend(h, qx);
        hashAppend(h, qy);
        hashAppend(h, rc);
        hashAppend(h, idx32);
        info.idHash = h;
        info.area = static_cast<float>(area);

        // Height & floor count selection (4.0 m ground floor, 3.2 m upper floors)
        if (bld.height > 0.0f) {
            info.height = std::max(3.6f, bld.height);
            info.floors = std::max(1, 1 + static_cast<int>(std::round(std::max(0.0f, info.height - 4.0f) / 3.2f)));
        } else if (bld.levels > 0.0f) {
            info.floors = std::max(1, static_cast<int>(std::round(bld.levels)));
            info.height = (info.floors == 1) ? 4.0f : (4.0f + static_cast<float>(info.floors - 1) * 3.2f);
        } else {
            bool nearMajorRoad = false;
            QRectF searchRect = bld.bounds.adjusted(-40.0, -40.0, 40.0, 40.0);
            int minCx, maxCx, minCy, maxCy;
            grid.getCellRange(searchRect, minCx, maxCx, minCy, maxCy);

            const double bx = centroid.x();
            const double by = centroid.y();
            for (int cy = minCy; cy <= maxCy && !nearMajorRoad; ++cy) {
                for (int cx = minCx; cx <= maxCx && !nearMajorRoad; ++cx) {
                    const auto &cellEdges = majorRoadCells[cy * grid.cols + cx];
                    for (int edgeIdx : cellEdges) {
                        const RoadEdge &re = edges[edgeIdx];
                        if (!re.bounds.intersects(searchRect)) continue;
                        const auto &pts = re.points;
                        for (int s = 0; s + 1 < pts.size(); ++s) {
                            if (pointToSegmentDistSq(bx, by, pts[s].x(), pts[s].y(),
                                                     pts[s + 1].x(), pts[s + 1].y()) <= kProximityDistSq) {
                                nearMajorRoad = true;
                                break;
                            }
                        }
                        if (nearMajorRoad) break;
                    }
                }
            }

            int floors = 3;
            const QString cbName = bld.name.toLower();
            if (CampusBuilder::isInsideCampus(centroid)) {
                if (cbName.contains("indoor stadium")) {
                    floors = 3;
                } else if (cbName.contains("auditorium") || cbName.contains("triguna sen")) {
                    floors = 3;
                } else if (cbName.contains("canteen")) {
                    floors = 1;
                } else if (area < 280.0) {
                    floors = 1 + static_cast<int>(h % 2);
                } else if (area > 1200.0) {
                    floors = 3 + static_cast<int>(h % 2);
                } else {
                    floors = 2 + static_cast<int>(h % 2);
                }
            } else if (nearMajorRoad) {
                floors = 4 + static_cast<int>(h % 4); // 4 to 7 floors
            } else if (area < 60.0) {
                floors = 2 + static_cast<int>(h % 2); // 2 to 3 floors
            } else if (area > 800.0) {
                floors = 3 + static_cast<int>(h % 3); // 3 to 5 floors
            } else {
                floors = 2 + static_cast<int>(h % 3); // 2 to 4 floors
            }
            info.floors = floors;
            info.height = (floors == 1) ? 4.0f : (4.0f + static_cast<float>(floors - 1) * 3.2f);
        }

        // Deterministic facade variant (0..15) by tag, footprint size, floor count, and ID hash
        const QString bType = bld.building.toLower();
        const QString bName = bld.name.toLower();
        const bool inJuCampus = CampusBuilder::isInsideCampus(centroid);
        const bool isInstitutional = inJuCampus ||
            (bType == "university" || bType == "school" || bType == "college" || bType == "hospital" ||
             bType == "clinic" || bType == "civic" || bType == "public" || bType == "government" ||
             bName.contains("university") || bName.contains("school") || bName.contains("college") ||
             bName.contains("hospital") || bName.contains("jadavpur") || bName.contains("institute"));
        const bool isCommercial =
            (bType == "commercial" || bType == "retail" || bType == "office" || bType == "shop" ||
             bType == "supermarket" || bType == "mall" || bType == "bank" || bType == "hotel" ||
             bType == "industrial" || bType == "warehouse");
        const bool isModernApt =
            (bType == "apartments") || (info.floors >= 5 && !isCommercial && !isInstitutional) ||
            (area > 360.0 && ((h >> 7) % 5 < 3) && !isCommercial && !isInstitutional);

        if (isInstitutional) {
            info.facadeVariant = 14 + static_cast<int>((h >> 8) % 2); // 14..15
        } else if (isCommercial) {
            info.facadeVariant = 12 + static_cast<int>((h >> 8) % 2); // 12..13
        } else if (isModernApt) {
            info.facadeVariant = 8 + static_cast<int>((h >> 8) % 4);  // 8..11
        } else {
            // Old Kolkata residential (0..7) weighted toward cream, grey, pale yellow, washed blue
            static const int kOldWeights[20] = {
                0, 0, 0, 0, // 0: faded cream plaster
                6, 6,       // 6: cream verandah
                4, 4, 4, 4, // 4: weathered grey concrete/plaster
                1, 1, 1,    // 1: pale yellow
                7,          // 7: pale ochre
                2, 2, 2,    // 2: washed Kolkata blue
                3, 3,       // 3: muted dusty rose-grey
                5           // 5: weathered brick + patched stucco
            };
            info.facadeVariant = kOldWeights[(h >> 8) % 20];
        }

        // Subtle chalky wall tint & light roof tint
        const float wt = 0.84f + 0.16f * (static_cast<float>((h >> 16) & 0xFF) / 255.0f);
        info.wallColor = QColor::fromRgbF(wt, wt * 0.995f, wt * 0.985f);

        // Roof material slot & subtle tint variation by ID hash (80% weathered concrete, 20% chalky terracotta)
        info.roofMatSlot = ((h >> 24) % 5 == 0) ? 7 : 6;
        const float rt = 0.88f + 0.12f * (static_cast<float>((h >> 32) & 0xFF) / 255.0f);
        info.roofTint = QColor::fromRgbF(rt, rt * 0.99f, rt * 0.98f);

        // Part A/B structural, window & rooftop variations
        info.windowOffset = static_cast<float>((h >> 40) & 0xFF) / 255.0f;
        info.windowPitch = 4.9f + 2.3f * (static_cast<float>((h >> 28) & 0xFF) / 255.0f);
        info.hasSetbackTopFloor = !inJuCampus && (info.floors > 5) && (((h >> 11) % 3) == 0);
        info.hasParapet = (area > 22.0);
        info.hasWaterTank = !inJuCampus && (area > 35.0) && (((h >> 14) % 3) == 0);
        info.hasStairHead = (area > 55.0) && (((h >> 17) % 2) == 0);
        info.hasClutter = !inJuCampus && (area > 40.0) && (((h >> 19) % 2) == 0);
        info.roofHeightOffset = 0.32f + 0.36f * (static_cast<float>((h >> 48) & 0xFF) / 255.0f);

        if (CampusBuilder::isHeroCampusBuilding(bld, info.centroid)) {
            m_suppressedBuildings[i] = true;
        }
        if (!m_suppressedBuildings[i] && m_landmarkAudit.isBuildingInRepairedCluster(i)) {
            m_suppressedBuildings[i] = true;
        }
        for (const auto &ez : m_exclusions) {
            const float dx = static_cast<float>(info.centroid.x()) - ez.x;
            const float dy = static_cast<float>(info.centroid.y()) - ez.y;
            if (dx * dx + dy * dy <= ez.radius * ez.radius) {
                m_suppressedBuildings[i] = true;
                break;
            }
        }
        if (!m_suppressedBuildings[i] && m_elevation.buildingIntersectsFlyover(bld, info.centroid)) {
            m_suppressedBuildings[i] = true;
        }
        // Clear railway 12 m track corridor & Jadavpur Station platform/forecourt site
        if (!m_suppressedBuildings[i]) {
            const float cx = static_cast<float>(info.centroid.x());
            const float cy = static_cast<float>(info.centroid.y());
            bool inRailClear = RailwaySystem::isPointInJadavpurSite(cx, cy);
            if (!inRailClear) {
                const auto &rails = m_mapData.railways();
                for (const Railway &rw : rails) {
                    if (rw.kind == QLatin1String("subway") || rw.kind == QLatin1String("tram")) continue;
                    if (!rw.bounds.adjusted(-14.0, -14.0, 14.0, 14.0).contains(cx, cy)) continue;
                    for (int k = 0; k + 1 < rw.points.size(); ++k) {
                        const float ax = static_cast<float>(rw.points[k].x()), ay = static_cast<float>(rw.points[k].y());
                        const float bx = static_cast<float>(rw.points[k + 1].x()), by = static_cast<float>(rw.points[k + 1].y());
                        const float dx = bx - ax, dy = by - ay;
                        const float l2 = dx * dx + dy * dy;
                        float t = (l2 > 1e-6f) ? std::clamp(((cx - ax) * dx + (cy - ay) * dy) / l2, 0.0f, 1.0f) : 0.0f;
                        const float px = ax + t * dx, py = ay + t * dy;
                        if ((cx - px) * (cx - px) + (cy - py) * (cy - py) <= 144.0f) {
                            inRailClear = true;
                            break;
                        }
                    }
                    if (inRailClear) break;
                }
            }
            if (inRailClear) {
                m_suppressedBuildings[i] = true;
                ++m_railRemovedBuildingsCount;
            }
        }

        m_buildingInfos[i] = info;
    }
}

void MapLoader::bucketFeaturesIntoTiles() {
    m_tiles.clear();

    auto ensureTile = [&](const TileKey &key) -> TileContent & {
        auto it = m_tiles.find(key);
        if (it == m_tiles.end()) {
            TileContent tc;
            tc.key = key;
            it = m_tiles.insert(key, std::move(tc));
        }
        return it.value();
    };

    // 1. Buildings (by centroid, skipping those replaced by manual landmarks)
    for (int i = 0; i < static_cast<int>(m_buildingInfos.size()); ++i) {
        if (i < static_cast<int>(m_suppressedBuildings.size()) && m_suppressedBuildings[i]) continue;
        const QPointF &c = m_buildingInfos[i].centroid;
        TileKey k = worldToTile(static_cast<float>(c.x()), static_cast<float>(c.y()));
        ensureTile(k).buildingIndices.push_back(i);
    }

    // 2. Road segments (by segment midpoint)
    const auto &edges = m_mapData.edges();
    for (int ei = 0; ei < edges.size(); ++ei) {
        const auto &pts = edges[ei].points;
        for (int si = 0; si + 1 < pts.size(); ++si) {
            const float mx = static_cast<float>(0.5 * (pts[si].x() + pts[si + 1].x()));
            const float my = static_cast<float>(0.5 * (pts[si].y() + pts[si + 1].y()));
            TileKey k = worldToTile(mx, my);
            ensureTile(k).roadSegments.emplace_back(ei, si);
        }
    }

    // 2b. Elevated flyover & approach ramp segments (from ElevationSystem profiles)
    const auto &profiles = m_elevation.profiles();
    for (int ei = 0; ei < static_cast<int>(profiles.size()); ++ei) {
        const auto &wp = profiles[ei];
        if (!m_elevation.isElevatedOrRampEdge(ei) || wp.skipMesh || wp.samples.size() < 2) continue;
        for (int k = 0; k + 1 < static_cast<int>(wp.samples.size()); ++k) {
            const float mx = 0.5f * (wp.samples[k].mapX + wp.samples[k + 1].mapX);
            const float my = 0.5f * (wp.samples[k].mapY + wp.samples[k + 1].mapY);
            TileKey tk = worldToTile(mx, my);
            ensureTile(tk).elevatedSegs.emplace_back(ei, k);
        }
    }

    // 3. Railway segments (by segment midpoint)
    const auto &rails = m_mapData.railways();
    for (int ri = 0; ri < rails.size(); ++ri) {
        const auto &pts = rails[ri].points;
        for (int si = 0; si + 1 < pts.size(); ++si) {
            const float mx = static_cast<float>(0.5 * (pts[si].x() + pts[si + 1].x()));
            const float my = static_cast<float>(0.5 * (pts[si].y() + pts[si + 1].y()));
            TileKey k = worldToTile(mx, my);
            ensureTile(k).railSegments.emplace_back(ri, si);
        }
    }

    // 4. Water lines (by segment midpoint)
    const auto &waterLines = m_mapData.waterLines();
    for (int wi = 0; wi < waterLines.size(); ++wi) {
        const auto &pts = waterLines[wi].points;
        for (int si = 0; si + 1 < pts.size(); ++si) {
            const float mx = static_cast<float>(0.5 * (pts[si].x() + pts[si + 1].x()));
            const float my = static_cast<float>(0.5 * (pts[si].y() + pts[si + 1].y()));
            TileKey k = worldToTile(mx, my);
            ensureTile(k).waterLineSegments.emplace_back(wi, si);
        }
    }

    // Helper for clipping oversized polygons (> 750 m) across tiles
    auto bucketLargePolygon = [&](const QVector<QPolygonF> &rings, bool isWater) {
        auto ecRings = toEarcutRings(rings);
        if (ecRings.empty()) return;

        // Flatten vertex coordinates for lookup
        std::vector<Vec2D> flatPts;
        for (const auto &r : ecRings) {
            for (const auto &p : r) {
                flatPts.push_back({static_cast<float>(p[0]), static_cast<float>(p[1])});
            }
        }
        std::vector<uint32_t> indices = mapbox::earcut<uint32_t>(ecRings);
        for (size_t i = 0; i + 2 < indices.size(); i += 3) {
            const Vec2D a = flatPts[indices[i]];
            const Vec2D b = flatPts[indices[i + 1]];
            const Vec2D c = flatPts[indices[i + 2]];

            const float minX = std::min({a[0], b[0], c[0]});
            const float maxX = std::max({a[0], b[0], c[0]});
            const float minY = std::min({a[1], b[1], c[1]});
            const float maxY = std::max({a[1], b[1], c[1]});

            // Clamp clipping range to map area [-6500, 6500] to avoid tiling huge river polygons outside area
            const int tx0 = std::max(-14, static_cast<int>(std::floor(minX / TILE_SIZE)));
            const int tx1 = std::min(14, static_cast<int>(std::floor(maxX / TILE_SIZE)));
            const int ty0 = std::max(-14, static_cast<int>(std::floor(minY / TILE_SIZE)));
            const int ty1 = std::min(14, static_cast<int>(std::floor(maxY / TILE_SIZE)));

            for (int ty = ty0; ty <= ty1; ++ty) {
                const float tileMinY = ty * TILE_SIZE;
                const float tileMaxY = (ty + 1) * TILE_SIZE;
                for (int tx = tx0; tx <= tx1; ++tx) {
                    const float tileMinX = tx * TILE_SIZE;
                    const float tileMaxX = (tx + 1) * TILE_SIZE;

                    auto clipped = clipTriangleToRect(a, b, c, tileMinX, tileMaxX, tileMinY, tileMaxY);
                    if (clipped.size() < 3) continue;

                    TileContent &tc = ensureTile({tx, ty});
                    auto &dst = isWater ? tc.clippedWaterTris : tc.clippedParkTris;
                    for (size_t v = 1; v + 1 < clipped.size(); ++v) {
                        dst.push_back({
                            clipped[0][0], clipped[0][1],
                            clipped[v][0], clipped[v][1],
                            clipped[v + 1][0], clipped[v + 1][1]
                        });
                    }
                }
            }
        }
    };

    // 5. Water polygons
    const auto &waterPolys = m_mapData.waterPolys();
    for (int i = 0; i < waterPolys.size(); ++i) {
        const QRectF &b = waterPolys[i].bounds;
        if (b.width() > 750.0 || b.height() > 750.0) {
            bucketLargePolygon(waterPolys[i].rings, true);
        } else {
            QPointF c = b.center();
            TileKey k = worldToTile(static_cast<float>(c.x()), static_cast<float>(c.y()));
            ensureTile(k).waterPolyIndices.push_back(i);
        }
    }

    // 6. Parks
    const auto &parks = m_mapData.parks();
    for (int i = 0; i < parks.size(); ++i) {
        const QRectF &b = parks[i].bounds;
        if (b.width() > 750.0 || b.height() > 750.0) {
            bucketLargePolygon(parks[i].rings, false);
        } else {
            QPointF c = b.center();
            TileKey k = worldToTile(static_cast<float>(c.x()), static_cast<float>(c.y()));
            ensureTile(k).parkIndices.push_back(i);
        }
    }

    // 7. Trees (only at natural=tree points)
    const auto &trees = m_mapData.trees();
    for (int i = 0; i < trees.size(); ++i) {
        const QPointF &p = trees[i].pos;
        TileKey k = worldToTile(static_cast<float>(p.x()), static_cast<float>(p.y()));
        ensureTile(k).treeIndices.push_back(i);
    }

    // 8. Traffic signals (for zebra crossings)
    const auto &sigPoints = m_mapData.trafficSignals();
    for (int i = 0; i < sigPoints.size(); ++i) {
        const QPointF &p = sigPoints[i].pos;
        TileKey k = worldToTile(static_cast<float>(p.x()), static_cast<float>(p.y()));
        ensureTile(k).signalIndices.push_back(i);
    }
}

const TileContent *MapLoader::tileContent(const TileKey &key) const {
    auto it = m_tiles.constFind(key);
    if (it == m_tiles.constEnd()) return nullptr;
    return &it.value();
}

std::vector<TileKey> MapLoader::allTileKeys() const {
    std::vector<TileKey> keys;
    keys.reserve(m_tiles.size());
    for (auto it = m_tiles.constBegin(); it != m_tiles.constEnd(); ++it) {
        keys.push_back(it.key());
    }
    return keys;
}

QVariantList MapLoader::nearbyLandmarks(float camWorldX, float camWorldY, float camWorldZ,
                                          float yawDeg, float pitchDeg,
                                          float viewWidth, float viewHeight,
                                          float maxDistanceMeters) const {
    QVariantList result;
    const float maxDistSq = maxDistanceMeters * maxDistanceMeters;
    const float vw = std::max(320.0f, viewWidth);
    const float vh = std::max(240.0f, viewHeight);

    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    const float ry = yawDeg * kDegToRad;
    const float rp = pitchDeg * kDegToRad;
    const float fx = -std::sin(ry) * std::cos(rp);
    const float fy = std::sin(rp);
    const float fz = -std::cos(ry) * std::cos(rp);

    const float rx = std::cos(ry);
    const float rzz = -std::sin(ry);

    // Up = cross(R, F)
    const float ux = -rzz * fy;
    const float uy = rzz * fx - rx * fz;
    const float uz = rx * fy;

    const float tanHalfV = std::tan(65.0f * 0.5f * kDegToRad);
    const float tanHalfH = tanHalfV * (vw / vh);

    struct Cand {
        int idx;
        float dist3d;
        float distHz;
        float sx;
        float sy;
        float halfW;
        float halfH;
    };
    std::vector<Cand> cands;
    cands.reserve(32);

    for (int i = 0; i < static_cast<int>(m_allLandmarksEx.size()); ++i) {
        const LandmarkPointEx &ex = m_allLandmarksEx[i];
        const float wx = static_cast<float>(ex.point.pos.x());
        const float wy = ex.roofY;
        const float wz = static_cast<float>(-ex.point.pos.y());

        const float vx = wx - camWorldX;
        const float vy = wy - camWorldY;
        const float vz = wz - camWorldZ;
        const float hzSq = vx * vx + vz * vz;
        if (hzSq < 12.0f * 12.0f || hzSq > maxDistSq) continue;

        const float depth = vx * fx + vy * fy + vz * fz;
        if (depth <= 2.0f) continue;

        const float pxCam = vx * rx + vz * rzz;
        const float pyCam = vx * ux + vy * uy + vz * uz;
        const float ndcX = pxCam / (depth * tanHalfH);
        const float ndcY = pyCam / (depth * tanHalfV);
        if (ndcX < -1.12f || ndcX > 1.12f || ndcY < -1.12f || ndcY > 1.12f) continue;

        const float sx = (ndcX * 0.5f + 0.5f) * vw;
        const float sy = (0.5f - ndcY * 0.5f) * vh;

        const float distHz = std::sqrt(hzSq);
        const float dist3d = std::sqrt(hzSq + vy * vy);
        const float labelScale = std::clamp(distHz * 0.00030f, 0.024f, 0.052f);
        const float pxPerWorld = vh / (2.0f * depth * tanHalfV);
        const float estItemW = static_cast<float>(ex.point.name.length()) * 10.5f + 22.0f;
        const float estItemH = 30.0f;

        Cand c;
        c.idx = i;
        c.dist3d = dist3d;
        c.distHz = distHz;
        c.sx = sx;
        c.sy = sy;
        c.halfW = std::max(38.0f, 0.5f * estItemW * labelScale * pxPerWorld) + 8.0f;
        c.halfH = std::max(13.0f, 0.5f * estItemH * labelScale * pxPerWorld) + 6.0f;
        cands.push_back(c);
    }

    // Nearest first: hide any farther label whose screen bounding box overlaps a closer one
    std::sort(cands.begin(), cands.end(), [](const Cand &a, const Cand &b) {
        return a.dist3d < b.dist3d;
    });

    std::vector<Cand> kept;
    kept.reserve(cands.size());
    for (const Cand &c : cands) {
        bool overlaps = false;
        for (const Cand &k : kept) {
            if (std::abs(c.sx - k.sx) < (c.halfW + k.halfW) &&
                std::abs(c.sy - k.sy) < (c.halfH + k.halfH)) {
                overlaps = true;
                break;
            }
        }
        if (!overlaps) {
            kept.push_back(c);
            const LandmarkPointEx &ex = m_allLandmarksEx[c.idx];
            QVariantMap item;
            item["name"] = ex.point.name;
            item["kind"] = ex.point.kind;
            item["x"] = static_cast<double>(ex.point.pos.x());
            item["y"] = static_cast<double>(ex.roofY);
            item["z"] = static_cast<double>(-ex.point.pos.y());
            item["dist"] = static_cast<double>(c.distHz);
            result.push_back(item);
        }
    }
    return result;
}

