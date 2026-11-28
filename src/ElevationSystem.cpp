#include "ElevationSystem.h"

#include <QDebug>
#include <QHash>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kRadToDeg = 180.0f / kPi;
constexpr float kMaxSegmentSampleLen = 8.0f;
constexpr float kBaseDeckHeight = 6.5f;
constexpr float kRailDeckHeight = 7.0f;
constexpr float kBaseRampLength = 110.0f; // smoothstep ~6% grade for 6.5 m

float smoothstep01(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float pointToSegDistSq2D(float px, float py, float ax, float ay, float bx, float by,
                         float *outT = nullptr) {
    const float dx = bx - ax;
    const float dy = by - ay;
    const float lenSq = dx * dx + dy * dy;
    if (lenSq <= 1e-8f) {
        if (outT) *outT = 0.0f;
        const float ex = px - ax;
        const float ey = py - ay;
        return ex * ex + ey * ey;
    }
    const float t = std::clamp(((px - ax) * dx + (py - ay) * dy) / lenSq, 0.0f, 1.0f);
    if (outT) *outT = t;
    const float cx = ax + t * dx;
    const float cy = ay + t * dy;
    const float ex = px - cx;
    const float ey = py - cy;
    return ex * ex + ey * ey;
}

float segToSegDist2D(float a0x, float a0y, float a1x, float a1y,
                     float b0x, float b0y, float b1x, float b1y) {
    auto cross = [](float ax, float ay, float bx, float by) { return ax * by - ay * bx; };
    const float d1 = cross(b1x - b0x, b1y - b0y, a0x - b0x, a0y - b0y);
    const float d2 = cross(b1x - b0x, b1y - b0y, a1x - b0x, a1y - b0y);
    const float d3 = cross(a1x - a0x, a1y - a0y, b0x - a0x, b0y - a0y);
    const float d4 = cross(a1x - a0x, a1y - a0y, b1x - a0x, b1y - a0y);
    if (((d1 > 0.0f && d2 < 0.0f) || (d1 < 0.0f && d2 > 0.0f)) &&
        ((d3 > 0.0f && d4 < 0.0f) || (d3 < 0.0f && d4 > 0.0f))) {
        return 0.0f;
    }
    const float dsq = std::min({
        pointToSegDistSq2D(a0x, a0y, b0x, b0y, b1x, b1y),
        pointToSegDistSq2D(a1x, a1y, b0x, b0y, b1x, b1y),
        pointToSegDistSq2D(b0x, b0y, a0x, a0y, a1x, a1y),
        pointToSegDistSq2D(b1x, b1y, a0x, a0y, a1x, a1y)
    });
    return std::sqrt(dsq);
}

int highwayRank(const RoadEdge &edge) {
    const QString &hw = edge.highway;
    if (hw == QLatin1String("motorway") || hw == QLatin1String("trunk")) return 5;
    if (hw == QLatin1String("primary")) return 4;
    if (hw == QLatin1String("secondary")) return 3;
    if (hw.endsWith(QLatin1String("_link"))) return 3;
    if (hw == QLatin1String("tertiary")) return 2;
    if (hw == QLatin1String("unclassified") || hw == QLatin1String("residential")) return 1;
    return 0;
}

bool isFlyoverBridgeEdge(const RoadEdge &edge) {
    if (!edge.bridge || edge.tunnel || edge.points.size() < 2) {
        return false;
    }
    if (edge.hasLayer) {
        return edge.layer > 0;
    }
    const QString &hw = edge.highway;
    if (hw == QLatin1String("primary") ||
        hw == QLatin1String("secondary") ||
        hw == QLatin1String("trunk") ||
        hw == QLatin1String("motorway")) {
        return true;
    }
    if (hw == QLatin1String("primary_link") ||
        hw == QLatin1String("secondary_link") ||
        hw == QLatin1String("trunk_link") ||
        hw == QLatin1String("motorway_link")) {
        return true;
    }
    if (edge.name.contains(QStringLiteral("Flyover"), Qt::CaseInsensitive) ||
        edge.name.contains(QStringLiteral("Overbridge"), Qt::CaseInsensitive)) {
        return true;
    }
    return false;
}

bool isArterialContinuationCandidate(const RoadEdge &edge) {
    if (edge.tunnel || edge.points.size() < 2) return false;
    const QString &hw = edge.highway;
    return (hw == QLatin1String("primary") ||
            hw == QLatin1String("secondary") ||
            hw == QLatin1String("trunk") ||
            hw == QLatin1String("motorway") ||
            hw == QLatin1String("tertiary") ||
            hw.endsWith(QLatin1String("_link")) ||
            hw == QLatin1String("unclassified"));
}

// Compute outward tangent at node N (moving AWAY from node N into edge)
QPointF edgeDirAwayFromNode(const RoadEdge &edge, qint64 nodeId) {
    const int n = edge.points.size();
    if (n < 2) return QPointF(0.0, 0.0);
    QPointF d(0.0, 0.0);
    if (edge.fromNode == nodeId) {
        for (int i = 1; i < n; ++i) {
            d = edge.points[i] - edge.points[0];
            if (std::hypot(d.x(), d.y()) > 1.0) break;
        }
    } else {
        for (int i = n - 2; i >= 0; --i) {
            d = edge.points[i] - edge.points[n - 1];
            if (std::hypot(d.x(), d.y()) > 1.0) break;
        }
    }
    const double len = std::hypot(d.x(), d.y());
    if (len < 1e-4) return QPointF(0.0, 0.0);
    return QPointF(d.x() / len, d.y() / len);
}

// Compute tangent arriving INTO node N from inside edge
QPointF edgeDirTowardNode(const RoadEdge &edge, qint64 nodeId) {
    const QPointF away = edgeDirAwayFromNode(edge, nodeId);
    return QPointF(-away.x(), -away.y());
}

float computePolylineLength(const RoadEdge &edge) {
    if (edge.length > 0.1f) return edge.length;
    float sum = 0.0f;
    for (int i = 1; i < edge.points.size(); ++i) {
        const QPointF d = edge.points[i] - edge.points[i - 1];
        sum += static_cast<float>(std::hypot(d.x(), d.y()));
    }
    return sum;
}

float yawDegFromMapDelta(float dMapX, float dMapY) {
    // World: dx = dMapX, dz = -dMapY. Car forward: (sin(yaw), -cos(yaw))
    const float worldDx = dMapX;
    const float worldDz = -dMapY;
    return std::atan2(worldDx, -worldDz) * kRadToDeg;
}

} // namespace

ElevationSystem::ElevationSystem(QObject *parent)
    : QObject(parent) {}

float ElevationSystem::roadWidthForEdge(const RoadEdge &edge) {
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
        if (edge.highway.endsWith(QLatin1String("_link"))) return 5.5f;
        if (edge.highway == QLatin1String("unclassified")) return 5.0f;
        return 3.0f;
    }
}

void ElevationSystem::initialize(const MapData &mapData) {
    m_mapData = &mapData;
    const auto &edges = mapData.edges();
    const int numEdges = static_cast<int>(edges.size());

    m_profiles.clear();
    m_profiles.resize(numEdges);
    m_isElevated.assign(numEdges, false);
    m_twinEdge.assign(numEdges, -1);
    m_chains.clear();
    m_parapets.clear();
    m_openGaps.clear();

    if (numEdges == 0) {
        buildSpatialGrids();
        return;
    }

    // 1. Build node -> incident edge lists and detect reverse twin edges
    QHash<qint64, std::vector<int>> nodeEdges;
    nodeEdges.reserve(numEdges / 2);
    for (int i = 0; i < numEdges; ++i) {
        nodeEdges[edges[i].fromNode].push_back(i);
        nodeEdges[edges[i].toNode].push_back(i);
    }

    for (int i = 0; i < numEdges; ++i) {
        if (m_twinEdge[i] >= 0) continue;
        const RoadEdge &a = edges[i];
        if (a.points.size() < 2) continue;
        const float lenA = computePolylineLength(a);
        const QPointF midA = a.points[a.points.size() / 2];

        const auto it = nodeEdges.constFind(a.toNode);
        if (it == nodeEdges.constEnd()) continue;
        int bestTwin = -1;
        float bestMidDist = 3.0f;
        for (int j : it.value()) {
            if (j <= i || m_twinEdge[j] >= 0) continue;
            const RoadEdge &b = edges[j];
            if (b.fromNode != a.toNode || b.toNode != a.fromNode) continue;
            if (b.points.size() < 2) continue;
            const float lenB = computePolylineLength(b);
            if (std::abs(lenA - lenB) > std::max(2.0f, 0.05f * lenA)) continue;
            const QPointF midB = b.points[b.points.size() / 2];
            const float midDist = static_cast<float>(std::hypot(midA.x() - midB.x(), midA.y() - midB.y()));
            if (midDist < bestMidDist) {
                bestMidDist = midDist;
                bestTwin = j;
            }
        }
        if (bestTwin >= 0) {
            m_twinEdge[i] = bestTwin;
            m_twinEdge[bestTwin] = i;
        }
    }

    // Helper: canonical physical representative for an edge
    auto canonicalEdge = [&](int e) -> int {
        const int t = m_twinEdge[e];
        return (t >= 0 && t < e) ? t : e;
    };

    // Helper: unique physical edges incident to a node
    auto uniquePhysicalEdgesAtNode = [&](qint64 nodeId) -> std::vector<int> {
        std::vector<int> res;
        const auto it = nodeEdges.constFind(nodeId);
        if (it == nodeEdges.constEnd()) return res;
        for (int e : it.value()) {
            const int c = canonicalEdge(e);
            if (std::find(res.begin(), res.end(), c) == res.end()) {
                res.push_back(c);
            }
        }
        return res;
    };

    // 2. Identify flyover bridge edges & group into connected components
    std::vector<bool> isBridgeFlag(numEdges, false);
    for (int i = 0; i < numEdges; ++i) {
        if (isFlyoverBridgeEdge(edges[i])) {
            isBridgeFlag[i] = true;
        }
    }
    // Mirror bridge flag across exact reverse twins (in case OSM tag differed slightly)
    for (int i = 0; i < numEdges; ++i) {
        if (isBridgeFlag[i] && m_twinEdge[i] >= 0 && !edges[m_twinEdge[i]].tunnel) {
            isBridgeFlag[m_twinEdge[i]] = true;
        }
    }

    std::vector<int> edgeComponent(numEdges, -1);
    std::vector<std::vector<int>> compBridges;
    for (int i = 0; i < numEdges; ++i) {
        if (!isBridgeFlag[i] || edgeComponent[i] >= 0) continue;
        const int compId = static_cast<int>(compBridges.size());
        std::vector<int> members;
        std::queue<int> q;
        q.push(i);
        edgeComponent[i] = compId;
        while (!q.empty()) {
            const int cur = q.front();
            q.pop();
            members.push_back(cur);
            const qint64 nodes[2] = {edges[cur].fromNode, edges[cur].toNode};
            for (qint64 nid : nodes) {
                const auto it = nodeEdges.constFind(nid);
                if (it == nodeEdges.constEnd()) continue;
                for (int nxt : it.value()) {
                    if (isBridgeFlag[nxt] && edgeComponent[nxt] < 0) {
                        edgeComponent[nxt] = compId;
                        q.push(nxt);
                    }
                }
            }
        }
        compBridges.push_back(std::move(members));
    }

    // 3. Per-edge end-ramp boundary state (height & target distance along approach / bridge borrow)
    // We store exact endpoint smoothstep constraints for every elevated/ramp canonical edge.
    struct RampCurveConstraint {
        bool active = false;
        float distAtStart = 0.0f; // Distance from ground end along ramp curve at edge's fromNode
        float distAtEnd = 0.0f;   // Distance from ground end along ramp curve at edge's toNode
        float totalLen = kBaseRampLength;
        float deckHeight = kBaseDeckHeight;
        int componentId = -1;
        bool isBridge = false;
    };

    // An edge can receive a ramp curve from its start terminal and/or its end terminal.
    struct EdgeCurves {
        std::vector<RampCurveConstraint> curves;
        int componentId = -1;
        float deckHeight = 0.0f;
        bool isBridge = false;
        bool isRailOverbridge = false;
        int layer = 0;
    };
    std::vector<EdgeCurves> edgeCurves(numEdges);

    // 4. For each flyover component, determine deck height and trace approach ramps at terminal nodes
    for (int compId = 0; compId < static_cast<int>(compBridges.size()); ++compId) {
        const auto &members = compBridges[compId];
        const bool crossesRail = checkComponentCrossesRailway(members);
        const float deckH = crossesRail ? kRailDeckHeight : kBaseDeckHeight;
        const float targetRampLen = crossesRail ? (kRailDeckHeight * (kBaseRampLength / kBaseDeckHeight))
                                                : kBaseRampLength;

        FlyoverChainInfo chainInfo;
        chainInfo.componentId = compId;
        chainInfo.deckHeight = deckH;
        chainInfo.isRailOverbridge = crossesRail;

        QSet<qint64> terminalNodes;
        for (int e : members) {
            EdgeCurves &ec = edgeCurves[e];
            ec.componentId = compId;
            ec.deckHeight = deckH;
            ec.isBridge = true;
            ec.isRailOverbridge = crossesRail;
            ec.layer = edges[e].hasLayer ? std::max(1, edges[e].layer) : 1;
            if (chainInfo.name.isEmpty() && !edges[e].name.isEmpty()) {
                chainInfo.name = edges[e].name;
            }
            if (canonicalEdge(e) == e) {
                chainInfo.bridgeEdges.push_back(e);
            }
            terminalNodes.insert(edges[e].fromNode);
            terminalNodes.insert(edges[e].toNode);
        }
        if (chainInfo.name.isEmpty()) {
            chainInfo.name = QStringLiteral("Flyover #%1").arg(compId + 1);
        }

        // Process every boundary node attached to at least one bridge edge and at least one non-bridge arterial edge
        for (qint64 termNode : terminalNodes) {
            std::vector<int> bridgeDirs;
            const auto physAtTerm = uniquePhysicalEdgesAtNode(termNode);
            for (int ce : physAtTerm) {
                if (isBridgeFlag[ce]) bridgeDirs.push_back(ce);
            }
            if (bridgeDirs.empty()) continue;

            // Find bridge edge entering termNode (pick primary direction; if interior Y-junction with >=2 bridges
            // and no continuing non-bridge arterial aligned with any bridge, it won't produce spurious ramps)
            for (int bridgeCe : bridgeDirs) {
                const QPointF bridgeInDir = edgeDirTowardNode(edges[bridgeCe], termNode);

                // Check if another bridge edge continues cleanly past termNode (interior joint / Y-junction)
                bool continuesAsBridge = false;
                for (int otherBr : bridgeDirs) {
                    if (otherBr == bridgeCe) continue;
                    const QPointF brOutDir = edgeDirAwayFromNode(edges[otherBr], termNode);
                    const float brDot = static_cast<float>(bridgeInDir.x() * brOutDir.x() + bridgeInDir.y() * brOutDir.y());
                    if (brDot > 0.20f) {
                        continuesAsBridge = true;
                        break;
                    }
                }
                if (continuesAsBridge) continue;

                // Find candidate continuing non-bridge arterial edges at termNode
                std::vector<int> startCands;
                for (int ce : physAtTerm) {
                    if (isBridgeFlag[ce]) continue;
                    if (!isArterialContinuationCandidate(edges[ce])) continue;
                    const QPointF outDir = edgeDirAwayFromNode(edges[ce], termNode);
                    const float dot = static_cast<float>(bridgeInDir.x() * outDir.x() + bridgeInDir.y() * outDir.y());
                    if (dot > 0.25f) {
                        startCands.push_back(ce);
                    }
                }
                if (startCands.empty()) {
                    for (int ce : physAtTerm) {
                        if (isBridgeFlag[ce] || edges[ce].tunnel || edges[ce].points.size() < 2) continue;
                        const QPointF outDir = edgeDirAwayFromNode(edges[ce], termNode);
                        const float dot = static_cast<float>(bridgeInDir.x() * outDir.x() + bridgeInDir.y() * outDir.y());
                        if (dot > 0.15f) {
                            startCands.push_back(ce);
                        }
                    }
                }
                // If bridge meets a dead-end or perpendicular T-junction right at termNode,
                // smoothly ramp down inside the end of bridgeCe so no sheer cliff exists.
                if (startCands.empty()) {
                    const float bridgeLen = computePolylineLength(edges[bridgeCe]);
                    const float borrowLen = std::min(targetRampLen, 0.45f * bridgeLen);
                    if (borrowLen > 1.0f) {
                        const bool bridgeIntoTerm = (edges[bridgeCe].toNode == termNode);
                        RampCurveConstraint brc;
                        brc.active = true;
                        brc.totalLen = borrowLen;
                        brc.deckHeight = deckH;
                        brc.componentId = compId;
                        brc.isBridge = true;
                        if (bridgeIntoTerm) {
                            brc.distAtStart = bridgeLen;
                            brc.distAtEnd = 0.0f;
                        } else {
                            brc.distAtStart = 0.0f;
                            brc.distAtEnd = bridgeLen;
                        }
                        edgeCurves[bridgeCe].curves.push_back(brc);
                        if (m_twinEdge[bridgeCe] >= 0) {
                            RampCurveConstraint twinBrc = brc;
                            std::swap(twinBrc.distAtStart, twinBrc.distAtEnd);
                            edgeCurves[m_twinEdge[bridgeCe]].curves.push_back(twinBrc);
                        }
                    }
                    continue;
                }

                // Sort candidates so higher tier / better collinearity come first; avoid picking ground slip roads if >1
                std::sort(startCands.begin(), startCands.end(), [&](int a, int b) {
                    const QPointF dA = edgeDirAwayFromNode(edges[a], termNode);
                    const QPointF dB = edgeDirAwayFromNode(edges[b], termNode);
                    const float dotA = static_cast<float>(bridgeInDir.x() * dA.x() + bridgeInDir.y() * dA.y());
                    const float dotB = static_cast<float>(bridgeInDir.x() * dB.x() + bridgeInDir.y() * dB.y());
                    const float scoreA = static_cast<float>(highwayRank(edges[a])) * 1.5f + dotA;
                    const float scoreB = static_cast<float>(highwayRank(edges[b])) * 1.5f + dotB;
                    return scoreA > scoreB;
                });

                // Only follow forks if both top candidates are genuine primary/secondary/trunk/link fork arms
                std::vector<int> chosenStarts;
                chosenStarts.push_back(startCands[0]);
                for (size_t k = 1; k < startCands.size(); ++k) {
                    const int cand = startCands[k];
                    if (highwayRank(edges[cand]) >= 3 && highwayRank(edges[cand]) >= highwayRank(edges[startCands[0]]) - 1) {
                        const QPointF d0 = edgeDirAwayFromNode(edges[startCands[0]], termNode);
                        const QPointF dk = edgeDirAwayFromNode(edges[cand], termNode);
                        const float forkDot = static_cast<float>(d0.x() * dk.x() + d0.y() * dk.y());
                        if (forkDot > 0.2f && forkDot < 0.995f) {
                            chosenStarts.push_back(cand);
                        }
                    }
                }

                for (int firstCe : chosenStarts) {
                    struct ChainStep {
                        int ce = -1;
                        bool forward = true; // true if walking fromNode -> toNode
                        float len = 0.0f;
                    };
                    std::vector<ChainStep> steps;
                    float availOutLen = 0.0f;
                    qint64 curNode = termNode;
                    int curCe = firstCe;
                    QSet<int> visitedCe;
                    bool hitAnotherBridge = false;

                    while (curCe >= 0 && availOutLen < targetRampLen) {
                        if (visitedCe.contains(curCe)) break;
                        visitedCe.insert(curCe);

                        const RoadEdge &ceEdge = edges[curCe];
                        const bool fwd = (ceEdge.fromNode == curNode);
                        const qint64 nextNode = fwd ? ceEdge.toNode : ceEdge.fromNode;
                        const float segLen = computePolylineLength(ceEdge);
                        const float takeLen = std::min(segLen, targetRampLen - availOutLen);
                        steps.push_back({curCe, fwd, segLen});
                        availOutLen += takeLen;

                        if (availOutLen >= targetRampLen - 0.1f) {
                            break;
                        }

                        // Advance to continuing non-bridge edge from nextNode
                        const QPointF curInDir = edgeDirTowardNode(ceEdge, nextNode);
                        const auto nextPhys = uniquePhysicalEdgesAtNode(nextNode);

                        // Stop cleanly if nextNode connects directly into another elevated bridge
                        bool nextIsBridge = false;
                        for (int ne : nextPhys) {
                            if (ne != curCe && isBridgeFlag[ne]) {
                                const QPointF nOut = edgeDirAwayFromNode(edges[ne], nextNode);
                                const float dot = static_cast<float>(curInDir.x() * nOut.x() + curInDir.y() * nOut.y());
                                if (dot > 0.25f) {
                                    nextIsBridge = true;
                                    break;
                                }
                            }
                        }
                        if (nextIsBridge) {
                            hitAnotherBridge = true;
                            break;
                        }

                        // Stop before crossing an arterial roundabout / T-junction (>= 2 non-collinear other main roads)
                        int bestNextCe = -1;
                        float bestNextScore = -1e9f;
                        int mainSideBranches = 0;
                        for (int ne : nextPhys) {
                            if (ne == curCe) continue;
                            if (!isArterialContinuationCandidate(edges[ne])) continue;
                            const QPointF nOut = edgeDirAwayFromNode(edges[ne], nextNode);
                            const float dot = static_cast<float>(curInDir.x() * nOut.x() + curInDir.y() * nOut.y());
                            if (dot < 0.35f) {
                                if (highwayRank(edges[ne]) >= 3) mainSideBranches++;
                                continue;
                            }
                            const float score = static_cast<float>(highwayRank(edges[ne])) * 1.5f + dot;
                            if (score > bestNextScore) {
                                bestNextScore = score;
                                bestNextCe = ne;
                            }
                        }
                        // If there's a cross/perpendicular major road (roundabout or T-junction), stop ramp before entering junction
                        if (mainSideBranches >= 2 || bestNextCe < 0) {
                            break;
                        }

                        curNode = nextNode;
                        curCe = bestNextCe;
                    }

                    if (steps.empty() || availOutLen < 1.0f) continue;

                    // If we stopped early at a T-junction / roundabout (< targetRampLen) and didn't hit another bridge,
                    // borrow the shortfall onto the bridge edge adjacent to termNode so ground cross-roads stay at y = 0.
                    float borrowOnBridge = 0.0f;
                    const float bridgeLen = computePolylineLength(edges[bridgeCe]);
                    if (!hitAnotherBridge && availOutLen < targetRampLen) {
                        const float deficit = targetRampLen - availOutLen;
                        borrowOnBridge = std::min(deficit, 0.45f * bridgeLen);
                    }
                    const float totalRampLen = availOutLen + borrowOnBridge;

                    // Apply ramp curve to approach chain edges (walking outward from termNode: d = 0 -> availOutLen)
                    float distSoFar = 0.0f;
                    for (const ChainStep &st : steps) {
                        const float d0 = distSoFar;
                        const float d1 = distSoFar + st.len;
                        // dFromGround = availOutLen - d
                        const float g0 = availOutLen - d0;
                        const float g1 = availOutLen - d1;

                        RampCurveConstraint rc;
                        rc.active = true;
                        rc.totalLen = totalRampLen;
                        rc.deckHeight = deckH;
                        rc.componentId = compId;
                        rc.isBridge = false;
                        if (st.forward) {
                            rc.distAtStart = g0;
                            rc.distAtEnd = g1;
                        } else {
                            rc.distAtStart = g1;
                            rc.distAtEnd = g0;
                        }
                        auto applyTo = [&](int eIdx, const RampCurveConstraint &c) {
                            EdgeCurves &ec = edgeCurves[eIdx];
                            if (ec.componentId < 0) ec.componentId = compId;
                            ec.deckHeight = std::max(ec.deckHeight, deckH);
                            ec.isRailOverbridge = ec.isRailOverbridge || crossesRail;
                            ec.layer = std::max(ec.layer, 1);
                            ec.curves.push_back(c);
                        };
                        applyTo(st.ce, rc);
                        if (m_twinEdge[st.ce] >= 0) {
                            // Twin edge has swapped from/to nodes, so from/to dists swap
                            RampCurveConstraint twinRc = rc;
                            std::swap(twinRc.distAtStart, twinRc.distAtEnd);
                            applyTo(m_twinEdge[st.ce], twinRc);
                        }
                        distSoFar += st.len;
                    }

                    // If we borrowed onto the bridge edge, apply matching ramp curve onto bridgeCe and its twin
                    if (borrowOnBridge > 0.1f) {
                        const bool bridgeIntoTerm = (edges[bridgeCe].toNode == termNode);
                        // Distance inward along bridge from termNode: b = 0 -> dFromGround = availOutLen; b = L -> availOutLen + L
                        const float gAtTerm = availOutLen;
                        const float gAtFar = availOutLen + bridgeLen;
                        RampCurveConstraint brc;
                        brc.active = true;
                        brc.totalLen = totalRampLen;
                        brc.deckHeight = deckH;
                        brc.componentId = compId;
                        brc.isBridge = true;
                        if (bridgeIntoTerm) {
                            brc.distAtStart = gAtFar;
                            brc.distAtEnd = gAtTerm;
                        } else {
                            brc.distAtStart = gAtTerm;
                            brc.distAtEnd = gAtFar;
                        }
                        edgeCurves[bridgeCe].curves.push_back(brc);
                        if (m_twinEdge[bridgeCe] >= 0) {
                            RampCurveConstraint twinBrc = brc;
                            std::swap(twinBrc.distAtStart, twinBrc.distAtEnd);
                            edgeCurves[m_twinEdge[bridgeCe]].curves.push_back(twinBrc);
                        }
                    }

                    // Record primary uphill entry for PgUp / automated tests (first valid ramp foot found)
                    if (chainInfo.primaryEntryEdge < 0 && !steps.empty()) {
                        const ChainStep &lastSt = steps.back();
                        const int entryEdge = lastSt.forward ? lastSt.ce : (m_twinEdge[lastSt.ce] >= 0 ? m_twinEdge[lastSt.ce] : lastSt.ce);
                        chainInfo.primaryEntryEdge = entryEdge;
                        chainInfo.testBridgeEdge = bridgeCe;

                        // Interpolate ramp foot point and uphill unit tangent by exact cumulative arc length along lastSt
                        const RoadEdge &eObj = edges[lastSt.ce];
                        const int nPts = eObj.points.size();
                        std::vector<float> eCum(nPts, 0.0f);
                        for (int p = 1; p < nPts; ++p) {
                            eCum[p] = eCum[p - 1] + static_cast<float>(std::hypot(
                                eObj.points[p].x() - eObj.points[p - 1].x(),
                                eObj.points[p].y() - eObj.points[p - 1].y()));
                        }
                        const float edgeTotalLen = std::max(0.1f, eCum.back());
                        const float distFromTermOnLast = std::clamp(availOutLen - (distSoFar - lastSt.len), 0.0f, edgeTotalLen);
                        // Distance along eObj's own fromNode->toNode direction corresponding to ramp foot
                        const float targetS = lastSt.forward ? distFromTermOnLast : (edgeTotalLen - distFromTermOnLast);

                        QPointF footPt = eObj.points[0];
                        QPointF uphillVec(0.0, 0.0);
                        for (int p = 1; p < nPts; ++p) {
                            if (eCum[p] >= targetS - 1e-4f || p + 1 == nPts) {
                                const float segL = std::max(1e-4f, eCum[p] - eCum[p - 1]);
                                const float t = std::clamp((targetS - eCum[p - 1]) / segL, 0.0f, 1.0f);
                                footPt = eObj.points[p - 1] + (eObj.points[p] - eObj.points[p - 1]) * t;
                                const QPointF segDir = eObj.points[p] - eObj.points[p - 1];
                                // Walking uphill toward termNode is -segDir when forward, +segDir when reversed
                                uphillVec = lastSt.forward ? -segDir : segDir;
                                break;
                            }
                        }
                        if (std::hypot(uphillVec.x(), uphillVec.y()) < 0.01) {
                            uphillVec = -edgeDirAwayFromNode(edges[firstCe], termNode);
                        }
                        const double uLen = std::max(0.001, std::hypot(uphillVec.x(), uphillVec.y()));
                        const double ux = uphillVec.x() / uLen;
                        const double uy = uphillVec.y() / uLen;
                        // Place 2.5 m inside the ramp foot heading straight uphill along roadway centerline
                        const float spawnMapX = static_cast<float>(footPt.x() + ux * 2.5);
                        const float spawnMapY = static_cast<float>(footPt.y() + uy * 2.5);
                        chainInfo.entryWorldX = spawnMapX;
                        chainInfo.entryWorldZ = -spawnMapY;
                        chainInfo.entryYawDeg = yawDegFromMapDelta(static_cast<float>(ux), static_cast<float>(uy));
                        chainInfo.testStartX = chainInfo.entryWorldX;
                        chainInfo.testStartZ = chainInfo.entryWorldZ;
                        chainInfo.testStartYawDeg = chainInfo.entryYawDeg;
                    }
                }
            }
        }

        // Fallback entry if a tiny isolated bridge had no valid arterial approach candidate
        if (chainInfo.primaryEntryEdge < 0 && !chainInfo.bridgeEdges.empty()) {
            const int be = chainInfo.bridgeEdges.front();
            const RoadEdge &eObj = edges[be];
            if (eObj.points.size() >= 2) {
                chainInfo.primaryEntryEdge = be;
                chainInfo.testBridgeEdge = be;
                const QPointF p0 = eObj.points[0];
                const QPointF p1 = eObj.points[1];
                chainInfo.entryWorldX = static_cast<float>(p0.x());
                chainInfo.entryWorldZ = static_cast<float>(-p0.y());
                chainInfo.entryYawDeg = yawDegFromMapDelta(static_cast<float>(p1.x() - p0.x()),
                                                             static_cast<float>(p1.y() - p0.y()));
                chainInfo.testStartX = chainInfo.entryWorldX;
                chainInfo.testStartZ = chainInfo.entryWorldZ;
                chainInfo.testStartYawDeg = chainInfo.entryYawDeg;
            }
        }

        m_chains.push_back(std::move(chainInfo));
    }

    // 5. Build subdivided WayProfile samples for every elevated / ramp edge
    for (int i = 0; i < numEdges; ++i) {
        const EdgeCurves &ec = edgeCurves[i];
        if (!ec.isBridge && ec.curves.empty()) continue;

        const RoadEdge &edge = edges[i];
        if (edge.points.size() < 2) continue;

        // Compute arc-length s at each original vertex
        std::vector<float> origS(edge.points.size(), 0.0f);
        for (int p = 1; p < edge.points.size(); ++p) {
            const QPointF d = edge.points[p] - edge.points[p - 1];
            origS[p] = origS[p - 1] + static_cast<float>(std::hypot(d.x(), d.y()));
        }
        const float totalLen = origS.back();
        if (totalLen < 0.2f) continue;

        auto evalHeightAtFrac = [&](float frac) -> float {
            if (ec.curves.empty()) {
                return ec.deckHeight;
            }
            float h = ec.isBridge ? ec.deckHeight : 0.0f;
            for (const RampCurveConstraint &c : ec.curves) {
                const float g = c.distAtStart + (c.distAtEnd - c.distAtStart) * frac;
                const float u = std::clamp(g / c.totalLen, 0.0f, 1.0f);
                const float hc = c.deckHeight * smoothstep01(u);
                if (ec.isBridge) {
                    h = std::min(h, hc);
                } else {
                    h = std::max(h, hc);
                }
            }
            return h;
        };

        WayProfile wp;
        wp.edgeIndex = i;
        wp.twinEdgeIndex = m_twinEdge[i];
        wp.componentId = ec.componentId;
        wp.layer = std::max(1, ec.layer);
        wp.deckHeight = ec.deckHeight;
        wp.totalLength = totalLen;
        wp.halfWidth = 0.5f * roadWidthForEdge(edge);
        wp.isBridge = ec.isBridge;
        wp.isRamp = !ec.isBridge;
        wp.isRailOverbridge = ec.isRailOverbridge;
        wp.skipMesh = (m_twinEdge[i] >= 0 && i > m_twinEdge[i] &&
                       (edgeCurves[m_twinEdge[i]].isBridge || !edgeCurves[m_twinEdge[i]].curves.empty()));

        for (int p = 1; p < edge.points.size(); ++p) {
            const QPointF a = edge.points[p - 1];
            const QPointF b = edge.points[p];
            const float segLen = origS[p] - origS[p - 1];
            const int subSteps = std::max(1, static_cast<int>(std::ceil(segLen / kMaxSegmentSampleLen)));
            const int startK = (p == 1) ? 0 : 1;
            for (int k = startK; k <= subSteps; ++k) {
                const float t = static_cast<float>(k) / static_cast<float>(subSteps);
                const float sVal = origS[p - 1] + t * segLen;
                const float frac = sVal / totalLen;
                ProfileSample ps;
                ps.s = sVal;
                ps.mapX = static_cast<float>(a.x() + t * (b.x() - a.x()));
                ps.mapY = static_cast<float>(a.y() + t * (b.y() - a.y()));
                ps.height = evalHeightAtFrac(frac);
                ps.halfWidth = wp.halfWidth;
                wp.samples.push_back(ps);
            }
        }

        // Only register as elevated/ramp if any sample exceeds minor epsilon (0.01 m) or is marked bridge
        bool anyElevated = ec.isBridge;
        for (const ProfileSample &ps : wp.samples) {
            if (ps.height > 0.01f) {
                anyElevated = true;
                break;
            }
        }
        if (!anyElevated) continue;

        m_profiles[i] = std::move(wp);
        m_isElevated[i] = true;
    }

    // Compute true peak continuous height per chain (handles tight-spacing bridges like Gol Park)
    for (FlyoverChainInfo &fc : m_chains) {
        float maxH = 0.0f;
        for (int be : fc.bridgeEdges) {
            for (const ProfileSample &ps : m_profiles[be].samples) {
                if (ps.height > maxH) maxH = ps.height;
            }
        }
        fc.peakHeight = (maxH > 0.1f) ? maxH : fc.deckHeight;
    }

    // 6. Generate parapet collision segments on non-twin edges, skipping Y-junction overlaps
    for (int i = 0; i < numEdges; ++i) {
        if (!m_isElevated[i]) continue;
        const WayProfile &wp = m_profiles[i];
        if (wp.skipMesh || wp.samples.size() < 2) continue;

        // Collect nearby other non-skipped elevated edges to trim junction overlaps
        std::vector<int> nearbyEdges;
        for (int j = 0; j < numEdges; ++j) {
            if (j == i || !m_isElevated[j] || m_profiles[j].skipMesh) continue;
            if (m_twinEdge[i] == j) continue;
            if (edges[j].bounds.adjusted(-25.0, -25.0, 25.0, 25.0).intersects(edges[i].bounds)) {
                nearbyEdges.push_back(j);
            }
        }

        auto isInsideOtherElevatedDeck = [&](float mapX, float mapY, float h) -> bool {
            if (h < 0.35f) return true; // No solid raised parapet needed right at ground flush join
            for (int j : nearbyEdges) {
                const WayProfile &other = m_profiles[j];
                const float thresholdSq = (other.halfWidth + 0.15f) * (other.halfWidth + 0.15f);
                for (size_t k = 1; k < other.samples.size(); ++k) {
                    const ProfileSample &a = other.samples[k - 1];
                    const ProfileSample &b = other.samples[k];
                    float t = 0.0f;
                    const float dsq = pointToSegDistSq2D(mapX, mapY, a.mapX, a.mapY, b.mapX, b.mapY, &t);
                    if (dsq <= thresholdSq) {
                        const float oh = a.height + t * (b.height - a.height);
                        if (std::abs(oh - h) < 1.2f) {
                            return true;
                        }
                    }
                }
            }
            return false;
        };

        for (size_t k = 1; k < wp.samples.size(); ++k) {
            const ProfileSample &a = wp.samples[k - 1];
            const ProfileSample &b = wp.samples[k];
            if (a.height < 0.25f && b.height < 0.25f) {
                m_profiles[i].samples[k - 1].leftParapet = false;
                m_profiles[i].samples[k - 1].rightParapet = false;
                continue;
            }

            const float dx = b.mapX - a.mapX;
            const float dy = b.mapY - a.mapY;
            const float segLen = std::hypot(dx, dy);
            if (segLen < 0.05f) continue;

            const float nx = -dy / segLen;
            const float ny = dx / segLen;
            const float offset = wp.halfWidth + 0.35f; // Parapet sits at outer kerb/parapet center
            const float sMid = 0.5f * (a.s + b.s);

            for (float side : {-1.0f, 1.0f}) {
                const float p0mx = a.mapX + nx * offset * side;
                const float p0my = a.mapY + ny * offset * side;
                const float p1mx = b.mapX + nx * offset * side;
                const float p1my = b.mapY + ny * offset * side;
                const float midX = 0.5f * (p0mx + p1mx);
                const float midY = 0.5f * (p0my + p1my);
                const float midH = 0.5f * (a.height + b.height);
                if (isInsideOtherElevatedDeck(midX, midY, midH)) {
                    if (side > 0.0f) {
                        m_profiles[i].samples[k - 1].leftParapet = false;
                    } else {
                        m_profiles[i].samples[k - 1].rightParapet = false;
                    }
                    continue;
                }
                ParapetSegment ps;
                ps.x0 = p0mx;
                ps.z0 = -p0my;
                ps.x1 = p1mx;
                ps.z1 = -p1my;
                ps.y0 = a.height;
                ps.y1 = b.height;
                ps.edgeIndex = i;
                ps.sMid = sMid;
                m_parapets.push_back(ps);
            }
        }
    }

    buildSpatialGrids();

    qInfo() << "[ElevationSystem] Initialized:" << m_chains.size() << "flyover chains |"
            << m_parapets.size() << "parapet segments";
}

bool ElevationSystem::checkComponentCrossesRailway(const std::vector<int> &compEdges) const {
    if (!m_mapData) return false;
    const auto &edges = m_mapData->edges();
    const auto &rails = m_mapData->railways();
    if (rails.empty()) return false;

    for (int eIdx : compEdges) {
        const RoadEdge &re = edges[eIdx];
        if (re.points.size() < 2) continue;
        const QRectF expanded = re.bounds.adjusted(-14.0, -14.0, 14.0, 14.0);
        for (const Railway &rw : rails) {
            if (rw.points.size() < 2 || !expanded.intersects(rw.bounds)) continue;
            for (int i = 1; i < re.points.size(); ++i) {
                const float a0x = static_cast<float>(re.points[i - 1].x());
                const float a0y = static_cast<float>(re.points[i - 1].y());
                const float a1x = static_cast<float>(re.points[i].x());
                const float a1y = static_cast<float>(re.points[i].y());
                for (int j = 1; j < rw.points.size(); ++j) {
                    const float b0x = static_cast<float>(rw.points[j - 1].x());
                    const float b0y = static_cast<float>(rw.points[j - 1].y());
                    const float b1x = static_cast<float>(rw.points[j].x());
                    const float b1y = static_cast<float>(rw.points[j].y());
                    if (segToSegDist2D(a0x, a0y, a1x, a1y, b0x, b0y, b1x, b1y) <= 12.0f) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

void ElevationSystem::buildWayProfileSamples(int, const std::vector<float> &) {
    // Handled directly inside initialize()
}

void ElevationSystem::buildSpatialGrids() {
    m_elevGrid.clear();
    m_elevGrid.resize(kGridDim * kGridDim);
    m_parapetGrid.clear();
    m_parapetGrid.resize(kGridDim * kGridDim);

    auto cellRange = [&](float minV, float maxV) -> std::pair<int, int> {
        const int c0 = std::clamp(static_cast<int>(std::floor((minV - kGridMin) / kGridCell)), 0, kGridDim - 1);
        const int c1 = std::clamp(static_cast<int>(std::floor((maxV - kGridMin) / kGridCell)), 0, kGridDim - 1);
        return {c0, c1};
    };

    for (size_t e = 0; e < m_profiles.size(); ++e) {
        if (!m_isElevated[e]) continue;
        const WayProfile &wp = m_profiles[e];
        if (wp.skipMesh) continue; // Twin edge shares identical geometry/footprint
        const float pad = wp.halfWidth + 2.0f;
        for (size_t k = 1; k < wp.samples.size(); ++k) {
            const ProfileSample &a = wp.samples[k - 1];
            const ProfileSample &b = wp.samples[k];
            const auto [cx0, cx1] = cellRange(std::min(a.mapX, b.mapX) - pad, std::max(a.mapX, b.mapX) + pad);
            const auto [cz0, cz1] = cellRange(std::min(-a.mapY, -b.mapY) - pad, std::max(-a.mapY, -b.mapY) + pad);
            const SegRef sr{static_cast<int>(e), static_cast<int>(k - 1)};
            for (int cz = cz0; cz <= cz1; ++cz) {
                for (int cx = cx0; cx <= cx1; ++cx) {
                    m_elevGrid[cz * kGridDim + cx].push_back(sr);
                }
            }
        }
    }

    for (size_t p = 0; p < m_parapets.size(); ++p) {
        const ParapetSegment &ps = m_parapets[p];
        const auto [cx0, cx1] = cellRange(std::min(ps.x0, ps.x1) - 1.5f, std::max(ps.x0, ps.x1) + 1.5f);
        const auto [cz0, cz1] = cellRange(std::min(ps.z0, ps.z1) - 1.5f, std::max(ps.z0, ps.z1) + 1.5f);
        for (int cz = cz0; cz <= cz1; ++cz) {
            for (int cx = cx0; cx <= cx1; ++cx) {
                m_parapetGrid[cz * kGridDim + cx].push_back(static_cast<int>(p));
            }
        }
    }
}

bool ElevationSystem::isInGap(int edgeIndex, float s) const {
    if (m_openGaps.empty()) return false;
    const int twin = (edgeIndex >= 0 && edgeIndex < static_cast<int>(m_twinEdge.size())) ? m_twinEdge[edgeIndex] : -1;
    const float edgeLen = (edgeIndex >= 0 && edgeIndex < static_cast<int>(m_profiles.size()))
                              ? m_profiles[edgeIndex].totalLength
                              : 0.0f;
    for (const OpenGap &gap : m_openGaps) {
        if (gap.wayId == edgeIndex) {
            if (s >= gap.startS && s <= gap.endS) return true;
        } else if (twin >= 0 && gap.wayId == twin) {
            const float mirroredS = edgeLen - s;
            if (mirroredS >= gap.startS && mirroredS <= gap.endS) return true;
        }
    }
    return false;
}

float ElevationSystem::getSurfaceHeight(float worldX, float worldZ, float currentY, SurfaceInfo *outInfo) const {
    SurfaceInfo best;
    best.height = 0.0f;
    best.layer = 0;
    best.wayId = -1;
    best.surfaceType = QStringLiteral("Ground");

    if (m_elevGrid.empty()) {
        if (outInfo) *outInfo = best;
        return 0.0f;
    }

    const int cx = static_cast<int>(std::floor((worldX - kGridMin) / kGridCell));
    const int cz = static_cast<int>(std::floor((worldZ - kGridMin) / kGridCell));
    if (cx < 0 || cx >= kGridDim || cz < 0 || cz >= kGridDim) {
        if (outInfo) *outInfo = best;
        return 0.0f;
    }

    const float mapX = worldX;
    const float mapY = -worldZ;
    const float heightCap = currentY + 0.6f;
    const auto &cell = m_elevGrid[cz * kGridDim + cx];

    bool foundSurface = false;
    float bestH = 0.0f;

    for (const SegRef &sr : cell) {
        const WayProfile &wp = m_profiles[sr.edgeIndex];
        const ProfileSample &a = wp.samples[sr.sampleIdx];
        const ProfileSample &b = wp.samples[sr.sampleIdx + 1];

        const float pad = wp.halfWidth + 0.45f; // Include kerb edge shoulder cleanly
        float t = 0.0f;
        const float dsq = pointToSegDistSq2D(mapX, mapY, a.mapX, a.mapY, b.mapX, b.mapY, &t);
        if (dsq > pad * pad) continue;

        const float sHere = a.s + t * (b.s - a.s);
        const float hHere = a.height + t * (b.height - a.height);

        if (hHere > heightCap) continue;

        if (isInGap(sr.edgeIndex, sHere)) {
            if (!foundSurface) {
                best.inOpenGap = true;
                best.wayId = sr.edgeIndex;
                best.s = sHere;
                best.surfaceType = QStringLiteral("OpenGap");
            }
            continue;
        }

        if (!foundSurface || hHere > bestH) {
            foundSurface = true;
            bestH = hHere;
            best.height = hHere;
            best.layer = (hHere > 0.2f) ? wp.layer : 0;
            best.wayId = sr.edgeIndex;
            best.s = sHere;
            best.isBridge = wp.isBridge;
            best.isRamp = wp.isRamp;
            best.inOpenGap = false;
            best.surfaceType = wp.isBridge ? QStringLiteral("FlyoverDeck")
                                           : (hHere > 0.05f ? QStringLiteral("FlyoverRamp")
                                                            : QStringLiteral("Ground"));
        }
    }

    if (outInfo) *outInfo = best;
    return best.height;
}

float ElevationSystem::getSurfaceHeightQml(float worldX, float worldZ, float currentY) const {
    return getSurfaceHeight(worldX, worldZ, currentY, nullptr);
}

float ElevationSystem::edgeHeightAt(int edgeIndex, float s) const {
    if (edgeIndex < 0 || edgeIndex >= static_cast<int>(m_profiles.size()) || !m_isElevated[edgeIndex]) {
        return 0.0f;
    }
    const WayProfile &wp = m_profiles[edgeIndex];
    if (wp.samples.empty()) return 0.0f;
    if (s <= wp.samples.front().s) return wp.samples.front().height;
    if (s >= wp.samples.back().s) return wp.samples.back().height;

    const auto it = std::lower_bound(
        wp.samples.begin(), wp.samples.end(), s,
        [](const ProfileSample &ps, float val) { return ps.s < val; });
    if (it == wp.samples.begin()) return it->height;
    const auto prev = std::prev(it);
    const float span = it->s - prev->s;
    if (span <= 1e-5f) return it->height;
    const float t = (s - prev->s) / span;
    return prev->height + t * (it->height - prev->height);
}

bool ElevationSystem::isElevatedOrRampEdge(int edgeIndex) const {
    return edgeIndex >= 0 && edgeIndex < static_cast<int>(m_isElevated.size()) && m_isElevated[edgeIndex];
}

const ElevationSystem::WayProfile *ElevationSystem::profileForEdge(int edgeIndex) const {
    if (!isElevatedOrRampEdge(edgeIndex)) return nullptr;
    return &m_profiles[edgeIndex];
}

bool ElevationSystem::isClearForPier(float mapX, float mapY, float clearance) const {
    if (!m_mapData) return true;
    const auto &grid = m_mapData->grid();
    const float qRad = clearance + 12.0f;
    const QRectF queryRect(mapX - qRad, mapY - qRad, qRad * 2.0f, qRad * 2.0f);
    int minCx = 0, maxCx = 0, minCy = 0, maxCy = 0;
    grid.getCellRange(queryRect, minCx, maxCx, minCy, maxCy);

    const auto &edges = m_mapData->edges();
    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            for (int idx : grid.roadCells[cy * grid.cols + cx]) {
                if (idx < 0 || idx >= static_cast<int>(edges.size())) continue;
                // Ground-level roads (not elevated/tunnel) must remain unobstructed by flyover piers!
                if (isElevatedOrRampEdge(idx) && edgeHeightAt(idx, 0.5f * computePolylineLength(edges[idx])) > 1.5f) {
                    continue;
                }
                const RoadEdge &re = edges[idx];
                if (re.tunnel || !re.bounds.intersects(queryRect)) continue;
                const float minDist = 0.5f * roadWidthForEdge(re) + 0.6f;
                const float minDistSq = minDist * minDist;
                for (int p = 1; p < re.points.size(); ++p) {
                    if (pointToSegDistSq2D(mapX, mapY,
                                           static_cast<float>(re.points[p - 1].x()),
                                           static_cast<float>(re.points[p - 1].y()),
                                           static_cast<float>(re.points[p].x()),
                                           static_cast<float>(re.points[p].y())) < minDistSq) {
                        return false;
                    }
                }
            }
        }
    }
    // Check railways too
    const QPointF pt(mapX, mapY);
    for (const Railway &rw : m_mapData->railways()) {
        if (!rw.bounds.adjusted(-clearance, -clearance, clearance, clearance).contains(pt)) continue;
        for (int p = 1; p < rw.points.size(); ++p) {
            if (pointToSegDistSq2D(mapX, mapY,
                                   static_cast<float>(rw.points[p - 1].x()),
                                   static_cast<float>(rw.points[p - 1].y()),
                                   static_cast<float>(rw.points[p].x()),
                                   static_cast<float>(rw.points[p].y())) < (clearance + 2.0f) * (clearance + 2.0f)) {
                return false;
            }
        }
    }
    return true;
}

bool ElevationSystem::isNearRampFootprint(float mapX, float mapY, float extraPad) const {
    if (m_elevGrid.empty()) return false;
    const float worldZ = -mapY;
    const int cx = static_cast<int>(std::floor((mapX - kGridMin) / kGridCell));
    const int cz = static_cast<int>(std::floor((worldZ - kGridMin) / kGridCell));
    if (cx < 0 || cx >= kGridDim || cz < 0 || cz >= kGridDim) return false;

    const auto &cell = m_elevGrid[cz * kGridDim + cx];
    for (const SegRef &sr : cell) {
        const WayProfile &wp = m_profiles[sr.edgeIndex];
        const ProfileSample &a = wp.samples[sr.sampleIdx];
        const ProfileSample &b = wp.samples[sr.sampleIdx + 1];
        const float avgH = 0.5f * (a.height + b.height);
        // Only solid retaining-wall sections (< 3.5 m high) block ground furniture underneath;
        // high decks (> 3.5 m) allow ground footpaths/streetlights underneath!
        if (avgH <= 0.12f || avgH > 3.5f) continue;
        const float pad = wp.halfWidth + 0.9f + extraPad;
        if (pointToSegDistSq2D(mapX, mapY, a.mapX, a.mapY, b.mapX, b.mapY) <= pad * pad) {
            return true;
        }
    }
    return false;
}

bool ElevationSystem::buildingIntersectsFlyover(const Building &bld, const QPointF &centroid) const {
    if (m_elevGrid.empty() || bld.rings.empty() || bld.rings.front().isEmpty()) return false;

    const QRectF bounds = bld.bounds;
    const int cx0 = std::clamp(static_cast<int>(std::floor((bounds.left() - 12.0 - kGridMin) / kGridCell)), 0, kGridDim - 1);
    const int cx1 = std::clamp(static_cast<int>(std::floor((bounds.right() + 12.0 - kGridMin) / kGridCell)), 0, kGridDim - 1);
    const int cz0 = std::clamp(static_cast<int>(std::floor((-bounds.bottom() - 12.0 - kGridMin) / kGridCell)), 0, kGridDim - 1);
    const int cz1 = std::clamp(static_cast<int>(std::floor((-bounds.top() + 12.0 - kGridMin) / kGridCell)), 0, kGridDim - 1);

    const QPolygonF &outer = bld.rings.front();
    for (int cz = cz0; cz <= cz1; ++cz) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            for (const SegRef &sr : m_elevGrid[cz * kGridDim + cx]) {
                const WayProfile &wp = m_profiles[sr.edgeIndex];
                const ProfileSample &a = wp.samples[sr.sampleIdx];
                const ProfileSample &b = wp.samples[sr.sampleIdx + 1];
                if (a.height < 0.25f && b.height < 0.25f) continue;

                const float pad = wp.halfWidth + 1.0f;
                const float padSq = pad * pad;
                if (pointToSegDistSq2D(static_cast<float>(centroid.x()), static_cast<float>(centroid.y()),
                                       a.mapX, a.mapY, b.mapX, b.mapY) <= padSq) {
                    return true;
                }
                for (int i = 0; i < outer.size(); ++i) {
                    const QPointF &v = outer[i];
                    if (pointToSegDistSq2D(static_cast<float>(v.x()), static_cast<float>(v.y()),
                                           a.mapX, a.mapY, b.mapX, b.mapY) <= padSq) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

void ElevationSystem::queryParapets(float worldX, float worldZ, float radius,
                                    std::vector<ParapetSegment> &outSegments) const {
    outSegments.clear();
    if (m_parapetGrid.empty()) return;

    const int cx0 = std::clamp(static_cast<int>(std::floor((worldX - radius - kGridMin) / kGridCell)), 0, kGridDim - 1);
    const int cx1 = std::clamp(static_cast<int>(std::floor((worldX + radius - kGridMin) / kGridCell)), 0, kGridDim - 1);
    const int cz0 = std::clamp(static_cast<int>(std::floor((worldZ - radius - kGridMin) / kGridCell)), 0, kGridDim - 1);
    const int cz1 = std::clamp(static_cast<int>(std::floor((worldZ + radius - kGridMin) / kGridCell)), 0, kGridDim - 1);

    std::vector<int> seen;
    seen.reserve(32);
    for (int cz = cz0; cz <= cz1; ++cz) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            for (int pIdx : m_parapetGrid[cz * kGridDim + cx]) {
                if (std::find(seen.begin(), seen.end(), pIdx) != seen.end()) continue;
                seen.push_back(pIdx);
                const ParapetSegment &ps = m_parapets[pIdx];
                if (!isInGap(ps.edgeIndex, ps.sMid)) {
                    outSegments.push_back(ps);
                }
            }
        }
    }
}

int ElevationSystem::getLayerAt(float x, float z) const {
    const int cx = static_cast<int>(std::floor((x - kGridMin) / kGridCell));
    const int cz = static_cast<int>(std::floor((z - kGridMin) / kGridCell));
    if (cx < 0 || cx >= kGridDim || cz < 0 || cz >= kGridDim) return 0;

    const float mapX = x;
    const float mapY = -z;
    for (const SegRef &sr : m_elevGrid[cz * kGridDim + cx]) {
        const WayProfile &wp = m_profiles[sr.edgeIndex];
        if (!wp.isBridge) continue;
        const ProfileSample &a = wp.samples[sr.sampleIdx];
        const ProfileSample &b = wp.samples[sr.sampleIdx + 1];
        const float pad = wp.halfWidth + 0.5f;
        if (pointToSegDistSq2D(mapX, mapY, a.mapX, a.mapY, b.mapX, b.mapY) <= pad * pad) {
            return wp.layer;
        }
    }
    return 0;
}

QVariantList ElevationSystem::flyoverOutlines() const {
    QVariantList out;
    for (size_t i = 0; i < m_profiles.size(); ++i) {
        if (!m_isElevated[i]) continue;
        const WayProfile &wp = m_profiles[i];
        if (wp.skipMesh || wp.samples.size() < 2) continue;
        QVariantMap item;
        item.insert(QStringLiteral("wayId"), static_cast<int>(i));
        item.insert(QStringLiteral("layer"), wp.layer);
        item.insert(QStringLiteral("halfWidth"), wp.halfWidth);
        item.insert(QStringLiteral("isBridge"), wp.isBridge);
        QVariantList pts;
        pts.reserve(static_cast<int>(wp.samples.size()));
        for (const ProfileSample &ps : wp.samples) {
            QVariantMap p;
            p.insert(QStringLiteral("x"), ps.mapX);
            p.insert(QStringLiteral("z"), -ps.mapY);
            p.insert(QStringLiteral("y"), ps.height);
            pts.push_back(p);
        }
        item.insert(QStringLiteral("points"), pts);
        out.push_back(item);
    }
    return out;
}

void ElevationSystem::openGap(int wayId, float start, float end) {
    if (wayId < 0 || wayId >= static_cast<int>(m_profiles.size())) return;
    if (start > end) std::swap(start, end);
    const OpenGap g{wayId, std::max(0.0f, start), end};
    m_openGaps.push_back(g);

    std::vector<int> affected{wayId};
    if (m_twinEdge[wayId] >= 0) {
        affected.push_back(m_twinEdge[wayId]);
    }
    emit gapsChanged(affected);
}

void ElevationSystem::clearGaps() {
    if (m_openGaps.empty()) return;
    std::vector<int> affected;
    for (const OpenGap &g : m_openGaps) {
        affected.push_back(g.wayId);
        if (m_twinEdge[g.wayId] >= 0) {
            affected.push_back(m_twinEdge[g.wayId]);
        }
    }
    m_openGaps.clear();
    emit gapsChanged(affected);
}

int ElevationSystem::openTestGapNearCar(float worldX, float worldZ, float currentY, float gapLength) {
    SurfaceInfo si;
    getSurfaceHeight(worldX, worldZ, currentY, &si);
    int wayId = si.wayId;
    float sCenter = si.s;
    if (wayId < 0 || !isElevatedOrRampEdge(wayId)) {
        // Fallback: use nearest bridge edge in flyover chains
        float bestDist = 1e9f;
        for (const FlyoverChainInfo &fc : m_chains) {
            for (int be : fc.bridgeEdges) {
                const WayProfile &wp = m_profiles[be];
                for (const ProfileSample &ps : wp.samples) {
                    const float d = std::hypot(ps.mapX - worldX, -ps.mapY - worldZ);
                    if (d < bestDist) {
                        bestDist = d;
                        wayId = be;
                        sCenter = ps.s;
                    }
                }
            }
        }
    }
    if (wayId < 0 || !isElevatedOrRampEdge(wayId)) return -1;

    const WayProfile &wp = m_profiles[wayId];
    const float half = 0.5f * std::max(6.0f, gapLength);
    // Shift gap slightly mid-span if near edge end
    float startS = std::clamp(sCenter, half + 2.0f, std::max(half + 2.0f, wp.totalLength - half - 2.0f)) - half;
    float endS = startS + 2.0f * half;
    if (wp.totalLength <= 2.0f * half + 4.0f) {
        startS = 0.15f * wp.totalLength;
        endS = 0.85f * wp.totalLength;
    }
    openGap(wayId, startS, endS);
    return wayId;
}

QVariantMap ElevationSystem::nearestRoadProfile(float worldX, float worldZ, float currentY) const {
    QVariantMap out;
    SurfaceInfo info;
    const float surfH = getSurfaceHeight(worldX, worldZ, currentY, &info);
    out.insert(QStringLiteral("surfaceHeight"), surfH);
    out.insert(QStringLiteral("surfaceType"), info.surfaceType);
    out.insert(QStringLiteral("layer"), info.layer);
    out.insert(QStringLiteral("wayId"), info.wayId);
    out.insert(QStringLiteral("wayS"), info.s);
    out.insert(QStringLiteral("inOpenGap"), info.inOpenGap);

    int targetWay = info.wayId;
    float targetS = info.s;
    if (targetWay < 0 && !m_elevGrid.empty()) {
        // Search nearby cells for nearest elevated/ramp profile for F13 graph display
        float bestD2 = 1e12f;
        const int cx = std::clamp(static_cast<int>(std::floor((worldX - kGridMin) / kGridCell)), 0, kGridDim - 1);
        const int cz = std::clamp(static_cast<int>(std::floor((worldZ - kGridMin) / kGridCell)), 0, kGridDim - 1);
        for (int dz = -2; dz <= 2; ++dz) {
            for (int dx = -2; dx <= 2; ++dx) {
                const int nx = cx + dx;
                const int nz = cz + dz;
                if (nx < 0 || nx >= kGridDim || nz < 0 || nz >= kGridDim) continue;
                for (const SegRef &sr : m_elevGrid[nz * kGridDim + nx]) {
                    const WayProfile &wp = m_profiles[sr.edgeIndex];
                    const ProfileSample &a = wp.samples[sr.sampleIdx];
                    const ProfileSample &b = wp.samples[sr.sampleIdx + 1];
                    float t = 0.0f;
                    const float dsq = pointToSegDistSq2D(worldX, -worldZ, a.mapX, a.mapY, b.mapX, b.mapY, &t);
                    if (dsq < bestD2) {
                        bestD2 = dsq;
                        targetWay = sr.edgeIndex;
                        targetS = a.s + t * (b.s - a.s);
                    }
                }
            }
        }
    }

    QVariantList samplesList;
    if (targetWay >= 0 && targetWay < static_cast<int>(m_profiles.size()) && m_isElevated[targetWay]) {
        const WayProfile &wp = m_profiles[targetWay];
        out.insert(QStringLiteral("profileWayId"), targetWay);
        out.insert(QStringLiteral("profileLength"), wp.totalLength);
        out.insert(QStringLiteral("profileDeckHeight"), wp.deckHeight);
        out.insert(QStringLiteral("profileS"), targetS);
        out.insert(QStringLiteral("profileName"),
                   (m_mapData && targetWay < static_cast<int>(m_mapData->edges().size()))
                       ? m_mapData->edges()[targetWay].name
                       : QString());
        samplesList.reserve(static_cast<int>(wp.samples.size()));
        for (const ProfileSample &ps : wp.samples) {
            QVariantMap m;
            m.insert(QStringLiteral("s"), ps.s);
            m.insert(QStringLiteral("h"), ps.height);
            samplesList.push_back(m);
        }
    } else {
        out.insert(QStringLiteral("profileWayId"), -1);
        out.insert(QStringLiteral("profileLength"), 100.0f);
        out.insert(QStringLiteral("profileDeckHeight"), 0.0f);
        out.insert(QStringLiteral("profileS"), 0.0f);
        out.insert(QStringLiteral("profileName"), QStringLiteral("Flat Ground Road"));
    }
    out.insert(QStringLiteral("samples"), samplesList);
    return out;
}

QVariantMap ElevationSystem::nearestFlyoverEntry(float worldX, float worldZ) const {
    QVariantMap out;
    float bestDist = 1e12f;
    const FlyoverChainInfo *bestChain = nullptr;
    for (const FlyoverChainInfo &fc : m_chains) {
        const float d = std::hypot(fc.entryWorldX - worldX, fc.entryWorldZ - worldZ);
        if (d < bestDist) {
            bestDist = d;
            bestChain = &fc;
        }
    }
    if (bestChain) {
        out.insert(QStringLiteral("found"), true);
        out.insert(QStringLiteral("name"), bestChain->name);
        out.insert(QStringLiteral("x"), bestChain->entryWorldX);
        out.insert(QStringLiteral("z"), bestChain->entryWorldZ);
        out.insert(QStringLiteral("yawDeg"), bestChain->entryYawDeg);
        out.insert(QStringLiteral("deckHeight"), bestChain->deckHeight);
        out.insert(QStringLiteral("distance"), bestDist);
    } else {
        out.insert(QStringLiteral("found"), false);
    }
    return out;
}
