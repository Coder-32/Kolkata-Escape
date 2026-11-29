#pragma once

#include "RacePhysics.h"
#include "TileBuilder.h"

#include <QColor>
#include <QObject>
#include <QQuick3DInstancing>
#include <vector>

namespace race {

class RaceParticleInstancing : public QQuick3DInstancing {
    Q_OBJECT
public:
    explicit RaceParticleInstancing(QQuick3DObject *parent = nullptr);
    void setEntries(const std::vector<QQuick3DInstancing::InstanceTableEntry> &entries);
    static QQuick3DInstancing::InstanceTableEntry makeEntry(
        const QVector3D &pos, const QVector3D &scale, const QVector3D &euler, const QColor &col);

protected:
    QByteArray getInstanceBuffer(int *instanceCount) override;

private:
    QByteArray m_buffer;
    int m_count = 0;
};

class RaceFxManager : public QObject {
    Q_OBJECT

    Q_PROPERTY(QQuick3DGeometry* quadGeo READ quadGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry* puffGeo READ puffGeo CONSTANT)
    Q_PROPERTY(QQuick3DInstancing* smokeInstancing READ smokeInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing* sparkInstancing READ sparkInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing* nitroInstancing READ nitroInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing* skidInstancing READ skidInstancing CONSTANT)

public:
    explicit RaceFxManager(QObject *parent = nullptr);
    ~RaceFxManager() override;

    QQuick3DGeometry *quadGeo() const { return m_quadGeo; }
    QQuick3DGeometry *puffGeo() const { return m_puffGeo; }
    QQuick3DInstancing *smokeInstancing() const { return m_smokeInst; }
    QQuick3DInstancing *sparkInstancing() const { return m_sparkInst; }
    QQuick3DInstancing *nitroInstancing() const { return m_nitroInst; }
    QQuick3DInstancing *skidInstancing() const { return m_skidInst; }

    void clearAll();
    void pushBursts(const std::vector<RaceFxBurst> &bursts);
    void tick(float dt);

private:
    struct Particle {
        float x = 0, y = 0, z = 0;
        float vx = 0, vy = 0, vz = 0;
        float age = 0, life = 0.5f;
        float scale = 0.4f;
        float yawDeg = 0.0f;
        QColor color;
    };

    void uploadInstancing(RaceParticleInstancing *inst, const std::vector<Particle> &list,
                          bool isSkid, bool isSpark);

    TileGeometry *m_quadGeo = nullptr;
    TileGeometry *m_puffGeo = nullptr;
    RaceParticleInstancing *m_smokeInst = nullptr;
    RaceParticleInstancing *m_sparkInst = nullptr;
    RaceParticleInstancing *m_nitroInst = nullptr;
    RaceParticleInstancing *m_skidInst = nullptr;

    std::vector<Particle> m_smokes;
    std::vector<Particle> m_sparks;
    std::vector<Particle> m_nitros;
    std::vector<Particle> m_skids;
};

} // namespace race
