#pragma once

#include "RaceTrackProvider.h"
#include "StreetFurniture.h"

#include <QObject>
#include <QQuick3DGeometry>
#include <QQuick3DInstancing>
#include <vector>

namespace race {

class RaceEnvironmentProps : public QObject {
    Q_OBJECT

    Q_PROPERTY(QQuick3DGeometry* treeGeometry READ treeGeometry CONSTANT)
    Q_PROPERTY(QQuick3DGeometry* lampGeometry READ lampGeometry CONSTANT)
    Q_PROPERTY(QQuick3DGeometry* parkedGeometry READ parkedGeometry CONSTANT)

    Q_PROPERTY(QQuick3DInstancing* treeInstancing READ treeInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing* lampInstancing READ lampInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing* parkedInstancing READ parkedInstancing CONSTANT)

    Q_PROPERTY(int visibleTrees READ visibleTrees NOTIFY countsChanged)
    Q_PROPERTY(int visibleLamps READ visibleLamps NOTIFY countsChanged)
    Q_PROPERTY(int visibleParked READ visibleParked NOTIFY countsChanged)

public:
    explicit RaceEnvironmentProps(QObject *parent = nullptr);
    ~RaceEnvironmentProps() override;

    void initialize(const RaceTrackProvider *trackProvider,
                    const StreetFurniture *furniture,
                    TileGeometry *sharedTreeGeo);

    QQuick3DGeometry *treeGeometry() const { return m_treeGeo; }
    QQuick3DGeometry *lampGeometry() const { return m_lampGeo; }
    QQuick3DGeometry *parkedGeometry() const { return m_parkedGeo; }

    QQuick3DInstancing *treeInstancing() const { return m_treeInst; }
    QQuick3DInstancing *lampInstancing() const { return m_lampInst; }
    QQuick3DInstancing *parkedInstancing() const { return m_parkedInst; }

    int visibleTrees() const { return m_visibleTrees; }
    int visibleLamps() const { return m_visibleLamps; }
    int visibleParked() const { return m_visibleParked; }

    // Dual-focus spatial visibility update + lamp tilt animation tick
    void updateDualFocus(float p1X, float p1Z, float p2X, float p2Z, float showRadius, float dt);

    // Street lamp impact animation (reuses StreetFurniture 0.55s smoothstep tilt logic)
    void hitLampPost(float worldX, float worldZ, float impactSpeedKmh, float dirX, float dirZ);
    void resetImpacts();

signals:
    void countsChanged();

private:
    struct LampAnimState {
        float dirX = 0.0f;
        float dirZ = 1.0f;
        float targetAngleDeg = 0.0f;
        float currentAngleDeg = 0.0f;
        float progress = 0.0f;
        bool active = false;
        bool fallen = false;
    };

    void buildParkedGeometry();

    const RaceTrackProvider *m_trackProvider = nullptr;
    TileGeometry *m_treeGeo = nullptr;
    QQuick3DGeometry *m_lampGeo = nullptr;
    TileGeometry *m_parkedGeo = nullptr;

    PropInstancing *m_treeInst = nullptr;
    PropInstancing *m_lampInst = nullptr;
    PropInstancing *m_parkedInst = nullptr;

    // 50 m spatial grid covering [-4600, 4600] -> 184 x 184
    static constexpr float kGridMin = -4600.0f;
    static constexpr float kGridCell = 50.0f;
    static constexpr int kGridDim = 184;
    std::vector<std::vector<int>> m_treeGrid;
    std::vector<std::vector<int>> m_lampGrid;
    std::vector<std::vector<int>> m_parkedGrid;
    std::vector<LampAnimState> m_lampAnims;

    std::vector<uint32_t> m_treeStamp;
    std::vector<uint32_t> m_lampStamp;
    std::vector<uint32_t> m_parkedStamp;
    uint32_t m_frameStamp = 1;

    float m_lastP1X = 1e9f, m_lastP1Z = 1e9f;
    float m_lastP2X = 1e9f, m_lastP2Z = 1e9f;
    bool m_hasActiveAnims = false;

    int m_visibleTrees = 0;
    int m_visibleLamps = 0;
    int m_visibleParked = 0;
};

} // namespace race
