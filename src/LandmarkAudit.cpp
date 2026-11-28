#include "LandmarkAudit.h"
#include "CampusBuilder.h"
#include "TileBuilder.h"
#include "earcut.hpp"

#include <QColor>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QImage>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QUrl>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#ifndef KOLKATA_DATA_DIR
#define KOLKATA_DATA_DIR ""
#endif

#ifndef KOLKATA_CACHE_DIR
#define KOLKATA_CACHE_DIR "cache"
#endif

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kRadToDeg = 180.0f / kPi;

struct LinCol {
    float r, g, b, a;
};

float srgbToLin(float c) {
    return (c <= 0.04045f) ? (c / 12.92f) : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

LinCol hexLin(const char *hex, float alpha = 1.0f, float mul = 1.0f) {
    const QColor c(hex);
    return {
        srgbToLin(static_cast<float>(c.redF())) * mul,
        srgbToLin(static_cast<float>(c.greenF())) * mul,
        srgbToLin(static_cast<float>(c.blueF())) * mul,
        alpha
    };
}

double ringSignedArea(const QPolygonF &ring) {
    const int n = ring.size();
    if (n < 3) return 0.0;
    double a = 0.0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        a += (ring[j].x() * ring[i].y()) - (ring[i].x() * ring[j].y());
    }
    return 0.5 * a;
}

double buildingAreaAndCentroid(const Building &bld, QPointF &outCentroid) {
    if (bld.rings.isEmpty() || bld.rings.front().size() < 3) {
        outCentroid = bld.bounds.center();
        return 0.0;
    }
    const QPolygonF &outer = bld.rings.front();
    double area = std::abs(ringSignedArea(outer));
    for (int r = 1; r < bld.rings.size(); ++r) {
        area -= std::abs(ringSignedArea(bld.rings[r]));
    }
    double cx = 0.0, cy = 0.0;
    const int n = outer.size();
    double sum2 = 0.0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        const double cross = outer[j].x() * outer[i].y() - outer[i].x() * outer[j].y();
        sum2 += cross;
        cx += (outer[j].x() + outer[i].x()) * cross;
        cy += (outer[j].y() + outer[i].y()) * cross;
    }
    if (std::abs(sum2) > 1e-4) {
        outCentroid = QPointF(cx / (3.0 * sum2), cy / (3.0 * sum2));
    } else {
        outCentroid = bld.bounds.center();
    }
    return std::max(0.0, area);
}

std::vector<std::array<double, 2>> cleanCCWRing(const QPolygonF &ring) {
    std::vector<std::array<double, 2>> pts;
    pts.reserve(ring.size());
    for (const QPointF &p : ring) {
        if (!pts.empty() && std::hypot(pts.back()[0] - p.x(), pts.back()[1] - p.y()) < 0.05) {
            continue;
        }
        pts.push_back({p.x(), p.y()});
    }
    if (pts.size() > 1 && std::hypot(pts.front()[0] - pts.back()[0], pts.front()[1] - pts.back()[1]) < 0.05) {
        pts.pop_back();
    }
    double a2 = 0.0;
    for (size_t i = 0, j = pts.size() - 1; i < pts.size(); j = i++) {
        a2 += (pts[j][0] * pts[i][1]) - (pts[i][0] * pts[j][1]);
    }
    if (a2 < 0.0) {
        std::reverse(pts.begin(), pts.end());
    }
    return pts;
}

float pointToSegDist2D(float px, float py, float ax, float ay, float bx, float by,
                       QPointF *outProj = nullptr) {
    const float dx = bx - ax;
    const float dy = by - ay;
    const float lenSq = dx * dx + dy * dy;
    if (lenSq <= 1e-8f) {
        if (outProj) *outProj = QPointF(ax, ay);
        return std::hypot(px - ax, py - ay);
    }
    const float t = std::clamp(((px - ax) * dx + (py - ay) * dy) / lenSq, 0.0f, 1.0f);
    const float qx = ax + t * dx;
    const float qy = ay + t * dy;
    if (outProj) *outProj = QPointF(qx, qy);
    return std::hypot(px - qx, py - qy);
}

bool isGroundDrivableRoad(const RoadEdge &edge, int edgeIdx, const ElevationSystem &elev) {
    if (edge.tunnel || edge.bridge || edge.points.size() < 2) return false;
    if (elev.isElevatedOrRampEdge(edgeIdx) && elev.edgeHeightAt(edgeIdx, 0.5f * edge.length) > 0.8f) {
        return false;
    }
    const QString &hw = edge.highway;
    return (hw == QLatin1String("motorway") || hw == QLatin1String("trunk") ||
            hw == QLatin1String("primary") || hw == QLatin1String("secondary") ||
            hw == QLatin1String("tertiary") || hw == QLatin1String("unclassified") ||
            hw == QLatin1String("residential") || hw == QLatin1String("living_street") ||
            hw == QLatin1String("service") || hw.endsWith(QLatin1String("_link")));
}

struct RoadQueryHit {
    int edgeIndex = -1;
    QString roadName;
    float distanceM = 1e6f;
    QPointF roadPoint;
};

RoadQueryHit findNearestGroundRoad(const MapData &mapData, const ElevationSystem &elev,
                                   const QPointF &targetPt, const std::vector<QPointF> *polyPts = nullptr) {
    RoadQueryHit best;
    const auto &edges = mapData.edges();
    const auto &grid = mapData.grid();

    auto testEdgesInRect = [&](const QRectF &qRect) {
        int minCx = 0, maxCx = 0, minCy = 0, maxCy = 0;
        grid.getCellRange(qRect, minCx, maxCx, minCy, maxCy);
        for (int cy = minCy; cy <= maxCy; ++cy) {
            for (int cx = minCx; cx <= maxCx; ++cx) {
                for (int ei : grid.roadCells[cy * grid.cols + cx]) {
                    const RoadEdge &re = edges[ei];
                    if (!isGroundDrivableRoad(re, ei, elev) || !re.bounds.intersects(qRect)) continue;
                    for (int s = 0; s + 1 < re.points.size(); ++s) {
                        const float ax = static_cast<float>(re.points[s].x());
                        const float ay = static_cast<float>(re.points[s].y());
                        const float bx = static_cast<float>(re.points[s + 1].x());
                        const float by = static_cast<float>(re.points[s + 1].y());
                        auto checkSample = [&](const QPointF &pt) {
                            QPointF proj;
                            const float d = pointToSegDist2D(static_cast<float>(pt.x()), static_cast<float>(pt.y()),
                                                             ax, ay, bx, by, &proj);
                            if (d < best.distanceM) {
                                best.distanceM = d;
                                best.edgeIndex = ei;
                                best.roadName = re.name.isEmpty() ? re.highway : re.name;
                                best.roadPoint = proj;
                            }
                        };
                        checkSample(targetPt);
                        if (polyPts) {
                            for (const QPointF &vp : *polyPts) {
                                checkSample(vp);
                            }
                        }
                    }
                }
            }
        }
    };

    testEdgesInRect(QRectF(targetPt.x() - 260.0, targetPt.y() - 260.0, 520.0, 520.0));
    if (best.edgeIndex < 0) {
        testEdgesInRect(QRectF(targetPt.x() - 800.0, targetPt.y() - 800.0, 1600.0, 1600.0));
    }
    return best;
}

bool isInsideBuildingFootprint(const MapData &mapData, const QPointF &pt) {
    const auto &grid = mapData.grid();
    const auto &buildings = mapData.buildings();
    const QRectF r(pt.x() - 2.0, pt.y() - 2.0, 4.0, 4.0);
    int minCx = 0, maxCx = 0, minCy = 0, maxCy = 0;
    grid.getCellRange(r, minCx, maxCx, minCy, maxCy);
    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            for (int bi : grid.buildingCells[cy * grid.cols + cx]) {
                const Building &b = buildings[bi];
                if (!b.bounds.contains(pt) || b.rings.isEmpty()) continue;
                if (b.rings.front().containsPoint(pt, Qt::OddEvenFill)) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool isOnCampusPavedRoad(const QPointF &pt) {
    if (!CampusBuilder::isInsideCampus(pt)) return false;
    // Gate 1 driveway toward EE/HT Lab & Gate 3 Campus Avenue
    const bool gate1Drive = (pt.x() >= -48.0 && pt.x() <= 26.0 && pt.y() >= -118.0 && pt.y() <= -72.0);
    const bool gate3Ave = (pt.x() >= -130.0 && pt.x() <= -56.0 && pt.y() >= 169.0 && pt.y() <= 181.0);
    return gate1Drive || gate3Ave;
}

float radiusForRoadEdge(const MapData &mapData, int edgeIdx, const QPointF &pt) {
    if (CampusBuilder::isInsideCampus(pt)) return 10.0f;
    if (edgeIdx < 0 || edgeIdx >= mapData.edges().size()) return 10.0f;
    const RoadEdge &re = mapData.edges()[edgeIdx];
    const float w = ElevationSystem::roadWidthForEdge(re);
    if (w < 8.5f || re.highwayType == HighwayType::Residential ||
        re.highway == QLatin1String("unclassified") ||
        re.highway == QLatin1String("living_street") ||
        re.highway == QLatin1String("service")) {
        return 10.0f;
    }
    return 15.0f;
}

bool checkFootprintOverlapsRoad(const MapData &mapData, const ElevationSystem &elev, const QPolygonF &ring) {
    if (ring.size() < 3) return false;
    const QRectF b = ring.boundingRect().adjusted(-12.0, -12.0, 12.0, 12.0);
    const auto &grid = mapData.grid();
    const auto &edges = mapData.edges();
    int minCx = 0, maxCx = 0, minCy = 0, maxCy = 0;
    grid.getCellRange(b, minCx, maxCx, minCy, maxCy);

    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            for (int ei : grid.roadCells[cy * grid.cols + cx]) {
                const RoadEdge &re = edges[ei];
                if (!isGroundDrivableRoad(re, ei, elev) || !re.bounds.intersects(b)) continue;
                const float rhw = 0.5f * ElevationSystem::roadWidthForEdge(re) - 0.6f;
                if (rhw <= 0.5f) continue;
                for (int s = 0; s + 1 < re.points.size(); ++s) {
                    const float ax = static_cast<float>(re.points[s].x());
                    const float ay = static_cast<float>(re.points[s].y());
                    const float bx = static_cast<float>(re.points[s + 1].x());
                    const float by = static_cast<float>(re.points[s + 1].y());
                    for (const QPointF &vp : ring) {
                        if (pointToSegDist2D(static_cast<float>(vp.x()), static_cast<float>(vp.y()),
                                             ax, ay, bx, by) < rhw) {
                            return true;
                        }
                    }
                }
            }
        }
    }
    return false;
}

class AuditMeshHelper {
public:
    MeshData &mesh;
    explicit AuditMeshHelper(MeshData &m) : mesh(m) {}

    void addQuad(const VertexPNColor &v0, const VertexPNColor &v1,
                 const VertexPNColor &v2, const VertexPNColor &v3) {
        const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
        mesh.addVertex(v0);
        mesh.addVertex(v1);
        mesh.addVertex(v2);
        mesh.addVertex(v3);

        const float ax = v1.x - v0.x, ay = v1.y - v0.y, az = v1.z - v0.z;
        const float bx = v2.x - v0.x, by = v2.y - v0.y, bz = v2.z - v0.z;
        const float cx = ay * bz - az * by;
        const float cy = az * bx - ax * bz;
        const float cz = ax * by - ay * bx;
        if (cx * v0.nx + cy * v0.ny + cz * v0.nz >= 0.0f) {
            mesh.addTriangle(base + 0, base + 1, base + 2);
            mesh.addTriangle(base + 0, base + 2, base + 3);
        } else {
            mesh.addTriangle(base + 0, base + 2, base + 1);
            mesh.addTriangle(base + 0, base + 3, base + 2);
        }
    }

    void addWallQuadMap(float ax, float ay, float bx, float by,
                        float y0, float y1, float nx, float nz, const LinCol &col) {
        addQuad(
            {ax, y0, -ay, nx, 0.0f, nz, 0.0f, 0.0f, col.r, col.g, col.b, col.a},
            {bx, y0, -by, nx, 0.0f, nz, 1.0f, 0.0f, col.r, col.g, col.b, col.a},
            {bx, y1, -by, nx, 0.0f, nz, 1.0f, 1.0f, col.r, col.g, col.b, col.a},
            {ax, y1, -ay, nx, 0.0f, nz, 0.0f, 1.0f, col.r, col.g, col.b, col.a});
    }

    void addBoxMap(float mx, float y0, float my, float w, float h, float d,
                   const LinCol &col, float yawDeg = 0.0f) {
        const float rad = yawDeg * kPi / 180.0f;
        const float c = std::cos(rad), s = std::sin(rad);
        const float hx = w * 0.5f, hz = d * 0.5f, y1 = y0 + h;
        const float wx = mx, wz = -my;
        auto pt = [&](float lx, float ly, float lz, float &ox, float &oy, float &oz) {
            ox = wx + lx * c + lz * s;
            oy = ly;
            oz = wz - lx * s + lz * c;
        };
        auto nrm = [&](float lx, float ly, float lz, float &nx, float &ny, float &nz) {
            nx = lx * c + lz * s;
            ny = ly;
            nz = -lx * s + lz * c;
        };
        auto face = [&](float x0, float yA, float z0, float x1, float yB, float z1,
                        float x2, float yC, float z2, float x3, float yD, float z3,
                        float fnx, float fny, float fnz, float shade) {
            float p0x, p0y, p0z, p1x, p1y, p1z, p2x, p2y, p2z, p3x, p3y, p3z, nx, ny, nz;
            pt(x0, yA, z0, p0x, p0y, p0z);
            pt(x1, yB, z1, p1x, p1y, p1z);
            pt(x2, yC, z2, p2x, p2y, p2z);
            pt(x3, yD, z3, p3x, p3y, p3z);
            nrm(fnx, fny, fnz, nx, ny, nz);
            const float r = col.r * shade, g = col.g * shade, b = col.b * shade;
            addQuad({p0x, p0y, p0z, nx, ny, nz, 0, 0, r, g, b, col.a},
                    {p1x, p1y, p1z, nx, ny, nz, 1, 0, r, g, b, col.a},
                    {p2x, p2y, p2z, nx, ny, nz, 1, 1, r, g, b, col.a},
                    {p3x, p3y, p3z, nx, ny, nz, 0, 1, r, g, b, col.a});
        };
        face(-hx, y1,  hz,  hx, y1,  hz,  hx, y1, -hz, -hx, y1, -hz,  0,  1,  0, 1.00f);
        face(-hx, y0,  hz,  hx, y0,  hz,  hx, y1,  hz, -hx, y1,  hz,  0,  0,  1, 0.96f);
        face( hx, y0, -hz, -hx, y0, -hz, -hx, y1, -hz,  hx, y1, -hz,  0,  0, -1, 0.90f);
        face( hx, y0,  hz,  hx, y0, -hz,  hx, y1, -hz,  hx, y1,  hz,  1,  0,  0, 0.93f);
        face(-hx, y0, -hz, -hx, y0,  hz, -hx, y1,  hz, -hx, y1, -hz, -1,  0,  0, 0.93f);
    }

    void addPolygonRoof(const std::vector<std::array<double, 2>> &ccw, float yElev, const LinCol &col) {
        if (ccw.size() < 3) return;
        std::vector<std::vector<std::array<double, 2>>> poly{ccw};
        const std::vector<uint32_t> triIdx = mapbox::earcut<uint32_t>(poly);
        const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
        for (const auto &pt : ccw) {
            const float x = static_cast<float>(pt[0]);
            const float z = -static_cast<float>(pt[1]);
            mesh.addVertex({x, yElev, z, 0.0f, 1.0f, 0.0f, x * 0.1f, z * 0.1f, col.r, col.g, col.b, 1.0f});
        }
        for (size_t i = 0; i + 2 < triIdx.size(); i += 3) {
            uint32_t i0 = triIdx[i], i1 = triIdx[i + 1], i2 = triIdx[i + 2];
            const auto &p0 = ccw[i0], &p1 = ccw[i1], &p2 = ccw[i2];
            const double crossY = (p1[0] - p0[0]) * (-(p2[1] - p0[1])) - (-(p1[1] - p0[1])) * (p2[0] - p0[0]);
            if (crossY > 0.0) std::swap(i1, i2);
            mesh.addTriangle(base + i0, base + i1, base + i2);
        }
    }

    // Textured 3D signboard facing outward direction (outMapX, outMapY)
    void addSignBoard(float mapX, float mapY, float centerY, float w, float h,
                      float outMapX, float outMapY, int rowIdx, int numRows,
                      const LinCol &frameCol) {
        const float len = std::max(1e-4f, std::hypot(outMapX, outMapY));
        const float ox = outMapX / len;
        const float oy = outMapY / len;
        // Tangent along board width (right-hand horizontal in map coords)
        const float tx = -oy;
        const float ty = ox;
        const float yawDeg = std::atan2(ox, -oy) * kRadToDeg;

        // Backing board box slightly recessed behind face
        addBoxMap(mapX - ox * 0.08f, centerY - h * 0.5f, mapY - oy * 0.08f,
                  w + 0.24f, h + 0.18f, 0.14f, frameCol, yawDeg);

        // Textured front quad
        const float hw = w * 0.5f;
        const float hh = h * 0.5f;
        const float vTop = static_cast<float>(rowIdx) / static_cast<float>(numRows) + 0.002f;
        const float vBot = static_cast<float>(rowIdx + 1) / static_cast<float>(numRows) - 0.002f;
        const float fx0 = mapX - tx * hw, fy0 = mapY - ty * hw;
        const float fx1 = mapX + tx * hw, fy1 = mapY + ty * hw;
        const float nx = ox, nz = -oy;
        addQuad(
            {fx0, centerY - hh, -fy0, nx, 0.0f, nz, 0.01f, vBot, 1.0f, 1.0f, 1.0f, 1.0f},
            {fx1, centerY - hh, -fy1, nx, 0.0f, nz, 0.99f, vBot, 1.0f, 1.0f, 1.0f, 1.0f},
            {fx1, centerY + hh, -fy1, nx, 0.0f, nz, 0.99f, vTop, 1.0f, 1.0f, 1.0f, 1.0f},
            {fx0, centerY + hh, -fy0, nx, 0.0f, nz, 0.01f, vTop, 1.0f, 1.0f, 1.0f, 1.0f});
    }

    void addRedCrossEmblem(float mapX, float mapY, float centerY, float size,
                           float outMapX, float outMapY) {
        const float yawDeg = std::atan2(outMapX, -outMapY) * kRadToDeg;
        const LinCol redCross = hexLin("#d62020");
        const LinCol backWhite = hexLin("#f7f6f2");
        addBoxMap(mapX, centerY - size * 0.55f, mapY, size * 1.15f, size * 1.15f, 0.14f, backWhite, yawDeg);
        addBoxMap(mapX + outMapX * 0.09f, centerY - size * 0.42f, mapY + outMapY * 0.09f,
                  size * 0.28f, size * 0.84f, 0.08f, redCross, yawDeg);
        addBoxMap(mapX + outMapX * 0.09f, centerY - size * 0.14f, mapY + outMapY * 0.09f,
                  size * 0.84f, size * 0.28f, 0.08f, redCross, yawDeg);
    }

    void addDrivewayRibbon(const QPointF &a, const QPointF &b, float halfW) {
        const float dx = static_cast<float>(b.x() - a.x());
        const float dy = static_cast<float>(b.y() - a.y());
        const float len = std::hypot(dx, dy);
        if (len < 0.5f) return;
        const float ux = dx / len, uy = dy / len;
        const float px = -uy * halfW, py = ux * halfW;
        const LinCol asphalt = hexLin("#3b3e42");
        const LinCol kerb = hexLin("#c4beb2");
        addQuad(
            {static_cast<float>(a.x()) - px, 0.032f, -(static_cast<float>(a.y()) - py), 0, 1, 0, 0, 0, asphalt.r, asphalt.g, asphalt.b, 1},
            {static_cast<float>(a.x()) + px, 0.032f, -(static_cast<float>(a.y()) + py), 0, 1, 0, 1, 0, asphalt.r, asphalt.g, asphalt.b, 1},
            {static_cast<float>(b.x()) + px, 0.032f, -(static_cast<float>(b.y()) + py), 0, 1, 0, 1, 1, asphalt.r, asphalt.g, asphalt.b, 1},
            {static_cast<float>(b.x()) - px, 0.032f, -(static_cast<float>(b.y()) - py), 0, 1, 0, 0, 1, asphalt.r, asphalt.g, asphalt.b, 1});
        // Curb edging
        const float yawDeg = std::atan2(dy, dx) * kRadToDeg;
        const float midX = 0.5f * static_cast<float>(a.x() + b.x());
        const float midY = 0.5f * static_cast<float>(a.y() + b.y());
        for (float side : {-1.0f, 1.0f}) {
            addBoxMap(midX - uy * side * (halfW + 0.16f), 0.0f, midY + ux * side * (halfW + 0.16f),
                      len, 0.14f, 0.30f, kerb, yawDeg);
        }
    }
};

constexpr int kSignRows = 12;

} // namespace

LandmarkAudit::LandmarkAudit(QObject *parent)
    : QObject(parent) {}

LandmarkAudit::~LandmarkAudit() {
    delete m_buildingsGeo;
    delete m_signageGeo;
    delete m_beaconsGeo;
    delete m_debugGeo;
}

void LandmarkAudit::loadManualFiles() {
    m_manualOverrides.clear();

    auto resolveDataPath = [](const char *filename) -> QString {
        const QString configured = QString::fromUtf8(KOLKATA_DATA_DIR);
        if (!configured.isEmpty()) {
            const QString p = QDir(configured).filePath(filename);
            if (QFileInfo::exists(p)) return p;
        }
        const QString local = QDir::current().filePath(QStringLiteral("data/%1").arg(filename));
        if (QFileInfo::exists(local)) return local;
        return {};
    };

    // Load data/landmark_manual.json (user overrides)
    const QString lmPath = resolveDataPath("landmark_manual.json");
    if (!lmPath.isEmpty()) {
        QFile f(lmPath);
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
            const QJsonArray arr = doc.object().value("entries").toArray();
            for (const QJsonValue &v : arr) {
                const QJsonObject o = v.toObject();
                ManualOverride mo;
                mo.name = o.value("name").toString().trimmed();
                if (!o.value("east_m").isNull() && o.value("east_m").isDouble()) {
                    mo.hasEast = true;
                    mo.eastM = static_cast<float>(o.value("east_m").toDouble());
                }
                if (!o.value("north_m").isNull() && o.value("north_m").isDouble()) {
                    mo.hasNorth = true;
                    mo.northM = static_cast<float>(o.value("north_m").toDouble());
                }
                mo.style = o.value("style").toString().trimmed();
                mo.floors = o.value("floors").toInt(0);
                if (!o.value("pickup_east_m").isNull() && o.value("pickup_east_m").isDouble()) {
                    mo.hasPickupEast = true;
                    mo.pickupEastM = static_cast<float>(o.value("pickup_east_m").toDouble());
                }
                if (!o.value("pickup_north_m").isNull() && o.value("pickup_north_m").isDouble()) {
                    mo.hasPickupNorth = true;
                    mo.pickupNorthM = static_cast<float>(o.value("pickup_north_m").toDouble());
                }
                mo.notes = o.value("notes").toString().trimmed();
                if (!mo.name.isEmpty()) m_manualOverrides.push_back(mo);
            }
        }
    }

    // Load optional data/campus_manual.json if user adds it later
    const QString campusPath = resolveDataPath("campus_manual.json");
    if (!campusPath.isEmpty()) {
        QFile cf(campusPath);
        if (cf.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(cf.readAll());
            const QJsonArray arr = doc.object().value("entries").toArray();
            for (const QJsonValue &v : arr) {
                const QJsonObject o = v.toObject();
                ManualOverride mo;
                mo.name = o.value("name").toString().trimmed();
                if (!o.value("east_m").isNull() && o.value("east_m").isDouble()) {
                    mo.hasEast = true;
                    mo.eastM = static_cast<float>(o.value("east_m").toDouble());
                }
                if (!o.value("north_m").isNull() && o.value("north_m").isDouble()) {
                    mo.hasNorth = true;
                    mo.northM = static_cast<float>(o.value("north_m").toDouble());
                }
                mo.style = o.value("style").toString().trimmed();
                mo.floors = o.value("floors").toInt(0);
                if (!mo.name.isEmpty()) m_manualOverrides.push_back(mo);
            }
        }
    }
}

void LandmarkAudit::auditAndRepair(const MapData &mapData, const ElevationSystem &elevation) {
    m_mapDataRef = &mapData;
    loadManualFiles();
    m_locations.clear();
    const auto &landmarks = mapData.landmarks();
    const auto &buildings = mapData.buildings();
    m_clusterBuildingMask.assign(buildings.size(), false);

    // Precompute building centroids & areas once for audit & clustering
    std::vector<QPointF> bCentroids(buildings.size());
    std::vector<double> bAreas(buildings.size(), 0.0);
    for (int i = 0; i < buildings.size(); ++i) {
        bAreas[i] = buildingAreaAndCentroid(buildings[i], bCentroids[i]);
    }

    // =========================================================================
    // PART 1: KPC SPECIAL CASE (executed & logged first)
    // =========================================================================
    int kpcLmIdx = -1;
    for (int i = 0; i < landmarks.size(); ++i) {
        const QString nm = landmarks[i].name.toLower();
        if (nm.contains(QStringLiteral("kpc")) && nm.contains(QStringLiteral("medical"))) {
            kpcLmIdx = i;
            break;
        }
    }
    qInfo() << "=========================================================================================";
    qInfo() << "                        LANDMARK AUDIT: KPC SPECIAL CASE REPORT                          ";
    qInfo() << "=========================================================================================";
    std::vector<int> kpcCluster;
    if (kpcLmIdx >= 0) {
        const LandmarkPoint &kpcPt = landmarks[kpcLmIdx];
        qInfo().nospace() << "[KPC Step 1] Label found: \"" << kpcPt.name << "\" | Type=Point ("
                          << kpcPt.kind << ") | Coords=(E=" << QString::number(kpcPt.pos.x(), 'f', 1)
                          << "m, N=" << QString::number(kpcPt.pos.y(), 'f', 1) << "m)";

        struct CandBld {
            int idx;
            double dist;
            double area;
            bool taggedHospitalCollege;
        };
        std::vector<CandBld> within250;
        for (int i = 0; i < buildings.size(); ++i) {
            const double d = std::hypot(bCentroids[i].x() - kpcPt.pos.x(), bCentroids[i].y() - kpcPt.pos.y());
            if (d <= 250.0) {
                const QString bt = buildings[i].building.toLower();
                const QString bn = buildings[i].name.toLower();
                const bool tagged = (bt == QLatin1String("hospital") || bt == QLatin1String("college") ||
                                     bn.contains(QStringLiteral("hospital")) || bn.contains(QStringLiteral("college")) ||
                                     bn.contains(QStringLiteral("kpc")));
                within250.push_back({i, d, bAreas[i], tagged});
            }
        }
        // Prefer tagged hospital/college, else institutional campus cluster >= 450 m2 within 140 m
        bool anyTagged = false;
        for (const auto &c : within250) {
            if (c.taggedHospitalCollege) { anyTagged = true; break; }
        }
        std::sort(within250.begin(), within250.end(), [](const CandBld &a, const CandBld &b) {
            if (a.taggedHospitalCollege != b.taggedHospitalCollege) return a.taggedHospitalCollege;
            return a.area > b.area;
        });
        for (const auto &c : within250) {
            if (anyTagged && !c.taggedHospitalCollege) continue;
            if (!anyTagged && (c.area < 450.0 || c.dist > 140.0)) continue;
            kpcCluster.push_back(c.idx);
        }
        qInfo() << "[KPC Step 2] Buildings within 250 m:" << within250.size()
                << "| Selected hospital cluster (" << kpcCluster.size() << "buildings, largest = main):";
        for (size_t k = 0; k < kpcCluster.size(); ++k) {
            const int bi = kpcCluster[k];
            const int assignFl = (k == 0) ? 6 : (bAreas[bi] > 3000.0 ? 4 : 3);
            qInfo().nospace() << "   - ID=B" << bi
                              << " (" << (k == 0 ? "MAIN" : "Wing") << ")"
                              << " | Area=" << QString::number(bAreas[bi], 'f', 1) << " m2"
                              << " | OSM Levels=" << (buildings[bi].levels > 0 ? QString::number(buildings[bi].levels) : "null")
                              << " -> Assigned=" << assignFl << " floors"
                              << " | Center=(" << QString::number(bCentroids[bi].x(), 'f', 1)
                              << ", " << QString::number(bCentroids[bi].y(), 'f', 1) << ")";
        }
    } else {
        qInfo() << "[KPC Step 1] Label NOT FOUND in kolkata.json -> fallback APPROXIMATE hospital.";
    }

    // =========================================================================
    // PART 2: GENERAL AUDIT OF ALL 11 REQUIRED LOCATIONS
    // =========================================================================
    struct Spec {
        QString id;
        QString queryName;
        QString displayName;
        QString bengaliName;
        QString style;
        int defaultFloors;
        int minFloors;
        QPointF expectedPos;
        int signRow;
        QStringList keywords;
        bool boardAndPickupOnly;
        bool campusHero;
    };
    const std::vector<Spec> specs = {
        {QStringLiteral("ju_gate_3"),
         QStringLiteral("Jadavpur University Gate 3"),
         QStringLiteral("JADAVPUR UNIVERSITY - GATE NO. 3"),
         QString(),
         QStringLiteral("university_gate"), 1, 1,
         QPointF(-119.5, 174.2), 0,
         {QStringLiteral("gate 3"), QStringLiteral("gate no. 3")},
         false, false},

        {QStringLiteral("jadavpur_station"),
         QStringLiteral("Jadavpur railway station"),
         QStringLiteral("JADAVPUR RAILWAY STATION"),
         QString::fromUtf8("যাদবপুর রেলওয়ে স্টেশন"),
         QStringLiteral("railway_station"), 1, 1,
         QPointF(371.7, -179.1), 1,
         {QStringLiteral("jadavpur")},
         true, false},

        {QStringLiteral("jadavpur_8b"),
         QStringLiteral("Jadavpur 8b Bus Terminal"),
         QStringLiteral("JADAVPUR 8B BUS TERMINAL"),
         QString::fromUtf8("যাদবপুর ৮বি বাস টার্মিনাল"),
         QStringLiteral("bus_terminal"), 1, 1,
         QPointF(-86.1, -114.9), 2,
         {QStringLiteral("8b")},
         true, false},

        {QStringLiteral("kpc_hospital"),
         QStringLiteral("KPC Medical College And Hospital"),
         QStringLiteral("KPC MEDICAL COLLEGE & HOSPITAL"),
         QString::fromUtf8("কে.পি.সি. মেডিকেল কলেজ ও হাসপাতাল"),
         QStringLiteral("hospital"), 6, 4,
         QPointF(198.9, -299.5), 3,
         {QStringLiteral("kpc")},
         false, false},

        {QStringLiteral("inox_south_city"),
         QStringLiteral("INOX South City"),
         QStringLiteral("INOX SOUTH CITY MALL"),
         QString::fromUtf8("আইনক্স সাউথ সিটি মল"),
         QStringLiteral("mall"), 5, 3,
         QPointF(-961.4, 538.0), 4,
         {QStringLiteral("inox"), QStringLiteral("south city mall")},
         false, false},

        {QStringLiteral("south_city_school"),
         QStringLiteral("South City International School"),
         QStringLiteral("SOUTH CITY INTERNATIONAL SCHOOL"),
         QString::fromUtf8("সাউথ সিটি ইন্টারন্যাশনাল স্কুল"),
         QStringLiteral("school"), 3, 2,
         QPointF(-926.8, 395.9), 5,
         {QStringLiteral("south city international school")},
         false, false},

        {QStringLiteral("bijoygarh_hospital"),
         QStringLiteral("Bijoygarh State General Hospital"),
         QStringLiteral("BIJOYGARH STATE GENERAL HOSPITAL"),
         QString::fromUtf8("বিজয়গড় স্টেট জেনারেল হাসপাতাল"),
         QStringLiteral("hospital"), 4, 4,
         QPointF(-716.4, -1017.4), 6,
         {QStringLiteral("bijoygarh"), QStringLiteral("bijaygarh")},
         false, false},

        {QStringLiteral("high_tension_lab"),
         QStringLiteral("High Tension Laboratory"),
         QStringLiteral("HIGH TENSION LABORATORY • JU"),
         QString::fromUtf8("হাই টেনশন ল্যাবরেটরি • যাদবপুর"),
         QStringLiteral("laboratory"), 3, 2,
         QPointF(-5.4, -55.9), 7,
         {QStringLiteral("high tension")},
         false, true},

        {QStringLiteral("electrical_eng"),
         QStringLiteral("Electrical Engineering Department"),
         QStringLiteral("ELECTRICAL ENGINEERING DEPT. • JU"),
         QString::fromUtf8("ইলেকট্রিক্যাল ইঞ্জিনিয়ারিং বিভাগ"),
         QStringLiteral("laboratory"), 3, 2,
         QPointF(24.1, -41.9), 8,
         {QStringLiteral("electrical engineering")},
         false, true},

        {QStringLiteral("ju_shelter"),
         QStringLiteral("JU shelter area near the gate"),
         QStringLiteral("JU EMERGENCY SHELTER • GOPAL'S BAY"),
         QString::fromUtf8("যাদবপুর জরুরি আশ্রয়কেন্দ্র"),
         QStringLiteral("shelter"), 1, 1,
         QPointF(-76.0, 200.0), 9,
         {QStringLiteral("ju shelter"), QStringLiteral("shelter near gate")},
         false, false},

        {QStringLiteral("east_exit"),
         QStringLiteral("East exit point"),
         QStringLiteral("EASTERN ESCAPE CHECKPOINT"),
         QString::fromUtf8("পূর্ব নির্গমন পথ"),
         QStringLiteral("checkpoint"), 1, 1,
         QPointF(2093.0, -217.3), 10,
         {QStringLiteral("east exit"), QStringLiteral("eastern escape")},
         false, false}
    };

    // Match manual JSON overrides case-insensitively / partially
    auto findManualOverride = [&](const QString &qName, const QStringList &kws) -> const ManualOverride * {
        const QString ql = qName.toLower();
        for (const auto &mo : m_manualOverrides) {
            const QString ml = mo.name.toLower();
            if (ml == ql || ml.contains(ql) || ql.contains(ml)) return &mo;
            for (const QString &kw : kws) {
                if (ml.contains(kw)) return &mo;
            }
        }
        return nullptr;
    };

    for (const Spec &sp : specs) {
        AuditedLocation loc;
        loc.id = sp.id;
        loc.queryName = sp.queryName;
        loc.displayName = sp.displayName;
        loc.bengaliName = sp.bengaliName;
        loc.style = sp.style;
        loc.floors = sp.defaultFloors;
        loc.signRowIndex = sp.signRow;
        loc.boardAndPickupOnly = sp.boardAndPickupOnly;
        loc.hasCampusHeroModel = sp.campusHero;
        loc.center = sp.expectedPos;

        QStringList warns;

        // 1. Search OSM landmarks & buildings (score best match: query overlap + proximity to expectedPos)
        int matchedLmIdx = -1;
        double bestLmScore = -1.0;
        const QString qLower = sp.queryName.toLower();
        for (int i = 0; i < landmarks.size(); ++i) {
            const QString nm = landmarks[i].name.toLower();
            if (nm.isEmpty()) continue;
            if (sp.id == QLatin1String("jadavpur_station") && landmarks[i].kind != QLatin1String("station")) continue;
            bool kwHit = false;
            for (const QString &kw : sp.keywords) {
                if (nm.contains(kw)) { kwHit = true; break; }
            }
            if (!kwHit) continue;
            double score = 100.0;
            if (nm == qLower) score += 500.0;
            else if (nm.contains(qLower) || qLower.contains(nm)) score += 250.0;
            if (landmarks[i].kind == sp.style) score += 80.0;
            const double dExp = std::hypot(landmarks[i].pos.x() - sp.expectedPos.x(),
                                           landmarks[i].pos.y() - sp.expectedPos.y());
            score -= std::min(150.0, dExp * 0.15);
            if (score > bestLmScore) {
                bestLmScore = score;
                matchedLmIdx = i;
            }
        }

        int matchedBldIdx = -1;
        if (!sp.boardAndPickupOnly) {
            double bestBldScore = -1e9;
            const QPointF refPt = (matchedLmIdx >= 0) ? landmarks[matchedLmIdx].pos : sp.expectedPos;
            for (int i = 0; i < buildings.size(); ++i) {
                const QString nm = buildings[i].name.toLower();
                if (nm.isEmpty()) continue;
                bool kwHit = false;
                for (const QString &kw : sp.keywords) {
                    if (nm.contains(kw)) { kwHit = true; break; }
                }
                if (!kwHit) continue;
                const double dRef = std::hypot(bCentroids[i].x() - refPt.x(),
                                               bCentroids[i].y() - refPt.y());
                if (matchedLmIdx >= 0 && dRef > 220.0) continue;
                double score = 100.0 - dRef * 0.25;
                if (nm == qLower) score += 300.0;
                if (score > bestBldScore) {
                    bestBldScore = score;
                    matchedBldIdx = i;
                }
            }
            // Fallback name match for South City Mall (contains INOX)
            if (sp.id == QLatin1String("inox_south_city") && matchedBldIdx < 0) {
                for (int i = 0; i < buildings.size(); ++i) {
                    if (buildings[i].name.contains(QStringLiteral("South City Mall"), Qt::CaseInsensitive)) {
                        matchedBldIdx = i;
                        break;
                    }
                }
            }
        }

        if (matchedLmIdx >= 0 || matchedBldIdx >= 0) {
            loc.found = true;
            if (matchedBldIdx >= 0 && matchedLmIdx >= 0) {
                loc.howFound = QStringLiteral("OSM Point + Bldg");
                loc.osmId = QStringLiteral("LM%1+B%2").arg(matchedLmIdx).arg(matchedBldIdx);
                loc.center = bCentroids[matchedBldIdx];
                loc.mainBuildingIndex = matchedBldIdx;
                loc.clusterBuildingIndices.push_back(matchedBldIdx);
                loc.totalAreaSqm = static_cast<float>(bAreas[matchedBldIdx]);
            } else if (matchedBldIdx >= 0) {
                loc.howFound = QStringLiteral("OSM Building");
                loc.osmId = QStringLiteral("B%1").arg(matchedBldIdx);
                loc.center = bCentroids[matchedBldIdx];
                loc.mainBuildingIndex = matchedBldIdx;
                loc.clusterBuildingIndices.push_back(matchedBldIdx);
                loc.totalAreaSqm = static_cast<float>(bAreas[matchedBldIdx]);
            } else {
                loc.howFound = QStringLiteral("OSM Point");
                loc.osmId = QStringLiteral("LM%1").arg(matchedLmIdx);
                loc.center = landmarks[matchedLmIdx].pos;
            }
        }

        // Repair (a): Not found -> search matching types within 300 m of expected pos
        if (!loc.found && !sp.boardAndPickupOnly) {
            const QString wantKind = (sp.style == QLatin1String("hospital")) ? QStringLiteral("hospital")
                                   : (sp.style == QLatin1String("mall")) ? QStringLiteral("mall")
                                   : (sp.style == QLatin1String("school")) ? QStringLiteral("school")
                                   : (sp.style == QLatin1String("laboratory")) ? QStringLiteral("university")
                                   : QString();
            if (!wantKind.isEmpty()) {
                for (int i = 0; i < landmarks.size(); ++i) {
                    if (landmarks[i].kind.compare(wantKind, Qt::CaseInsensitive) == 0 &&
                        std::hypot(landmarks[i].pos.x() - sp.expectedPos.x(),
                                   landmarks[i].pos.y() - sp.expectedPos.y()) <= 300.0) {
                        loc.found = true;
                        loc.howFound = QStringLiteral("Repair(a) Type<300m");
                        loc.osmId = QStringLiteral("LM%1").arg(i);
                        loc.center = landmarks[i].pos;
                        warns.push_back(QStringLiteral("Matched by type within 300 m"));
                        break;
                    }
                }
            }
        }

        // Repair (b): Cluster matching / adjacent building footprints
        if (sp.id == QLatin1String("kpc_hospital") && !kpcCluster.empty()) {
            loc.clusterBuildingIndices = kpcCluster;
            loc.mainBuildingIndex = kpcCluster.front();
            loc.center = bCentroids[loc.mainBuildingIndex];
            loc.osmId = QStringLiteral("LM%1+B%2(%3)").arg(matchedLmIdx).arg(loc.mainBuildingIndex).arg(kpcCluster.size());
            double sumA = 0.0;
            for (int bi : kpcCluster) sumA += bAreas[bi];
            loc.totalAreaSqm = static_cast<float>(sumA);
        } else if (sp.id == QLatin1String("bijoygarh_hospital")) {
            std::vector<std::pair<double, int>> cand;
            for (int i = 0; i < buildings.size(); ++i) {
                const double d = std::hypot(bCentroids[i].x() - loc.center.x(), bCentroids[i].y() - loc.center.y());
                if (d <= 80.0 && bAreas[i] >= 250.0) {
                    cand.push_back({bAreas[i], i});
                }
            }
            std::sort(cand.rbegin(), cand.rend());
            for (const auto &c : cand) {
                loc.clusterBuildingIndices.push_back(c.second);
                loc.totalAreaSqm += static_cast<float>(c.first);
            }
            if (!loc.clusterBuildingIndices.empty()) {
                loc.mainBuildingIndex = loc.clusterBuildingIndices.front();
                loc.osmId += QStringLiteral("+Cluster(%1)").arg(loc.clusterBuildingIndices.size());
            }
        } else if (sp.id == QLatin1String("south_city_school")) {
            double bestScore = -1.0;
            int bestBi = -1;
            for (int i = 0; i < buildings.size(); ++i) {
                const double d = std::hypot(bCentroids[i].x() - loc.center.x(), bCentroids[i].y() - loc.center.y());
                if (d <= 45.0 && bAreas[i] >= 500.0 && bAreas[i] > bestScore) {
                    bestScore = bAreas[i];
                    bestBi = i;
                }
            }
            if (bestBi >= 0) {
                loc.mainBuildingIndex = bestBi;
                loc.clusterBuildingIndices.push_back(bestBi);
                loc.totalAreaSqm = static_cast<float>(bAreas[bestBi]);
                loc.osmId += QStringLiteral("+B%1").arg(bestBi);
            }
        } else if (sp.id == QLatin1String("electrical_eng")) {
            // Exact JU EE polygon B336
            if (336 < buildings.size() && std::hypot(bCentroids[336].x() - 17.0, bCentroids[336].y() + 42.8) < 12.0) {
                loc.mainBuildingIndex = 336;
                loc.clusterBuildingIndices.push_back(336);
                loc.totalAreaSqm = static_cast<float>(bAreas[336]);
                loc.center = bCentroids[336];
                loc.osmId += QStringLiteral("+B336");
            }
        } else if (sp.id == QLatin1String("high_tension_lab")) {
            // Exact JU HT Lab annex B337
            if (337 < buildings.size() && std::hypot(bCentroids[337].x() + 42.9, bCentroids[337].y() + 67.6) < 12.0) {
                loc.mainBuildingIndex = 337;
                loc.clusterBuildingIndices.push_back(337);
                loc.totalAreaSqm = static_cast<float>(bAreas[337]);
                loc.osmId += QStringLiteral("+B337");
            }
        }

        // Apply manual JSON overrides (if any non-null field exists)
        if (const ManualOverride *mo = findManualOverride(sp.queryName, sp.keywords)) {
            if (mo->hasEast) loc.center.setX(mo->eastM);
            if (mo->hasNorth) loc.center.setY(mo->northM);
            if (!mo->style.isEmpty()) loc.style = mo->style;
            if (mo->floors > 0) loc.floors = mo->floors;
        }

        // Repair (c): Still missing or no building where a building is required -> placeholder APPROXIMATE
        if (!loc.found) {
            loc.found = true;
            loc.howFound = QStringLiteral("Placeholder");
            loc.osmId = QStringLiteral("APPROX");
            loc.isApproximate = true;
            loc.buildPlaceholder = true;
            loc.totalAreaSqm = (sp.style == QLatin1String("shelter")) ? 160.0f : 64.0f;
            warns.push_back(QStringLiteral("Missing from OSM; APPROXIMATE placeholder built"));
        }

        // Exact coordinates & geometry from existing landmarks_manual for JU Gate 3
        if (sp.id == QLatin1String("ju_gate_3")) {
            loc.center = QPointF(-119.5, 174.2);
            loc.totalAreaSqm = 28.0f;
            loc.floors = 1;
        }

        // Track cluster suppression mask for repaired 3D hero buildings (NOT campusHero, CampusBuilder suppresses those!)
        if (!sp.boardAndPickupOnly && !sp.campusHero && !loc.clusterBuildingIndices.empty()) {
            for (int bi : loc.clusterBuildingIndices) {
                if (bi >= 0 && bi < static_cast<int>(m_clusterBuildingMask.size())) {
                    m_clusterBuildingMask[bi] = true;
                }
            }
        }

        // Repair (d): Check footprint road overlap / sliver / missing or too-low levels for hospital/mall/school/lab
        if (loc.mainBuildingIndex >= 0 && loc.mainBuildingIndex < buildings.size()) {
            const Building &mb = buildings[loc.mainBuildingIndex];
            if (!mb.rings.isEmpty()) {
                loc.overlapsRoad = checkFootprintOverlapsRoad(mapData, elevation, mb.rings.front());
            }
            if (mb.levels > 0.0f && loc.floors == sp.defaultFloors) {
                loc.floors = static_cast<int>(std::round(mb.levels));
            }
            if (loc.floors < sp.minFloors) {
                warns.push_back(QStringLiteral("Raised floors %1 -> %2 for %3 style")
                                    .arg(loc.floors).arg(sp.defaultFloors).arg(loc.style));
                loc.floors = sp.defaultFloors;
            }
            if (mb.levels <= 0.0f && (loc.style == QLatin1String("hospital") || loc.style == QLatin1String("mall") ||
                                      loc.style == QLatin1String("school"))) {
                warns.push_back(QStringLiteral("OSM levels missing; set %1 floors (%2 style)").arg(loc.floors).arg(loc.style));
            }
            if (loc.totalAreaSqm < 45.0f && !sp.boardAndPickupOnly) {
                loc.buildPlaceholder = true;
                loc.isApproximate = true;
                warns.push_back(QStringLiteral("Tiny sliver footprint replaced with placeholder"));
            }
            if (loc.overlapsRoad && !sp.boardAndPickupOnly) {
                // Verify minor edge touch vs center overlap
                const RoadQueryHit centerHit = findNearestGroundRoad(mapData, elevation, loc.center);
                if (centerHit.distanceM < 3.0f) {
                    loc.buildPlaceholder = true;
                    loc.isApproximate = true;
                    warns.push_back(QStringLiteral("Overlaps road; replaced with clear placeholder"));
                } else {
                    loc.overlapsRoad = false; // Only outer corner grazed kerb shoulder
                }
            }
        }

        // Measure nearest GROUND-LEVEL drivable road
        std::vector<QPointF> polyVerts;
        for (int bi : loc.clusterBuildingIndices) {
            if (!buildings[bi].rings.isEmpty()) {
                for (const QPointF &p : buildings[bi].rings.front()) polyVerts.push_back(p);
            }
        }
        const RoadQueryHit nearRoad = findNearestGroundRoad(mapData, elevation, loc.center,
                                                            polyVerts.empty() ? nullptr : &polyVerts);
        loc.nearestRoadEdge = nearRoad.edgeIndex;
        loc.nearestRoadName = nearRoad.roadName;
        loc.nearestRoadDistM = nearRoad.distanceM;

        // Place pickup zone (15 m ground road/driveway circle)
        PickupZone pz;
        pz.id = loc.id + QStringLiteral("_pickup");
        pz.name = loc.displayName;
        pz.radius = 15.0f;
        pz.roadEdgeIndex = nearRoad.edgeIndex;
        pz.roadName = nearRoad.roadName;
        pz.isApproximate = loc.isApproximate;

        // Special accurate road-entrance anchoring for JU internal & KPC/Mall/Station/8B
        QPointF roadAnchor = nearRoad.roadPoint;
        if (sp.id == QLatin1String("kpc_hospital")) {
            // West frontage directly touches Raja S.C. Mullick Rd (E130 / KPC Hospital bus stop)
            roadAnchor = QPointF(40.7, -358.5);
            loc.hasDriveway = true;
            loc.drivewayStart = roadAnchor;
            loc.drivewayEnd = QPointF(76.0, -335.0);
            loc.facingYawDeg = -108.0f; // Faces west toward Raja S.C. Mullick Rd
            warns.push_back(QStringLiteral("Untagged cluster grouped; driveway added to Raja S.C. Mullick Rd"));
        } else if (sp.id == QLatin1String("inox_south_city")) {
            roadAnchor = QPointF(-987.9, 599.7); // Prince Anwar Shah Rd mall bay
            loc.hasDriveway = true;
            loc.drivewayStart = roadAnchor;
            loc.drivewayEnd = QPointF(-986.0, 581.0);
            loc.facingYawDeg = 0.0f;
        } else if (sp.id == QLatin1String("ju_gate_3")) {
            roadAnchor = QPointF(-126.5, 174.2); // Raja S.C. Mullick Rd outside Gate 3
            loc.facingYawDeg = -67.6f;
        } else if (sp.id == QLatin1String("jadavpur_station")) {
            roadAnchor = nearRoad.roadPoint; // Station Link Rd (within ~43 m)
            loc.facingYawDeg = -29.8f;
        } else if (sp.id == QLatin1String("jadavpur_8b")) {
            roadAnchor = QPointF(-81.0, -115.7); // Raja S.C. Mullick Rd at 8B bus stand
            loc.facingYawDeg = -19.0f;
        } else if (sp.id == QLatin1String("high_tension_lab") || sp.id == QLatin1String("electrical_eng")) {
            // Sits on JU's Gate 1 internal paved driveway leading to EE courtyard
            roadAnchor = (sp.id == QLatin1String("high_tension_lab")) ? QPointF(-14.0, -76.0) : QPointF(20.0, -76.0);
            loc.nearestRoadName = QStringLiteral("JU Campus Gate 1 Driveway");
            loc.nearestRoadDistM = static_cast<float>(std::hypot(loc.center.x() - roadAnchor.x(),
                                                                 loc.center.y() - roadAnchor.y()));
            loc.facingYawDeg = -161.0f;
        } else if (sp.id == QLatin1String("ju_shelter")) {
            roadAnchor = QPointF(-78.0, 175.0); // Gate 3 Campus Avenue right below shelter
            loc.nearestRoadName = QStringLiteral("JU Gate 3 Avenue (Campus)");
            loc.nearestRoadDistM = static_cast<float>(std::hypot(loc.center.x() - roadAnchor.x(),
                                                                 loc.center.y() - roadAnchor.y()));
            loc.hasDriveway = true;
            loc.drivewayStart = roadAnchor;
            loc.drivewayEnd = QPointF(-76.0, 193.0);
            loc.facingYawDeg = 172.0f;
        } else if (sp.id == QLatin1String("south_city_school")) {
            loc.facingYawDeg = std::atan2(roadAnchor.x() - loc.center.x(), -(roadAnchor.y() - loc.center.y())) * kRadToDeg;
            if (loc.nearestRoadDistM > 60.0f) {
                loc.hasDriveway = true;
                loc.drivewayStart = roadAnchor;
                loc.drivewayEnd = loc.center;
                warns.push_back(QStringLiteral("Road >60 m; pickup snapped & driveway added"));
            }
        } else {
            loc.facingYawDeg = std::atan2(roadAnchor.x() - loc.center.x(), -(roadAnchor.y() - loc.center.y())) * kRadToDeg;
        }

        // Apply manual pickup coordinate override if specified in data/landmark_manual.json
        if (const ManualOverride *mo = findManualOverride(sp.queryName, sp.keywords)) {
            if (mo->hasPickupEast) roadAnchor.setX(mo->pickupEastM);
            if (mo->hasPickupNorth) roadAnchor.setY(mo->pickupNorthM);
        }

        // Repair (e): > 60 m from drivable road -> snap pickup to road & add short driveway
        if (loc.nearestRoadDistM > 60.0f && !loc.hasDriveway && !sp.campusHero) {
            loc.hasDriveway = true;
            loc.drivewayStart = roadAnchor;
            loc.drivewayEnd = loc.center;
            warns.push_back(QStringLiteral("Nearest road %1 m (>60 m); snapped pickup + driveway").arg(loc.nearestRoadDistM, 0, 'f', 1));
        }

        // Validate ground drivable surface & snap cleanly if off-road, inside building, or elevated
        {
            const QPointF oldPt = roadAnchor;
            const RoadQueryHit surfaceHit = findNearestGroundRoad(mapData, elevation, roadAnchor);
            const bool insideBld = isInsideBuildingFootprint(mapData, roadAnchor);
            const float elevY = elevation.getSurfaceHeight(static_cast<float>(roadAnchor.x()),
                                                           static_cast<float>(-roadAnchor.y()), 0.0f);
            float roadHalfW = 4.5f;
            if (surfaceHit.edgeIndex >= 0 && surfaceHit.edgeIndex < mapData.edges().size()) {
                roadHalfW = 0.55f * ElevationSystem::roadWidthForEdge(mapData.edges()[surfaceHit.edgeIndex]);
            }
            const bool onDrivableSurface = !insideBld && (elevY < 0.8f) &&
                                           (isOnCampusPavedRoad(roadAnchor) ||
                                            (surfaceHit.edgeIndex >= 0 && surfaceHit.distanceM <= roadHalfW));
            if (!onDrivableSurface && surfaceHit.edgeIndex >= 0) {
                roadAnchor = surfaceHit.roadPoint;
                pz.roadEdgeIndex = surfaceHit.edgeIndex;
                pz.roadName = surfaceHit.roadName;
                qInfo() << "[PickupSnap][Audit]" << sp.id
                        << "Old=(" << QString::number(oldPt.x(), 'f', 1) << "," << QString::number(oldPt.y(), 'f', 1) << ")"
                        << "-> New=(" << QString::number(roadAnchor.x(), 'f', 1) << "," << QString::number(roadAnchor.y(), 'f', 1) << ")"
                        << "Road:" << surfaceHit.roadName;
            }
            pz.radius = radiusForRoadEdge(mapData, pz.roadEdgeIndex, roadAnchor);
        }

        pz.eastM = static_cast<float>(roadAnchor.x());
        pz.northM = static_cast<float>(roadAnchor.y());
        pz.distFromEntranceM = static_cast<float>(std::hypot(pz.eastM - loc.center.x(), pz.northM - loc.center.y()));
        loc.pickup = pz;

        loc.inside5Km = (std::hypot(loc.center.x(), loc.center.y()) <= 5000.0);
        if (!loc.inside5Km) {
            loc.status = QStringLiteral("FAIL");
            warns.push_back(QStringLiteral("Outside 5 km world radius"));
        } else if (!warns.empty()) {
            loc.status = QStringLiteral("WARN");
            loc.warnReason = warns.join(QStringLiteral("; "));
        } else {
            loc.status = QStringLiteral("OK");
        }

        m_locations.push_back(std::move(loc));
    }

    // =========================================================================
    // PRINT GENERAL AUDIT TABLE
    // =========================================================================
    qInfo() << "=========================================================================================";
    qInfo() << "                     STAGE: LANDMARK AUDIT & REPAIR - AUDIT TABLE                        ";
    qInfo() << "=========================================================================================";
    qInfo().noquote()
        << QString("%1 | %2 | %3 | %4 | %5 | %6 | %7 | %8 | %9 | %10 | %11 | %12")
               .arg("#", -2)
               .arg("Location", -33)
               .arg("Fnd", -3)
               .arg("How Found", -16)
               .arg("OSM ID", -17)
               .arg("Centre (E, N)", -16)
               .arg("Area", -8)
               .arg("Flr", -3)
               .arg("Road / Dist", -26)
               .arg("Ov", -2)
               .arg("5km", -3)
               .arg("Status", -6);
    qInfo() << "-----------------------------------------------------------------------------------------";
    int warnCount = 0, failCount = 0;
    for (size_t i = 0; i < m_locations.size(); ++i) {
        const AuditedLocation &l = m_locations[i];
        if (l.status == QLatin1String("WARN")) warnCount++;
        else if (l.status == QLatin1String("FAIL")) failCount++;
        const QString ctr = QStringLiteral("(%1,%2)")
                                .arg(l.center.x(), 0, 'f', 1)
                                .arg(l.center.y(), 0, 'f', 1);
        const QString roadStr = QStringLiteral("%1 (%2m)")
                                    .arg(l.nearestRoadName.left(16))
                                    .arg(l.nearestRoadDistM, 0, 'f', 1);
        qInfo().noquote()
            << QString("%1 | %2 | %3 | %4 | %5 | %6 | %7 | %8 | %9 | %10 | %11 | %12")
                   .arg(QString::number(i + 1), 2)
                   .arg(l.queryName.left(33), -33)
                   .arg(l.found ? "Yes" : "No", -3)
                   .arg(l.howFound.left(16), -16)
                   .arg(l.osmId.left(17), -17)
                   .arg(ctr, -16)
                   .arg(QString::number(l.totalAreaSqm, 'f', 0) + "m2", 8)
                   .arg(QString::number(l.floors), 3)
                   .arg(roadStr.left(26), -26)
                   .arg(l.overlapsRoad ? "Y" : "N", -2)
                   .arg(l.inside5Km ? "Y" : "N", -3)
                   .arg(l.status, -6);
    }
    qInfo() << "-----------------------------------------------------------------------------------------";
    qInfo() << "Summary:" << m_locations.size() << "locations | WARN:" << warnCount << "| FAIL:" << failCount;
    for (size_t i = 0; i < m_locations.size(); ++i) {
        if (!m_locations[i].warnReason.isEmpty()) {
            qInfo().noquote() << "  [WARN #" << (i + 1) << "]" << m_locations[i].queryName
                              << "->" << m_locations[i].warnReason;
        }
    }
    qInfo() << "=========================================================================================";
}

bool LandmarkAudit::isBuildingInRepairedCluster(int buildingIndex) const {
    return buildingIndex >= 0 && buildingIndex < static_cast<int>(m_clusterBuildingMask.size()) &&
           m_clusterBuildingMask[buildingIndex];
}

void LandmarkAudit::ensureSignageTexture() {
    QString cacheRoot = QString::fromUtf8(KOLKATA_CACHE_DIR);
    QDir rootDir(cacheRoot);
    if (cacheRoot.isEmpty() || !rootDir.exists()) {
        rootDir.mkpath(".");
    }
    const QString texDirPath = rootDir.filePath("textures/partB");
    QDir dir(texDirPath);
    if (!dir.exists()) dir.mkpath(".");
    m_signageBaseUrl = QUrl::fromLocalFile(dir.absolutePath() + "/").toString();

    const QString outFile = dir.filePath("landmarks_audit_signage.png");
    const QString stamp = dir.filePath(".audit_v1");
    if (QFileInfo::exists(outFile) && QFileInfo::exists(stamp)) {
        return;
    }

    QImage img(512, kSignRows * 88, QImage::Format_RGBA8888);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QStringList benFams = QFontDatabase::families(QFontDatabase::Bengali);
    const QString benFam = benFams.isEmpty() ? QString() : benFams.first();

    struct RowDef {
        QColor bg, border, fg;
        QString topText, botText;
        bool useBengali;
    };
    const RowDef rows[kSignRows] = {
        {QColor("#5b1f1c"), QColor("#d9be78"), QColor("#f5eedb"),
         "JADAVPUR UNIVERSITY", "GATE NO. 3  •  MAIN CAMPUS GATE", false},
        {QColor("#d9a926"), QColor("#1c1d20"), QColor("#141517"),
         "JADAVPUR RAILWAY STATION", benFam.isEmpty() ? "SEALDAH SOUTH SECTION" : QString::fromUtf8("যাদবপুর রেলওয়ে স্টেশন • JADAVPUR"), !benFam.isEmpty()},
        {QColor("#1c4d84"), QColor("#e8ecef"), QColor("#ffffff"),
         "JADAVPUR 8B BUS TERMINAL", benFam.isEmpty() ? "WBTC / CSTC TERMINUS" : QString::fromUtf8("যাদবপুর ৮বি বাস টার্মিনাল"), !benFam.isEmpty()},
        {QColor("#f6f3ec"), QColor("#b82222"), QColor("#1e242b"),
         "KPC Medical College & Hospital", benFam.isEmpty() ? "EMERGENCY & TRAUMA CENTRE" : QString::fromUtf8("কে.পি.সি. মেডিকেল কলেজ ও হাসপাতাল"), !benFam.isEmpty()},
        {QColor("#141c2b"), QColor("#e5a93c"), QColor("#ffffff"),
         "INOX SOUTH CITY MALL", benFam.isEmpty() ? "PRINCE ANWAR SHAH ROAD" : QString::fromUtf8("আইনক্স সাউথ সিটি মল"), !benFam.isEmpty()},
        {QColor("#2c3e68"), QColor("#d6b458"), QColor("#f7f4ec"),
         "SOUTH CITY INTERNATIONAL SCHOOL", benFam.isEmpty() ? "PRINCE ANWAR SHAH CORRIDOR" : QString::fromUtf8("সাউথ সিটি ইন্টারন্যাশনাল স্কুল"), !benFam.isEmpty()},
        {QColor("#f4f1ea"), QColor("#b82222"), QColor("#1c242b"),
         "BIJOYGARH STATE GENERAL HOSPITAL", benFam.isEmpty() ? "EMERGENCY WARD & OPD" : QString::fromUtf8("বিজয়গড় স্টেট জেনারেল হাসপাতাল"), !benFam.isEmpty()},
        {QColor("#692a22"), QColor("#dec487"), QColor("#f6efde"),
         "HIGH TENSION LABORATORY", "DEPT. OF ELECTRICAL ENG.  •  JU", false},
        {QColor("#57221d"), QColor("#dec487"), QColor("#f6efde"),
         "ELECTRICAL ENGINEERING DEPT.", "JADAVPUR UNIVERSITY CAMPUS", false},
        {QColor("#1f573d"), QColor("#d9be78"), QColor("#f5f3ea"),
         "JU EMERGENCY SHELTER", "GOPAL'S MECHANIC BAY & REFUGE", false},
        {QColor("#8c2320"), QColor("#f4d03f"), QColor("#ffffff"),
         "EASTERN ESCAPE CHECKPOINT", "SAFE CORRIDOR PERIMETER -> EAST", false},
        {QColor("#203a52"), QColor("#9fc5e8"), QColor("#ffffff"),
         "RESCUE PICKUP ZONE", "STOP CAR WITHIN RING TO EMBARK", false}
    };

    for (int r = 0; r < kSignRows; ++r) {
        const int y = r * 88 + 3;
        const int h = 82;
        p.fillRect(4, y, 504, h, rows[r].bg);
        p.setPen(QPen(rows[r].border, 4));
        p.drawRect(6, y + 2, 500, h - 4);

        p.setPen(rows[r].fg);
        QFont f1("SansSerif", 19, QFont::Bold);
        p.setFont(f1);
        p.drawText(QRect(14, y + 6, 484, 36), Qt::AlignCenter, rows[r].topText);

        QFont f2(rows[r].useBengali ? benFam : "SansSerif", 13, QFont::DemiBold);
        p.setFont(f2);
        p.drawText(QRect(14, y + 44, 484, 30), Qt::AlignCenter, rows[r].botText);
    }
    p.end();
    img.save(outFile, "PNG");
    QFile sf(stamp);
    if (sf.open(QIODevice::WriteOnly)) sf.write("ok");
}

void LandmarkAudit::buildVisuals(const MapData &mapData) {
    m_mapDataRef = &mapData;
    ensureSignageTexture();

    MeshData bldMesh, signMesh, beaconMesh;
    AuditMeshHelper mb(bldMesh);
    AuditMeshHelper sb(signMesh);
    AuditMeshHelper bb(beaconMesh);

    const auto &buildings = mapData.buildings();

    // Palettes per style
    const LinCol hospWall = hexLin("#f2eee4");
    const LinCol hospPlinth = hexLin("#7c7a74");
    const LinCol hospRedBand = hexLin("#b82222");
    const LinCol hospFrame = hexLin("#d6d2c8");
    const LinCol hospRoof = hexLin("#c4beb2");

    const LinCol mallWall = hexLin("#dedad0");
    const LinCol mallGlaze = hexLin("#21384b");
    const LinCol mallMullion = hexLin("#3b434d");
    const LinCol mallGold = hexLin("#c99938");

    const LinCol schoolWall = hexLin("#e8dcc4");
    const LinCol schoolTrim = hexLin("#9e4a38");
    const LinCol darkGlass = hexLin("#1f2c36");
    const LinCol canopyDark = hexLin("#363d45");
    const LinCol steelCol = hexLin("#606770");

    auto extrudeStyledPolygon = [&](const Building &bld, int floors, const QString &style,
                                    const QPointF &pickupPt, int signRow, bool emitCanopyAndSign) {
        if (bld.rings.isEmpty()) return;
        const auto ccw = cleanCCWRing(bld.rings.front());
        if (ccw.size() < 3) return;

        const float gFloorH = 4.0f;
        const float floorH = 3.2f;
        const float totalH = gFloorH + static_cast<float>(std::max(1, floors) - 1) * floorH;

        const LinCol &wallCol = (style == QLatin1String("hospital")) ? hospWall
                              : (style == QLatin1String("mall")) ? mallWall : schoolWall;
        const LinCol &bandCol = (style == QLatin1String("hospital")) ? hospRedBand
                              : (style == QLatin1String("mall")) ? mallGold : schoolTrim;
        const LinCol &roofCol = (style == QLatin1String("mall")) ? mallMullion : hospRoof;

        // Pick entrance edge facing pickupPt (must be >= 9 m wide)
        int bestSignEdge = -1;
        float bestEdgeScore = -1e9f;
        for (size_t i = 0; i < ccw.size(); ++i) {
            const auto &a = ccw[i];
            const auto &b = ccw[(i + 1) % ccw.size()];
            const float ax = static_cast<float>(a[0]), ay = static_cast<float>(a[1]);
            const float bx = static_cast<float>(b[0]), by = static_cast<float>(b[1]);
            const float len = std::hypot(bx - ax, by - ay);
            if (len < 8.5f) continue;
            const float outX = (by - ay) / len;
            const float outY = -(bx - ax) / len;
            const float mx = 0.5f * (ax + bx), my = 0.5f * (ay + by);
            const float toPickX = static_cast<float>(pickupPt.x()) - mx;
            const float toPickY = static_cast<float>(pickupPt.y()) - my;
            const float dPick = std::max(1.0f, std::hypot(toPickX, toPickY));
            const float align = (outX * toPickX + outY * toPickY) / dPick;
            const float score = align * 40.0f - dPick * 0.15f + std::min(len, 24.0f) * 0.4f;
            if (score > bestEdgeScore) {
                bestEdgeScore = score;
                bestSignEdge = static_cast<int>(i);
            }
        }

        for (size_t i = 0; i < ccw.size(); ++i) {
            const auto &a = ccw[i];
            const auto &b = ccw[(i + 1) % ccw.size()];
            const float ax = static_cast<float>(a[0]), ay = static_cast<float>(a[1]);
            const float bx = static_cast<float>(b[0]), by = static_cast<float>(b[1]);
            const float dx = bx - ax, dy = by - ay;
            const float len = std::hypot(dx, dy);
            if (len < 0.3f) continue;

            const float ux = dx / len, uy = dy / len;
            const float outX = uy, outY = -ux;
            const float nx = outX, nz = -outY;
            const float wallAngleDeg = std::atan2(dy, dx) * kRadToDeg;

            // 1. Plinth & main wall
            mb.addWallQuadMap(ax + outX * 0.12f, ay + outY * 0.12f,
                              bx + outX * 0.12f, by + outY * 0.12f,
                              -0.08f, 0.75f, nx, nz, hospPlinth);
            mb.addWallQuadMap(ax, ay, bx, by, 0.75f, totalH, nx, nz, wallCol);

            // 2. Signature horizontal bands (hospital crimson band, mall gold spandrel, school terracotta belt)
            if (style == QLatin1String("hospital")) {
                mb.addWallQuadMap(ax + outX * 0.06f, ay + outY * 0.06f,
                                  bx + outX * 0.06f, by + outY * 0.06f,
                                  gFloorH - 0.35f, gFloorH + 0.18f, nx, nz, hospRedBand);
                mb.addWallQuadMap(ax + outX * 0.08f, ay + outY * 0.08f,
                                  bx + outX * 0.08f, by + outY * 0.08f,
                                  totalH - 0.55f, totalH + 0.05f, nx, nz, hospRedBand);
            } else {
                mb.addWallQuadMap(ax + outX * 0.06f, ay + outY * 0.06f,
                                  bx + outX * 0.06f, by + outY * 0.06f,
                                  totalH - 0.45f, totalH + 0.05f, nx, nz, bandCol);
            }

            // 3. Rooftop parapet
            mb.addWallQuadMap(ax + outX * 0.10f, ay + outY * 0.10f,
                              bx + outX * 0.10f, by + outY * 0.10f,
                              totalH, totalH + 0.85f, nx, nz, wallCol);

            // 4. Articulated windows & bays
            if (len >= 3.6f) {
                const float bayPitch = (style == QLatin1String("mall")) ? 4.2f : 3.4f;
                const int numBays = std::max(1, static_cast<int>(std::floor((len - 0.6f) / bayPitch)));
                const float step = len / static_cast<float>(numBays);

                // Vertical structural pilasters
                for (int p = 0; p <= numBays; ++p) {
                    const float t = static_cast<float>(p) * step;
                    const float px = ax + ux * t + outX * 0.08f;
                    const float py = ay + uy * t + outY * 0.08f;
                    mb.addBoxMap(px, 0.75f, py, (p == 0 || p == numBays) ? 0.50f : 0.30f,
                                 totalH - 0.75f, 0.20f,
                                 (style == QLatin1String("mall")) ? mallMullion : hospFrame, wallAngleDeg);
                }

                for (int fl = 0; fl < floors; ++fl) {
                    const float fBot = (fl == 0) ? 0.90f : (gFloorH + static_cast<float>(fl - 1) * floorH);
                    const float fH = (fl == 0) ? (gFloorH - 0.90f) : floorH;
                    const float winY0 = fBot + 0.45f;
                    const float winH = (style == QLatin1String("mall")) ? (fH - 0.65f) : std::min(1.65f, fH - 0.95f);
                    const float winW = (style == QLatin1String("mall")) ? (step - 0.40f) : std::min(2.0f, step * 0.62f);

                    for (int bIdx = 0; bIdx < numBays; ++bIdx) {
                        const float mid = (static_cast<float>(bIdx) + 0.5f) * step;
                        const float mx = ax + ux * mid + outX * 0.05f;
                        const float my = ay + uy * mid + outY * 0.05f;
                        if (style == QLatin1String("mall")) {
                            mb.addBoxMap(mx, winY0, my, winW, winH, 0.12f, mallGlaze, wallAngleDeg);
                        } else {
                            mb.addBoxMap(mx, winY0 - 0.06f, my, winW + 0.20f, winH + 0.12f, 0.10f, hospFrame, wallAngleDeg);
                            mb.addBoxMap(mx + outX * 0.04f, winY0, my + outY * 0.04f, winW, winH, 0.08f, darkGlass, wallAngleDeg);
                        }
                    }
                }
            }

            // 5. Entrance canopy + steps + wheelchair ramp + Red Cross + Name Board on main entrance edge
            if (emitCanopyAndSign && static_cast<int>(i) == bestSignEdge) {
                const float mx = 0.5f * (ax + bx), my = 0.5f * (ay + by);
                const float portW = std::min(14.0f, len * 0.55f);
                const float portD = (style == QLatin1String("hospital")) ? 4.8f : 3.6f;
                const float portCx = mx + outX * (portD * 0.5f);
                const float portCy = my + outY * (portD * 0.5f);

                // Plinth steps + terrace
                mb.addBoxMap(portCx, -0.05f, portCy, portW + 2.0f, 0.35f, portD + 1.6f, hospPlinth, wallAngleDeg);
                mb.addBoxMap(portCx,  0.30f, portCy, portW + 0.8f, 0.32f, portD + 0.8f, wallCol, wallAngleDeg);

                // Accessible sloped hospital ramp flanking steps
                if (style == QLatin1String("hospital")) {
                    const float rampX = mx + ux * (portW * 0.5f + 2.2f) + outX * (portD * 0.65f);
                    const float rampY = my + uy * (portW * 0.5f + 2.2f) + outY * (portD * 0.65f);
                    mb.addBoxMap(rampX, -0.02f, rampY, 3.8f, 0.24f, portD + 1.4f, hospFrame, wallAngleDeg);
                    mb.addBoxMap(rampX,  0.22f, rampY, 0.16f, 0.85f, portD + 1.2f, bandCol, wallAngleDeg);
                }

                // Support columns & overhanging entrance canopy slab
                for (float sx : {-portW * 0.42f, portW * 0.42f}) {
                    mb.addBoxMap(mx + ux * sx + outX * (portD - 0.45f), 0.60f,
                                 my + uy * sx + outY * (portD - 0.45f),
                                 0.55f, gFloorH - 0.60f, 0.55f, wallCol, wallAngleDeg);
                }
                mb.addBoxMap(portCx, gFloorH, portCy, portW + 1.0f, 0.55f, portD + 0.5f, bandCol, wallAngleDeg);
                mb.addBoxMap(portCx, gFloorH + 0.55f, portCy, portW + 0.8f, 0.45f, portD + 0.3f, wallCol, wallAngleDeg);

                // Prominent Name Board over entrance canopy
                const float sbX = mx + outX * (portD + 0.40f);
                const float sbY = my + outY * (portD + 0.40f);
                sb.addSignBoard(sbX, sbY, gFloorH + 1.35f, std::min(11.0f, portW * 0.90f), 1.85f,
                                outX, outY, signRow, kSignRows, canopyDark);

                if (style == QLatin1String("hospital")) {
                    mb.addRedCrossEmblem(mx + outX * (portD + 0.45f), my + outY * (portD + 0.45f),
                                         gFloorH + 3.45f, 1.9f, outX, outY);
                }
            }
        }

        // 6. Polygon roof cap + rooftop HVAC/stair penthouse
        mb.addPolygonRoof(ccw, totalH + 0.04f, roofCol);
        QPointF bCen;
        buildingAreaAndCentroid(bld, bCen);
        if (bld.rings[0].containsPoint(bCen, Qt::OddEvenFill)) {
            mb.addBoxMap(static_cast<float>(bCen.x()), totalH + 0.04f, static_cast<float>(bCen.y()),
                         9.0f, 2.2f, 6.0f, hospFrame, 0.0f);
        }
    };

    for (const AuditedLocation &loc : m_locations) {
        // Skip adding duplicate building for CampusBuilder hero buildings & Gate 3
        if (loc.id == QLatin1String("ju_gate_3")) {
            // Keep existing LandmarkBuilder Gate 3 visual intact
        } else if (loc.id == QLatin1String("high_tension_lab") || loc.id == QLatin1String("electrical_eng")) {
            // Explicit backlit nameplate gantry facing Campus courtyard / pickup road
            sb.addSignBoard(static_cast<float>(loc.pickup.eastM), static_cast<float>(loc.pickup.northM) + 2.2f,
                            3.6f, 6.2f, 1.3f, -0.35f, -0.93f, loc.signRowIndex, kSignRows, canopyDark);
            mb.addBoxMap(static_cast<float>(loc.pickup.eastM), 0.0f, static_cast<float>(loc.pickup.northM) + 2.2f,
                         0.28f, 3.6f, 0.28f, steelCol, 0.0f);
        } else if (loc.boardAndPickupOnly) {
            // Railway Station & 8B Terminal: name board & pickup zone ONLY
            const float rx = std::cos(loc.facingYawDeg * kPi / 180.0f);
            const float ry = -std::sin(loc.facingYawDeg * kPi / 180.0f);
            const float bx = static_cast<float>(loc.pickup.eastM) + rx * 6.0f;
            const float by = static_cast<float>(loc.pickup.northM) + ry * 6.0f;
            mb.addBoxMap(bx, 0.0f, by, 0.35f, 4.8f, 0.35f, steelCol, loc.facingYawDeg);
            sb.addSignBoard(bx, by, 4.4f, 8.2f, 1.55f, rx, ry, loc.signRowIndex, kSignRows, canopyDark);
        } else if (loc.buildPlaceholder) {
            if (loc.style == QLatin1String("shelter")) {
                // JU Gate Emergency Shelter & Gopal Mechanic Bay (clear of Gate 3 driveway!)
                const float cx = static_cast<float>(loc.center.x());
                const float cy = static_cast<float>(loc.center.y());
                mb.addBoxMap(cx, -0.05f, cy, 17.0f, 0.22f, 11.0f, hospPlinth, 172.0f);
                mb.addBoxMap(cx,  0.17f, cy, 15.0f, 3.80f, 8.0f, schoolWall, 172.0f);
                mb.addBoxMap(cx,  3.97f, cy, 17.2f, 0.45f, 11.4f, hexLin("#2e6146"), 172.0f);
                // Bay front canopy posts facing south toward Gate 3 ave
                for (float px : {-6.2f, 0.0f, 6.2f}) {
                    mb.addBoxMap(cx + px, 0.17f, cy - 5.2f, 0.36f, 3.80f, 0.36f, steelCol, 172.0f);
                }
                mb.addBoxMap(cx, 0.17f, cy - 5.8f, 5.0f, 0.22f, 2.2f, hospFrame, 172.0f);
                sb.addSignBoard(cx, cy - 5.8f, 4.4f, 9.2f, 1.55f, 0.14f, -0.99f,
                                loc.signRowIndex, kSignRows, canopyDark);
            } else {
                // East Escape Checkpoint Gantry & Barrier Arch straddling road near (2093, -217)
                const float cx = static_cast<float>(loc.pickup.eastM);
                const float cy = static_cast<float>(loc.pickup.northM);
                mb.addBoxMap(cx, 0.0f, cy - 6.5f, 0.6f, 6.2f, 0.6f, steelCol, 0.0f);
                mb.addBoxMap(cx, 0.0f, cy + 6.5f, 0.6f, 6.2f, 0.6f, steelCol, 0.0f);
                mb.addBoxMap(cx, 5.8f, cy, 1.2f, 0.7f, 14.0f, hexLin("#9e2420"), 0.0f);
                sb.addSignBoard(cx - 0.8f, cy, 6.0f, 10.5f, 1.85f, -1.0f, 0.0f,
                                loc.signRowIndex, kSignRows, canopyDark);
            }
        } else if (!loc.clusterBuildingIndices.empty()) {
            // Extrude every building in cluster cleanly from OSM polygon
            for (int bi : loc.clusterBuildingIndices) {
                const bool isMain = (bi == loc.mainBuildingIndex);
                const int bFloors = isMain ? loc.floors
                                           : std::max(2, std::min(loc.floors - 1, 3));
                extrudeStyledPolygon(buildings[bi], bFloors, loc.style,
                                     QPointF(loc.pickup.eastM, loc.pickup.northM),
                                     loc.signRowIndex, isMain);
            }
            // KPC entrance gate arch + bilingual signboard at Raja S.C. Mullick Road entrance
            if (loc.id == QLatin1String("kpc_hospital")) {
                const float gx = 43.0f, gy = -349.0f;
                mb.addBoxMap(gx, 0.0f, gy - 4.8f, 0.9f, 4.8f, 0.9f, hospWall, 18.0f);
                mb.addBoxMap(gx, 0.0f, gy + 4.8f, 0.9f, 4.8f, 0.9f, hospWall, 18.0f);
                mb.addBoxMap(gx, 4.6f, gy, 1.1f, 0.75f, 11.2f, hospRedBand, 18.0f);
                sb.addSignBoard(gx - 0.65f, gy, 5.3f, 9.6f, 1.65f, -0.95f, 0.30f,
                                loc.signRowIndex, kSignRows, hospRedBand);
                mb.addRedCrossEmblem(gx - 0.70f, gy, 6.9f, 1.35f, -0.95f, 0.30f);
            }
        }

        // Paved driveway if snapped from > 60 m or KPC/Mall/Shelter apron
        if (loc.hasDriveway) {
            mb.addDrivewayRibbon(loc.drivewayStart, loc.drivewayEnd, 3.5f);
        }

        // Ground-level 15 m PickupZone beacon + ring visible from > 300 m!
        {
            const float px = loc.pickup.eastM;
            const float pz = -loc.pickup.northM;
            const LinCol ringCol = loc.pickup.isApproximate
                                       ? LinCol{0.96f, 0.65f, 0.12f, 0.85f}
                                       : LinCol{0.10f, 0.90f, 0.55f, 0.85f};
            const LinCol colCol = loc.pickup.isApproximate
                                      ? LinCol{0.96f, 0.65f, 0.12f, 0.24f}
                                      : LinCol{0.12f, 0.88f, 0.56f, 0.24f};
            constexpr int kSegs = 28;
            for (int s = 0; s < kSegs; ++s) {
                const float a0 = (2.0f * kPi * s) / kSegs;
                const float a1 = (2.0f * kPi * (s + 1)) / kSegs;
                const float c0 = std::cos(a0), s0 = std::sin(a0);
                const float c1 = std::cos(a1), s1 = std::sin(a1);
                // Flat glowing ring at y = 0.08 m (inner 14.3 m, outer 15.0 m)
                const float rIn = loc.pickup.radius - 0.70f;
                const float rOut = loc.pickup.radius;
                bb.addQuad(
                    {px + rIn * c0, 0.08f, pz + rIn * s0, 0, 1, 0, 0, 0, ringCol.r, ringCol.g, ringCol.b, ringCol.a},
                    {px + rOut * c0, 0.08f, pz + rOut * s0, 0, 1, 0, 1, 0, ringCol.r, ringCol.g, ringCol.b, ringCol.a},
                    {px + rOut * c1, 0.08f, pz + rOut * s1, 0, 1, 0, 1, 1, ringCol.r, ringCol.g, ringCol.b, ringCol.a},
                    {px + rIn * c1, 0.08f, pz + rIn * s1, 0, 1, 0, 0, 1, ringCol.r, ringCol.g, ringCol.b, ringCol.a});
                // Tall translucent beacon beam (visible from 350 m+!)
                const float beamR = 1.45f;
                const float beamH = 42.0f;
                bb.addQuad(
                    {px + beamR * c0, 0.10f, pz + beamR * s0, c0, 0, s0, 0, 0, colCol.r, colCol.g, colCol.b, colCol.a},
                    {px + beamR * c1, 0.10f, pz + beamR * s1, c1, 0, s1, 1, 0, colCol.r, colCol.g, colCol.b, colCol.a},
                    {px + beamR * 0.45f * c1, beamH, pz + beamR * 0.45f * s1, c1, 0, s1, 1, 1, colCol.r, colCol.g, colCol.b, 0.03f},
                    {px + beamR * 0.45f * c0, beamH, pz + beamR * 0.45f * s0, c0, 0, s0, 0, 1, colCol.r, colCol.g, colCol.b, 0.03f});
            }
        }
    }

    bldMesh.finalizeBounds();
    signMesh.finalizeBounds();
    beaconMesh.finalizeBounds();
    m_triangleCount = bldMesh.triangleCount() + signMesh.triangleCount() + beaconMesh.triangleCount();

    if (!m_buildingsGeo) {
        m_buildingsGeo = new TileGeometry();
        QJSEngine::setObjectOwnership(m_buildingsGeo, QJSEngine::CppOwnership);
    }
    m_buildingsGeo->setMeshData(bldMesh);

    if (!m_signageGeo) {
        m_signageGeo = new TileGeometry();
        QJSEngine::setObjectOwnership(m_signageGeo, QJSEngine::CppOwnership);
    }
    m_signageGeo->setMeshData(signMesh);

    if (!m_beaconsGeo) {
        m_beaconsGeo = new TileGeometry();
        QJSEngine::setObjectOwnership(m_beaconsGeo, QJSEngine::CppOwnership);
    }
    m_beaconsGeo->setMeshData(beaconMesh);
    m_beaconsGeo->setBounds(QVector3D(-6000.0f, -5.0f, -6000.0f), QVector3D(6000.0f, 80.0f, 6000.0f));
    m_beaconsGeo->update();

    updateDebugOutlines(mapData);

    qInfo() << "[LandmarkAudit] Built" << m_locations.size() << "audited landmarks & pickup beacons |"
            << m_triangleCount << "triangles";
}

void LandmarkAudit::updateDebugOutlines(const MapData &mapData) {
    struct LineV { float x, y, z, r, g, b, a; };
    std::vector<LineV> verts;
    auto pushLine = [&](float x0, float y0, float z0, float x1, float y1, float z1,
                        float r, float g, float b) {
        verts.push_back({x0, y0, z0, r, g, b, 1.0f});
        verts.push_back({x1, y1, z1, r, g, b, 1.0f});
    };

    const auto &buildings = mapData.buildings();
    for (size_t idx = 0; idx < m_locations.size(); ++idx) {
        const AuditedLocation &loc = m_locations[idx];
        const bool isSelected = (static_cast<int>(idx) == m_galleryIndex);
        const float fr = isSelected ? 1.0f : 0.25f;
        const float fg = isSelected ? 0.85f : 0.75f;
        const float fb = isSelected ? 0.15f : 0.95f;

        // Footprint outlines in gold/cyan
        for (int bi : loc.clusterBuildingIndices) {
            if (bi < 0 || bi >= buildings.size() || buildings[bi].rings.isEmpty()) continue;
            const QPolygonF &ring = buildings[bi].rings.front();
            for (int k = 0; k < ring.size(); ++k) {
                const QPointF &a = ring[k];
                const QPointF &b = ring[(k + 1) % ring.size()];
                pushLine(static_cast<float>(a.x()), 0.30f, -static_cast<float>(a.y()),
                         static_cast<float>(b.x()), 0.30f, -static_cast<float>(b.y()), fr, fg, fb);
                pushLine(static_cast<float>(a.x()), 12.0f, -static_cast<float>(a.y()),
                         static_cast<float>(b.x()), 12.0f, -static_cast<float>(b.y()), fr, fg, fb);
            }
        }
        // Pickup zone circle (15 m green) + vertical pole line
        const float px = loc.pickup.eastM;
        const float pz = -loc.pickup.northM;
        constexpr int kSegs = 24;
        for (int s = 0; s < kSegs; ++s) {
            const float a0 = (2.0f * kPi * s) / kSegs;
            const float a1 = (2.0f * kPi * (s + 1)) / kSegs;
            pushLine(px + loc.pickup.radius * std::cos(a0), 0.25f, pz + loc.pickup.radius * std::sin(a0),
                     px + loc.pickup.radius * std::cos(a1), 0.25f, pz + loc.pickup.radius * std::sin(a1),
                     0.15f, 1.0f, 0.35f);
        }
        pushLine(px, 0.25f, pz, px, 25.0f, pz, 0.15f, 1.0f, 0.35f);
    }

    if (!m_debugGeo) {
        m_debugGeo = new TileGeometry();
        QJSEngine::setObjectOwnership(m_debugGeo, QJSEngine::CppOwnership);
    }
    m_debugGeo->clear();
    if (!verts.empty()) {
        QByteArray bytes(reinterpret_cast<const char *>(verts.data()), static_cast<int>(verts.size() * sizeof(LineV)));
        m_debugGeo->setVertexData(bytes);
        m_debugGeo->setStride(sizeof(LineV));
        m_debugGeo->setPrimitiveType(QQuick3DGeometry::PrimitiveType::Lines);
        m_debugGeo->addAttribute(QQuick3DGeometry::Attribute::PositionSemantic, 0, QQuick3DGeometry::Attribute::F32Type);
        m_debugGeo->addAttribute(QQuick3DGeometry::Attribute::ColorSemantic, 3 * sizeof(float), QQuick3DGeometry::Attribute::F32Type);
        m_debugGeo->setBounds(QVector3D(-6000.0f, -5.0f, -6000.0f), QVector3D(6000.0f, 80.0f, 6000.0f));
    }
    m_debugGeo->update();
}

QQuick3DGeometry *LandmarkAudit::buildingsGeometry() const { return m_buildingsGeo; }
QQuick3DGeometry *LandmarkAudit::signageGeometry() const { return m_signageGeo; }
QQuick3DGeometry *LandmarkAudit::beaconsGeometry() const { return m_beaconsGeo; }
QQuick3DGeometry *LandmarkAudit::debugOutlineGeometry() const { return m_debugGeo; }

void LandmarkAudit::setGalleryIndex(int idx) {
    if (m_locations.empty()) return;
    const int n = static_cast<int>(m_locations.size());
    const int wrapped = ((idx % n) + n) % n;
    if (wrapped != m_galleryIndex) {
        m_galleryIndex = wrapped;
        if (m_mapDataRef) {
            updateDebugOutlines(*m_mapDataRef);
        }
        emit galleryChanged();
    }
}

void LandmarkAudit::nextGalleryLocation() {
    setGalleryIndex(m_galleryIndex + 1);
}

void LandmarkAudit::prevGalleryLocation() {
    setGalleryIndex(m_galleryIndex - 1);
}

QVariantMap LandmarkAudit::currentGalleryInfo() const {
    QVariantMap m;
    if (m_locations.empty()) return m;
    const AuditedLocation &l = m_locations[std::clamp(m_galleryIndex, 0, static_cast<int>(m_locations.size()) - 1)];
    m.insert(QStringLiteral("index"), m_galleryIndex);
    m.insert(QStringLiteral("count"), static_cast<int>(m_locations.size()));
    m.insert(QStringLiteral("id"), l.id);
    m.insert(QStringLiteral("name"), l.queryName);
    m.insert(QStringLiteral("displayName"), l.displayName);
    m.insert(QStringLiteral("status"), l.status);
    m.insert(QStringLiteral("warnReason"), l.warnReason);
    m.insert(QStringLiteral("howFound"), l.howFound);
    m.insert(QStringLiteral("osmId"), l.osmId);
    m.insert(QStringLiteral("eastM"), l.center.x());
    m.insert(QStringLiteral("northM"), l.center.y());
    m.insert(QStringLiteral("areaSqm"), l.totalAreaSqm);
    m.insert(QStringLiteral("floors"), l.floors);
    m.insert(QStringLiteral("style"), l.style);
    m.insert(QStringLiteral("roadName"), l.nearestRoadName);
    m.insert(QStringLiteral("roadDistM"), l.nearestRoadDistM);
    m.insert(QStringLiteral("pickupEastM"), l.pickup.eastM);
    m.insert(QStringLiteral("pickupNorthM"), l.pickup.northM);
    m.insert(QStringLiteral("isApproximate"), l.isApproximate);

    // Camera viewpoint ~60 m out from pickup/frontage side, framing pickup beacon + nameboard + facade
    float dirX = l.pickup.eastM - static_cast<float>(l.center.x());
    float dirZ = (-l.pickup.northM) - (-static_cast<float>(l.center.y()));
    float dirLen = std::hypot(dirX, dirZ);
    if (dirLen < 5.0f) {
        const float rad = l.facingYawDeg * kPi / 180.0f;
        dirX = std::sin(rad);
        dirZ = -std::cos(rad);
        dirLen = 1.0f;
    }
    const float ux = dirX / dirLen;
    const float uz = dirZ / dirLen;
    const float pickX = l.pickup.eastM;
    const float pickZ = -l.pickup.northM;
    const float camX = pickX + ux * 60.0f;
    const float camZ = pickZ + uz * 60.0f;
    const float camY = 18.0f;
    const float targetX = pickX - ux * 16.0f;
    const float targetZ = pickZ - uz * 16.0f;
    const float lookDx = targetX - camX;
    const float lookDz = targetZ - camZ;
    const float lookYaw = std::atan2(-lookDx, -lookDz) * kRadToDeg;
    const float lookPitch = std::atan2(4.0f - camY, std::hypot(lookDx, lookDz)) * kRadToDeg;

    m.insert(QStringLiteral("camX"), camX);
    m.insert(QStringLiteral("camY"), camY);
    m.insert(QStringLiteral("camZ"), camZ);
    m.insert(QStringLiteral("camYaw"), lookYaw);
    m.insert(QStringLiteral("camPitch"), lookPitch);
    return m;
}

QVariantList LandmarkAudit::pickupZones() const {
    QVariantList out;
    out.reserve(static_cast<int>(m_locations.size()));
    for (const AuditedLocation &l : m_locations) {
        QVariantMap z;
        z.insert(QStringLiteral("id"), l.pickup.id);
        z.insert(QStringLiteral("name"), l.queryName);
        z.insert(QStringLiteral("displayName"), l.displayName);
        z.insert(QStringLiteral("east_m"), l.pickup.eastM);
        z.insert(QStringLiteral("north_m"), l.pickup.northM);
        z.insert(QStringLiteral("worldX"), l.pickup.eastM);
        z.insert(QStringLiteral("worldZ"), -l.pickup.northM);
        z.insert(QStringLiteral("radius"), l.pickup.radius);
        z.insert(QStringLiteral("roadEdge"), l.pickup.roadEdgeIndex);
        z.insert(QStringLiteral("roadName"), l.pickup.roadName);
        z.insert(QStringLiteral("approximate"), l.pickup.isApproximate);
        out.push_back(z);
    }
    return out;
}

QVariantList LandmarkAudit::minimapMarkers() const {
    return pickupZones();
}

void LandmarkAudit::updatePlayerTrigger(float worldX, float worldY, float worldZ, float speedKmh, float dt) {
    if (std::abs(worldY) > 1.8f) {
        if (!m_activePickupName.isEmpty()) {
            m_activePickupName.clear();
            m_activePickupProgress = 0.0f;
            m_triggerDwell = 0.0f;
            m_triggerLastZone = -1;
            emit pickupStateChanged();
        }
        return;
    }

    int hitZone = -1;
    for (size_t i = 0; i < m_locations.size(); ++i) {
        const PickupZone &pz = m_locations[i].pickup;
        const float d = std::hypot(worldX - pz.eastM, worldZ - (-pz.northM));
        if (d <= pz.radius) {
            hitZone = static_cast<int>(i);
            break;
        }
    }

    if (hitZone < 0) {
        if (!m_activePickupName.isEmpty() || m_activePickupProgress > 0.0f) {
            m_activePickupName.clear();
            m_activePickupProgress = 0.0f;
            m_triggerDwell = 0.0f;
            m_triggerLastZone = -1;
            emit pickupStateChanged();
        }
        return;
    }

    const QString &name = m_locations[hitZone].queryName;
    if (hitZone != m_triggerLastZone) {
        m_triggerLastZone = hitZone;
        m_triggerDwell = 0.0f;
    }
    if (speedKmh < 20.0f) {
        m_triggerDwell = std::min(1.5f, m_triggerDwell + dt);
    } else {
        m_triggerDwell = std::max(0.0f, m_triggerDwell - dt * 0.5f);
    }
    const float prog = m_triggerDwell / 1.5f;
    if (name != m_activePickupName || std::abs(prog - m_activePickupProgress) > 0.02f) {
        m_activePickupName = name;
        m_activePickupProgress = prog;
        emit pickupStateChanged();
    }
}
