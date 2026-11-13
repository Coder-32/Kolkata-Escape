#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <vector>

class TextureGenerator : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString textureBaseUrl READ textureBaseUrl CONSTANT)

public:
    explicit TextureGenerator(QObject *parent = nullptr);

    bool ensureTextures();
    QString textureDirectory() const { return m_cacheDir; }
    QString textureBaseUrl() const { return m_baseUrl; }

private:
    QString resolveCacheDir() const;

    QString m_cacheDir;
    QString m_baseUrl;
};

