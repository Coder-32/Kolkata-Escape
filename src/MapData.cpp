#include "MapData.h"

#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonValue>
#include <QMessageBox>
#include <QElapsedTimer>
#include <QDebug>
#include <cmath>
#include <algorithm>

#ifndef KOLKATA_DATA_DIR
#define KOLKATA_DATA_DIR ""
#endif

void SpatialGrid::init(float cSize, float x0, float y0, int c, int r) {
    cellSize = cSize;
    minX = x0;
    minY = y0;
    cols = c;
    rows = r;
    const int total = cols * rows;
    roadCells.assign(total, std::vector<int>());
    buildingCells.assign(total, std::vector<int>());
    waterPolyCells.assign(total, std::vector<int>());
    waterLineCells.assign(total, std::vector<int>());
    parkCells.assign(total, std::vector<int>());
    railwayCells.assign(total, std::vector<int>());
    signalCells.assign(total, std::vector<int>());
    busStopCells.assign(total, std::vector<int>());
    treeCells.assign(total, std::vector<int>());
    landmarkCells.assign(total, std::vector<int>());
}

void SpatialGrid::getCellRange(const QRectF &rect, int &minCx, int &maxCx, int &minCy, int &maxCy) const {
    minCx = std::clamp(static_cast<int>(std::floor((rect.left() - minX) / cellSize)), 0, cols - 1);
    maxCx = std::clamp(static_cast<int>(std::floor((rect.right() - minX) / cellSize)), 0, cols - 1);
    minCy = std::clamp(static_cast<int>(std::floor((rect.top() - minY) / cellSize)), 0, rows - 1);
    maxCy = std::clamp(static_cast<int>(std::floor((rect.bottom() - minY) / cellSize)), 0, rows - 1);
}

void SpatialGrid::addFeature(const QRectF &bounds, int index, std::vector<std::vector<int>> &cells) {
    int minCx, maxCx, minCy, maxCy;
    getCellRange(bounds, minCx, maxCx, minCy, maxCy);
    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            cells[cy * cols + cx].push_back(index);
        }
    }
}

HighwayType MapData::parseHighwayType(const QString &highway) {
    if (highway == "motorway" || highway == "motorway_link" ||
        highway == "trunk" || highway == "trunk_link") {
        return HighwayType::MotorwayTrunk;
    }
    if (highway == "primary" || highway == "primary_link") {
        return HighwayType::Primary;
    }
    if (highway == "secondary" || highway == "secondary_link") {
        return HighwayType::Secondary;
    }
    if (highway == "tertiary" || highway == "tertiary_link") {
        return HighwayType::Tertiary;
    }
    if (highway == "residential" || highway == "living_street") {
        return HighwayType::Residential;
    }
    return HighwayType::Other;
}

static QVector<QPointF> parseFlatPoints(const QJsonArray &arr) {
    QVector<QPointF> pts;
    const int count = arr.size();
    pts.reserve(count / 2);
    for (int i = 0; i + 1 < count; i += 2) {
        pts.push_back(QPointF(arr[i].toDouble(), arr[i + 1].toDouble()));
    }
    return pts;
}

static QRectF computePointsBounds(const QVector<QPointF> &pts) {
    if (pts.isEmpty()) return QRectF();
    qreal minX = pts[0].x();
    qreal maxX = minX;
    qreal minY = pts[0].y();
    qreal maxY = minY;
    for (int i = 1; i < pts.size(); ++i) {
        const qreal px = pts[i].x();
        const qreal py = pts[i].y();
        if (px < minX) minX = px;
        if (px > maxX) maxX = px;
        if (py < minY) minY = py;
        if (py > maxY) maxY = py;
    }
    return QRectF(QPointF(minX, minY), QPointF(maxX, maxY));
}

static QVector<QPolygonF> parseFlatRings(const QJsonArray &ringsArr, QRectF &outBounds) {
    QVector<QPolygonF> rings;
    rings.reserve(ringsArr.size());
    bool first = true;
    for (const QJsonValue &ringVal : ringsArr) {
        QJsonArray ptArr = ringVal.toArray();
        QVector<QPointF> pts = parseFlatPoints(ptArr);
        if (pts.size() >= 3) {
            QPolygonF poly(pts);
            rings.push_back(poly);
            QRectF rBounds = poly.boundingRect();
            if (first) {
                outBounds = rBounds;
                first = false;
            } else {
                outBounds = outBounds.united(rBounds);
            }
        }
    }
    return rings;
}

bool MapData::loadData(QWidget *parentWindow) {
    QStringList candidates;
    if (strlen(KOLKATA_DATA_DIR) > 0) {
        candidates << QDir(KOLKATA_DATA_DIR).filePath("kolkata.json");
    }
    candidates << QDir(QCoreApplication::applicationDirPath() + "/data").filePath("kolkata.json");
    candidates << QDir(QCoreApplication::applicationDirPath()).filePath("kolkata.json");
    candidates << QDir::current().filePath("data/kolkata.json");

    QString chosenPath;
    for (const QString &path : candidates) {
        if (QFile::exists(path)) {
            chosenPath = QDir::cleanPath(path);
            break;
        }
    }

    if (chosenPath.isEmpty()) {
        QString msg = "Could not find kolkata.json.\nTried the following paths:\n";
        for (const QString &p : candidates) {
            msg += " - " + QDir::toNativeSeparators(p) + "\n";
        }
        msg += "\nRun tools/fetch_osm.py first.";
        qWarning().noquote() << msg;
        if (parentWindow) {
            QMessageBox::critical(parentWindow, "Data Missing", msg);
        }
        return false;
    }

    qDebug() << "Loading map data from:" << chosenPath;

    QElapsedTimer timer;
    timer.start();

    QFile file(chosenPath);
    if (!file.open(QIODevice::ReadOnly)) {
        QString msg = "Failed to open file: " + chosenPath + "\nError: " + file.errorString();
        qWarning().noquote() << msg;
        if (parentWindow) {
            QMessageBox::critical(parentWindow, "File Open Error", msg);
        }
        return false;
    }

    QByteArray rawData = file.readAll();
    const qint64 fileSize = rawData.size();
    file.close();

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(rawData, &parseError);
    if (doc.isNull()) {
        QString msg = "Failed to parse JSON in " + chosenPath + "\nError: " + parseError.errorString();
        qWarning().noquote() << msg;
        if (parentWindow) {
            QMessageBox::critical(parentWindow, "JSON Parse Error", msg);
        }
        return false;
    }

    QJsonObject root = doc.object();

    // 1. Graph nodes
    QJsonArray nodesArr = root["graph"].toObject()["nodes"].toArray();
    m_nodes.clear();
    m_nodes.reserve(nodesArr.size());
    for (const QJsonValue &v : nodesArr) {
        QJsonArray n = v.toArray();
        if (n.size() >= 3) {
            GraphNode gn;
            gn.id = static_cast<qint64>(n[0].toDouble());
            gn.pos = QPointF(n[1].toDouble(), n[2].toDouble());
            m_nodes.push_back(gn);
        }
    }

    // 2. Graph edges (Roads)
    QJsonArray edgesArr = root["graph"].toObject()["edges"].toArray();
    m_edges.clear();
    m_edges.reserve(edgesArr.size());
    for (const QJsonValue &v : edgesArr) {
        QJsonObject e = v.toObject();
        RoadEdge edge;
        edge.fromNode = static_cast<qint64>(e["from"].toDouble());
        edge.toNode = static_cast<qint64>(e["to"].toDouble());
        edge.highway = e["highway"].toString();
        edge.highwayType = parseHighwayType(edge.highway);
        edge.name = e["name"].isNull() ? QString() : e["name"].toString();
        edge.hasOneway = !e["oneway"].isNull();
        edge.oneway = e["oneway"].toBool(false);
        edge.lanes = e["lanes"].isNull() ? 0 : e["lanes"].toInt();
        edge.maxspeed = e["maxspeed"].isNull() ? QString() : e["maxspeed"].toString();
        edge.bridge = e["bridge"].toBool(false);
        edge.tunnel = e["tunnel"].toBool(false);
        if (e.contains("layer") && !e["layer"].isNull()) {
            edge.hasLayer = true;
            edge.layer = e["layer"].toInt(0);
        }
        edge.length = static_cast<float>(e["length"].toDouble(0.0));
        edge.points = parseFlatPoints(e["pts"].toArray());
        edge.bounds = computePointsBounds(edge.points);
        m_edges.push_back(edge);
    }

    // 3. Buildings
    QJsonArray bArr = root["buildings"].toArray();
    m_buildings.clear();
    m_buildings.reserve(bArr.size());
    for (const QJsonValue &v : bArr) {
        QJsonObject b = v.toObject();
        Building bld;
        bld.building = b["building"].toString();
        bld.levels = b["levels"].isNull() ? 0.0f : static_cast<float>(b["levels"].toDouble());
        bld.height = b["height"].isNull() ? 0.0f : static_cast<float>(b["height"].toDouble());
        bld.name = b["name"].isNull() ? QString() : b["name"].toString();
        bld.rings = parseFlatRings(b["rings"].toArray(), bld.bounds);
        if (!bld.rings.isEmpty()) {
            m_buildings.push_back(bld);
        }
    }

    // 4. Water
    QJsonObject waterObj = root["water"].toObject();
    QJsonArray wPolys = waterObj["polys"].toArray();
    m_waterPolys.clear();
    m_waterPolys.reserve(wPolys.size());
    for (const QJsonValue &v : wPolys) {
        QJsonObject wp = v.toObject();
        WaterPoly poly;
        poly.name = wp["name"].isNull() ? QString() : wp["name"].toString();
        poly.rings = parseFlatRings(wp["rings"].toArray(), poly.bounds);
        if (!poly.rings.isEmpty()) {
            m_waterPolys.push_back(poly);
        }
    }

    QJsonArray wLines = waterObj["lines"].toArray();
    m_waterLines.clear();
    m_waterLines.reserve(wLines.size());
    for (const QJsonValue &v : wLines) {
        QJsonObject wl = v.toObject();
        WaterLine line;
        line.kind = wl["kind"].toString();
        line.name = wl["name"].isNull() ? QString() : wl["name"].toString();
        line.points = parseFlatPoints(wl["pts"].toArray());
        line.bounds = computePointsBounds(line.points);
        if (line.points.size() >= 2) {
            m_waterLines.push_back(line);
        }
    }

    // 5. Parks
    QJsonArray parkArr = root["parks"].toArray();
    m_parks.clear();
    m_parks.reserve(parkArr.size());
    for (const QJsonValue &v : parkArr) {
        QJsonObject pk = v.toObject();
        Park park;
        park.name = pk["name"].isNull() ? QString() : pk["name"].toString();
        park.rings = parseFlatRings(pk["rings"].toArray(), park.bounds);
        if (!park.rings.isEmpty()) {
            m_parks.push_back(park);
        }
    }

    // 6. Railways
    QJsonArray railArr = root["railways"].toArray();
    m_railways.clear();
    m_railways.reserve(railArr.size());
    for (const QJsonValue &v : railArr) {
        QJsonObject rl = v.toObject();
        Railway r;
        r.kind = rl["kind"].toString();
        r.name = rl["name"].isNull() ? QString() : rl["name"].toString();
        r.bridge = rl["bridge"].toBool(false);
        r.tunnel = rl["tunnel"].toBool(false);
        if (rl.contains("layer") && !rl["layer"].isNull()) {
            r.hasLayer = true;
            r.layer = rl["layer"].toInt(0);
        }
        r.points = parseFlatPoints(rl["pts"].toArray());
        r.bounds = computePointsBounds(r.points);
        if (r.points.size() >= 2) {
            m_railways.push_back(r);
        }
    }

    // 7. Signals
    QJsonArray sigArr = root["signals"].toArray();
    m_signals.clear();
    m_signals.reserve(sigArr.size());
    for (const QJsonValue &v : sigArr) {
        QJsonArray pt = v.toArray();
        if (pt.size() >= 2) {
            m_signals.push_back({QPointF(pt[0].toDouble(), pt[1].toDouble())});
        }
    }

    // 8. Bus stops
    QJsonArray busArr = root["bus_stops"].toArray();
    m_busStops.clear();
    m_busStops.reserve(busArr.size());
    for (const QJsonValue &v : busArr) {
        QJsonArray pt = v.toArray();
        if (pt.size() >= 2) {
            BusStopPoint bp;
            bp.pos = QPointF(pt[0].toDouble(), pt[1].toDouble());
            if (pt.size() >= 3 && !pt[2].isNull()) {
                bp.name = pt[2].toString();
            }
            m_busStops.push_back(bp);
        }
    }

    // 9. Trees
    QJsonArray treeArr = root["trees"].toArray();
    m_trees.clear();
    m_trees.reserve(treeArr.size());
    for (const QJsonValue &v : treeArr) {
        QJsonArray pt = v.toArray();
        if (pt.size() >= 2) {
            m_trees.push_back({QPointF(pt[0].toDouble(), pt[1].toDouble())});
        }
    }

    // 10. Landmarks
    QJsonArray lmArr = root["landmarks"].toArray();
    m_landmarks.clear();
    m_landmarks.reserve(lmArr.size());
    for (const QJsonValue &v : lmArr) {
        QJsonObject lm = v.toObject();
        LandmarkPoint lp;
        lp.pos = QPointF(lm["x"].toDouble(), lm["y"].toDouble());
        lp.name = lm["name"].toString();
        lp.kind = lm["kind"].toString();
        m_landmarks.push_back(lp);
    }

    // Release JSON document
    doc = QJsonDocument();

    buildSpatialGrid();

    const qint64 elapsedMs = timer.elapsed();
    qInfo() << "Map loaded in" << elapsedMs << "ms";
    qInfo() << "Road edges:" << m_edges.size();
    qInfo() << "Buildings:" << m_buildings.size();
    qInfo() << "Water polys:" << m_waterPolys.size() << "lines:" << m_waterLines.size();
    qInfo() << "Parks:" << m_parks.size() << "Railways:" << m_railways.size();
    qInfo() << "Nodes:" << m_nodes.size() << "Signals:" << m_signals.size() << "Trees:" << m_trees.size();

    if (elapsedMs > 5000) {
        const double mb = static_cast<double>(fileSize) / (1024.0 * 1024.0);
        qWarning().noquote() << QString("Warning: Loading took %1 ms (> 5 s). JSON size: %2 MB")
                                    .arg(elapsedMs).arg(mb, 0, 'f', 2);
    }

    return true;
}

void MapData::buildSpatialGrid() {
    // Default 5 km radius circle => [-5500, 5500] range
    float minX = -6000.0f;
    float maxX =  6000.0f;
    float minY = -6000.0f;
    float maxY =  6000.0f;

    // Check bounds from features if available
    bool hasBounds = false;
    QRectF totalRect;
    auto expandBounds = [&](const QRectF &b) {
        if (!b.isValid()) return;
        if (!hasBounds) {
            totalRect = b;
            hasBounds = true;
        } else {
            totalRect = totalRect.united(b);
        }
    };

    for (const auto &e : m_edges) expandBounds(e.bounds);
    for (const auto &b : m_buildings) expandBounds(b.bounds);
    for (const auto &w : m_waterPolys) expandBounds(w.bounds);
    for (const auto &w : m_waterLines) expandBounds(w.bounds);
    for (const auto &p : m_parks) expandBounds(p.bounds);
    for (const auto &r : m_railways) expandBounds(r.bounds);

    if (hasBounds) {
        minX = std::min(minX, static_cast<float>(totalRect.left()) - 200.0f);
        maxX = std::max(maxX, static_cast<float>(totalRect.right()) + 200.0f);
        minY = std::min(minY, static_cast<float>(totalRect.top()) - 200.0f);
        maxY = std::max(maxY, static_cast<float>(totalRect.bottom()) + 200.0f);
        m_totalBounds = totalRect;
    } else {
        m_totalBounds = QRectF(minX, minY, maxX - minX, maxY - minY);
    }

    const float cellSize = 250.0f;
    const int cols = std::max(1, static_cast<int>(std::ceil((maxX - minX) / cellSize)));
    const int rows = std::max(1, static_cast<int>(std::ceil((maxY - minY) / cellSize)));

    m_grid.init(cellSize, minX, minY, cols, rows);

    for (int i = 0; i < m_edges.size(); ++i) {
        m_grid.addFeature(m_edges[i].bounds, i, m_grid.roadCells);
    }
    for (int i = 0; i < m_buildings.size(); ++i) {
        m_grid.addFeature(m_buildings[i].bounds, i, m_grid.buildingCells);
    }
    for (int i = 0; i < m_waterPolys.size(); ++i) {
        m_grid.addFeature(m_waterPolys[i].bounds, i, m_grid.waterPolyCells);
    }
    for (int i = 0; i < m_waterLines.size(); ++i) {
        m_grid.addFeature(m_waterLines[i].bounds, i, m_grid.waterLineCells);
    }
    for (int i = 0; i < m_parks.size(); ++i) {
        m_grid.addFeature(m_parks[i].bounds, i, m_grid.parkCells);
    }
    for (int i = 0; i < m_railways.size(); ++i) {
        m_grid.addFeature(m_railways[i].bounds, i, m_grid.railwayCells);
    }
    for (int i = 0; i < m_signals.size(); ++i) {
        m_grid.addFeature(QRectF(m_signals[i].pos, QSizeF(1, 1)), i, m_grid.signalCells);
    }
    for (int i = 0; i < m_busStops.size(); ++i) {
        m_grid.addFeature(QRectF(m_busStops[i].pos, QSizeF(1, 1)), i, m_grid.busStopCells);
    }
    for (int i = 0; i < m_trees.size(); ++i) {
        m_grid.addFeature(QRectF(m_trees[i].pos, QSizeF(1, 1)), i, m_grid.treeCells);
    }
    for (int i = 0; i < m_landmarks.size(); ++i) {
        m_grid.addFeature(QRectF(m_landmarks[i].pos, QSizeF(1, 1)), i, m_grid.landmarkCells);
    }
}

