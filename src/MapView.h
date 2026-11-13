#pragma once

#include <QWidget>
#include <QPointF>
#include <QRectF>
#include <QPixmap>
#include <QTimer>
#include <QTransform>
#include "MapData.h"

class MapView : public QWidget {
    Q_OBJECT

public:
    explicit MapView(MapData *mapData, QWidget *parent = nullptr);

    QPointF screenToWorld(const QPointF &screenPt) const;
    QPointF worldToScreen(const QPointF &worldPt) const;
    QTransform worldToScreenTransform() const;

signals:
    void cursorPositionChanged(const QPointF &worldPos);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private slots:
    void onInteractionIdle();

private:
    void rebuildCache();
    QRectF visibleWorldRect() const;

    MapData *m_mapData = nullptr;

    QPointF m_center{0.0, 0.0};
    qreal m_scale = 1.0; // screen pixels per world meter
    bool m_initialFitDone = false;

    bool m_showGraphNodes = false;
    bool m_isPanning = false;
    bool m_isInteracting = false;
    QPoint m_lastMousePos;

    QTimer m_idleTimer;
    QPixmap m_cachedPixmap;
    QPointF m_cachedCenter{0.0, 0.0};
    qreal m_cachedScale = 1.0;
    QSize m_cachedSize;

    uint32_t m_queryStamp = 0;
    std::vector<uint32_t> m_roadVisited;
    std::vector<uint32_t> m_bldVisited;
    std::vector<uint32_t> m_wPolyVisited;
    std::vector<uint32_t> m_wLineVisited;
    std::vector<uint32_t> m_parkVisited;
    std::vector<uint32_t> m_railVisited;
    std::vector<uint32_t> m_sigVisited;
    std::vector<uint32_t> m_busVisited;
    std::vector<uint32_t> m_treeVisited;
    std::vector<uint32_t> m_lmVisited;
};

