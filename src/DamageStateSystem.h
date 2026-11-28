#pragma once

#include "MapLoader.h"
#include "StreetFurniture.h"
#include "TileBuilder.h"
#include <QJsonObject>
#include <QObject>
#include <QQuick3DGeometry>
#include <QQuick3DInstancing>
#include <QVector3D>
#include <vector>

class GameManager;
class MissionSystem;
class VfxSystem;

class DamageStateSystem : public QObject {
    Q_OBJECT

    Q_PROPERTY(QQuick3DGeometry *craterGeo READ craterGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *wreckGeo READ wreckGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *rubbleGeo READ rubbleGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *facadeDmgGeo READ facadeDmgGeo CONSTANT)

    Q_PROPERTY(QQuick3DInstancing *craterInstancing READ craterInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *wreckInstancing READ wreckInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *rubbleInstancing READ rubbleInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *facadeDmgInstancing READ facadeDmgInstancing CONSTANT)

    Q_PROPERTY(int actLevel READ actLevel NOTIFY damageChanged)
    Q_PROPERTY(int activeSiteCount READ activeSiteCount NOTIFY damageChanged)
    Q_PROPERTY(int visibleFireCount READ visibleFireCount NOTIFY damageChanged)

public:
    explicit DamageStateSystem(const MapLoader *loader, QObject *parent = nullptr);
    ~DamageStateSystem() override = default;

    void initialize(GameManager *gm, MissionSystem *missions, VfxSystem *vfx);
    Q_INVOKABLE void tick(float dt, const QVector3D &camPos);
    Q_INVOKABLE void setActLevel(int actLevel);

    QJsonObject toJson() const;
    void fromJson(const QJsonObject &obj);

    QQuick3DGeometry *craterGeo() const { return m_craterGeo; }
    QQuick3DGeometry *wreckGeo() const { return m_wreckGeo; }
    QQuick3DGeometry *rubbleGeo() const { return m_rubbleGeo; }
    QQuick3DGeometry *facadeDmgGeo() const { return m_facadeDmgGeo; }

    QQuick3DInstancing *craterInstancing() const { return m_craterInst; }
    QQuick3DInstancing *wreckInstancing() const { return m_wreckInst; }
    QQuick3DInstancing *rubbleInstancing() const { return m_rubbleInst; }
    QQuick3DInstancing *facadeDmgInstancing() const { return m_facadeDmgInst; }

    int actLevel() const { return m_actLevel; }
    int activeSiteCount() const { return m_activeSiteCount; }
    int visibleFireCount() const { return m_visibleFireCount; }

signals:
    void damageChanged();

private:
    struct DamageSite {
        QVector3D pos;
        float yawDeg = 0.0f;
        float scale = 1.0f;
        bool hasCrater = true;
        bool hasWreck = false;
        bool hasFacade = false;
        bool hasFire = false;
        float fireTimer = 0.0f;
    };

    void generateDeterministicSites();
    void buildGeometries();
    int targetCountForAct(int act) const;

    const MapLoader *m_loader = nullptr;
    GameManager *m_gm = nullptr;
    MissionSystem *m_missions = nullptr;
    VfxSystem *m_vfx = nullptr;

    std::vector<DamageSite> m_sites;
    int m_actLevel = -1; // -1 = inactive (menu/explore)
    int m_activeSiteCount = 0;
    int m_visibleFireCount = 0;
    uint32_t m_seed = 0xDA4A6E01u;

    TileGeometry *m_craterGeo = nullptr;
    TileGeometry *m_wreckGeo = nullptr;
    TileGeometry *m_rubbleGeo = nullptr;
    TileGeometry *m_facadeDmgGeo = nullptr;

    PropInstancing *m_craterInst = nullptr;
    PropInstancing *m_wreckInst = nullptr;
    PropInstancing *m_rubbleInst = nullptr;
    PropInstancing *m_facadeDmgInst = nullptr;

    std::vector<PropInstanceSpec> m_craterBatch;
    std::vector<PropInstanceSpec> m_wreckBatch;
    std::vector<PropInstanceSpec> m_rubbleBatch;
    std::vector<PropInstanceSpec> m_facadeBatch;

    float m_lodTimer = 0.0f;
};
