#pragma once

#include <QObject>
#include <QString>

class FacadeAtlas : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString textureBaseUrl READ textureBaseUrl CONSTANT)

public:
    explicit FacadeAtlas(QObject *parent = nullptr);

    // Ensures 2048x2048 16-variant facade atlas and 2048x1024 8-bay shopfront atlas exist in cache/textures/.
    bool ensureAtlases();

    QString textureBaseUrl() const { return m_baseUrl; }
    QString cacheDir() const { return m_cacheDir; }

private:
    QString resolveCacheDir() const;

    QString m_cacheDir;
    QString m_baseUrl;
};

