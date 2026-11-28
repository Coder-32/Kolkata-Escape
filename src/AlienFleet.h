#pragma once

#include "StreetFurniture.h"
#include "TileBuilder.h"
#include <QObject>
#include <QQuick3DGeometry>
#include <QQuick3DInstancing>
#include <QVector3D>
#include <vector>

class GameManager;
class VfxSystem;

class AlienFleet : public QObject {
    Q_OBJECT

    Q_PROPERTY(QQuick3DGeometry *mothershipGeo READ mothershipGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *carrierGeo READ carrierGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *dropshipGeo READ dropshipGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *fighterGeo READ fighterGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *ringGeo READ ringGeo CONSTANT)

    Q_PROPERTY(QQuick3DInstancing *mothershipInstancing READ mothershipInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *carrierInstancing READ carrierInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *dropshipInstancing READ dropshipInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *fighterInstancing READ fighterInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *ringInstancing READ ringInstancing CONSTANT)

    Q_PROPERTY(int activeShipCount READ activeShipCount NOTIFY fleetUpdated)

public:
    explicit AlienFleet(QObject *parent = nullptr);
    ~AlienFleet() override = default;

    void initialize(VfxSystem *vfx, GameManager *gm = nullptr);
    Q_INVOKABLE void tick(float dt, const QVector3D &carPos);
    Q_INVOKABLE void clearAll();

    QQuick3DGeometry *mothershipGeo() const { return m_mothershipGeo; }
    QQuick3DGeometry *carrierGeo() const { return m_carrierGeo; }
    QQuick3DGeometry *dropshipGeo() const { return m_dropshipGeo; }
    QQuick3DGeometry *fighterGeo() const { return m_fighterGeo; }
    QQuick3DGeometry *ringGeo() const { return m_ringGeo; }

    QQuick3DInstancing *mothershipInstancing() const { return m_mothershipInst; }
    QQuick3DInstancing *carrierInstancing() const { return m_carrierInst; }
    QQuick3DInstancing *dropshipInstancing() const { return m_dropshipInst; }
    QQuick3DInstancing *fighterInstancing() const { return m_fighterInst; }
    QQuick3DInstancing *ringInstancing() const { return m_ringInst; }

    int activeShipCount() const { return m_activeShipCount; }

    Q_INVOKABLE void ensureMothershipVisible(const QVector3D &center = QVector3D(0.0f, 740.0f, -250.0f));
    Q_INVOKABLE void spawnCarrierAt(const QVector3D &groundTarget);
    Q_INVOKABLE void spawnDropshipAt(const QVector3D &groundTarget);
    Q_INVOKABLE void spawnFighterFlyby(const QVector3D &groundTarget);

signals:
    void fleetUpdated();

private:
    struct Carrier {
        bool active = false;
        QVector3D pos;
        float yawDeg = 0.0f;
        float age = 0.0f;
        float life = 28.0f;
        float beamCooldown = 1.5f;
        float dropshipCooldown = 6.0f;
    };

    struct Dropship {
        bool active = false;
        QVector3D pos;
        QVector3D targetGround;
        float yawDeg = 0.0f;
        float age = 0.0f;
        int phase = 0; // 0=descend, 1=unload, 2=ascend
        bool unloaded = false;
    };

    struct Fighter {
        bool active = false;
        QVector3D pos;
        QVector3D vel;
        float yawDeg = 0.0f;
        float rollDeg = 0.0f;
        float age = 0.0f;
        float maxAge = 10.0f;
        float trailAccum = 0.0f;
    };

    float telegraphDurationForDifficulty() const;
    void buildGeometries();

    VfxSystem *m_vfx = nullptr;
    GameManager *m_gm = nullptr;

    TileGeometry *m_mothershipGeo = nullptr;
    TileGeometry *m_carrierGeo = nullptr;
    TileGeometry *m_dropshipGeo = nullptr;
    TileGeometry *m_fighterGeo = nullptr;
    TileGeometry *m_ringGeo = nullptr;

    PropInstancing *m_mothershipInst = nullptr;
    PropInstancing *m_carrierInst = nullptr;
    PropInstancing *m_dropshipInst = nullptr;
    PropInstancing *m_fighterInst = nullptr;
    PropInstancing *m_ringInst = nullptr;

    bool m_mothershipActive = false;
    QVector3D m_mothershipPos{0.0f, 740.0f, -250.0f};
    float m_mothershipBeamTimer = 7.0f;

    std::vector<Carrier> m_carriers;
    std::vector<Dropship> m_dropships;
    std::vector<Fighter> m_fighters;

    std::vector<PropInstanceSpec> m_mothershipBatch;
    std::vector<PropInstanceSpec> m_carrierBatch;
    std::vector<PropInstanceSpec> m_dropshipBatch;
    std::vector<PropInstanceSpec> m_fighterBatch;
    std::vector<PropInstanceSpec> m_ringBatch;
    std::vector<PropInstanceSpec> m_shadowBatch;

    float m_time = 0.0f;
    int m_activeShipCount = 0;
};
