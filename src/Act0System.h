#pragma once

#include "StreetFurniture.h"
#include "TileBuilder.h"
#include <QObject>
#include <QPointF>
#include <QQuick3DGeometry>
#include <QQuick3DInstancing>
#include <QString>
#include <QVector3D>
#include <vector>

class CheckpointSystem;
class DialogueSystem;
class GameManager;
class InvasionDirector;
class Minimap;
class MissionSystem;
class VehicleController;
class VfxSystem;
class AlienFleet;

class Act0System : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool active READ active NOTIFY stateChanged)
    Q_PROPERTY(bool shelterCutsceneActive READ shelterCutsceneActive NOTIFY stateChanged)
    Q_PROPERTY(bool act1TitleCardVisible READ act1TitleCardVisible NOTIFY stateChanged)
    Q_PROPERTY(float progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(int currentBeatIndex READ currentBeatIndex NOTIFY progressChanged)
    Q_PROPERTY(QString promptText READ promptText NOTIFY progressChanged)
    Q_PROPERTY(QString radioBanner READ radioBanner NOTIFY progressChanged)
    Q_PROPERTY(float timeScale READ timeScale NOTIFY progressChanged)
    Q_PROPERTY(float fadeAlpha READ fadeAlpha NOTIFY progressChanged)
    Q_PROPERTY(float routeLengthM READ routeLengthM CONSTANT)
    Q_PROPERTY(QString routeSummary READ routeSummary CONSTANT)

    // Burning bus obstacle geometry & instancing (Beat 70%)
    Q_PROPERTY(QQuick3DGeometry *busObstacleGeo READ busObstacleGeo CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *busObstacleInstancing READ busObstacleInstancing CONSTANT)

public:
    explicit Act0System(QObject *parent = nullptr);
    ~Act0System() override = default;

    void initialize(GameManager *gm, VehicleController *vehicle, Minimap *minimap,
                    MissionSystem *missions, DialogueSystem *dialogue,
                    CheckpointSystem *checkpoints, VfxSystem *vfx,
                    AlienFleet *fleet, InvasionDirector *director);
    Q_INVOKABLE bool loadJson(const QString &filePath);

    Q_INVOKABLE void startAct0();
    Q_INVOKABLE void stopAct0();
    Q_INVOKABLE void tick(float dt, float currentFps);
    Q_INVOKABLE void skipCurrentBeat();
    Q_INVOKABLE void finishAct0ToAct1();

    bool active() const { return m_active; }
    bool shelterCutsceneActive() const { return m_shelterCutsceneActive; }
    bool act1TitleCardVisible() const { return m_act1TitleCardVisible; }
    float progress() const { return m_progress; }
    int currentBeatIndex() const { return m_beatIndex; }
    QString promptText() const { return m_promptText; }
    QString radioBanner() const { return m_radioBanner; }
    float timeScale() const { return m_timeScale; }
    float fadeAlpha() const { return m_fadeAlpha; }
    float routeLengthM() const { return m_totalRouteM; }
    QString routeSummary() const { return m_routeSummary; }

    QQuick3DGeometry *busObstacleGeo() const { return m_busGeo; }
    QQuick3DInstancing *busObstacleInstancing() const { return m_busInst; }

signals:
    void stateChanged();
    void progressChanged();

private:
    struct BeatDef {
        float progress = 0.0f;
        QString id;
        QString speaker;
        QString line;
        QString prompt;
        bool checkpoint = false;
        bool fired = false;
    };

    void buildLoopRoute();
    void triggerBeat(int idx, float currentFps);
    void sampleRouteAtS(float s, QVector3D &outWorldPos, float &outYawDeg) const;

    GameManager *m_gm = nullptr;
    VehicleController *m_vehicle = nullptr;
    Minimap *m_minimap = nullptr;
    MissionSystem *m_missions = nullptr;
    DialogueSystem *m_dialogue = nullptr;
    CheckpointSystem *m_checkpoints = nullptr;
    VfxSystem *m_vfx = nullptr;
    AlienFleet *m_fleet = nullptr;
    InvasionDirector *m_director = nullptr;

    std::vector<QPointF> m_waypoints;
    std::vector<QPointF> m_routePts;
    std::vector<float> m_routeCumS;
    float m_totalRouteM = 0.0f;
    QString m_routeSummary;
    std::vector<BeatDef> m_beats;

    bool m_active = false;
    bool m_shelterCutsceneActive = false;
    bool m_act1TitleCardVisible = false;
    float m_progress = 0.0f;
    float m_bestS = 0.0f;
    int m_beatIndex = -1;
    QString m_promptText;
    QString m_radioBanner;
    float m_bannerTimer = 0.0f;

    float m_slowMoTimer = 0.0f;
    float m_timeScale = 1.0f;
    float m_fadeAlpha = 0.0f;
    float m_idleTimer = 0.0f;
    bool m_idleNudgeFired = false;
    float m_strafeAccum = 0.0f;
    float m_wrongWayCooldown = 0.0f;
    float m_cutsceneTimer = 0.0f;
    float m_titleCardTimer = 0.0f;
    bool m_gateOpened = false;
    bool m_gateSlammed = false;

    TileGeometry *m_busGeo = nullptr;
    PropInstancing *m_busInst = nullptr;
    std::vector<PropInstanceSpec> m_busBatch;
    QVector3D m_busPos;
    float m_busYawDeg = 0.0f;
};
