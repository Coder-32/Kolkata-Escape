#include "GeometryBuilders.h"
#include "CampusBuilder.h"
#include "earcut.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace {

constexpr float kPi = 3.14159265358979323846f;

struct LinearColor {
    float r, g, b, a;
};

float srgbToLinear(float c) {
    return (c <= 0.04045f) ? (c / 12.92f) : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

LinearColor toLinear(const QColor &c) {
    return {
        srgbToLinear(static_cast<float>(c.redF())),
        srgbToLinear(static_cast<float>(c.greenF())),
        srgbToLinear(static_cast<float>(c.blueF())),
        static_cast<float>(c.alphaF())
    };
}

LinearColor toLinearHex(const char *hex) {
    return toLinear(QColor(hex));
}

void emitOrientedQuad(MeshData &mesh,
                      const VertexPNColor &v0,
                      const VertexPNColor &v1,
                      const VertexPNColor &v2,
                      const VertexPNColor &v3) {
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
    const float dotN = cx * v0.nx + cy * v0.ny + cz * v0.nz;

    if (dotN >= 0.0f) {
        mesh.addTriangle(base + 0, base + 1, base + 2);
        mesh.addTriangle(base + 0, base + 2, base + 3);
    } else {
        mesh.addTriangle(base + 0, base + 2, base + 1);
        mesh.addTriangle(base + 0, base + 3, base + 2);
    }
}

void emitRibbonSegment(MeshData &mesh,
                       float ax, float ay,
                       float bx, float by,
                       float yElev,
                       float halfWidth,
                       const LinearColor &col,
                       bool addCaps,
                       float uvScaleMeters = 2.0f,
                       int capSegments = 10) {
    const float dx = bx - ax;
    const float dy = by - ay;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-4f) return;

    const float dirX = dx / len;
    const float dirZ = -dy / len;
    const float px = -dirZ * halfWidth;
    const float pz = dirX * halfWidth;

    const float ax3 = ax;
    const float az3 = -ay;
    const float bx3 = bx;
    const float bz3 = -by;

    const float uLen = len / uvScaleMeters;
    const float vHalf = halfWidth / uvScaleMeters;

    const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
    mesh.addVertex({ax3 - px, yElev, az3 - pz, 0.0f, 1.0f, 0.0f, 0.0f, -vHalf, col.r, col.g, col.b, col.a});
    mesh.addVertex({ax3 + px, yElev, az3 + pz, 0.0f, 1.0f, 0.0f, 0.0f,  vHalf, col.r, col.g, col.b, col.a});
    mesh.addVertex({bx3 + px, yElev, bz3 + pz, 0.0f, 1.0f, 0.0f, uLen,  vHalf, col.r, col.g, col.b, col.a});
    mesh.addVertex({bx3 - px, yElev, bz3 - pz, 0.0f, 1.0f, 0.0f, uLen, -vHalf, col.r, col.g, col.b, col.a});

    mesh.addTriangle(base + 0, base + 1, base + 2);
    mesh.addTriangle(base + 0, base + 2, base + 3);

    if (addCaps) {
        const float capY = yElev - 0.0001f;
        auto addDisc = [&](float cx, float cz) {
            const uint32_t centerIdx = static_cast<uint32_t>(mesh.vertices.size());
            mesh.addVertex({cx, capY, cz, 0.0f, 1.0f, 0.0f,
                            cx / uvScaleMeters, -cz / uvScaleMeters,
                            col.r, col.g, col.b, col.a});
            for (int i = 0; i <= capSegments; ++i) {
                const float angle = (2.0f * kPi * i) / static_cast<float>(capSegments);
                const float vx = cx + halfWidth * std::cos(angle);
                const float vz = cz - halfWidth * std::sin(angle);
                mesh.addVertex({vx, capY, vz, 0.0f, 1.0f, 0.0f,
                                vx / uvScaleMeters, -vz / uvScaleMeters,
                                col.r, col.g, col.b, col.a});
            }
            for (int i = 0; i < capSegments; ++i) {
                mesh.addTriangle(centerIdx, centerIdx + 1 + i, centerIdx + 2 + i);
            }
        };
        addDisc(ax3, az3);
        addDisc(bx3, bz3);
    }
}

void emitDashedLine(MeshData &mesh,
                    float ax, float ay,
                    float bx, float by,
                    float yElev,
                    float halfWidth,
                    float dashLen,
                    float gapLen,
                    const LinearColor &col) {
    const float dx = bx - ax;
    const float dy = by - ay;
    const float totalLen = std::sqrt(dx * dx + dy * dy);
    if (totalLen < 0.25f) return;

    const float ux = dx / totalLen;
    const float uy = dy / totalLen;
    const float cycle = dashLen + gapLen;

    for (float t = 0.0f; t < totalLen; t += cycle) {
        const float tEnd = std::min(t + dashLen, totalLen);
        if (tEnd - t < 0.20f) break;
        emitRibbonSegment(mesh,
                          ax + ux * t, ay + uy * t,
                          ax + ux * tEnd, ay + uy * tEnd,
                          yElev, halfWidth, col, false, 1.0f);
    }
}

double cleanSignedArea(const std::vector<std::array<double, 2>> &ring) {
    const size_t n = ring.size();
    if (n < 3) return 0.0;
    double sum = 0.0;
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        sum += (ring[j][0] * ring[i][1]) - (ring[i][0] * ring[j][1]);
    }
    return 0.5 * sum;
}

std::vector<std::vector<std::array<double, 2>>> prepareEarcutPolygon(const QVector<QPolygonF> &rings,
                                                                     bool enforceOrientation) {
    std::vector<std::vector<std::array<double, 2>>> out;
    out.reserve(rings.size());

    for (int r = 0; r < rings.size(); ++r) {
        const QPolygonF &ring = rings[r];
        std::vector<std::array<double, 2>> pts;
        pts.reserve(ring.size());

        for (const QPointF &p : ring) {
            if (!pts.empty() && std::abs(pts.back()[0] - p.x()) < 1e-5 &&
                std::abs(pts.back()[1] - p.y()) < 1e-5) {
                continue;
            }
            pts.push_back({p.x(), p.y()});
        }
        if (pts.size() > 1 && std::abs(pts.front()[0] - pts.back()[0]) < 1e-5 &&
            std::abs(pts.front()[1] - pts.back()[1]) < 1e-5) {
            pts.pop_back();
        }
        if (pts.size() < 3) continue;

        if (enforceOrientation) {
            const double area = cleanSignedArea(pts);
            if (std::abs(area) < 1e-6) continue;
            const bool wantCCW = (r == 0);
            if ((wantCCW && area < 0.0) || (!wantCCW && area > 0.0)) {
                std::reverse(pts.begin(), pts.end());
            }
        }
        out.push_back(std::move(pts));
    }
    return out;
}

void emitFlatEarcutPolygon(MeshData &mesh,
                           const QVector<QPolygonF> &rings,
                           float yElev,
                           const LinearColor &col,
                           float uvScaleMeters = 4.0f) {
    auto poly = prepareEarcutPolygon(rings, true);
    if (poly.empty()) return;

    const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
    std::vector<std::array<float, 2>> flat2D;
    for (const auto &ring : poly) {
        for (const auto &p : ring) {
            const float x = static_cast<float>(p[0]);
            const float y = static_cast<float>(p[1]);
            flat2D.push_back({x, y});
            mesh.addVertex({x, yElev, -y, 0.0f, 1.0f, 0.0f,
                            x / uvScaleMeters, y / uvScaleMeters,
                            col.r, col.g, col.b, col.a});
        }
    }

    const std::vector<uint32_t> triIdx = mapbox::earcut<uint32_t>(poly);
    for (size_t i = 0; i + 2 < triIdx.size(); i += 3) {
        uint32_t i0 = triIdx[i];
        uint32_t i1 = triIdx[i + 1];
        uint32_t i2 = triIdx[i + 2];

        const auto &p0 = flat2D[i0];
        const auto &p1 = flat2D[i1];
        const auto &p2 = flat2D[i2];
        const float crossY = (p1[0] - p0[0]) * (p2[1] - p0[1]) - (p1[1] - p0[1]) * (p2[0] - p0[0]);
        if (crossY < 0.0f) {
            std::swap(i1, i2);
        }
        mesh.addTriangle(base + i0, base + i1, base + i2);
    }
}

float roadWidthForEdge(const RoadEdge &edge) {
    if (edge.lanes > 0) {
        return static_cast<float>(edge.lanes) * 3.3f;
    }
    switch (edge.highwayType) {
    case HighwayType::MotorwayTrunk:
        return 14.0f;
    case HighwayType::Primary:
        return 12.0f;
    case HighwayType::Secondary:
        return 9.0f;
    case HighwayType::Tertiary:
        return 7.0f;
    case HighwayType::Residential:
        return 5.0f;
    case HighwayType::Other:
    default:
        if (edge.highway.endsWith("_link")) return 5.5f;
        if (edge.highway == "unclassified") return 5.0f;
        return 3.0f;
    }
}

int roadPriorityTier(HighwayType ht) {
    switch (ht) {
    case HighwayType::MotorwayTrunk: return 5;
    case HighwayType::Primary:       return 4;
    case HighwayType::Secondary:     return 3;
    case HighwayType::Tertiary:      return 2;
    case HighwayType::Residential:   return 1;
    case HighwayType::Other:
    default:                         return 0;
    }
}

float pointToSegDist2D(float px, float py, float ax, float ay, float bx, float by) {
    const float dx = bx - ax;
    const float dy = by - ay;
    const float lenSq = dx * dx + dy * dy;
    if (lenSq < 1e-8f) {
        return std::hypot(px - ax, py - ay);
    }
    const float t = std::clamp(((px - ax) * dx + (py - ay) * dy) / lenSq, 0.0f, 1.0f);
    return std::hypot(px - (ax + t * dx), py - (ay + t * dy));
}

float segToSegDist2D(float a0x, float a0y, float a1x, float a1y,
                     float b0x, float b0y, float b1x, float b1y) {
    // Check endpoint-to-segment distances & intersection
    auto cross = [](float ax, float ay, float bx, float by) { return ax * by - ay * bx; };
    const float d1 = cross(b1x - b0x, b1y - b0y, a0x - b0x, a0y - b0y);
    const float d2 = cross(b1x - b0x, b1y - b0y, a1x - b0x, a1y - b0y);
    const float d3 = cross(a1x - a0x, a1y - a0y, b0x - a0x, b0y - a0y);
    const float d4 = cross(a1x - a0x, a1y - a0y, b1x - a0x, b1y - a0y);
    if (((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) &&
        ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0))) {
        return 0.0f;
    }
    return std::min({
        pointToSegDist2D(a0x, a0y, b0x, b0y, b1x, b1y),
        pointToSegDist2D(a1x, a1y, b0x, b0y, b1x, b1y),
        pointToSegDist2D(b0x, b0y, a0x, a0y, a1x, a1y),
        pointToSegDist2D(b1x, b1y, a0x, a0y, a1x, a1y)
    });
}

} // namespace

void MeshData::addVertex(const VertexPNColor &v) {
    vertices.push_back(v);
    if (!hasBounds) {
        boundsMin = QVector3D(v.x, v.y, v.z);
        boundsMax = boundsMin;
        hasBounds = true;
    } else {
        boundsMin.setX(std::min(boundsMin.x(), v.x));
        boundsMin.setY(std::min(boundsMin.y(), v.y));
        boundsMin.setZ(std::min(boundsMin.z(), v.z));
        boundsMax.setX(std::max(boundsMax.x(), v.x));
        boundsMax.setY(std::max(boundsMax.y(), v.y));
        boundsMax.setZ(std::max(boundsMax.z(), v.z));
    }
}

void MeshData::addTriangle(uint32_t i0, uint32_t i1, uint32_t i2) {
    indices.push_back(i0);
    indices.push_back(i1);
    indices.push_back(i2);
}

void MeshData::finalizeBounds() {
    if (!hasBounds) {
        boundsMin = QVector3D(0.0f, 0.0f, 0.0f);
        boundsMax = QVector3D(0.0f, 0.0f, 0.0f);
    }
}

namespace GeometryBuilders {

MeshData buildGroundMesh(const QRectF &worldBounds) {
    MeshData mesh;
    const QRectF expanded = worldBounds.isValid()
                                ? worldBounds.adjusted(-4500.0, -4500.0, 4500.0, 4500.0)
                                : QRectF(-10000.0, -10000.0, 20000.0, 20000.0);

    const float minX = static_cast<float>(expanded.left());
    const float maxX = static_cast<float>(expanded.right());
    const float minY = static_cast<float>(expanded.top());
    const float maxY = static_cast<float>(expanded.bottom());
    const float minZ = -maxY;
    const float maxZ = -minY;
    const float y = -0.08f;

    // UVs in world meters directly so CustomMaterial scales cleanly
    mesh.addVertex({minX, y, minZ, 0.0f, 1.0f, 0.0f, minX, maxY, 1.0f, 1.0f, 1.0f, 1.0f});
    mesh.addVertex({minX, y, maxZ, 0.0f, 1.0f, 0.0f, minX, minY, 1.0f, 1.0f, 1.0f, 1.0f});
    mesh.addVertex({maxX, y, maxZ, 0.0f, 1.0f, 0.0f, maxX, minY, 1.0f, 1.0f, 1.0f, 1.0f});
    mesh.addVertex({maxX, y, minZ, 0.0f, 1.0f, 0.0f, maxX, maxY, 1.0f, 1.0f, 1.0f, 1.0f});

    mesh.addTriangle(0, 1, 2);
    mesh.addTriangle(0, 2, 3);
    mesh.finalizeBounds();
    return mesh;
}

MeshData buildRoadMesh(const MapData &data, const ElevationSystem &elevation, const TileContent &tile) {
    MeshData mesh;
    const auto &edges = data.edges();
    const LinearColor white{1.0f, 1.0f, 1.0f, 1.0f};

    mesh.vertices.reserve(tile.roadSegments.size() * 28);
    mesh.indices.reserve(tile.roadSegments.size() * 64);

    for (const auto &seg : tile.roadSegments) {
        if (elevation.isElevatedOrRampEdge(seg.first)) continue;
        const RoadEdge &edge = edges[seg.first];
        const QPointF &p0 = edge.points[seg.second];
        const QPointF &p1 = edge.points[seg.second + 1];

        const float width = roadWidthForEdge(edge);
        const int tier = roadPriorityTier(edge.highwayType);
        const float microOffset = static_cast<float>(seg.first % 5) * 0.00006f;
        const float yRoad = 0.02f + static_cast<float>(tier) * 0.0004f + microOffset;

        emitRibbonSegment(mesh,
                          static_cast<float>(p0.x()), static_cast<float>(p0.y()),
                          static_cast<float>(p1.x()), static_cast<float>(p1.y()),
                          yRoad, width * 0.5f, white, true, 2.0f, 10);
    }

    mesh.finalizeBounds();
    return mesh;
}

MeshData buildFootpathMesh(const MapData &data, const ElevationSystem &elevation, const QHash<qint64, int> &nodeDegrees, const TileContent &tile) {
    MeshData mesh;
    const auto &edges = data.edges();
    const auto &buildings = data.buildings();
    const auto &grid = data.grid();
    const LinearColor white{1.0f, 1.0f, 1.0f, 1.0f};
    const LinearColor kerbTop{0.94f, 0.93f, 0.91f, 1.0f};
    const LinearColor kerbBot{0.66f, 0.65f, 0.63f, 1.0f};
    const LinearColor apronCol{0.95f, 0.94f, 0.92f, 1.0f};

    constexpr float kKerbBottomY = 0.02f;
    constexpr float kKerbTopY = 0.17f; // 0.15 m raised kerb
    constexpr float kGroundY = -0.08f;
    constexpr float kApronY = -0.05f;
    constexpr float kSpanLen = 8.0f;

    std::array<std::vector<uint32_t>, 2> bucketIndices; // 0 = footpath/kerb, 1 = roadside concrete apron
    std::array<QVector3D, 2> subMin;
    std::array<QVector3D, 2> subMax;
    std::array<bool, 2> subHasBounds{};

    auto addQuadSub = [&](int slot,
                          const VertexPNColor &v0,
                          const VertexPNColor &v1,
                          const VertexPNColor &v2,
                          const VertexPNColor &v3) {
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
        const float dotN = cx * v0.nx + cy * v0.ny + cz * v0.nz;

        auto pushTri = [&](uint32_t a, uint32_t b, uint32_t c) {
            bucketIndices[slot].push_back(a);
            bucketIndices[slot].push_back(b);
            bucketIndices[slot].push_back(c);
        };
        if (dotN >= 0.0f) {
            pushTri(base + 0, base + 1, base + 2);
            pushTri(base + 0, base + 2, base + 3);
        } else {
            pushTri(base + 0, base + 2, base + 1);
            pushTri(base + 0, base + 3, base + 2);
        }

        for (uint32_t vi : {base, base + 1, base + 2, base + 3}) {
            const auto &v = mesh.vertices[vi];
            if (!subHasBounds[slot]) {
                subMin[slot] = QVector3D(v.x, v.y, v.z);
                subMax[slot] = subMin[slot];
                subHasBounds[slot] = true;
            } else {
                subMin[slot].setX(std::min(subMin[slot].x(), v.x));
                subMin[slot].setY(std::min(subMin[slot].y(), v.y));
                subMin[slot].setZ(std::min(subMin[slot].z(), v.z));
                subMax[slot].setX(std::max(subMax[slot].x(), v.x));
                subMax[slot].setY(std::max(subMax[slot].y(), v.y));
                subMax[slot].setZ(std::max(subMax[slot].z(), v.z));
            }
        }
    };

    for (const auto &seg : tile.roadSegments) {
        if (elevation.isElevatedOrRampEdge(seg.first)) continue;
        const RoadEdge &edge = edges[seg.first];
        if (edge.bridge || edge.tunnel) continue;

        float targetFw = 0.0f;
        switch (edge.highwayType) {
        case HighwayType::Primary:     targetFw = 2.4f; break;
        case HighwayType::Secondary:   targetFw = 2.1f; break;
        case HighwayType::Tertiary:    targetFw = 1.8f; break;
        case HighwayType::Residential: targetFw = 1.5f; break;
        default: break;
        }
        const float apronTarget = (edge.highwayType == HighwayType::Other && edge.highway != "unclassified") ? 1.8f : 3.2f;

        const QPointF &p0 = edge.points[seg.second];
        const QPointF &p1 = edge.points[seg.second + 1];
        const float ax = static_cast<float>(p0.x());
        const float ay = static_cast<float>(p0.y());
        const float bx = static_cast<float>(p1.x());
        const float by = static_cast<float>(p1.y());

        const float dx = bx - ax;
        const float dy = by - ay;
        const float rawLen = std::sqrt(dx * dx + dy * dy);
        if (rawLen < 1.2f) continue;

        const float ux = dx / rawLen;
        const float uy = dy / rawLen;
        const float hw = roadWidthForEdge(edge) * 0.5f;

        // Compact trim at 3+ way intersections so crossing streets stay clean without breaking long blocks
        float trim0 = 0.0f;
        float trim1 = 0.0f;
        if (seg.second == 0 && nodeDegrees.value(edge.fromNode, 1) >= 3) {
            trim0 = std::min(rawLen * 0.25f, std::min(hw * 0.65f, 3.5f));
        }
        if (seg.second + 1 == edge.points.size() - 1 && nodeDegrees.value(edge.toNode, 1) >= 3) {
            trim1 = std::min(rawLen * 0.25f, std::min(hw * 0.65f, 3.5f));
        }
        const float availLen = rawLen - trim0 - trim1;
        if (availLen < 1.0f) continue;

        // Query nearby buildings & crossing roads once for this segment
        const float searchPad = hw + targetFw + apronTarget + 2.0f;
        QRectF searchRect(std::min(ax, bx) - searchPad, std::min(ay, by) - searchPad,
                          std::abs(bx - ax) + searchPad * 2.0f, std::abs(by - ay) + searchPad * 2.0f);
        int minCx, maxCx, minCy, maxCy;
        grid.getCellRange(searchRect, minCx, maxCx, minCy, maxCy);

        std::vector<int> nearBlds;
        std::vector<int> nearRoads;
        for (int cy = minCy; cy <= maxCy; ++cy) {
            for (int cx = minCx; cx <= maxCx; ++cx) {
                const int cellIdx = cy * grid.cols + cx;
                for (int bi : grid.buildingCells[cellIdx]) {
                    if (buildings[bi].bounds.intersects(searchRect)) {
                        nearBlds.push_back(bi);
                    }
                }
                for (int ri : grid.roadCells[cellIdx]) {
                    if (ri != seg.first && edges[ri].bounds.intersects(searchRect)) {
                        nearRoads.push_back(ri);
                    }
                }
            }
        }
        std::sort(nearBlds.begin(), nearBlds.end());
        nearBlds.erase(std::unique(nearBlds.begin(), nearBlds.end()), nearBlds.end());
        std::sort(nearRoads.begin(), nearRoads.end());
        nearRoads.erase(std::unique(nearRoads.begin(), nearRoads.end()), nearRoads.end());

        // Subdivide segment into ~8 m spans so local crossing alleys or close corners don't erase the whole block
        const int numSpans = std::max(1, static_cast<int>(std::ceil(availLen / kSpanLen)));
        const float spanStep = availLen / static_cast<float>(numSpans);

        for (int sp = 0; sp < numSpans; ++sp) {
            const float t0 = trim0 + static_cast<float>(sp) * spanStep;
            const float t1 = trim0 + static_cast<float>(sp + 1) * spanStep;
            const float q0x = ax + ux * t0;
            const float q0y = ay + uy * t0;
            const float q1x = ax + ux * t1;
            const float q1y = ay + uy * t1;
            const float qLen = t1 - t0;
            const float midX = 0.5f * (q0x + q1x);
            const float midY = 0.5f * (q0y + q1y);

            for (int side : {1, -1}) {
                const float px = -uy * static_cast<float>(side);
                const float py = ux * static_cast<float>(side);

                // Closest building setback on this side of this local span
                float minBldDist = 1e6f;
                for (int bi : nearBlds) {
                    const Building &bld = buildings[bi];
                    if (bld.rings.isEmpty()) continue;
                    const QPolygonF &outer = bld.rings[0];
                    const int nPts = outer.size();
                    for (int k = 0; k < nPts; ++k) {
                        const QPointF &ba = outer[k];
                        const QPointF &bb = outer[(k + 1) % nPts];
                        const float emx = 0.5f * static_cast<float>(ba.x() + bb.x());
                        const float emy = 0.5f * static_cast<float>(ba.y() + bb.y());
                        if ((emx - midX) * px + (emy - midY) * py <= 0.0f) continue;

                        const float d = segToSegDist2D(
                            q0x, q0y, q1x, q1y,
                            static_cast<float>(ba.x()), static_cast<float>(ba.y()),
                            static_cast<float>(bb.x()), static_cast<float>(bb.y()));
                        minBldDist = std::min(minBldDist, d);
                    }
                }

                // Nearest crossing/parallel road clearance along this span's shoulder center
                auto hasRoadConflict = [&](float centerOff, float stripHalfW) -> bool {
                    const float c0x = q0x + px * centerOff;
                    const float c0y = q0y + py * centerOff;
                    const float c1x = q1x + px * centerOff;
                    const float c1y = q1y + py * centerOff;
                    for (int ri : nearRoads) {
                        const RoadEdge &other = edges[ri];
                        const float otherHw = roadWidthForEdge(other) * 0.5f;
                        const auto &opts = other.points;
                        for (int s = 0; s + 1 < opts.size(); ++s) {
                            const float d = segToSegDist2D(
                                c0x, c0y, c1x, c1y,
                                static_cast<float>(opts[s].x()), static_cast<float>(opts[s].y()),
                                static_cast<float>(opts[s + 1].x()), static_cast<float>(opts[s + 1].y()));
                            if (d < otherHw + stripHalfW) {
                                return true;
                            }
                        }
                    }
                    return false;
                };

                float usedFw = 0.0f;
                const float availableSetback = minBldDist - hw;
                if (targetFw > 0.0f && availableSetback >= 1.05f) {
                    const float candidateFw = std::min(targetFw, availableSetback - 0.05f);
                    if (!hasRoadConflict(hw + candidateFw * 0.5f, candidateFw * 0.35f + 0.25f)) {
                        usedFw = candidateFw;
                        const float inner0x = q0x + px * hw,            inner0y = q0y + py * hw;
                        const float inner1x = q1x + px * hw,            inner1y = q1y + py * hw;
                        const float outer0x = q0x + px * (hw + usedFw), outer0y = q0y + py * (hw + usedFw);
                        const float outer1x = q1x + px * (hw + usedFw), outer1y = q1y + py * (hw + usedFw);

                        const float uEnd = qLen / 2.0f;
                        const float vWidth = usedFw / 2.0f;

                        // Raised pavement surface (y = 0.17 m)
                        addQuadSub(0,
                                   {inner0x, kKerbTopY, -inner0y, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f,   white.r, white.g, white.b, 1.0f},
                                   {outer0x, kKerbTopY, -outer0y, 0.0f, 1.0f, 0.0f, 0.0f, vWidth, white.r, white.g, white.b, 1.0f},
                                   {outer1x, kKerbTopY, -outer1y, 0.0f, 1.0f, 0.0f, uEnd, vWidth, white.r, white.g, white.b, 1.0f},
                                   {inner1x, kKerbTopY, -inner1y, 0.0f, 1.0f, 0.0f, uEnd, 0.0f,   white.r, white.g, white.b, 1.0f});

                        // Crisp 0.15 m inner kerb vertical face facing road
                        const float knx = -px;
                        const float knz = py;
                        addQuadSub(0,
                                   {inner0x, kKerbBottomY, -inner0y, knx, 0.0f, knz, 0.0f, 0.12f, kerbBot.r, kerbBot.g, kerbBot.b, 1.0f},
                                   {inner1x, kKerbBottomY, -inner1y, knx, 0.0f, knz, uEnd, 0.12f, kerbBot.r, kerbBot.g, kerbBot.b, 1.0f},
                                   {inner1x, kKerbTopY,    -inner1y, knx, 0.0f, knz, uEnd, 0.22f, kerbTop.r, kerbTop.g, kerbTop.b, 1.0f},
                                   {inner0x, kKerbTopY,    -inner0y, knx, 0.0f, knz, 0.0f, 0.22f, kerbTop.r, kerbTop.g, kerbTop.b, 1.0f});

                        // Outer kerb drop face to ground/apron
                        const float onx = px;
                        const float onz = -py;
                        addQuadSub(0,
                                   {outer0x, kGroundY,  -outer0y, onx, 0.0f, onz, 0.0f, 0.12f, kerbBot.r, kerbBot.g, kerbBot.b, 1.0f},
                                   {outer1x, kGroundY,  -outer1y, onx, 0.0f, onz, uEnd, 0.12f, kerbBot.r, kerbBot.g, kerbBot.b, 1.0f},
                                   {outer1x, kKerbTopY, -outer1y, onx, 0.0f, onz, uEnd, 0.22f, kerbTop.r, kerbTop.g, kerbTop.b, 1.0f},
                                   {outer0x, kKerbTopY, -outer0y, onx, 0.0f, onz, 0.0f, 0.22f, kerbTop.r, kerbTop.g, kerbTop.b, 1.0f});

                        // End caps on first/last span when trimmed
                        if (sp == 0 && trim0 > 0.0f) {
                            addQuadSub(0,
                                       {inner0x, kKerbBottomY, -inner0y, -ux, 0.0f, uy, 0.0f,   0.12f, kerbBot.r, kerbBot.g, kerbBot.b, 1.0f},
                                       {outer0x, kKerbBottomY, -outer0y, -ux, 0.0f, uy, vWidth, 0.12f, kerbBot.r, kerbBot.g, kerbBot.b, 1.0f},
                                       {outer0x, kKerbTopY,    -outer0y, -ux, 0.0f, uy, vWidth, 0.22f, kerbTop.r, kerbTop.g, kerbTop.b, 1.0f},
                                       {inner0x, kKerbTopY,    -inner0y, -ux, 0.0f, uy, 0.0f,   0.22f, kerbTop.r, kerbTop.g, kerbTop.b, 1.0f});
                        }
                        if (sp == numSpans - 1 && trim1 > 0.0f) {
                            addQuadSub(0,
                                       {inner1x, kKerbBottomY, -inner1y, ux, 0.0f, -uy, 0.0f,   0.12f, kerbBot.r, kerbBot.g, kerbBot.b, 1.0f},
                                       {outer1x, kKerbBottomY, -outer1y, ux, 0.0f, -uy, vWidth, 0.12f, kerbBot.r, kerbBot.g, kerbBot.b, 1.0f},
                                       {outer1x, kKerbTopY,    -outer1y, ux, 0.0f, -uy, vWidth, 0.22f, kerbTop.r, kerbTop.g, kerbTop.b, 1.0f},
                                       {inner1x, kKerbTopY,    -inner1y, ux, 0.0f, -uy, 0.0f,   0.22f, kerbTop.r, kerbTop.g, kerbTop.b, 1.0f});
                        }
                    }
                }

                // Lighter concrete hard-surface paving/apron outside the footpath (or road edge) up to nearby buildings
                const float apronStart = hw + usedFw;
                const float remainingSetback = minBldDist - apronStart;
                const float apronW = std::min(apronTarget, std::max(0.0f, remainingSetback - 0.05f));
                if (apronW >= 0.55f && !hasRoadConflict(apronStart + apronW * 0.5f, apronW * 0.35f + 0.15f)) {
                    const float aInner0x = q0x + px * apronStart,          aInner0y = q0y + py * apronStart;
                    const float aInner1x = q1x + px * apronStart,          aInner1y = q1y + py * apronStart;
                    const float aOuter0x = q0x + px * (apronStart + apronW), aOuter0y = q0y + py * (apronStart + apronW);
                    const float aOuter1x = q1x + px * (apronStart + apronW), aOuter1y = q1y + py * (apronStart + apronW);

                    const float uApron = qLen / 3.0f;
                    const float vApron = apronW / 3.0f;
                    addQuadSub(1,
                               {aInner0x, kApronY, -aInner0y, 0.0f, 1.0f, 0.0f, 0.0f,   0.0f,   apronCol.r, apronCol.g, apronCol.b, 1.0f},
                               {aOuter0x, kApronY, -aOuter0y, 0.0f, 1.0f, 0.0f, 0.0f,   vApron, apronCol.r, apronCol.g, apronCol.b, 1.0f},
                               {aOuter1x, kApronY, -aOuter1y, 0.0f, 1.0f, 0.0f, uApron, vApron, apronCol.r, apronCol.g, apronCol.b, 1.0f},
                               {aInner1x, kApronY, -aInner1y, 0.0f, 1.0f, 0.0f, uApron, 0.0f,   apronCol.r, apronCol.g, apronCol.b, 1.0f});
                }
            }
        }
    }

    if (mesh.vertices.empty()) {
        return mesh;
    }

    mesh.subsets.resize(2);
    for (int s = 0; s < 2; ++s) {
        const uint32_t offset = static_cast<uint32_t>(mesh.indices.size());
        if (bucketIndices[s].empty()) {
            mesh.indices.push_back(0);
            mesh.indices.push_back(0);
            mesh.indices.push_back(0);
            const auto &v0 = mesh.vertices[0];
            const QVector3D p(v0.x, v0.y, v0.z);
            mesh.subsets[s] = {offset, 3, p, p};
        } else {
            mesh.indices.insert(mesh.indices.end(), bucketIndices[s].begin(), bucketIndices[s].end());
            mesh.subsets[s] = {offset, static_cast<uint32_t>(bucketIndices[s].size()), subMin[s], subMax[s]};
        }
    }

    mesh.finalizeBounds();
    return mesh;
}

MeshData buildRoadMarkingMesh(const MapData &data, const ElevationSystem &elevation, const TileContent &tile) {
    MeshData mesh;
    const auto &edges = data.edges();
    const auto &sigPoints = data.trafficSignals();
    const auto &grid = data.grid();

    const LinearColor whitePaint = toLinearHex("#e5e4dc");
    const LinearColor yellowPaint = toLinearHex("#d8b44c");
    const LinearColor ironOuter = toLinearHex("#1d1e20");
    const LinearColor ironInner = toLinearHex("#2d2f33");
    const LinearColor patchDark = toLinearHex("#242426");
    const LinearColor patchMid = toLinearHex("#2e2d2b");

    auto emitDisc = [&](float cx, float cy, float yElev, float radius, int sides, const LinearColor &col) {
        const uint32_t centerIdx = static_cast<uint32_t>(mesh.vertices.size());
        mesh.addVertex({cx, yElev, -cy, 0.0f, 1.0f, 0.0f, 0.5f, 0.5f, col.r, col.g, col.b, 1.0f});
        for (int i = 0; i <= sides; ++i) {
            const float a = (2.0f * kPi * i) / static_cast<float>(sides);
            const float vx = cx + radius * std::cos(a);
            const float vz = -cy - radius * std::sin(a);
            mesh.addVertex({vx, yElev, vz, 0.0f, 1.0f, 0.0f, 0.5f, 0.5f, col.r, col.g, col.b, 1.0f});
        }
        for (int i = 0; i < sides; ++i) {
            mesh.addTriangle(centerIdx, centerIdx + 1 + i, centerIdx + 2 + i);
        }
    };

    for (const auto &seg : tile.roadSegments) {
        if (elevation.isElevatedOrRampEdge(seg.first)) continue;
        const RoadEdge &edge = edges[seg.first];
        const auto ht = edge.highwayType;

        const QPointF &p0 = edge.points[seg.second];
        const QPointF &p1 = edge.points[seg.second + 1];
        const float ax = static_cast<float>(p0.x());
        const float ay = static_cast<float>(p0.y());
        const float bx = static_cast<float>(p1.x());
        const float by = static_cast<float>(p1.y());

        const float dx = bx - ax;
        const float dy = by - ay;
        const float len = std::sqrt(dx * dx + dy * dy);
        if (len < 0.5f) continue;

        const float hw = roadWidthForEdge(edge) * 0.5f;
        const int tier = roadPriorityTier(ht);
        const float yMark = 0.0252f + static_cast<float>(tier) * 0.0004f;
        const float ux = dx / len;
        const float uy = dy / len;
        const float px = -uy;
        const float py = ux;

        // 1. Lane markings (primary / secondary / motorway)
        if (ht == HighwayType::MotorwayTrunk ||
            ht == HighwayType::Primary ||
            ht == HighwayType::Secondary) {
            const LinearColor &centerCol = (ht == HighwayType::Secondary) ? whitePaint : yellowPaint;
            emitDashedLine(mesh, ax, ay, bx, by, yMark, 0.09f, 3.0f, 4.0f, centerCol);

            const float edgeOff = std::max(0.5f, hw - 0.35f);
            emitRibbonSegment(mesh, ax + px * edgeOff, ay + py * edgeOff,
                              bx + px * edgeOff, by + py * edgeOff,
                              yMark, 0.07f, whitePaint, false, 1.0f);
            emitRibbonSegment(mesh, ax - px * edgeOff, ay - py * edgeOff,
                              bx - px * edgeOff, by - py * edgeOff,
                              yMark, 0.07f, whitePaint, false, 1.0f);
        }

        // 2. Occasional road patches & manhole covers (skip bridges/tunnels)
        if (!edge.bridge && !edge.tunnel &&
            (ht == HighwayType::MotorwayTrunk || ht == HighwayType::Primary ||
             ht == HighwayType::Secondary || ht == HighwayType::Tertiary ||
             ht == HighwayType::Residential)) {
            const uint32_t segHash = static_cast<uint32_t>(seg.first) * 2654435761u ^
                                     static_cast<uint32_t>(seg.second) * 2246822519u;

            // Occasional bitumen repair patch (~14% of longer segments)
            if (len >= 9.0f && (segHash % 7u) == 0u) {
                const float tPos = 0.25f + 0.50f * (static_cast<float>((segHash >> 4) & 0xFFu) / 255.0f);
                const float sideOff = (((segHash >> 12) & 1u) ? 1.0f : -1.0f) * std::min(hw * 0.42f, 1.6f);
                const float cx = ax + dx * tPos + px * sideOff;
                const float cy = ay + dy * tPos + py * sideOff;
                const float halfL = 0.9f + 0.7f * (static_cast<float>((segHash >> 14) & 0xFFu) / 255.0f);
                const float halfW = 0.55f + 0.45f * (static_cast<float>((segHash >> 22) & 0xFFu) / 255.0f);
                const LinearColor &pCol = ((segHash >> 3) & 1u) ? patchDark : patchMid;
                const float yPatch = 0.0230f + static_cast<float>(tier) * 0.0004f;
                emitRibbonSegment(mesh, cx - ux * halfL, cy - uy * halfL,
                                  cx + ux * halfL, cy + uy * halfL,
                                  yPatch, halfW, pCol, false, 2.0f);
            }

            // Manhole cover roughly every ~40 m along street centerline/lane
            if (len >= 8.0f && ((segHash >> 5) % 4u) == 0u) {
                const float tPos = 0.20f + 0.60f * (static_cast<float>((segHash >> 8) & 0xFFu) / 255.0f);
                const float laneOff = (((segHash >> 16) % 3u) == 0u) ? 0.0f : std::min(hw * 0.35f, 1.1f);
                const float mx = ax + dx * tPos + px * laneOff;
                const float my = ay + dy * tPos + py * laneOff;
                const float yManhole = 0.0242f + static_cast<float>(tier) * 0.0004f;
                emitDisc(mx, my, yManhole, 0.39f, 8, ironOuter);
                emitDisc(mx, my, yManhole + 0.0002f, 0.33f, 8, ironInner);
            }
        }
    }

    // 3. Zebra crossings at traffic signal nodes
    std::vector<QPointF> placedCrossings;
    for (int sigIdx : tile.signalIndices) {
        const QPointF &sigPos = sigPoints[sigIdx].pos;
        const float sx = static_cast<float>(sigPos.x());
        const float sy = static_cast<float>(sigPos.y());

        QRectF searchRect(sx - 24.0, sy - 24.0, 48.0, 48.0);
        int minCx, maxCx, minCy, maxCy;
        grid.getCellRange(searchRect, minCx, maxCx, minCy, maxCy);

        std::vector<int> nearRoads;
        for (int cy = minCy; cy <= maxCy; ++cy) {
            for (int cx = minCx; cx <= maxCx; ++cx) {
                for (int ri : grid.roadCells[cy * grid.cols + cx]) {
                    nearRoads.push_back(ri);
                }
            }
        }
        std::sort(nearRoads.begin(), nearRoads.end());
        nearRoads.erase(std::unique(nearRoads.begin(), nearRoads.end()), nearRoads.end());

        for (int ri : nearRoads) {
            if (elevation.isElevatedOrRampEdge(ri)) continue;
            const RoadEdge &edge = edges[ri];
            if (edge.highwayType != HighwayType::MotorwayTrunk &&
                edge.highwayType != HighwayType::Primary &&
                edge.highwayType != HighwayType::Secondary &&
                edge.highwayType != HighwayType::Tertiary) {
                continue;
            }
            const float hw = roadWidthForEdge(edge) * 0.5f;
            const int tier = roadPriorityTier(edge.highwayType);
            const float yZebra = 0.0260f + static_cast<float>(tier) * 0.0004f;

            const auto &pts = edge.points;
            for (int s = 0; s + 1 < pts.size(); ++s) {
                const float ax = static_cast<float>(pts[s].x());
                const float ay = static_cast<float>(pts[s].y());
                const float bx = static_cast<float>(pts[s + 1].x());
                const float by = static_cast<float>(pts[s + 1].y());
                const float vx = bx - ax, vy = by - ay;
                const float segLen = std::hypot(vx, vy);
                if (segLen < 6.0f) continue;

                const float ux = vx / segLen, uy = vy / segLen;
                float tProj = ((sx - ax) * ux + (sy - ay) * uy);
                tProj = std::clamp(tProj, 0.0f, segLen);
                const float cx = ax + ux * tProj;
                const float cy = ay + uy * tProj;
                if (std::hypot(cx - sx, cy - sy) > hw + 10.0f) continue;

                // Place zebra crossing ~5.5 m before intersection center along this approach
                const float zT = (tProj > segLen * 0.5f) ? std::max(2.5f, tProj - 5.5f)
                                                         : std::min(segLen - 2.5f, tProj + 5.5f);
                const float zx = ax + ux * zT;
                const float zy = ay + uy * zT;

                bool duplicate = false;
                for (const QPointF &prev : placedCrossings) {
                    if (std::hypot(prev.x() - zx, prev.y() - zy) < 4.0f) {
                        duplicate = true;
                        break;
                    }
                }
                if (duplicate) continue;
                placedCrossings.push_back(QPointF(zx, zy));

                const float px = -uy;
                const float py = ux;
                const float crossSpan = std::max(2.0f, hw - 0.5f);
                constexpr float stripeStep = 0.85f;
                constexpr float halfBarLen = 1.35f;
                constexpr float halfBarWidth = 0.22f;

                for (float d = -crossSpan + 0.4f; d <= crossSpan - 0.4f; d += stripeStep) {
                    const float mx = zx + px * d;
                    const float my = zy + py * d;
                    emitRibbonSegment(mesh,
                                      mx - ux * halfBarLen, my - uy * halfBarLen,
                                      mx + ux * halfBarLen, my + uy * halfBarLen,
                                      yZebra, halfBarWidth, whitePaint, false, 1.0f);
                }
                break;
            }
        }
    }

    mesh.finalizeBounds();
    return mesh;
}

MeshData buildBuildingMesh(const MapData &data, const std::vector<BuildingInfo> &infos, const TileContent &tile) {
    MeshData mesh;
    if (tile.buildingIndices.empty()) return mesh;

    const auto &buildings = data.buildings();
    const auto &edges = data.edges();
    const auto &grid = data.grid();
    constexpr float yBase = -0.08f;
    constexpr float yGroundFloor = 4.0f;
    constexpr int kNumSubsets = 5; // 0=facade, 1=shopfront, 2=roofConcrete, 3=roofTerracotta, 4=detail

    std::array<std::vector<uint32_t>, kNumSubsets> bucketIndices;
    std::array<QVector3D, kNumSubsets> subMin;
    std::array<QVector3D, kNumSubsets> subMax;
    std::array<bool, kNumSubsets> subHasBounds{};

    auto addSubTri = [&](int slot, uint32_t i0, uint32_t i1, uint32_t i2) {
        bucketIndices[slot].push_back(i0);
        bucketIndices[slot].push_back(i1);
        bucketIndices[slot].push_back(i2);
        for (uint32_t vi : {i0, i1, i2}) {
            const auto &v = mesh.vertices[vi];
            if (!subHasBounds[slot]) {
                subMin[slot] = QVector3D(v.x, v.y, v.z);
                subMax[slot] = subMin[slot];
                subHasBounds[slot] = true;
            } else {
                subMin[slot].setX(std::min(subMin[slot].x(), v.x));
                subMin[slot].setY(std::min(subMin[slot].y(), v.y));
                subMin[slot].setZ(std::min(subMin[slot].z(), v.z));
                subMax[slot].setX(std::max(subMax[slot].x(), v.x));
                subMax[slot].setY(std::max(subMax[slot].y(), v.y));
                subMax[slot].setZ(std::max(subMax[slot].z(), v.z));
            }
        }
    };

    auto addSubQuad = [&](int slot,
                          const VertexPNColor &v0,
                          const VertexPNColor &v1,
                          const VertexPNColor &v2,
                          const VertexPNColor &v3) {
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
        const float dotN = cx * v0.nx + cy * v0.ny + cz * v0.nz;
        if (dotN >= 0.0f) {
            addSubTri(slot, base + 0, base + 1, base + 2);
            addSubTri(slot, base + 0, base + 2, base + 3);
        } else {
            addSubTri(slot, base + 0, base + 2, base + 1);
            addSubTri(slot, base + 0, base + 3, base + 2);
        }
    };

    auto addDetailBox = [&](float cx, float cy, float y0, float w, float d, float h, const LinearColor &col) {
        const float hx = w * 0.5f, hy = d * 0.5f;
        const float y1 = y0 + h;
        const float x0 = cx - hx, x1 = cx + hx;
        const float z0 = -cy - hy, z1 = -cy + hy;
        // Top, Front (+Z), Back (-Z), Right (+X), Left (-X)
        addSubQuad(4, {x0, y1, z1, 0,1,0, 0,0, col.r,col.g,col.b,1}, {x1, y1, z1, 0,1,0, 1,0, col.r,col.g,col.b,1},
                      {x1, y1, z0, 0,1,0, 1,1, col.r,col.g,col.b,1}, {x0, y1, z0, 0,1,0, 0,1, col.r,col.g,col.b,1});
        addSubQuad(4, {x0, y0, z1, 0,0,1, 0,0, col.r*0.9f,col.g*0.9f,col.b*0.9f,1}, {x1, y0, z1, 0,0,1, 1,0, col.r*0.9f,col.g*0.9f,col.b*0.9f,1},
                      {x1, y1, z1, 0,0,1, 1,1, col.r,col.g,col.b,1}, {x0, y1, z1, 0,0,1, 0,1, col.r,col.g,col.b,1});
        addSubQuad(4, {x1, y0, z0, 0,0,-1, 0,0, col.r*0.85f,col.g*0.85f,col.b*0.85f,1}, {x0, y0, z0, 0,0,-1, 1,0, col.r*0.85f,col.g*0.85f,col.b*0.85f,1},
                      {x0, y1, z0, 0,0,-1, 1,1, col.r*0.95f,col.g*0.95f,col.b*0.95f,1}, {x1, y1, z0, 0,0,-1, 0,1, col.r*0.95f,col.g*0.95f,col.b*0.95f,1});
        addSubQuad(4, {x1, y0, z1, 1,0,0, 0,0, col.r*0.88f,col.g*0.88f,col.b*0.88f,1}, {x1, y0, z0, 1,0,0, 1,0, col.r*0.88f,col.g*0.88f,col.b*0.88f,1},
                      {x1, y1, z0, 1,0,0, 1,1, col.r,col.g,col.b,1}, {x1, y1, z1, 1,0,0, 0,1, col.r,col.g,col.b,1});
        addSubQuad(4, {x0, y0, z0, -1,0,0, 0,0, col.r*0.88f,col.g*0.88f,col.b*0.88f,1}, {x0, y0, z1, -1,0,0, 1,0, col.r*0.88f,col.g*0.88f,col.b*0.88f,1},
                      {x0, y1, z1, -1,0,0, 1,1, col.r,col.g,col.b,1}, {x0, y1, z0, -1,0,0, 0,1, col.r,col.g,col.b,1});
    };

    auto addWaterTank = [&](float cx, float cy, float yRoof, const LinearColor &tankCol, const LinearColor &plinthCol) {
        addDetailBox(cx, cy, yRoof, 1.35f, 1.35f, 0.35f, plinthCol);
        const float y0 = yRoof + 0.35f;
        const float y1 = y0 + 1.25f;
        constexpr float rad = 0.58f;
        constexpr int sides = 6;
        for (int i = 0; i < sides; ++i) {
            const float a0 = (2.0f * kPi * i) / sides;
            const float a1 = (2.0f * kPi * (i + 1)) / sides;
            const float c0 = std::cos(a0), s0 = -std::sin(a0);
            const float c1 = std::cos(a1), s1 = -std::sin(a1);
            const float am = 0.5f * (a0 + a1);
            const float nx = std::cos(am), nz = -std::sin(am);
            addSubQuad(4,
                       {cx + rad * c0, y0, -cy + rad * s0, nx, 0, nz, 0, 0, tankCol.r*0.9f, tankCol.g*0.9f, tankCol.b*0.9f, 1},
                       {cx + rad * c1, y0, -cy + rad * s1, nx, 0, nz, 1, 0, tankCol.r*0.9f, tankCol.g*0.9f, tankCol.b*0.9f, 1},
                       {cx + rad * c1, y1, -cy + rad * s1, nx, 0, nz, 1, 1, tankCol.r, tankCol.g, tankCol.b, 1},
                       {cx + rad * c0, y1, -cy + rad * s0, nx, 0, nz, 0, 1, tankCol.r, tankCol.g, tankCol.b, 1});
        }
        const uint32_t capCenter = static_cast<uint32_t>(mesh.vertices.size());
        mesh.addVertex({cx, y1, -cy, 0, 1, 0, 0.5f, 0.5f, tankCol.r, tankCol.g, tankCol.b, 1});
        for (int i = 0; i <= sides; ++i) {
            const float a = (2.0f * kPi * i) / sides;
            mesh.addVertex({cx + rad * std::cos(a), y1, -cy - rad * std::sin(a), 0, 1, 0,
                            0.5f, 0.5f, tankCol.r, tankCol.g, tankCol.b, 1});
        }
        for (int i = 0; i < sides; ++i) {
            addSubTri(4, capCenter, capCenter + 1 + i, capCenter + 2 + i);
        }
    };

    static const LinearColor kParapetCol = toLinearHex("#9b988e");
    static const LinearColor kStairHeadCol = toLinearHex("#b7b3a8");
    static const LinearColor kPlinthCol = toLinearHex("#7e7b73");
    static const LinearColor kTankColors[3] = {
        toLinearHex("#222a33"),
        toLinearHex("#25373d"),
        toLinearHex("#28292c")
    };
    static const LinearColor kAwningColors[5] = {
        toLinearHex("#446656"),
        toLinearHex("#834f47"),
        toLinearHex("#4c5f76"),
        toLinearHex("#948056"),
        toLinearHex("#b8b2a2")
    };
    static const LinearColor kAwningShadow = toLinearHex("#2a2926");
    static const LinearColor kMetalGrey = toLinearHex("#585c62");

    mesh.vertices.reserve(tile.buildingIndices.size() * 64);

    for (int bIdx : tile.buildingIndices) {
        const Building &bld = buildings[bIdx];
        const BuildingInfo &info = infos[bIdx];

        auto poly = prepareEarcutPolygon(bld.rings, true);
        if (poly.empty()) continue;

        const float yFullTop = info.height;
        const bool doSetback = info.hasSetbackTopFloor && (yFullTop > yGroundFloor + 3.2f * 3.0f);
        const float yMainTop = doSetback ? std::max(yGroundFloor + 3.2f, yFullTop - 3.2f) : yFullTop;
        const LinearColor wallCol = toLinear(info.wallColor);
        const LinearColor roofCol = toLinear(info.roofTint);
        const int rSlot = (info.roofMatSlot == 7) ? 3 : 2;
        const float variantF = static_cast<float>(std::clamp(info.facadeVariant, 0, 15));
        const bool inJuCampus = CampusBuilder::isInsideCampus(info.centroid);

        // Gather nearby primary/secondary/tertiary roads for ground-floor commercial shopfronts
        QRectF roadQuery = bld.bounds.adjusted(-22.0, -22.0, 22.0, 22.0);
        int minCx, maxCx, minCy, maxCy;
        grid.getCellRange(roadQuery, minCx, maxCx, minCy, maxCy);
        std::vector<int> nearMainRoads;
        for (int cy = minCy; cy <= maxCy; ++cy) {
            for (int cx = minCx; cx <= maxCx; ++cx) {
                for (int ri : grid.roadCells[cy * grid.cols + cx]) {
                    const auto ht = edges[ri].highwayType;
                    if ((ht == HighwayType::Primary || ht == HighwayType::Secondary || ht == HighwayType::Tertiary) &&
                        edges[ri].bounds.intersects(roadQuery)) {
                        nearMainRoads.push_back(ri);
                    }
                }
            }
        }
        std::sort(nearMainRoads.begin(), nearMainRoads.end());
        nearMainRoads.erase(std::unique(nearMainRoads.begin(), nearMainRoads.end()), nearMainRoads.end());

        auto edgeFacesMainRoad = [&](float mx, float my, float outX, float outY) -> bool {
            if (nearMainRoads.empty()) return false;
            constexpr float kMaxShopDistSq = 21.0f * 21.0f;
            for (int ri : nearMainRoads) {
                const auto &pts = edges[ri].points;
                for (int s = 0; s + 1 < pts.size(); ++s) {
                    const float ax = static_cast<float>(pts[s].x());
                    const float ay = static_cast<float>(pts[s].y());
                    const float bx = static_cast<float>(pts[s + 1].x());
                    const float by = static_cast<float>(pts[s + 1].y());
                    const float dx = bx - ax, dy = by - ay;
                    const float lSq = dx * dx + dy * dy;
                    if (lSq < 1e-6f) continue;
                    const float t = std::clamp(((mx - ax) * dx + (my - ay) * dy) / lSq, 0.0f, 1.0f);
                    const float rx = ax + t * dx;
                    const float ry = ay + t * dy;
                    const float vx = rx - mx, vy = ry - my;
                    const float dSq = vx * vx + vy * vy;
                    if (dSq <= kMaxShopDistSq) {
                        const float d = std::sqrt(std::max(1e-4f, dSq));
                        if ((vx / d) * outX + (vy / d) * outY > 0.25f) {
                            return true;
                        }
                    }
                }
            }
            return false;
        };

        auto emitWallQuad = [&](int slot,
                                float ax, float ay, float bx, float by,
                                float y0, float y1,
                                float u0, float u1, float v0, float v1,
                                float nx, float nz,
                                float varIdx, float hNorm0, float hNorm1) {
            const float uv1x0 = varIdx + std::clamp(hNorm0, 0.0f, 1.0f) * 0.45f;
            const float uv1x1 = varIdx + std::clamp(hNorm1, 0.0f, 1.0f) * 0.45f;
            const uint32_t vb = static_cast<uint32_t>(mesh.vertices.size());
            mesh.addVertex({ax, y0, -ay, nx, 0.0f, nz, u0, v0, wallCol.r, wallCol.g, wallCol.b, 1.0f, uv1x0, y0});
            mesh.addVertex({bx, y0, -by, nx, 0.0f, nz, u1, v0, wallCol.r, wallCol.g, wallCol.b, 1.0f, uv1x0, y0});
            mesh.addVertex({bx, y1, -by, nx, 0.0f, nz, u1, v1, wallCol.r, wallCol.g, wallCol.b, 1.0f, uv1x1, y1});
            mesh.addVertex({ax, y1, -ay, nx, 0.0f, nz, u0, v1, wallCol.r, wallCol.g, wallCol.b, 1.0f, uv1x1, y1});
            addSubTri(slot, vb + 0, vb + 1, vb + 2);
            addSubTri(slot, vb + 0, vb + 2, vb + 3);
        };

        const float totalSpanH = std::max(1.0f, yFullTop - yBase);
        const float ySplit = std::min(yGroundFloor, yMainTop);
        const float hNormSplit = (ySplit - yBase) / totalSpanH;
        const float hNormMain = (yMainTop - yBase) / totalSpanH;

        // 1. Extruded main walls (ground floor 4.0 m, upper floors 3.2 m)
        for (size_t ringIdx = 0; ringIdx < poly.size(); ++ringIdx) {
            const auto &ring = poly[ringIdx];
            const size_t n = ring.size();
            float runDist = 0.0f;

            for (size_t i = 0; i < n; ++i) {
                const auto &a = ring[i];
                const auto &b = ring[(i + 1) % n];

                const float ax = static_cast<float>(a[0]);
                const float ay = static_cast<float>(a[1]);
                const float bx = static_cast<float>(b[0]);
                const float by = static_cast<float>(b[1]);

                const float dx = bx - ax;
                const float dy = by - ay;
                const float len = std::sqrt(dx * dx + dy * dy);
                if (len < 1e-4f) continue;

                const float nx = dy / len;
                const float nz = dx / len;
                const float outX = nx;
                const float outY = -nz; // map Y = -Z

                // Ground-floor segment [yBase .. ySplit] (never turn campus buildings into street shops)
                const bool isShop = !inJuCampus && (ringIdx == 0) && (len >= 3.2f) && (ySplit >= 3.5f) &&
                                    edgeFacesMainRoad(0.5f * (ax + bx), 0.5f * (ay + by), outX, outY);
                if (isShop) {
                    const float shopSeed = static_cast<float>((info.idHash + i * 7u) % 8u);
                    const float su0 = info.windowOffset + runDist / 4.0f;
                    const float su1 = info.windowOffset + (runDist + len) / 4.0f;
                    emitWallQuad(1, ax, ay, bx, by, yBase, ySplit, su0, su1, 0.0f, 1.0f,
                                 nx, nz, shopSeed, 0.0f, hNormSplit);

                    // 3D shopfront awning projecting 0.85 m over footpath
                    const float insetT = std::min(0.15f, 0.4f / len);
                    const float aw0x = ax + dx * insetT;
                    const float aw0y = ay + dy * insetT;
                    const float aw1x = bx - dx * insetT;
                    const float aw1y = by - dy * insetT;
                    const float awOut = 0.85f;
                    const LinearColor &awCol = kAwningColors[(info.idHash + i) % 5u];
                    addSubQuad(4,
                               {aw0x, 2.90f, -aw0y, outX*0.35f, 0.94f, -outY*0.35f, 0,0, awCol.r,awCol.g,awCol.b,1},
                               {aw1x, 2.90f, -aw1y, outX*0.35f, 0.94f, -outY*0.35f, 1,0, awCol.r,awCol.g,awCol.b,1},
                               {aw1x + outX*awOut, 2.52f, -(aw1y + outY*awOut), outX*0.35f, 0.94f, -outY*0.35f, 1,1, awCol.r*0.92f,awCol.g*0.92f,awCol.b*0.92f,1},
                               {aw0x + outX*awOut, 2.52f, -(aw0y + outY*awOut), outX*0.35f, 0.94f, -outY*0.35f, 0,1, awCol.r*0.92f,awCol.g*0.92f,awCol.b*0.92f,1});
                    addSubQuad(4,
                               {aw0x + outX*awOut, 2.51f, -(aw0y + outY*awOut), 0, -1, 0, 0,0, kAwningShadow.r,kAwningShadow.g,kAwningShadow.b,1},
                               {aw1x + outX*awOut, 2.51f, -(aw1y + outY*awOut), 0, -1, 0, 1,0, kAwningShadow.r,kAwningShadow.g,kAwningShadow.b,1},
                               {aw1x, 2.89f, -aw1y, 0, -1, 0, 1,1, kAwningShadow.r,kAwningShadow.g,kAwningShadow.b,1},
                               {aw0x, 2.89f, -aw0y, 0, -1, 0, 0,1, kAwningShadow.r,kAwningShadow.g,kAwningShadow.b,1});
                } else {
                    const float pitch = std::max(4.5f, info.windowPitch);
                    const float u0 = info.windowOffset + runDist / pitch;
                    const float u1 = info.windowOffset + (runDist + len) / pitch;
                    const float vGndTop = (ySplit - yBase) / (yGroundFloor - yBase);
                    emitWallQuad(0, ax, ay, bx, by, yBase, ySplit, u0, u1, 0.0f, vGndTop,
                                 nx, nz, variantF, 0.0f, hNormSplit);
                }

                // Upper floors [ySplit .. yMainTop] aligned cleanly at 3.2 m per floor
                if (yMainTop > ySplit + 0.05f) {
                    const float pitch = std::max(4.5f, info.windowPitch);
                    const float u0 = info.windowOffset + runDist / pitch;
                    const float u1 = info.windowOffset + (runDist + len) / pitch;
                    const float vUp = (yMainTop - ySplit) / 3.2f;
                    emitWallQuad(0, ax, ay, bx, by, ySplit, yMainTop, u0, u1, 0.0f, vUp,
                                 nx, nz, variantF, hNormSplit, hNormMain);

                    // Small bay protrusion on ~1/3 of long exterior walls (>= 9.5 m)
                    if (ringIdx == 0 && len >= 9.5f && ((info.idHash + i * 13u) % 3u == 0u)) {
                        const float bayDepth = 0.48f;
                        const float bayY0 = ySplit - 0.12f;
                        const float bayY1 = yMainTop;
                        const float p0x = ax + dx * 0.34f, p0y = ay + dy * 0.34f;
                        const float p1x = ax + dx * 0.66f, p1y = ay + dy * 0.66f;
                        const float q0x = p0x + outX * bayDepth, q0y = p0y + outY * bayDepth;
                        const float q1x = p1x + outX * bayDepth, q1y = p1y + outY * bayDepth;
                        const float bayLen = len * 0.32f;
                        const float bu0 = info.windowOffset + (runDist + len * 0.34f) / pitch;
                        const float bu1 = info.windowOffset + (runDist + len * 0.66f) / pitch;
                        const float bv = (bayY1 - bayY0) / 3.2f;

                        // Front face of bay
                        emitWallQuad(0, q0x, q0y, q1x, q1y, bayY0, bayY1, bu0, bu1, 0.0f, bv,
                                     nx, nz, variantF, hNormSplit, hNormMain);
                        // Left cheek & right cheek
                        const float ux = dx / len, uy = dy / len;
                        emitWallQuad(0, p0x, p0y, q0x, q0y, bayY0, bayY1, 0.0f, bayDepth / pitch, 0.0f, bv,
                                     -ux, uy, variantF, hNormSplit, hNormMain);
                        emitWallQuad(0, q1x, q1y, p1x, p1y, bayY0, bayY1, 0.0f, bayDepth / pitch, 0.0f, bv,
                                     ux, -uy, variantF, hNormSplit, hNormMain);
                        // Bay soffit & top concrete cap
                        addSubQuad(4,
                                   {p0x, bayY1, -p0y, 0,1,0, 0,0, kParapetCol.r,kParapetCol.g,kParapetCol.b,1},
                                   {q0x, bayY1, -q0y, 0,1,0, 0,1, kParapetCol.r,kParapetCol.g,kParapetCol.b,1},
                                   {q1x, bayY1, -q1y, 0,1,0, 1,1, kParapetCol.r,kParapetCol.g,kParapetCol.b,1},
                                   {p1x, bayY1, -p1y, 0,1,0, 1,0, kParapetCol.r,kParapetCol.g,kParapetCol.b,1});
                        addSubQuad(4,
                                   {p0x, bayY0, -p0y, 0,-1,0, 0,0, kParapetCol.r*0.7f,kParapetCol.g*0.7f,kParapetCol.b*0.7f,1},
                                   {p1x, bayY0, -p1y, 0,-1,0, 1,0, kParapetCol.r*0.7f,kParapetCol.g*0.7f,kParapetCol.b*0.7f,1},
                                   {q1x, bayY0, -q1y, 0,-1,0, 1,1, kParapetCol.r*0.7f,kParapetCol.g*0.7f,kParapetCol.b*0.7f,1},
                                   {q0x, bayY0, -q0y, 0,-1,0, 0,1, kParapetCol.r*0.7f,kParapetCol.g*0.7f,kParapetCol.b*0.7f,1});
                    }
                }
                runDist += len;
            }
        }

        // 2. Main triangulated roof at yMainTop (3 m per tile)
        const uint32_t roofBase = static_cast<uint32_t>(mesh.vertices.size());
        std::vector<std::array<float, 2>> flatRoofPts;
        for (const auto &ring : poly) {
            for (const auto &p : ring) {
                const float px = static_cast<float>(p[0]);
                const float py = static_cast<float>(p[1]);
                flatRoofPts.push_back({px, py});
                mesh.addVertex({px, yMainTop, -py, 0.0f, 1.0f, 0.0f,
                                px / 3.0f, py / 3.0f,
                                roofCol.r, roofCol.g, roofCol.b, roofCol.a});
            }
        }

        const std::vector<uint32_t> triIdx = mapbox::earcut<uint32_t>(poly);
        for (size_t i = 0; i + 2 < triIdx.size(); i += 3) {
            uint32_t i0 = triIdx[i];
            uint32_t i1 = triIdx[i + 1];
            uint32_t i2 = triIdx[i + 2];
            const auto &p0 = flatRoofPts[i0];
            const auto &p1 = flatRoofPts[i1];
            const auto &p2 = flatRoofPts[i2];
            const float crossY = (p1[0] - p0[0]) * (p2[1] - p0[1]) - (p1[1] - p0[1]) * (p2[0] - p0[0]);
            if (crossY < 0.0f) std::swap(i1, i2);
            addSubTri(rSlot, roofBase + i0, roofBase + i1, roofBase + i2);
        }

        // 3. Optional top-floor setback (for > 5 floors, 1/3 deterministic)
        const float cxM = static_cast<float>(info.centroid.x());
        const float cyM = static_cast<float>(info.centroid.y());
        float activeRoofY = yMainTop;
        if (doSetback && !poly.empty() && poly[0].size() >= 3) {
            std::vector<std::array<double, 2>> sbRing;
            sbRing.reserve(poly[0].size());
            bool validSb = true;
            for (const auto &pt : poly[0]) {
                const double rx = pt[0] - cxM;
                const double ry = pt[1] - cyM;
                const double dist = std::hypot(rx, ry);
                if (dist < 2.2) { validSb = false; break; }
                const double scale = std::max(0.55, (dist - 1.6) / dist);
                sbRing.push_back({cxM + rx * scale, cyM + ry * scale});
            }
            if (validSb) {
                activeRoofY = yFullTop;
                const size_t sn = sbRing.size();
                float sRun = 0.0f;
                const float pitch = std::max(4.5f, info.windowPitch);
                for (size_t i = 0; i < sn; ++i) {
                    const float ax = static_cast<float>(sbRing[i][0]);
                    const float ay = static_cast<float>(sbRing[i][1]);
                    const float bx = static_cast<float>(sbRing[(i + 1) % sn][0]);
                    const float by = static_cast<float>(sbRing[(i + 1) % sn][1]);
                    const float dx = bx - ax, dy = by - ay;
                    const float len = std::sqrt(dx * dx + dy * dy);
                    if (len < 1e-4f) continue;
                    const float nx = dy / len, nz = dx / len;
                    emitWallQuad(0, ax, ay, bx, by, yMainTop, yFullTop,
                                 info.windowOffset + sRun / pitch,
                                 info.windowOffset + (sRun + len) / pitch,
                                 0.0f, 1.0f, nx, nz, variantF, hNormMain, 1.0f);
                    sRun += len;
                }
                std::vector<std::vector<std::array<double, 2>>> sbPoly{sbRing};
                const uint32_t sbBase = static_cast<uint32_t>(mesh.vertices.size());
                for (const auto &p : sbRing) {
                    const float px = static_cast<float>(p[0]);
                    const float py = static_cast<float>(p[1]);
                    mesh.addVertex({px, yFullTop, -py, 0.0f, 1.0f, 0.0f,
                                    px / 3.0f, py / 3.0f, roofCol.r, roofCol.g, roofCol.b, 1.0f});
                }
                const auto sbTris = mapbox::earcut<uint32_t>(sbPoly);
                for (size_t i = 0; i + 2 < sbTris.size(); i += 3) {
                    uint32_t i0 = sbTris[i], i1 = sbTris[i + 1], i2 = sbTris[i + 2];
                    const auto &p0 = sbRing[i0], &p1 = sbRing[i1], &p2 = sbRing[i2];
                    if ((p1[0] - p0[0]) * (p2[1] - p0[1]) - (p1[1] - p0[1]) * (p2[0] - p0[0]) < 0.0) {
                        std::swap(i1, i2);
                    }
                    addSubTri(rSlot, sbBase + i0, sbBase + i1, sbBase + i2);
                }
            }
        }

        // 4. Rooftop parapet lip around main roof outer ring
        if (info.hasParapet && !poly.empty() && poly[0].size() >= 3) {
            const float pH = info.roofHeightOffset;
            const auto &outer = poly[0];
            const size_t on = outer.size();
            for (size_t i = 0; i < on; ++i) {
                const float ax = static_cast<float>(outer[i][0]);
                const float ay = static_cast<float>(outer[i][1]);
                const float bx = static_cast<float>(outer[(i + 1) % on][0]);
                const float by = static_cast<float>(outer[(i + 1) % on][1]);
                const float dx = bx - ax, dy = by - ay;
                const float len = std::sqrt(dx * dx + dy * dy);
                if (len < 0.5f) continue;

                const float nx = dy / len, nz = dx / len;
                const float inX = -nx * 0.22f, inY = nz * 0.22f; // inward perpendicular 22 cm
                const float y0 = yMainTop;
                const float y1 = y0 + pH;

                // Outer lip, Top coping, Inner lip
                addSubQuad(4,
                           {ax, y0, -ay, nx, 0, nz, 0,0, kParapetCol.r*0.92f, kParapetCol.g*0.92f, kParapetCol.b*0.92f, 1},
                           {bx, y0, -by, nx, 0, nz, 1,0, kParapetCol.r*0.92f, kParapetCol.g*0.92f, kParapetCol.b*0.92f, 1},
                           {bx, y1, -by, nx, 0, nz, 1,1, kParapetCol.r, kParapetCol.g, kParapetCol.b, 1},
                           {ax, y1, -ay, nx, 0, nz, 0,1, kParapetCol.r, kParapetCol.g, kParapetCol.b, 1});
                addSubQuad(4,
                           {ax, y1, -ay, 0,1,0, 0,0, kParapetCol.r*1.05f, kParapetCol.g*1.05f, kParapetCol.b*1.05f, 1},
                           {bx, y1, -by, 0,1,0, 1,0, kParapetCol.r*1.05f, kParapetCol.g*1.05f, kParapetCol.b*1.05f, 1},
                           {bx + inX, y1, -(by + inY), 0,1,0, 1,1, kParapetCol.r*1.05f, kParapetCol.g*1.05f, kParapetCol.b*1.05f, 1},
                           {ax + inX, y1, -(ay + inY), 0,1,0, 0,1, kParapetCol.r*1.05f, kParapetCol.g*1.05f, kParapetCol.b*1.05f, 1});
                addSubQuad(4,
                           {bx + inX, y0, -(by + inY), -nx, 0, -nz, 0,0, kParapetCol.r*0.78f, kParapetCol.g*0.78f, kParapetCol.b*0.78f, 1},
                           {ax + inX, y0, -(ay + inY), -nx, 0, -nz, 1,0, kParapetCol.r*0.78f, kParapetCol.g*0.78f, kParapetCol.b*0.78f, 1},
                           {ax + inX, y1, -(ay + inY), -nx, 0, -nz, 1,1, kParapetCol.r*0.86f, kParapetCol.g*0.86f, kParapetCol.b*0.86f, 1},
                           {bx + inX, y1, -(by + inY), -nx, 0, -nz, 0,1, kParapetCol.r*0.86f, kParapetCol.g*0.86f, kParapetCol.b*0.86f, 1});
            }
        }

        // 5. Stair-head room (mumty), overhead water tank (~1/3), and rooftop antennas/clutter
        if (info.hasStairHead) {
            const float ox = (static_cast<float>((info.idHash >> 20) & 0xFF) / 255.0f - 0.5f) * 2.2f;
            const float oy = (static_cast<float>((info.idHash >> 28) & 0xFF) / 255.0f - 0.5f) * 2.2f;
            addDetailBox(cxM + ox, cyM + oy, activeRoofY, 2.5f, 2.7f, 2.1f, kStairHeadCol);
        }
        if (info.hasWaterTank) {
            const float ox = (static_cast<float>((info.idHash >> 36) & 0xFF) / 255.0f - 0.5f) * 2.6f;
            const float oy = (static_cast<float>((info.idHash >> 44) & 0xFF) / 255.0f - 0.5f) * 2.6f;
            const LinearColor &tCol = kTankColors[(info.idHash >> 5) % 3u];
            addWaterTank(cxM - ox, cyM + oy, activeRoofY, tCol, kPlinthCol);
        }
        if (info.hasClutter) {
            const float ox = ((info.idHash >> 9) & 1u) ? 1.4f : -1.4f;
            const float oy = ((info.idHash >> 10) & 1u) ? -1.4f : 1.4f;
            // Slim rooftop antenna mast & crossbar
            addDetailBox(cxM + ox, cyM + oy, activeRoofY, 0.08f, 0.08f, 1.75f, kMetalGrey);
            addDetailBox(cxM + ox, cyM + oy, activeRoofY + 1.45f, 0.90f, 0.06f, 0.06f, kMetalGrey);
            // Drying-line posts
            addDetailBox(cxM - ox * 0.8f - 1.1f, cyM - oy * 0.8f, activeRoofY, 0.07f, 0.07f, 1.4f, kMetalGrey);
            addDetailBox(cxM - ox * 0.8f + 1.1f, cyM - oy * 0.8f, activeRoofY, 0.07f, 0.07f, 1.4f, kMetalGrey);
            addDetailBox(cxM - ox * 0.8f, cyM - oy * 0.8f, activeRoofY + 1.32f, 2.2f, 0.04f, 0.04f, kMetalGrey);
        }
    }

    if (mesh.vertices.empty()) {
        return mesh;
    }

    mesh.subsets.resize(kNumSubsets);
    for (int s = 0; s < kNumSubsets; ++s) {
        const uint32_t offset = static_cast<uint32_t>(mesh.indices.size());
        if (bucketIndices[s].empty()) {
            mesh.indices.push_back(0);
            mesh.indices.push_back(0);
            mesh.indices.push_back(0);
            const auto &v0 = mesh.vertices[0];
            const QVector3D p(v0.x, v0.y, v0.z);
            mesh.subsets[s] = {offset, 3, p, p};
        } else {
            mesh.indices.insert(mesh.indices.end(), bucketIndices[s].begin(), bucketIndices[s].end());
            mesh.subsets[s] = {offset, static_cast<uint32_t>(bucketIndices[s].size()), subMin[s], subMax[s]};
        }
    }

    mesh.finalizeBounds();
    return mesh;
}

MeshData buildWaterMesh(const MapData &data, const TileContent &tile) {
    MeshData mesh;
    const LinearColor waterCol = toLinearHex("#38789a");
    constexpr float yWater = -0.022f;

    const auto &waterPolys = data.waterPolys();
    for (int idx : tile.waterPolyIndices) {
        emitFlatEarcutPolygon(mesh, waterPolys[idx].rings, yWater, waterCol, 4.0f);
    }

    for (const ClippedTri2D &t : tile.clippedWaterTris) {
        const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
        mesh.addVertex({t.x0, yWater, -t.y0, 0.0f, 1.0f, 0.0f, t.x0 / 4.0f, t.y0 / 4.0f, waterCol.r, waterCol.g, waterCol.b, waterCol.a});
        mesh.addVertex({t.x1, yWater, -t.y1, 0.0f, 1.0f, 0.0f, t.x1 / 4.0f, t.y1 / 4.0f, waterCol.r, waterCol.g, waterCol.b, waterCol.a});
        mesh.addVertex({t.x2, yWater, -t.y2, 0.0f, 1.0f, 0.0f, t.x2 / 4.0f, t.y2 / 4.0f, waterCol.r, waterCol.g, waterCol.b, waterCol.a});
        const float crossY = (t.x1 - t.x0) * (t.y2 - t.y0) - (t.y1 - t.y0) * (t.x2 - t.x0);
        if (crossY >= 0.0f) {
            mesh.addTriangle(base, base + 1, base + 2);
        } else {
            mesh.addTriangle(base, base + 2, base + 1);
        }
    }

    const auto &waterLines = data.waterLines();
    for (const auto &seg : tile.waterLineSegments) {
        const WaterLine &wl = waterLines[seg.first];
        const QPointF &p0 = wl.points[seg.second];
        const QPointF &p1 = wl.points[seg.second + 1];
        const float halfW = (wl.kind == "river" || wl.kind == "canal") ? 3.0f : 1.5f;
        emitRibbonSegment(mesh,
                          static_cast<float>(p0.x()), static_cast<float>(p0.y()),
                          static_cast<float>(p1.x()), static_cast<float>(p1.y()),
                          yWater, halfW, waterCol, true, 4.0f, 8);
    }

    mesh.finalizeBounds();
    return mesh;
}

MeshData buildParkMesh(const MapData &data, const TileContent &tile) {
    MeshData mesh;
    const LinearColor parkCol = toLinearHex("#4d7542");
    constexpr float yPark = -0.052f;

    const auto &parks = data.parks();
    for (int idx : tile.parkIndices) {
        emitFlatEarcutPolygon(mesh, parks[idx].rings, yPark, parkCol, 4.0f);
    }

    for (const ClippedTri2D &t : tile.clippedParkTris) {
        const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
        mesh.addVertex({t.x0, yPark, -t.y0, 0.0f, 1.0f, 0.0f, t.x0 / 4.0f, t.y0 / 4.0f, parkCol.r, parkCol.g, parkCol.b, parkCol.a});
        mesh.addVertex({t.x1, yPark, -t.y1, 0.0f, 1.0f, 0.0f, t.x1 / 4.0f, t.y1 / 4.0f, parkCol.r, parkCol.g, parkCol.b, parkCol.a});
        mesh.addVertex({t.x2, yPark, -t.y2, 0.0f, 1.0f, 0.0f, t.x2 / 4.0f, t.y2 / 4.0f, parkCol.r, parkCol.g, parkCol.b, parkCol.a});
        const float crossY = (t.x1 - t.x0) * (t.y2 - t.y0) - (t.y1 - t.y0) * (t.x2 - t.x0);
        if (crossY >= 0.0f) {
            mesh.addTriangle(base, base + 1, base + 2);
        } else {
            mesh.addTriangle(base, base + 2, base + 1);
        }
    }

    mesh.finalizeBounds();
    return mesh;
}

MeshData buildRailwayMesh(const MapData &data, const TileContent &tile) {
    MeshData mesh;
    const LinearColor ballastCol = toLinearHex("#6d6a64");
    const LinearColor railCol = toLinearHex("#2c2e32");
    const LinearColor tramRailCol = toLinearHex("#383a3e");
    const auto &rails = data.railways();

    for (const auto &seg : tile.railSegments) {
        const Railway &r = rails[seg.first];
        // Underground Metro tunnels must not be rendered; surface broad-gauge rail is rendered by RailwaySystem (no duplicate geometry)
        if (r.kind != "tram") continue;

        const QPointF &p0 = r.points[seg.second];
        const QPointF &p1 = r.points[seg.second + 1];

        const float ax = static_cast<float>(p0.x());
        const float ay = static_cast<float>(p0.y());
        const float bx = static_cast<float>(p1.x());
        const float by = static_cast<float>(p1.y());

        const float dx = bx - ax;
        const float dy = by - ay;
        const float len = std::sqrt(dx * dx + dy * dy);
        if (len < 1e-4f) continue;

        // Street-embedded Kolkata tram rails: no gravel ballast, slim flush steel rails only
        const float nx = -dy / len * 0.72f;
        const float ny = dx / len * 0.72f;
        emitRibbonSegment(mesh, ax + nx, ay + ny, bx + nx, by + ny, 0.0295f, 0.075f, tramRailCol, false, 2.0f);
        emitRibbonSegment(mesh, ax - nx, ay - ny, bx - nx, by - ny, 0.0295f, 0.075f, tramRailCol, false, 2.0f);
    }

    mesh.finalizeBounds();
    return mesh;
}

MeshData buildTreeUnitMesh() {
    MeshData mesh;
    const LinearColor trunkBotCol = toLinearHex("#483424");
    const LinearColor trunkTopCol = toLinearHex("#574130");

    auto addTaperedLimb = [&](float x0, float y0, float z0, float r0,
                              float x1, float y1, float z1, float r1, int sides) {
        const float dx = x1 - x0, dy = y1 - y0, dz = z1 - z0;
        const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (len < 1e-4f) return;
        const float ux = dx / len, uy = dy / len, uz = dz / len;
        // Orthonormal basis around limb axis
        float px = -uz, py = 0.0f, pz = ux;
        if (std::hypot(px, pz) < 1e-3f) { px = 1.0f; py = 0.0f; pz = 0.0f; }
        const float plen = std::sqrt(px * px + py * py + pz * pz);
        px /= plen; py /= plen; pz /= plen;
        const float qx = uy * pz - uz * py;
        const float qy = uz * px - ux * pz;
        const float qz = ux * py - uy * px;

        for (int i = 0; i < sides; ++i) {
            const float a0 = (2.0f * kPi * i) / sides;
            const float a1 = (2.0f * kPi * (i + 1)) / sides;
            const float c0 = std::cos(a0), s0 = std::sin(a0);
            const float c1 = std::cos(a1), s1 = std::sin(a1);
            const float cm = std::cos(0.5f * (a0 + a1));
            const float sm = std::sin(0.5f * (a0 + a1));
            const float nx = px * cm + qx * sm;
            const float ny = py * cm + qy * sm;
            const float nz = pz * cm + qz * sm;

            const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
            mesh.addVertex({x0 + r0 * (px * c0 + qx * s0), y0 + r0 * (py * c0 + qy * s0), z0 + r0 * (pz * c0 + qz * s0),
                            nx, ny, nz, 0.0f, 0.0f, trunkBotCol.r, trunkBotCol.g, trunkBotCol.b, 1.0f});
            mesh.addVertex({x0 + r0 * (px * c1 + qx * s1), y0 + r0 * (py * c1 + qy * s1), z0 + r0 * (pz * c1 + qz * s1),
                            nx, ny, nz, 1.0f, 0.0f, trunkBotCol.r, trunkBotCol.g, trunkBotCol.b, 1.0f});
            mesh.addVertex({x1 + r1 * (px * c1 + qx * s1), y1 + r1 * (py * c1 + qy * s1), z1 + r1 * (pz * c1 + qz * s1),
                            nx, ny, nz, 1.0f, 1.0f, trunkTopCol.r, trunkTopCol.g, trunkTopCol.b, 1.0f});
            mesh.addVertex({x1 + r1 * (px * c0 + qx * s0), y1 + r1 * (py * c0 + qy * s0), z1 + r1 * (pz * c0 + qz * s0),
                            nx, ny, nz, 0.0f, 1.0f, trunkTopCol.r, trunkTopCol.g, trunkTopCol.b, 1.0f});
            mesh.addTriangle(base + 0, base + 1, base + 2);
            mesh.addTriangle(base + 0, base + 2, base + 3);
        }
    };

    // Main gnarled trunk & 3 main spreading tropical branches
    addTaperedLimb(0.0f, -0.08f, 0.0f, 0.28f, 0.06f, 2.45f, -0.04f, 0.19f, 6);
    addTaperedLimb(0.05f, 2.20f, -0.03f, 0.14f,  0.95f, 3.65f,  0.55f, 0.07f, 4);
    addTaperedLimb(0.05f, 2.25f, -0.03f, 0.14f, -0.88f, 3.75f, -0.45f, 0.07f, 4);
    addTaperedLimb(0.05f, 2.30f, -0.03f, 0.13f,  0.10f, 3.85f, -0.95f, 0.06f, 4);

    // Multi-lobe irregular banyan / krishnachura / neem style spreading foliage canopy
    struct FoliageLobe {
        float cx, cy, cz;
        float rx, ry, rz;
        const char *hexBase;
        const char *hexSun;
    };
    const FoliageLobe lobes[4] = {
        { 0.05f, 4.55f, -0.05f, 2.15f, 1.50f, 2.05f, "#324428", "#435630"},
        { 1.05f, 3.75f,  0.70f, 1.75f, 1.25f, 1.70f, "#2c3d22", "#3e512c"},
        {-1.00f, 3.85f, -0.55f, 1.70f, 1.28f, 1.80f, "#374929", "#4e5c31"},
        { 0.12f, 3.95f, -1.05f, 1.65f, 1.18f, 1.60f, "#293920", "#45552d"}
    };

    constexpr int slices = 7;
    constexpr int stacks = 4;
    for (int l = 0; l < 4; ++l) {
        const FoliageLobe &lb = lobes[l];
        const LinearColor baseC = toLinearHex(lb.hexBase);
        const LinearColor sunC = toLinearHex(lb.hexSun);
        const uint32_t sBase = static_cast<uint32_t>(mesh.vertices.size());

        for (int st = 0; st <= stacks; ++st) {
            const float phi = kPi * static_cast<float>(st) / static_cast<float>(stacks);
            const float sinPhi = std::sin(phi);
            const float cosPhi = std::cos(phi);
            for (int sl = 0; sl <= slices; ++sl) {
                const float theta = 2.0f * kPi * static_cast<float>(sl) / static_cast<float>(slices);
                const float dx = sinPhi * std::cos(theta);
                const float dy = cosPhi;
                const float dz = -sinPhi * std::sin(theta);
                // Organic bumpiness per vertex so canopy silhouette is ragged, never geometric
                const float bump = 0.90f + 0.16f * std::sin(theta * 3.0f + l * 1.7f)
                                         + 0.10f * std::cos(phi * 4.0f + l * 0.9f);
                const float sunMix = std::clamp(0.45f + 0.55f * dy, 0.0f, 1.0f);
                const float r = baseC.r * (1.0f - sunMix) + sunC.r * sunMix;
                const float g = baseC.g * (1.0f - sunMix) + sunC.g * sunMix;
                const float b = baseC.b * (1.0f - sunMix) + sunC.b * sunMix;

                mesh.addVertex({
                    lb.cx + dx * lb.rx * bump,
                    lb.cy + dy * lb.ry * bump,
                    lb.cz + dz * lb.rz * bump,
                    dx, dy, dz,
                    static_cast<float>(sl) / slices, static_cast<float>(st) / stacks,
                    r, g, b, 1.0f
                });
            }
        }
        const int rowStride = slices + 1;
        for (int st = 0; st < stacks; ++st) {
            for (int sl = 0; sl < slices; ++sl) {
                const uint32_t a = sBase + st * rowStride + sl;
                const uint32_t b = a + rowStride;
                const uint32_t c = b + 1;
                const uint32_t d = a + 1;
                if (st != 0) mesh.addTriangle(a, b, d);
                if (st != stacks - 1) mesh.addTriangle(b, c, d);
            }
        }
    }

    mesh.finalizeBounds();
    return mesh;
}

FlyoverTileMeshes buildFlyoverMeshes(const MapData &data, const ElevationSystem &elevation, const TileContent &tile) {
    FlyoverTileMeshes out;
    if (tile.elevatedSegs.empty()) return out;
    Q_UNUSED(data);

    const LinearColor white{1.0f, 1.0f, 1.0f, 1.0f};
    const LinearColor whitePaint = toLinearHex("#e5e4dc");
    const LinearColor yellowPaint = toLinearHex("#d8b44c");
    const LinearColor kerbTopCol = toLinearHex("#e6e4de");
    const LinearColor kerbSideCol = toLinearHex("#b7b5ae");
    const LinearColor parapetTopCol = toLinearHex("#dcdad2");
    const LinearColor parapetWallCol = toLinearHex("#c4c2ba");
    const LinearColor soffitSideCol = toLinearHex("#a5a49d");
    const LinearColor soffitBotCol = toLinearHex("#86857f");
    const LinearColor retainColA = toLinearHex("#b7b4ac");
    const LinearColor retainColB = toLinearHex("#aca9a1");
    const LinearColor pierCol = toLinearHex("#b5b4ad");
    const LinearColor pierPlinthCol = toLinearHex("#919089");
    const LinearColor capBeamCol = toLinearHex("#a1a099");

    auto emitQuad3 = [&](MeshData &mesh,
                         const QVector3D &p0, const QVector3D &p1,
                         const QVector3D &p2, const QVector3D &p3,
                         const QVector3D &n,
                         float u0, float v0, float u1, float v1,
                         const LinearColor &c) {
        emitOrientedQuad(
            mesh,
            {p0.x(), p0.y(), p0.z(), n.x(), n.y(), n.z(), u0, v0, c.r, c.g, c.b, 1.0f},
            {p1.x(), p1.y(), p1.z(), n.x(), n.y(), n.z(), u1, v0, c.r, c.g, c.b, 1.0f},
            {p2.x(), p2.y(), p2.z(), n.x(), n.y(), n.z(), u1, v1, c.r, c.g, c.b, 1.0f},
            {p3.x(), p3.y(), p3.z(), n.x(), n.y(), n.z(), u0, v1, c.r, c.g, c.b, 1.0f});
    };

    auto emitBox3 = [&](MeshData &mesh,
                        const QVector3D &center,
                        const QVector3D &axisAlong,
                        const QVector3D &axisRight,
                        float halfL, float halfW,
                        float yBot, float yTop,
                        const LinearColor &sideCol,
                        const LinearColor &capCol) {
        const QVector3D cL = axisRight * halfW;
        const QVector3D cF = axisAlong * halfL;
        const QVector3D bl = center - cF - cL;
        const QVector3D br = center - cF + cL;
        const QVector3D fr = center + cF + cL;
        const QVector3D fl = center + cF - cL;

        const QVector3D b0(bl.x(), yBot, bl.z()), b1(br.x(), yBot, br.z()),
                        b2(fr.x(), yBot, fr.z()), b3(fl.x(), yBot, fl.z());
        const QVector3D t0(bl.x(), yTop, bl.z()), t1(br.x(), yTop, br.z()),
                        t2(fr.x(), yTop, fr.z()), t3(fl.x(), yTop, fl.z());

        emitQuad3(mesh, t0, t1, t2, t3, QVector3D(0.0f, 1.0f, 0.0f), 0.0f, 0.0f, 1.0f, 1.0f, capCol);
        emitQuad3(mesh, b0, b3, b2, b1, QVector3D(0.0f, -1.0f, 0.0f), 0.0f, 0.0f, 1.0f, 1.0f, capCol);
        emitQuad3(mesh, b1, b2, t2, t1, axisRight, 0.0f, 0.0f, 1.0f, 1.0f, sideCol);
        emitQuad3(mesh, b3, b0, t0, t3, -axisRight, 0.0f, 0.0f, 1.0f, 1.0f, sideCol);
        emitQuad3(mesh, b2, b3, t3, t2, axisAlong, 0.0f, 0.0f, 1.0f, 1.0f, sideCol);
        emitQuad3(mesh, b0, b1, t1, t0, -axisAlong, 0.0f, 0.0f, 1.0f, 1.0f, sideCol);
    };

    // Compute smooth mitered right-hand lateral vector in 3D XZ at sample vertex idx
    auto sampleRightOffset = [](const ElevationSystem::WayProfile &wp, int idx) -> QVector3D {
        const int n = static_cast<int>(wp.samples.size());
        QVector3D d0(0.0f, 0.0f, 0.0f), d1(0.0f, 0.0f, 0.0f);
        if (idx > 0) {
            const float dx = wp.samples[idx].mapX - wp.samples[idx - 1].mapX;
            const float dz = -(wp.samples[idx].mapY - wp.samples[idx - 1].mapY);
            const float l = std::hypot(dx, dz);
            if (l > 1e-4f) d0 = QVector3D(dx / l, 0.0f, dz / l);
        }
        if (idx + 1 < n) {
            const float dx = wp.samples[idx + 1].mapX - wp.samples[idx].mapX;
            const float dz = -(wp.samples[idx + 1].mapY - wp.samples[idx].mapY);
            const float l = std::hypot(dx, dz);
            if (l > 1e-4f) d1 = QVector3D(dx / l, 0.0f, dz / l);
        }
        QVector3D t = d0 + d1;
        if (t.lengthSquared() < 1e-5f) t = (d1.lengthSquared() > 0.0f) ? d1 : d0;
        t.normalize();
        const QVector3D rgt(-t.z(), 0.0f, t.x());
        if (d0.lengthSquared() > 0.0f && d1.lengthSquared() > 0.0f) {
            const QVector3D r1(-d1.z(), 0.0f, d1.x());
            const float denom = std::max(0.72f, QVector3D::dotProduct(rgt, r1));
            return rgt * std::min(1.38f, 1.0f / denom);
        }
        return rgt;
    };

    const auto &profiles = elevation.profiles();
    for (const auto &seg : tile.elevatedSegs) {
        const int edgeIdx = seg.first;
        const int k = seg.second;
        if (edgeIdx < 0 || edgeIdx >= static_cast<int>(profiles.size())) continue;
        const ElevationSystem::WayProfile &wp = profiles[edgeIdx];
        if (k < 0 || k + 1 >= static_cast<int>(wp.samples.size())) continue;

        const ElevationSystem::ProfileSample &a = wp.samples[k];
        const ElevationSystem::ProfileSample &b = wp.samples[k + 1];
        const float dx = b.mapX - a.mapX;
        const float dz = -(b.mapY - a.mapY);
        const float segLen = std::hypot(dx, dz);
        if (segLen < 0.05f) continue;

        const float sMid = 0.5f * (a.s + b.s);
        const bool segInGap = elevation.isInGap(edgeIdx, sMid);
        const float hw = wp.halfWidth;
        const QVector3D fwd(dx / segLen, 0.0f, dz / segLen);
        const QVector3D rSeg(-fwd.z(), 0.0f, fwd.x());
        const QVector3D rA = sampleRightOffset(wp, k);
        const QVector3D rB = sampleRightOffset(wp, k + 1);

        const QVector3D centerA(a.mapX, 0.0f, -a.mapY);
        const QVector3D centerB(b.mapX, 0.0f, -b.mapY);

        if (segInGap) {
            // Expose clean sheared deck slab caps on open-gap boundaries where adjacent seg is solid
            if (k > 0 && !elevation.isInGap(edgeIdx, 0.5f * (wp.samples[k - 1].s + a.s)) && a.height > 1.0f) {
                emitBox3(out.structures, QVector3D(a.mapX, 0.0f, -a.mapY), fwd, rA,
                         0.25f, hw + 0.55f, std::max(0.0f, a.height - 1.15f), a.height + 0.15f,
                         soffitSideCol, soffitSideCol);
            }
            if (k + 2 < static_cast<int>(wp.samples.size()) &&
                !elevation.isInGap(edgeIdx, 0.5f * (b.s + wp.samples[k + 2].s)) && b.height > 1.0f) {
                emitBox3(out.structures, QVector3D(b.mapX, 0.0f, -b.mapY), fwd, rB,
                         0.25f, hw + 0.55f, std::max(0.0f, b.height - 1.15f), b.height + 0.15f,
                         soffitSideCol, soffitSideCol);
            }
            continue;
        }

        const float yA = std::max(0.022f, a.height + 0.02f);
        const float yB = std::max(0.022f, b.height + 0.02f);
        const float dh = yB - yA;
        QVector3D slopeN(-fwd.x() * dh, segLen, -fwd.z() * dh);
        slopeN.normalize();

        // 1. Elevated asphalt roadway surface
        const QVector3D aL = centerA - rA * hw + QVector3D(0.0f, yA, 0.0f);
        const QVector3D aR = centerA + rA * hw + QVector3D(0.0f, yA, 0.0f);
        const QVector3D bR = centerB + rB * hw + QVector3D(0.0f, yB, 0.0f);
        const QVector3D bL = centerB - rB * hw + QVector3D(0.0f, yB, 0.0f);
        emitQuad3(out.roadSurface, aL, aR, bR, bL, slopeN,
                  a.s * 0.5f, -hw * 0.5f, b.s * 0.5f, hw * 0.5f, white);

        // 2. Lane markings (center yellow dashes synced to a.s + white outer edge stripes)
        const float yMarkA = yA + 0.008f;
        const float yMarkB = yB + 0.008f;
        {
            // Center dashed line (3 m dash, 4 m gap = 7 m cycle)
            constexpr float kDash = 3.0f;
            constexpr float kCycle = 7.0f;
            const float startCycle = std::floor(a.s / kCycle) * kCycle;
            for (float ds0 = startCycle; ds0 < b.s; ds0 += kCycle) {
                const float dStart = std::max(ds0, a.s);
                const float dEnd = std::min(ds0 + kDash, b.s);
                if (dEnd - dStart < 0.18f) continue;
                const float f0 = (dStart - a.s) / segLen;
                const float f1 = (dEnd - a.s) / segLen;
                const QVector3D p0 = centerA + (centerB - centerA) * f0;
                const QVector3D p1 = centerA + (centerB - centerA) * f1;
                const float ym0 = yMarkA + (yMarkB - yMarkA) * f0;
                const float ym1 = yMarkA + (yMarkB - yMarkA) * f1;
                const QVector3D r0 = rA + (rB - rA) * f0;
                const QVector3D r1 = rA + (rB - rA) * f1;
                emitQuad3(out.laneMarkings,
                          p0 - r0 * 0.09f + QVector3D(0, ym0, 0),
                          p0 + r0 * 0.09f + QVector3D(0, ym0, 0),
                          p1 + r1 * 0.09f + QVector3D(0, ym1, 0),
                          p1 - r1 * 0.09f + QVector3D(0, ym1, 0),
                          slopeN, 0.0f, 0.0f, 1.0f, 1.0f, yellowPaint);
            }
            const float edgeOff = std::max(0.5f, hw - 0.35f);
            for (float side : {-1.0f, 1.0f}) {
                const float inOff = edgeOff - 0.07f;
                const float outOff = edgeOff + 0.07f;
                emitQuad3(out.laneMarkings,
                          centerA + rA * (side * inOff) + QVector3D(0, yMarkA, 0),
                          centerA + rA * (side * outOff) + QVector3D(0, yMarkA, 0),
                          centerB + rB * (side * outOff) + QVector3D(0, yMarkB, 0),
                          centerB + rB * (side * inOff) + QVector3D(0, yMarkB, 0),
                          slopeN, 0.0f, 0.0f, 1.0f, 1.0f, whitePaint);
            }
        }

        const float avgH = 0.5f * (a.height + b.height);

        // 3. Kerbs + 1 m solid parapets on deck & raised ramp sections
        if (avgH >= 0.06f) {
            const float kerbTopOffA = (a.height > 0.05f) ? 0.15f : 0.0f;
            const float kerbTopOffB = (b.height > 0.05f) ? 0.15f : 0.0f;
            const float kerbOut = hw + 0.32f;

            // Right (+1) and Left (-1) kerbs
            for (float side : {-1.0f, 1.0f}) {
                const QVector3D aInBot = centerA + rA * (side * hw) + QVector3D(0, yA, 0);
                const QVector3D aInTop = centerA + rA * (side * hw) + QVector3D(0, yA + kerbTopOffA, 0);
                const QVector3D aOutTop = centerA + rA * (side * kerbOut) + QVector3D(0, yA + kerbTopOffA, 0);
                const QVector3D bInBot = centerB + rB * (side * hw) + QVector3D(0, yB, 0);
                const QVector3D bInTop = centerB + rB * (side * hw) + QVector3D(0, yB + kerbTopOffB, 0);
                const QVector3D bOutTop = centerB + rB * (side * kerbOut) + QVector3D(0, yB + kerbTopOffB, 0);

                emitQuad3(out.structures, aInBot, aInTop, bInTop, bInBot, -rSeg * side,
                          0.0f, 0.0f, 1.0f, 1.0f, kerbSideCol);
                emitQuad3(out.structures, aInTop, aOutTop, bOutTop, bInTop, slopeN,
                          0.0f, 0.0f, 1.0f, 1.0f, kerbTopCol);

                const bool wantParapet = (side < 0.0f) ? a.leftParapet : a.rightParapet;
                if (wantParapet && avgH >= 0.25f) {
                    const float pIn = hw + 0.22f;
                    const float pOut = hw + 0.56f;
                    const float pH = 1.00f;
                    const QVector3D paIB = centerA + rA * (side * pIn) + QVector3D(0, yA, 0);
                    const QVector3D paIT = centerA + rA * (side * pIn) + QVector3D(0, yA + pH, 0);
                    const QVector3D paOT = centerA + rA * (side * pOut) + QVector3D(0, yA + pH, 0);
                    const QVector3D paOB = centerA + rA * (side * pOut) + QVector3D(0, yA, 0);
                    const QVector3D pbIB = centerB + rB * (side * pIn) + QVector3D(0, yB, 0);
                    const QVector3D pbIT = centerB + rB * (side * pIn) + QVector3D(0, yB + pH, 0);
                    const QVector3D pbOT = centerB + rB * (side * pOut) + QVector3D(0, yB + pH, 0);
                    const QVector3D pbOB = centerB + rB * (side * pOut) + QVector3D(0, yB, 0);

                    emitQuad3(out.structures, paIB, paIT, pbIT, pbIB, -rSeg * side,
                              0.0f, 0.0f, 1.0f, 1.0f, parapetWallCol);
                    emitQuad3(out.structures, paIT, paOT, pbOT, pbIT, slopeN,
                              0.0f, 0.0f, 1.0f, 1.0f, parapetTopCol);
                    emitQuad3(out.structures, paOB, pbOB, pbOT, paOT, rSeg * side,
                              0.0f, 0.0f, 1.0f, 1.0f, parapetWallCol);
                }
            }
        }

        const float outerDeckW = hw + 0.56f;

        // 4. Retaining walls on ramp approaches (< 3.6 m high)
        if (avgH >= 0.06f && avgH < 3.60f) {
            const LinearColor &rCol = (k % 2 == 0) ? retainColA : retainColB;
            constexpr float kGroundEmbedY = -0.15f;
            for (float side : {-1.0f, 1.0f}) {
                const QVector3D waBot = centerA + rA * (side * outerDeckW) + QVector3D(0, kGroundEmbedY, 0);
                const QVector3D waTop = centerA + rA * (side * outerDeckW) + QVector3D(0, yA + 0.02f, 0);
                const QVector3D wbTop = centerB + rB * (side * outerDeckW) + QVector3D(0, yB + 0.02f, 0);
                const QVector3D wbBot = centerB + rB * (side * outerDeckW) + QVector3D(0, kGroundEmbedY, 0);
                emitQuad3(out.structures, waBot, wbBot, wbTop, waTop, rSeg * side,
                          0.0f, 0.0f, 1.0f, 1.0f, rCol);
            }
        }

        // 5. Elevated deck underside soffit & sloped girder cheeks (avgH >= 1.25 m)
        if (avgH >= 1.25f) {
            const float soffitYA = std::max(-0.10f, a.height - 1.15f);
            const float soffitYB = std::max(-0.10f, b.height - 1.15f);
            const float soffitHalfW = hw * 0.62f;

            const QVector3D aOutL = centerA - rA * outerDeckW + QVector3D(0, yA, 0);
            const QVector3D aOutR = centerA + rA * outerDeckW + QVector3D(0, yA, 0);
            const QVector3D bOutL = centerB - rB * outerDeckW + QVector3D(0, yB, 0);
            const QVector3D bOutR = centerB + rB * outerDeckW + QVector3D(0, yB, 0);

            const QVector3D aBotL = centerA - rA * soffitHalfW + QVector3D(0, soffitYA, 0);
            const QVector3D aBotR = centerA + rA * soffitHalfW + QVector3D(0, soffitYA, 0);
            const QVector3D bBotL = centerB - rB * soffitHalfW + QVector3D(0, soffitYB, 0);
            const QVector3D bBotR = centerB + rB * soffitHalfW + QVector3D(0, soffitYB, 0);

            // Sloped box girder webs + bottom soffit
            QVector3D leftWebN = QVector3D::crossProduct(bBotL - aOutL, aBotL - aOutL);
            if (leftWebN.y() > 0.0f) leftWebN = -leftWebN;
            leftWebN.normalize();
            emitQuad3(out.structures, aOutL, bOutL, bBotL, aBotL, leftWebN,
                      0.0f, 0.0f, 1.0f, 1.0f, soffitSideCol);

            QVector3D rightWebN = QVector3D::crossProduct(aBotR - aOutR, bBotR - aOutR);
            if (rightWebN.y() > 0.0f) rightWebN = -rightWebN;
            rightWebN.normalize();
            emitQuad3(out.structures, aOutR, aBotR, bBotR, bOutR, rightWebN,
                      0.0f, 0.0f, 1.0f, 1.0f, soffitSideCol);

            emitQuad3(out.structures, aBotL, bBotL, bBotR, aBotR, QVector3D(0.0f, -1.0f, 0.0f),
                      0.0f, 0.0f, 1.0f, 1.0f, soffitBotCol);
        }

        // 6. Piers every 18 m with crossbeams on elevated spans (>= 3.6 m deck height)
        if (avgH >= 3.60f) {
            constexpr float kPierSpacing = 18.0f;
            for (float sPier = kPierSpacing; sPier < wp.totalLength - 4.0f; sPier += kPierSpacing) {
                if (sPier < a.s || sPier >= b.s) continue;
                if (elevation.isInGap(edgeIdx, sPier)) continue;

                const float f = std::clamp((sPier - a.s) / (b.s - a.s), 0.0f, 1.0f);
                const float pmx = a.mapX + f * (b.mapX - a.mapX);
                const float pmy = a.mapY + f * (b.mapY - a.mapY);
                const float ph = a.height + f * (b.height - a.height);
                const QVector3D pierCenter(pmx, 0.0f, -pmy);

                // Hammerhead crossbeam just below deck soffit
                const float capTop = ph - 1.12f;
                const float capBot = ph - 2.02f;
                emitBox3(out.structures, pierCenter, fwd, rSeg,
                         0.68f, hw * 0.86f, capBot, capTop, capBeamCol, capBeamCol);

                const float colTop = capBot + 0.05f;
                const bool centerClear = elevation.isClearForPier(pmx, pmy, 1.9f);
                if (centerClear && hw < 6.0f) {
                    emitBox3(out.structures, pierCenter, fwd, rSeg,
                             0.72f, 0.85f, -0.15f, 0.45f, pierPlinthCol, pierPlinthCol);
                    emitBox3(out.structures, pierCenter, fwd, rSeg,
                             0.60f, 0.72f, 0.45f, colTop, pierCol, pierCol);
                } else {
                    const float straddleOff = hw * 0.64f;
                    const float lx = pmx - rSeg.x() * straddleOff;
                    const float ly = pmy + rSeg.z() * straddleOff; // note worldZ = -mapY
                    const float rx = pmx + rSeg.x() * straddleOff;
                    const float ry = pmy - rSeg.z() * straddleOff;
                    if (elevation.isClearForPier(lx, ly, 1.4f)) {
                        const QVector3D cL(lx, 0.0f, -ly);
                        emitBox3(out.structures, cL, fwd, rSeg, 0.55f, 0.55f, -0.15f, 0.45f, pierPlinthCol, pierPlinthCol);
                        emitBox3(out.structures, cL, fwd, rSeg, 0.48f, 0.48f, 0.45f, colTop, pierCol, pierCol);
                    }
                    if (elevation.isClearForPier(rx, ry, 1.4f)) {
                        const QVector3D cR(rx, 0.0f, -ry);
                        emitBox3(out.structures, cR, fwd, rSeg, 0.55f, 0.55f, -0.15f, 0.45f, pierPlinthCol, pierPlinthCol);
                        emitBox3(out.structures, cR, fwd, rSeg, 0.48f, 0.48f, 0.45f, colTop, pierCol, pierCol);
                    }
                }
            }
        }
    }

    out.roadSurface.finalizeBounds();
    out.laneMarkings.finalizeBounds();
    out.structures.finalizeBounds();
    return out;
}

} // namespace GeometryBuilders
