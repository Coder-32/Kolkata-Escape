#include "MapView.h"

#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QFontMetrics>
#include <cmath>
#include <algorithm>

MapView::MapView(MapData *mapData, QWidget *parent)
    : QWidget(parent), m_mapData(mapData) {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent);

    m_idleTimer.setSingleShot(true);
    connect(&m_idleTimer, &QTimer::timeout, this, &MapView::onInteractionIdle);

    if (m_mapData) {
        m_roadVisited.resize(m_mapData->edges().size(), 0);
        m_bldVisited.resize(m_mapData->buildings().size(), 0);
        m_wPolyVisited.resize(m_mapData->waterPolys().size(), 0);
        m_wLineVisited.resize(m_mapData->waterLines().size(), 0);
        m_parkVisited.resize(m_mapData->parks().size(), 0);
        m_railVisited.resize(m_mapData->railways().size(), 0);
        m_sigVisited.resize(m_mapData->trafficSignals().size(), 0);
        m_busVisited.resize(m_mapData->busStops().size(), 0);
        m_treeVisited.resize(m_mapData->trees().size(), 0);
        m_lmVisited.resize(m_mapData->landmarks().size(), 0);
    }
}

QTransform MapView::worldToScreenTransform() const {
    QTransform t;
    t.translate(width() / 2.0, height() / 2.0);
    t.scale(m_scale, -m_scale);
    t.translate(-m_center.x(), -m_center.y());
    return t;
}

QPointF MapView::screenToWorld(const QPointF &screenPt) const {
    return worldToScreenTransform().inverted().map(screenPt);
}

QPointF MapView::worldToScreen(const QPointF &worldPt) const {
    return worldToScreenTransform().map(worldPt);
}

QRectF MapView::visibleWorldRect() const {
    const QTransform inv = worldToScreenTransform().inverted();
    const QPointF p0 = inv.map(QPointF(0, 0));
    const QPointF p1 = inv.map(QPointF(width(), 0));
    const QPointF p2 = inv.map(QPointF(0, height()));
    const QPointF p3 = inv.map(QPointF(width(), height()));
    const qreal minX = std::min({p0.x(), p1.x(), p2.x(), p3.x()});
    const qreal maxX = std::max({p0.x(), p1.x(), p2.x(), p3.x()});
    const qreal minY = std::min({p0.y(), p1.y(), p2.y(), p3.y()});
    const qreal maxY = std::max({p0.y(), p1.y(), p2.y(), p3.y()});
    return QRectF(QPointF(minX, minY), QPointF(maxX, maxY));
}

void MapView::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    if (!m_initialFitDone && width() > 10 && height() > 10) {
        // Initial view: centered on the origin, showing roughly 1.5 km wide area
        m_scale = width() / 1500.0;
        m_center = QPointF(0.0, 0.0);
        m_initialFitDone = true;
    }
    rebuildCache();
}

void MapView::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        m_isPanning = true;
        m_lastMousePos = event->pos();
    }
}

void MapView::mouseMoveEvent(QMouseEvent *event) {
    const QPointF worldPos = screenToWorld(event->position());
    emit cursorPositionChanged(worldPos);

    if (m_isPanning) {
        const QPoint diff = event->pos() - m_lastMousePos;
        m_lastMousePos = event->pos();

        const qreal dxWorld = diff.x() / m_scale;
        const qreal dyWorld = -diff.y() / m_scale;
        m_center.rx() -= dxWorld;
        m_center.ry() -= dyWorld;

        m_isInteracting = true;
        m_idleTimer.start(100);
        update();
    }
}

void MapView::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && m_isPanning) {
        m_isPanning = false;
        m_idleTimer.start(100);
    }
}

void MapView::wheelEvent(QWheelEvent *event) {
    const qreal numDegrees = event->angleDelta().y() / 8.0;
    const qreal numSteps = numDegrees / 15.0;
    const qreal factor = std::pow(1.15, numSteps);

    const QPointF mouseScreen = event->position();
    const QPointF mouseWorld = screenToWorld(mouseScreen);

    const qreal newScale = std::clamp(m_scale * factor, 0.01, 100.0);
    if (std::abs(newScale - m_scale) < 1e-6) return;

    m_scale = newScale;
    m_center.setX(mouseWorld.x() - (mouseScreen.x() - width() / 2.0) / m_scale);
    m_center.setY(mouseWorld.y() + (mouseScreen.y() - height() / 2.0) / m_scale);

    m_isInteracting = true;
    m_idleTimer.start(100);
    update();
}

void MapView::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_G) {
        m_showGraphNodes = !m_showGraphNodes;
        rebuildCache();
        update();
    } else {
        QWidget::keyPressEvent(event);
    }
}

void MapView::onInteractionIdle() {
    m_isInteracting = false;
    rebuildCache();
    update();
}

void MapView::rebuildCache() {
    if (!m_mapData || width() <= 0 || height() <= 0) return;

    const qreal dpr = devicePixelRatioF();
    const QSize pixmapSize(static_cast<int>(width() * dpr), static_cast<int>(height() * dpr));
    if (pixmapSize.isEmpty()) return;

    m_cachedPixmap = QPixmap(pixmapSize);
    m_cachedPixmap.setDevicePixelRatio(dpr);
    m_cachedPixmap.fill(QColor(242, 239, 233)); // Map background

    QPainter painter(&m_cachedPixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QTransform trans = worldToScreenTransform();
    painter.setTransform(trans);

    const QRectF visRect = visibleWorldRect();
    const SpatialGrid &grid = m_mapData->grid();

    int minCx, maxCx, minCy, maxCy;
    grid.getCellRange(visRect, minCx, maxCx, minCy, maxCy);

    m_queryStamp++;
    const uint32_t stamp = m_queryStamp;

    // 1. Parks (Green)
    painter.setBrush(QColor(205, 235, 195));
    painter.setPen(QPen(QColor(175, 215, 165), 1.0 / m_scale));
    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            const auto &cell = grid.parkCells[cy * grid.cols + cx];
            for (int idx : cell) {
                if (m_parkVisited[idx] == stamp) continue;
                m_parkVisited[idx] = stamp;
                const Park &pk = m_mapData->parks()[idx];
                if (!pk.bounds.intersects(visRect)) continue;

                QPainterPath path;
                path.setFillRule(Qt::OddEvenFill);
                for (const auto &ring : pk.rings) {
                    path.addPolygon(ring);
                }
                painter.drawPath(path);
            }
        }
    }

    // 2. Water (Blue)
    // 2a. Water Polygons
    painter.setBrush(QColor(170, 218, 255));
    painter.setPen(QPen(QColor(140, 195, 240), 1.0 / m_scale));
    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            const auto &cell = grid.waterPolyCells[cy * grid.cols + cx];
            for (int idx : cell) {
                if (m_wPolyVisited[idx] == stamp) continue;
                m_wPolyVisited[idx] = stamp;
                const WaterPoly &wp = m_mapData->waterPolys()[idx];
                if (!wp.bounds.intersects(visRect)) continue;

                QPainterPath path;
                path.setFillRule(Qt::OddEvenFill);
                for (const auto &ring : wp.rings) {
                    path.addPolygon(ring);
                }
                painter.drawPath(path);
            }
        }
    }

    // 2b. Water Lines
    const qreal waterLineWidth = std::max(1.5 / m_scale, 2.5);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(150, 205, 245), waterLineWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            const auto &cell = grid.waterLineCells[cy * grid.cols + cx];
            for (int idx : cell) {
                if (m_wLineVisited[idx] == stamp) continue;
                m_wLineVisited[idx] = stamp;
                const WaterLine &wl = m_mapData->waterLines()[idx];
                if (!wl.bounds.intersects(visRect)) continue;
                painter.drawPolyline(wl.points.constData(), wl.points.size());
            }
        }
    }

    // 3. Buildings (Filled polygons with holes)
    painter.setBrush(QColor(225, 220, 212));
    painter.setPen(QPen(QColor(195, 190, 180), 0.8 / m_scale));
    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            const auto &cell = grid.buildingCells[cy * grid.cols + cx];
            for (int idx : cell) {
                if (m_bldVisited[idx] == stamp) continue;
                m_bldVisited[idx] = stamp;
                const Building &bld = m_mapData->buildings()[idx];
                if (!bld.bounds.intersects(visRect)) continue;

                // LOD check for small buildings at low zoom
                if (m_scale < 0.3 && bld.bounds.width() * m_scale < 2.0 && bld.bounds.height() * m_scale < 2.0) {
                    continue;
                }

                QPainterPath path;
                path.setFillRule(Qt::OddEvenFill);
                for (const auto &ring : bld.rings) {
                    path.addPolygon(ring);
                }
                painter.drawPath(path);
            }
        }
    }

    // 4. Railways (Dashed lines)
    painter.setBrush(Qt::NoBrush);
    QPen railPen(QColor(80, 80, 80), std::max(1.5 / m_scale, 2.0));
    railPen.setStyle(Qt::DashLine);
    railPen.setCapStyle(Qt::FlatCap);
    painter.setPen(railPen);
    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            const auto &cell = grid.railwayCells[cy * grid.cols + cx];
            for (int idx : cell) {
                if (m_railVisited[idx] == stamp) continue;
                m_railVisited[idx] = stamp;
                const Railway &rw = m_mapData->railways()[idx];
                if (!rw.bounds.intersects(visRect)) continue;
                painter.drawPolyline(rw.points.constData(), rw.points.size());
            }
        }
    }

    // 5. Roads (Lines with width and color by highway type)
    std::vector<int> visibleRoads;
    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            const auto &cell = grid.roadCells[cy * grid.cols + cx];
            for (int idx : cell) {
                if (m_roadVisited[idx] == stamp) continue;
                m_roadVisited[idx] = stamp;
                const RoadEdge &edge = m_mapData->edges()[idx];
                if (!edge.bounds.intersects(visRect)) continue;

                // LOD: skip minor residential roads at very low zoom
                if (m_scale < 0.15 && edge.highwayType == HighwayType::Residential) {
                    continue;
                }
                if (m_scale < 0.1 && edge.highwayType == HighwayType::Other) {
                    continue;
                }
                visibleRoads.push_back(idx);
            }
        }
    }

    auto getRoadStyle = [this](HighwayType type, bool bridge, bool tunnel, QColor &color, qreal &widthMeters) {
        switch (type) {
        case HighwayType::MotorwayTrunk:
            color = QColor(230, 110, 137);
            widthMeters = std::max(10.0, 6.0 / m_scale);
            break;
        case HighwayType::Primary:
            color = QColor(253, 191, 111);
            widthMeters = std::max(8.0, 4.5 / m_scale);
            break;
        case HighwayType::Secondary:
            color = QColor(255, 223, 89);
            widthMeters = std::max(6.0, 3.5 / m_scale);
            break;
        case HighwayType::Tertiary:
            color = QColor(255, 255, 255);
            widthMeters = std::max(4.5, 2.5 / m_scale);
            break;
        case HighwayType::Residential:
            color = QColor(255, 255, 255);
            widthMeters = std::max(3.0, 1.8 / m_scale);
            break;
        default:
            color = QColor(215, 215, 215);
            widthMeters = std::max(2.0, 1.0 / m_scale);
            break;
        }

        if (tunnel) {
            color = color.darker(160);
        }
    };

    // First pass: Draw bridge casings
    for (int idx : visibleRoads) {
        const RoadEdge &edge = m_mapData->edges()[idx];
        if (!edge.bridge) continue;

        QColor color;
        qreal widthMeters;
        getRoadStyle(edge.highwayType, edge.bridge, edge.tunnel, color, widthMeters);

        QPen casingPen(QColor(50, 50, 50), widthMeters + (3.0 / m_scale), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(casingPen);
        painter.drawPolyline(edge.points.constData(), edge.points.size());
    }

    // Second pass: Draw road surfaces
    for (int idx : visibleRoads) {
        const RoadEdge &edge = m_mapData->edges()[idx];
        QColor color;
        qreal widthMeters;
        getRoadStyle(edge.highwayType, edge.bridge, edge.tunnel, color, widthMeters);

        QPen roadPen(color, widthMeters, edge.tunnel ? Qt::DashLine : Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(roadPen);
        painter.drawPolyline(edge.points.constData(), edge.points.size());
    }

    // 6. Points (Signals, bus stops, trees, landmarks)
    // Traffic Signals
    if (m_scale >= 0.25) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(220, 50, 40));
        const qreal rSig = std::max(3.0 / m_scale, 4.0);
        for (int cy = minCy; cy <= maxCy; ++cy) {
            for (int cx = minCx; cx <= maxCx; ++cx) {
                const auto &cell = grid.signalCells[cy * grid.cols + cx];
                for (int idx : cell) {
                    if (m_sigVisited[idx] == stamp) continue;
                    m_sigVisited[idx] = stamp;
                    const auto &sig = m_mapData->trafficSignals()[idx];
                    if (visRect.contains(sig.pos)) {
                        painter.drawEllipse(sig.pos, rSig, rSig);
                    }
                }
            }
        }
    }

    // Bus Stops
    if (m_scale >= 0.5) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(40, 120, 220));
        const qreal rBus = std::max(2.5 / m_scale, 3.5);
        for (int cy = minCy; cy <= maxCy; ++cy) {
            for (int cx = minCx; cx <= maxCx; ++cx) {
                const auto &cell = grid.busStopCells[cy * grid.cols + cx];
                for (int idx : cell) {
                    if (m_busVisited[idx] == stamp) continue;
                    m_busVisited[idx] = stamp;
                    const auto &bus = m_mapData->busStops()[idx];
                    if (visRect.contains(bus.pos)) {
                        painter.drawEllipse(bus.pos, rBus, rBus);
                    }
                }
            }
        }
    }

    // Trees
    if (m_scale >= 0.6) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(60, 160, 60));
        const qreal rTree = std::max(2.0 / m_scale, 3.0);
        for (int cy = minCy; cy <= maxCy; ++cy) {
            for (int cx = minCx; cx <= maxCx; ++cx) {
                const auto &cell = grid.treeCells[cy * grid.cols + cx];
                for (int idx : cell) {
                    if (m_treeVisited[idx] == stamp) continue;
                    m_treeVisited[idx] = stamp;
                    const auto &tree = m_mapData->trees()[idx];
                    if (visRect.contains(tree.pos)) {
                        painter.drawEllipse(tree.pos, rTree, rTree);
                    }
                }
            }
        }
    }

    // Landmarks & Labels
    std::vector<int> visibleLandmarks;
    painter.setPen(QPen(QColor(255, 255, 255), 1.0 / m_scale));
    painter.setBrush(QColor(230, 100, 30));
    const qreal rLm = std::max(4.0 / m_scale, 5.0);
    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            const auto &cell = grid.landmarkCells[cy * grid.cols + cx];
            for (int idx : cell) {
                if (m_lmVisited[idx] == stamp) continue;
                m_lmVisited[idx] = stamp;
                const auto &lm = m_mapData->landmarks()[idx];
                if (visRect.contains(lm.pos)) {
                    painter.drawEllipse(lm.pos, rLm, rLm);
                    visibleLandmarks.push_back(idx);
                }
            }
        }
    }

    // 7. Labels (Screen space to avoid y-flip and font scaling issues)
    if (m_scale >= 0.3) {
        painter.resetTransform();
        QFont font = painter.font();
        font.setPointSize(9);
        font.setBold(true);
        painter.setFont(font);
        const QFontMetrics fm(font);

        QVector<QRectF> drawnLabelRects;

        for (int idx : visibleLandmarks) {
            const auto &lm = m_mapData->landmarks()[idx];
            const QPointF screenPt = trans.map(lm.pos);

            const QRect textRect = fm.boundingRect(lm.name);
            const QRectF labelRect(screenPt.x() + 7, screenPt.y() - textRect.height() / 2.0, textRect.width() + 6, textRect.height() + 4);

            bool overlaps = false;
            for (const auto &prev : drawnLabelRects) {
                if (labelRect.intersects(prev)) {
                    overlaps = true;
                    break;
                }
            }
            if (overlaps) continue;

            drawnLabelRects.push_back(labelRect);

            // Draw label background pill
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(255, 255, 255, 210));
            painter.drawRoundedRect(labelRect, 3, 3);

            // Draw label text
            painter.setPen(QColor(40, 40, 40));
            painter.drawText(labelRect, Qt::AlignCenter, lm.name);
        }
    }

    // 8. Optional: Graph Nodes (Press G to toggle)
    if (m_showGraphNodes) {
        painter.setTransform(trans);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(120, 50, 180));
        const qreal rNode = std::max(2.5 / m_scale, 3.5);
        for (const auto &node : m_mapData->nodes()) {
            if (visRect.contains(node.pos)) {
                painter.drawEllipse(node.pos, rNode, rNode);
            }
        }
    }

    m_cachedCenter = m_center;
    m_cachedScale = m_scale;
    m_cachedSize = size();
}

void MapView::paintEvent(QPaintEvent *) {
    QPainter painter(this);

    if (m_isInteracting && !m_cachedPixmap.isNull()) {
        // Draw cached pixmap transformed during active interaction
        const qreal scaleRatio = m_scale / m_cachedScale;
        const qreal screenDx = (width() / 2.0) - (m_center.x() - m_cachedCenter.x()) * m_scale - (m_cachedSize.width() / 2.0) * scaleRatio;
        const qreal screenDy = (height() / 2.0) + (m_center.y() - m_cachedCenter.y()) * m_scale - (m_cachedSize.height() / 2.0) * scaleRatio;

        painter.save();
        painter.translate(screenDx, screenDy);
        painter.scale(scaleRatio, scaleRatio);
        painter.drawPixmap(0, 0, m_cachedPixmap);
        painter.restore();
        return;
    }

    if (!m_cachedPixmap.isNull()) {
        painter.drawPixmap(0, 0, m_cachedPixmap);
    }
}
