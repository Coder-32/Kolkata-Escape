#include "EventScheduler.h"
#include "DialogueSystem.h"
#include "MissionSystem.h"
#include "VfxSystem.h"

#include <QDebug>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>

EventScheduler::EventScheduler(QObject *parent)
    : QObject(parent) {
}

void EventScheduler::initialize(DialogueSystem *dialogue, MissionSystem *missions) {
    m_dialogue = dialogue;
    m_missions = missions;
}

float EventScheduler::warningDurationSec() const {
    if (m_difficulty == 0) return 4.5f; // Easy
    if (m_difficulty == 2) return 2.0f; // Hard
    return 3.0f;                        // Normal
}

void EventScheduler::setDifficulty(int difficulty) {
    const int clamped = std::clamp(difficulty, 0, 2);
    if (m_difficulty != clamped) {
        m_difficulty = clamped;
        emit stateChanged();
    }
}

bool EventScheduler::loadJson(const QString &filePath) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        qWarning() << "[EventScheduler] Failed to open" << filePath;
        return false;
    }
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    m_events.clear();

    // 1. Load distance-based story beats ("beats") as telegraphed disaster events
    for (const QJsonValue &v : root.value(QStringLiteral("beats")).toArray()) {
        const QJsonObject o = v.toObject();
        ScheduledEvent ev;
        ev.id = o.value(QStringLiteral("id")).toString();
        ev.missionId = o.value(QStringLiteral("missionId")).toString();
        ev.triggerType = QStringLiteral("distance");
        ev.eastM = static_cast<float>(o.value(QStringLiteral("east_m")).toDouble());
        ev.northM = static_cast<float>(o.value(QStringLiteral("north_m")).toDouble());
        ev.radiusM = static_cast<float>(o.value(QStringLiteral("triggerRadiusM")).toDouble(55.0));
        ev.action = QStringLiteral("spawn_disaster");
        ev.actionParam = o.value(QStringLiteral("headline")).toString();
        m_events.push_back(std::move(ev));
    }

    // 2. Load explicit framework/mission events ("frameworkEvents" or "events")
    const QJsonArray fwArr = root.contains(QStringLiteral("frameworkEvents"))
                                 ? root.value(QStringLiteral("frameworkEvents")).toArray()
                                 : root.value(QStringLiteral("events")).toArray();
    for (const QJsonValue &v : fwArr) {
        const QJsonObject o = v.toObject();
        ScheduledEvent ev;
        ev.id = o.value(QStringLiteral("id")).toString();
        ev.missionId = o.value(QStringLiteral("missionId")).toString();
        ev.triggerType = o.value(QStringLiteral("triggerType")).toString(QStringLiteral("time"));
        ev.missionState = o.value(QStringLiteral("missionState")).toString();
        ev.triggerTimeSec = static_cast<float>(o.value(QStringLiteral("triggerTimeSec")).toDouble(0.0));
        ev.eastM = static_cast<float>(o.value(QStringLiteral("east_m")).toDouble(0.0));
        ev.northM = static_cast<float>(o.value(QStringLiteral("north_m")).toDouble(0.0));
        ev.radiusM = static_cast<float>(o.value(QStringLiteral("radius_m")).toDouble(55.0));
        ev.action = o.value(QStringLiteral("action")).toString();
        ev.actionParam = o.value(QStringLiteral("actionParam")).toString();
        if (o.contains(QStringLiteral("skyTop"))) ev.skyTop = QColor(o.value(QStringLiteral("skyTop")).toString());
        if (o.contains(QStringLiteral("skyHor"))) ev.skyHor = QColor(o.value(QStringLiteral("skyHor")).toString());
        ev.fogDensity = static_cast<float>(o.value(QStringLiteral("fogDensity")).toDouble(0.70));
        if (!ev.id.isEmpty()) m_events.push_back(std::move(ev));
    }

    qInfo() << "[EventScheduler] Loaded" << m_events.size() << "scheduled events/beats from" << filePath;
    return true;
}

void EventScheduler::resetForMission(const QString &missionId) {
    m_trackedMissionId = missionId;
    m_missionElapsedSec = 0.0f;
    for (ScheduledEvent &ev : m_events) {
        if (ev.missionId.isEmpty() || ev.missionId == missionId) {
            ev.fired = false;
        }
    }
    m_warningActive = false;
    m_warningRemainingSec = 0.0f;
    m_warningText.clear();
    emit stateChanged();
}

void EventScheduler::notifyMissionState(const QString &missionId, const QString &stateName) {
    for (ScheduledEvent &ev : m_events) {
        if (ev.fired) continue;
        if (!ev.missionId.isEmpty() && ev.missionId != missionId) continue;
        if (ev.triggerType == QLatin1String("mission_state") && ev.missionState == stateName) {
            ev.fired = true;
            executeAction(ev);
        }
    }
}

void EventScheduler::tick(float dt, float playerEastM, float playerNorthM, const QString &activeMissionId) {
    if (m_trackedMissionId != activeMissionId) {
        resetForMission(activeMissionId);
    }
    m_missionElapsedSec += dt;

    if (m_warningActive) {
        m_warningRemainingSec = std::max(0.0f, m_warningRemainingSec - dt);
        if (m_warningRemainingSec <= 0.0f) {
            m_warningActive = false;
            m_warningText.clear();
        }
        emit stateChanged();
    }

    for (ScheduledEvent &ev : m_events) {
        if (ev.fired) continue;
        if (!ev.missionId.isEmpty() && ev.missionId != activeMissionId) continue;

        bool hit = false;
        if (ev.triggerType == QLatin1String("time") && m_missionElapsedSec >= ev.triggerTimeSec) {
            hit = true;
        } else if (ev.triggerType == QLatin1String("distance")) {
            const float d = static_cast<float>(std::hypot(ev.eastM - playerEastM, ev.northM - playerNorthM));
            if (d <= ev.radiusM) hit = true;
        }
        if (hit) {
            ev.fired = true;
            executeAction(ev);
        }
    }
}

void EventScheduler::clearOverrides() {
    m_warningActive = false;
    m_warningRemainingSec = 0.0f;
    m_warningText.clear();
    if (m_skyOverrideActive) {
        m_skyOverrideActive = false;
        emit skyChanged();
    }
    emit stateChanged();
}

void EventScheduler::executeAction(const ScheduledEvent &ev) {
    qInfo() << "[EventScheduler] Triggered" << ev.id << "| action=" << ev.action << "| param=" << ev.actionParam;
    if (ev.action == QLatin1String("start_dialogue")) {
        if (m_dialogue && !ev.actionParam.isEmpty()) {
            m_dialogue->playDialogue(ev.actionParam, false);
        }
    } else if (ev.action == QLatin1String("spawn_disaster")) {
        m_warningActive = true;
        m_warningRemainingSec = warningDurationSec();
        m_warningText = ev.actionParam.isEmpty() ? QStringLiteral("HAZARD TELEGRAPH") : ev.actionParam;
        if (m_vfx) {
            const QVector3D pos(ev.eastM, 0.0f, -ev.northM);
            if (ev.actionParam.contains(QLatin1String("Bridge"), Qt::CaseInsensitive) ||
                ev.actionParam.contains(QLatin1String("Collapse"), Qt::CaseInsensitive)) {
                m_vfx->triggerBridgeCollapse(pos, 0.0f);
            } else if (ev.actionParam.contains(QLatin1String("Crack"), Qt::CaseInsensitive) ||
                       ev.actionParam.contains(QLatin1String("Tremor"), Qt::CaseInsensitive) ||
                       ev.actionParam.contains(QLatin1String("Fissure"), Qt::CaseInsensitive)) {
                m_vfx->triggerRoadCrack(pos, 0.0f, 24.0f);
            } else {
                m_vfx->spawnBeamStrike(pos, 14.0f, m_warningRemainingSec, QColor(0, 235, 255));
            }
        }
        emit stateChanged();
    } else if (ev.action == QLatin1String("change_sky")) {
        m_skyOverrideActive = true;
        m_skyTopOverride = ev.skyTop;
        m_skyHorOverride = ev.skyHor;
        m_fogDensityOverride = ev.fogDensity;
        emit skyChanged();
    }
    emit eventTriggered(ev.id, ev.action, ev.actionParam);
}
