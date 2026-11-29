#pragma once

#include "RaceCollisionSystem.h"
#include "RaceFxManager.h"
#include "RaceVehicle.h"
#include "MapLoader.h"
#include "TileBuilder.h"

#include <QObject>
#include <QPointF>
#include <QQuick3DInstancing>
#include <vector>

namespace race {

struct RaceCoin {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float phase = 0.0f;
    bool collected = false;
};

class RaceCoinManager : public QObject {
    Q_OBJECT

    Q_PROPERTY(QQuick3DGeometry* coinGeometry READ coinGeometry CONSTANT)
    Q_PROPERTY(QQuick3DInstancing* coinInstancing READ coinInstancing CONSTANT)
    Q_PROPERTY(int totalCoins READ totalCoins NOTIFY coinsChanged)
    Q_PROPERTY(int remainingCoins READ remainingCoins NOTIFY coinsChanged)

public:
    explicit RaceCoinManager(QObject *parent = nullptr);
    ~RaceCoinManager() override;

    QQuick3DGeometry *coinGeometry() const { return m_coinGeo; }
    QQuick3DInstancing *coinInstancing() const { return m_coinInst; }
    int totalCoins() const { return static_cast<int>(m_coins.size()); }
    int remainingCoins() const { return m_remaining; }

    // Deterministically place coins along the race route & nearby connected roads (never inside buildings/water)
    void generateForRoute(const std::vector<QPointF> &routePoly,
                          const MapLoader *loader,
                          const RaceCollisionSystem &collision,
                          uint32_t seed);

    void clearAll();

    // Swept collection for both vehicles; returns number of newly collected coins and emits pickup FX
    int stepAndCollect(float dt, RaceVehicle &v0, RaceVehicle &v1,
                       std::vector<RaceFxBurst> &outFx,
                       bool &outP0Collected, bool &outP1Collected);

    const std::vector<RaceCoin> &coins() const { return m_coins; }

signals:
    void coinsChanged();

private:
    void buildCoinGeometry();
    void uploadInstances();

    TileGeometry *m_coinGeo = nullptr;
    RaceParticleInstancing *m_coinInst = nullptr;
    std::vector<RaceCoin> m_coins;
    int m_remaining = 0;
    float m_animClock = 0.0f;
};

} // namespace race
