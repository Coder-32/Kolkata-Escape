#pragma once

#include "MapLoader.h"
#include "TileBuilder.h"
#include <QColor>
#include <QObject>
#include <QQuick3DInstancing>
#include <QVector3D>
#include <vector>

struct PropInstanceSpec {
    QVector3D pos;
    QVector3D scale{1.0f, 1.0f, 1.0f};
    QVector3D euler{0.0f, 0.0f, 0.0f};
    QColor color{255, 255, 255, 255};
};

class PropInstancing : public QQuick3DInstancing {
    Q_OBJECT
public:
    explicit PropInstancing(QQuick3DObject *parent = nullptr);

    void setInstances(const std::vector<PropInstanceSpec> &specs);
    int activeCount() const { return m_count; }

protected:
    QByteArray getInstanceBuffer(int *instanceCount) override;

private:
    QByteArray m_buffer;
    int m_count = 0;
};

class StreetFurniture : public QObject {
    Q_OBJECT

    Q_PROPERTY(QQuick3DGeometry *lampGeo READ lampGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *wireGeo READ wireGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *signalGeo READ signalGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *busShelterGeo READ busShelterGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *stallGeo READ stallGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *umbrellaGeo READ umbrellaGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *hoardingGeo0 READ hoardingGeo0 CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *hoardingGeo1 READ hoardingGeo1 CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *hoardingGeo2 READ hoardingGeo2 CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *hoardingGeo3 READ hoardingGeo3 CONSTANT)

    Q_PROPERTY(QQuick3DInstancing *lampInstancing READ lampInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *wireInstancing READ wireInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *signalInstancing READ signalInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *busShelterInstancing READ busShelterInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *stallInstancing READ stallInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *umbrellaInstancing READ umbrellaInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *streetTreeInstancing READ streetTreeInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *hoardingInstancing0 READ hoardingInstancing0 CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *hoardingInstancing1 READ hoardingInstancing1 CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *hoardingInstancing2 READ hoardingInstancing2 CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *hoardingInstancing3 READ hoardingInstancing3 CONSTANT)

    Q_PROPERTY(QString hoardingTextureUrl READ hoardingTextureUrl CONSTANT)

    Q_PROPERTY(int visibleLamps READ visibleLamps NOTIFY countsChanged)
    Q_PROPERTY(int visibleWires READ visibleWires NOTIFY countsChanged)
    Q_PROPERTY(int visibleSignals READ visibleSignals NOTIFY countsChanged)
    Q_PROPERTY(int visibleBusShelters READ visibleBusShelters NOTIFY countsChanged)
    Q_PROPERTY(int visibleHoardings READ visibleHoardings NOTIFY countsChanged)
    Q_PROPERTY(int visibleStalls READ visibleStalls NOTIFY countsChanged)
    Q_PROPERTY(int visibleUmbrellas READ visibleUmbrellas NOTIFY countsChanged)
    Q_PROPERTY(int visibleStreetTrees READ visibleStreetTrees NOTIFY countsChanged)
    Q_PROPERTY(int totalTriangles READ totalTriangles NOTIFY countsChanged)

public:
    explicit StreetFurniture(const MapLoader *loader, QObject *parent = nullptr);
    ~StreetFurniture() override;

    void initialize();
    Q_INVOKABLE void updateCamera(float camX, float camY, float camZ);

    QQuick3DGeometry *lampGeo() const { return m_lampGeo; }
    QQuick3DGeometry *wireGeo() const { return m_wireGeo; }
    QQuick3DGeometry *signalGeo() const { return m_signalGeo; }
    QQuick3DGeometry *busShelterGeo() const { return m_busShelterGeo; }
    QQuick3DGeometry *stallGeo() const { return m_stallGeo; }
    QQuick3DGeometry *umbrellaGeo() const { return m_umbrellaGeo; }
    QQuick3DGeometry *hoardingGeo0() const { return m_hoardingGeos[0]; }
    QQuick3DGeometry *hoardingGeo1() const { return m_hoardingGeos[1]; }
    QQuick3DGeometry *hoardingGeo2() const { return m_hoardingGeos[2]; }
    QQuick3DGeometry *hoardingGeo3() const { return m_hoardingGeos[3]; }

    QQuick3DInstancing *lampInstancing() const { return m_lampInst; }
    QQuick3DInstancing *wireInstancing() const { return m_wireInst; }
    QQuick3DInstancing *signalInstancing() const { return m_signalInst; }
    QQuick3DInstancing *busShelterInstancing() const { return m_busShelterInst; }
    QQuick3DInstancing *stallInstancing() const { return m_stallInst; }
    QQuick3DInstancing *umbrellaInstancing() const { return m_umbrellaInst; }
    QQuick3DInstancing *streetTreeInstancing() const { return m_streetTreeInst; }
    QQuick3DInstancing *hoardingInstancing0() const { return m_hoardingInsts[0]; }
    QQuick3DInstancing *hoardingInstancing1() const { return m_hoardingInsts[1]; }
    QQuick3DInstancing *hoardingInstancing2() const { return m_hoardingInsts[2]; }
    QQuick3DInstancing *hoardingInstancing3() const { return m_hoardingInsts[3]; }

    QString hoardingTextureUrl() const { return m_hoardingTexUrl; }

    int visibleLamps() const { return m_visLamps; }
    int visibleWires() const { return m_visWires; }
    int visibleSignals() const { return m_visSignals; }
    int visibleBusShelters() const { return m_visBusShelters; }
    int visibleHoardings() const { return m_visHoardings; }
    int visibleStalls() const { return m_visStalls; }
    int visibleUmbrellas() const { return m_visUmbrellas; }
    int visibleStreetTrees() const { return m_visStreetTrees; }
    int totalTriangles() const { return m_totalTriangles; }

    const std::vector<PropInstanceSpec> &allLamps() const { return m_allLamps; }
    const std::vector<QPointF> &allStreetTrees() const { return m_allStreetTrees; }
    const std::vector<PropInstanceSpec> &allSignals() const { return m_allSignals; }
    const std::vector<PropInstanceSpec> &allStalls() const { return m_allStalls; }
    const std::vector<PropInstanceSpec> &allUmbrellas() const { return m_allUmbrellas; }

    // Crash realism prop reactions (animated falling lamps, flying stalls/umbrellas)
    void tick(float dt);
    bool hitLampPost(float wx, float wz, float speedKmh, float dirX, float dirZ);
    bool hitBreakableProp(float wx, float wz, float vx, float vz, QColor *outColor = nullptr);

signals:
    void countsChanged();

private:
    struct FallingLampAnim {
        int lampIdx = -1;
        float progress = 0.0f;
        float targetAngle = 10.0f; // ~10 deg dent, ~84 deg full fall
        float dirX = 0.0f;
        float dirZ = 1.0f;
        bool done = false;
    };

    struct FlyingPropAnim {
        bool isUmbrella = false;
        int propIdx = -1;
        float baseY = 0.0f;
        float vx = 0.0f, vy = 0.0f, vz = 0.0f;
        float vrx = 0.0f, vry = 0.0f, vrz = 0.0f;
        float age = 0.0f;
        bool done = false;
    };
    void ensureHoardingTexture();
    void buildUnitMeshes();
    void generateCityPlacements();

    const MapLoader *m_loader = nullptr;

    TileGeometry *m_lampGeo = nullptr;
    TileGeometry *m_wireGeo = nullptr;
    TileGeometry *m_signalGeo = nullptr;
    TileGeometry *m_busShelterGeo = nullptr;
    TileGeometry *m_stallGeo = nullptr;
    TileGeometry *m_umbrellaGeo = nullptr;
    TileGeometry *m_hoardingGeos[4] = {nullptr, nullptr, nullptr, nullptr};

    PropInstancing *m_lampInst = nullptr;
    PropInstancing *m_wireInst = nullptr;
    PropInstancing *m_signalInst = nullptr;
    PropInstancing *m_busShelterInst = nullptr;
    PropInstancing *m_stallInst = nullptr;
    PropInstancing *m_umbrellaInst = nullptr;
    TreeInstancing *m_streetTreeInst = nullptr;
    PropInstancing *m_hoardingInsts[4] = {nullptr, nullptr, nullptr, nullptr};

    std::vector<PropInstanceSpec> m_allLamps;
    std::vector<PropInstanceSpec> m_allWires;
    std::vector<PropInstanceSpec> m_allSignals;
    std::vector<PropInstanceSpec> m_allBusShelters;
    std::vector<PropInstanceSpec> m_allStalls;
    std::vector<PropInstanceSpec> m_allUmbrellas;
    std::vector<QPointF> m_allStreetTrees;
    std::vector<PropInstanceSpec> m_allHoardings[4];

    QString m_hoardingTexUrl;
    float m_lastUpdateX = 1e9f;
    float m_lastUpdateY = 1e9f;
    float m_lastUpdateZ = 1e9f;
    bool m_forceUpdate = false;
    std::vector<FallingLampAnim> m_fallingLamps;
    std::vector<FlyingPropAnim> m_flyingProps;

    int m_trisLamp = 0;
    int m_trisWire = 0;
    int m_trisSignal = 0;
    int m_trisBusShelter = 0;
    int m_trisStall = 0;
    int m_trisUmbrella = 0;
    int m_trisHoarding = 0;

    int m_visLamps = 0;
    int m_visWires = 0;
    int m_visSignals = 0;
    int m_visBusShelters = 0;
    int m_visHoardings = 0;
    int m_visStalls = 0;
    int m_visUmbrellas = 0;
    int m_visStreetTrees = 0;
    int m_totalTriangles = 0;
};

