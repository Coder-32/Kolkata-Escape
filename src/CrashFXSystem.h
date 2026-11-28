#pragma once

#include "StreetFurniture.h"
#include "TileBuilder.h"
#include <QColor>
#include <QObject>
#include <QQuick3DGeometry>
#include <QQuick3DInstancing>
#include <QString>
#include <QVector3D>
#include <vector>

class CrashFXSystem : public QObject {
    Q_OBJECT

    Q_PROPERTY(QQuick3DGeometry *cubeGeo READ cubeGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *shardGeo READ shardGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *quadGeo READ quadGeo CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *debrisInstancing READ debrisInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *sparkInstancing READ sparkInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *smokeInstancing READ smokeInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *skidInstancing READ skidInstancing CONSTANT)
    Q_PROPERTY(QString crackTextureUrl READ crackTextureUrl CONSTANT)
    Q_PROPERTY(int activeParticleCount READ activeParticleCount NOTIFY countsChanged)
    Q_PROPERTY(int activeSkidCount READ activeSkidCount NOTIFY countsChanged)

public:
    explicit CrashFXSystem(QObject *parent = nullptr);
    ~CrashFXSystem() override = default;

    void initialize();
    void tick(float dt);
    void clearAll();

    QQuick3DGeometry *cubeGeo() const { return m_cubeGeo; }
    QQuick3DGeometry *shardGeo() const { return m_shardGeo; }
    QQuick3DGeometry *quadGeo() const { return m_quadGeo; }
    QQuick3DInstancing *debrisInstancing() const { return m_debrisInst; }
    QQuick3DInstancing *sparkInstancing() const { return m_sparkInst; }
    QQuick3DInstancing *smokeInstancing() const { return m_smokeInst; }
    QQuick3DInstancing *skidInstancing() const { return m_skidInst; }
    QString crackTextureUrl() const { return m_crackTexUrl; }

    int activeParticleCount() const { return m_activeParticles; }
    int activeSkidCount() const { return m_activeSkids; }

    // Pooled effect emitters
    void emitBuildingHit(float x, float y, float z, float nx, float nz, float intensity);
    void emitWallScrape(float x, float y, float z, float nx, float nz, float speedKmh);
    void emitTreeHit(float x, float y, float z, float intensity);
    void emitLampHit(float x, float y, float z, float intensity, bool sheared);
    void emitTrafficHit(float x, float y, float z, float intensity);
    void emitPropShatter(float x, float y, float z, float vx, float vz, const QColor &tint);
    void emitGlassShatter(float x, float y, float z, int count);
    void emitEngineSmoke(float x, float y, float z, bool withFire);
    void emitTyreSmoke(float x, float y, float z, float intensity);
    void addSkidMark(float x, float y, float z, float yawDeg, float lengthM, float alpha = 0.72f);

signals:
    void countsChanged();

private:
    struct Particle {
        bool active = false;
        int kind = 0; // 0 = debris, 1 = spark, 2 = smoke/fire
        float x = 0.0f, y = 0.0f, z = 0.0f;
        float vx = 0.0f, vy = 0.0f, vz = 0.0f;
        float rx = 0.0f, ry = 0.0f, rz = 0.0f;
        float vrx = 0.0f, vry = 0.0f, vrz = 0.0f;
        float sx = 0.1f, sy = 0.1f, sz = 0.1f;
        float age = 0.0f;
        float maxAge = 1.0f;
        float gravity = 14.0f;
        float bounce = 0.35f;
        float baseY = 0.02f;
        QColor color{255, 255, 255, 255};
    };

    struct SkidDecal {
        bool active = false;
        float x = 0.0f, y = 0.03f, z = 0.0f;
        float yawDeg = 0.0f;
        float lengthM = 0.6f;
        float age = 0.0f;
        float maxAge = 12.0f;
        float baseAlpha = 0.72f;
    };

    void spawnParticle(const Particle &p);
    void ensureCrackTexture();
    float randRange(float lo, float hi);

    TileGeometry *m_cubeGeo = nullptr;
    TileGeometry *m_shardGeo = nullptr;
    TileGeometry *m_quadGeo = nullptr;
    PropInstancing *m_debrisInst = nullptr;
    PropInstancing *m_sparkInst = nullptr;
    PropInstancing *m_smokeInst = nullptr;
    PropInstancing *m_skidInst = nullptr;

    std::vector<Particle> m_particles;
    int m_particleCursor = 0;

    std::vector<SkidDecal> m_skids;
    int m_skidCursor = 0;

    std::vector<PropInstanceSpec> m_debrisBatch;
    std::vector<PropInstanceSpec> m_sparkBatch;
    std::vector<PropInstanceSpec> m_smokeBatch;
    std::vector<PropInstanceSpec> m_skidBatch;

    QString m_crackTexUrl;
    uint32_t m_rng = 0x9E3779B9u;
    int m_activeParticles = 0;
    int m_activeSkids = 0;
    float m_smokeEmitAccum = 0.0f;
};
