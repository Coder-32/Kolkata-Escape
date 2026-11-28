#pragma once

#include <QColor>
#include <QObject>
#include <QString>
#include <vector>

class DialogueSystem;
class MissionSystem;
class VfxSystem;

class EventScheduler : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool warningActive READ warningActive NOTIFY stateChanged)
    Q_PROPERTY(QString warningText READ warningText NOTIFY stateChanged)
    Q_PROPERTY(float warningRemainingSec READ warningRemainingSec NOTIFY stateChanged)
    Q_PROPERTY(float warningDurationSec READ warningDurationSec NOTIFY stateChanged)
    Q_PROPERTY(bool skyOverrideActive READ skyOverrideActive NOTIFY skyChanged)
    Q_PROPERTY(QColor skyTopOverride READ skyTopOverride NOTIFY skyChanged)
    Q_PROPERTY(QColor skyHorOverride READ skyHorOverride NOTIFY skyChanged)
    Q_PROPERTY(float fogDensityOverride READ fogDensityOverride NOTIFY skyChanged)

public:
    struct ScheduledEvent {
        QString id;
        QString missionId;
        QString triggerType;  // "time", "distance", "mission_state"
        QString missionState; // "on_start", "on_mid", "on_complete"
        float triggerTimeSec = 0.0f;
        float eastM = 0.0f;
        float northM = 0.0f;
        float radiusM = 55.0f;
        QString action;       // "start_dialogue", "spawn_disaster", "change_sky"
        QString actionParam;
        QColor skyTop{QStringLiteral("#547fae")};
        QColor skyHor{QStringLiteral("#e6d4bc")};
        float fogDensity = 0.70f;
        bool fired = false;
    };

    explicit EventScheduler(QObject *parent = nullptr);

    void initialize(DialogueSystem *dialogue, MissionSystem *missions);
    void setVfxSystem(VfxSystem *vfx) { m_vfx = vfx; }
    Q_INVOKABLE bool loadJson(const QString &filePath);
    Q_INVOKABLE void setDifficulty(int difficulty);
    Q_INVOKABLE void resetForMission(const QString &missionId);
    Q_INVOKABLE void notifyMissionState(const QString &missionId, const QString &stateName);
    Q_INVOKABLE void tick(float dt, float playerEastM, float playerNorthM, const QString &activeMissionId);
    Q_INVOKABLE void clearOverrides();

    float warningDurationSec() const;
    bool warningActive() const { return m_warningActive; }
    QString warningText() const { return m_warningText; }
    float warningRemainingSec() const { return m_warningRemainingSec; }
    bool skyOverrideActive() const { return m_skyOverrideActive; }
    QColor skyTopOverride() const { return m_skyTopOverride; }
    QColor skyHorOverride() const { return m_skyHorOverride; }
    float fogDensityOverride() const { return m_fogDensityOverride; }
    int eventCount() const { return static_cast<int>(m_events.size()); }

signals:
    void stateChanged();
    void skyChanged();
    void eventTriggered(const QString &id, const QString &action, const QString &param);

private:
    void executeAction(const ScheduledEvent &ev);

    DialogueSystem *m_dialogue = nullptr;
    MissionSystem *m_missions = nullptr;
    VfxSystem *m_vfx = nullptr;
    std::vector<ScheduledEvent> m_events;
    int m_difficulty = 1; // 0:Easy(4.5s), 1:Normal(3.0s), 2:Hard(2.0s)
    QString m_trackedMissionId;
    float m_missionElapsedSec = 0.0f;

    bool m_warningActive = false;
    QString m_warningText;
    float m_warningRemainingSec = 0.0f;

    bool m_skyOverrideActive = false;
    QColor m_skyTopOverride{QStringLiteral("#547fae")};
    QColor m_skyHorOverride{QStringLiteral("#e6d4bc")};
    float m_fogDensityOverride = 0.70f;
};
