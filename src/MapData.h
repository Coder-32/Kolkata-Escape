#pragma once

#include <QString>
#include <QVector>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <cstdint>
#include <vector>

class QWidget;

enum class HighwayType {
    MotorwayTrunk,
    Primary,
    Secondary,
    Tertiary,
    Residential,
    Other
};

struct GraphNode {
    qint64 id = 0;
    QPointF pos;
};

struct RoadEdge {
    qint64 fromNode = 0;
    qint64 toNode = 0;
    QString highway;
    HighwayType highwayType = HighwayType::Other;
    QString name;
    bool hasOneway = false;
    bool oneway = false;
    int lanes = 0;
    QString maxspeed;
    bool bridge = false;
    bool tunnel = false;
    int layer = 0;
    bool hasLayer = false;
    float length = 0.0f;
    QVector<QPointF> points;
    QRectF bounds;
};

struct Building {
    QString building;
    float levels = 0.0f;
    float height = 0.0f;
    QString name;
    QVector<QPolygonF> rings; // index 0 is outer ring, >=1 are holes
    QRectF bounds;
};

struct WaterPoly {
    QString name;
    QVector<QPolygonF> rings;
    QRectF bounds;
};

struct WaterLine {
    QString kind;
    QString name;
    QVector<QPointF> points;
    QRectF bounds;
};

struct Park {
    QString name;
    QVector<QPolygonF> rings;
    QRectF bounds;
};

struct Railway {
    QString kind;
    QString name;
    bool bridge = false;
    bool tunnel = false;
    int layer = 0;
    bool hasLayer = false;
    QVector<QPointF> points;
    QRectF bounds;
};

struct SignalPoint {
    QPointF pos;
};

struct BusStopPoint {
    QPointF pos;
    QString name;
};

struct TreePoint {
    QPointF pos;
};

struct LandmarkPoint {
    QPointF pos;
    QString name;
    QString kind;
};

struct SpatialGrid {
    float cellSize = 250.0f;
    float minX = -6000.0f;
    float minY = -6000.0f;
    int cols = 48;
    int rows = 48;

    std::vector<std::vector<int>> roadCells;
    std::vector<std::vector<int>> buildingCells;
    std::vector<std::vector<int>> waterPolyCells;
    std::vector<std::vector<int>> waterLineCells;
    std::vector<std::vector<int>> parkCells;
    std::vector<std::vector<int>> railwayCells;
    std::vector<std::vector<int>> signalCells;
    std::vector<std::vector<int>> busStopCells;
    std::vector<std::vector<int>> treeCells;
    std::vector<std::vector<int>> landmarkCells;

    void init(float cSize, float x0, float y0, int c, int r);
    void addFeature(const QRectF &bounds, int index, std::vector<std::vector<int>> &cells);
    void getCellRange(const QRectF &rect, int &minCx, int &maxCx, int &minCy, int &maxCy) const;
};

class MapData {
public:
    MapData() = default;

    bool loadData(QWidget *parentWindow = nullptr);

    const QVector<GraphNode>& nodes() const { return m_nodes; }
    const QVector<RoadEdge>& edges() const { return m_edges; }
    const QVector<Building>& buildings() const { return m_buildings; }
    const QVector<WaterPoly>& waterPolys() const { return m_waterPolys; }
    const QVector<WaterLine>& waterLines() const { return m_waterLines; }
    const QVector<Park>& parks() const { return m_parks; }
    const QVector<Railway>& railways() const { return m_railways; }
    const QVector<SignalPoint>& trafficSignals() const { return m_signals; }
    const QVector<BusStopPoint>& busStops() const { return m_busStops; }
    const QVector<TreePoint>& trees() const { return m_trees; }
    const QVector<LandmarkPoint>& landmarks() const { return m_landmarks; }

    const SpatialGrid& grid() const { return m_grid; }
    QRectF totalBounds() const { return m_totalBounds; }

    static HighwayType parseHighwayType(const QString &highway);

private:
    void buildSpatialGrid();

    QVector<GraphNode> m_nodes;
    QVector<RoadEdge> m_edges;
    QVector<Building> m_buildings;
    QVector<WaterPoly> m_waterPolys;
    QVector<WaterLine> m_waterLines;
    QVector<Park> m_parks;
    QVector<Railway> m_railways;
    QVector<SignalPoint> m_signals;
    QVector<BusStopPoint> m_busStops;
    QVector<TreePoint> m_trees;
    QVector<LandmarkPoint> m_landmarks;

    SpatialGrid m_grid;
    QRectF m_totalBounds;
};
