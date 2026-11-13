#pragma once

#include "TileBuilder.h"
#include <QObject>
#include <QString>

class LandmarkBuilder : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuick3DGeometry *landmarksGeometry READ landmarksGeometry CONSTANT)
    Q_PROPERTY(QString signageBaseUrl READ signageBaseUrl CONSTANT)
    Q_PROPERTY(int triangleCount READ triangleCount CONSTANT)
    Q_PROPERTY(int landmarkCount READ landmarkCount CONSTANT)

public:
    explicit LandmarkBuilder(QObject *parent = nullptr);
    ~LandmarkBuilder() override;

    void build();

    QQuick3DGeometry *landmarksGeometry() const { return m_geo; }
    QString signageBaseUrl() const { return m_signageBaseUrl; }
    int triangleCount() const { return m_triangleCount; }
    int landmarkCount() const { return m_landmarkCount; }

private:
    void ensureSignageTexture();

    TileGeometry *m_geo = nullptr;
    QString m_signageDir;
    QString m_signageBaseUrl;
    int m_triangleCount = 0;
    int m_landmarkCount = 0;
};

