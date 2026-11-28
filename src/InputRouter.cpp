#include "InputRouter.h"
#include "GameManager.h"

#include <QDebug>

InputRouter::InputRouter(QObject *parent)
    : QObject(parent) {
}

void InputRouter::initialize(GameManager *gameMgr) {
    m_gameMgr = gameMgr;
    if (m_gameMgr) {
        connect(m_gameMgr, &GameManager::stateChanged, this, &InputRouter::syncFromState);
        connect(m_gameMgr, &GameManager::introPhaseChanged, this, &InputRouter::syncFromState);
    }
    syncFromState();
}

QString InputRouter::gameStateName() const {
    if (!m_gameMgr) return QStringLiteral("Unknown");
    switch (m_gameMgr->state()) {
    case GameManager::MainMenu:      return QStringLiteral("MainMenu");
    case GameManager::ExploreMap:    return QStringLiteral("ExploreMap");
    case GameManager::StoryIntro:    return QStringLiteral("StoryIntro");
    case GameManager::Playing:       return QStringLiteral("Playing");
    case GameManager::Paused:        return QStringLiteral("Paused");
    case GameManager::Cutscene:      return QStringLiteral("Cutscene");
    case GameManager::Dialogue:      return QStringLiteral("Dialogue");
    case GameManager::GameOver:      return QStringLiteral("GameOver");
    case GameManager::LevelComplete: return QStringLiteral("LevelComplete");
    case GameManager::Ending:        return QStringLiteral("Ending");
    default:                         return QStringLiteral("Other");
    }
}

void InputRouter::syncFromState() {
    QString nextTarget = QStringLiteral("menu");
    if (m_gameMgr) {
        const int st = m_gameMgr->state();
        if (st == GameManager::MainMenu) {
            nextTarget = QStringLiteral("menu");
        } else if (st == GameManager::ExploreMap) {
            nextTarget = m_drivingMode ? QStringLiteral("car") : QStringLiteral("free-fly");
        } else if (st == GameManager::Playing) {
            nextTarget = m_onFoot ? QStringLiteral("on-foot") : QStringLiteral("car");
        } else if (st == GameManager::Paused) {
            nextTarget = QStringLiteral("pause");
        } else if (st == GameManager::StoryIntro || st == GameManager::Cutscene) {
            nextTarget = QStringLiteral("skip-only");
        } else if (st == GameManager::GameOver) {
            nextTarget = QStringLiteral("menu");
        } else {
            nextTarget = QStringLiteral("menu");
        }
    }

    if (m_activeTarget != nextTarget) {
        m_activeTarget = nextTarget;
        emit routingChanged();
        printDiagnostics(QStringLiteral("State/TargetChanged"));
    }
}

void InputRouter::setActiveFocusItem(const QString &name) {
    if (m_activeFocusItem != name) {
        m_activeFocusItem = name;
        emit routingChanged();
    }
}

void InputRouter::setBlockingOverlay(const QString &name) {
    if (m_blockingOverlay != name) {
        m_blockingOverlay = name;
        emit routingChanged();
    }
}

void InputRouter::setDrivingMode(bool driving) {
    if (m_drivingMode != driving) {
        m_drivingMode = driving;
        syncFromState();
        emit routingChanged();
    }
}

void InputRouter::setOnFoot(bool foot) {
    if (m_onFoot != foot) {
        m_onFoot = foot;
        syncFromState();
        emit routingChanged();
    }
}

void InputRouter::recordVehicleKeyEvent(const QString &keyName) {
    Q_UNUSED(keyName);
    m_deliveredKeyCount++;
    emit routingChanged();
}

void InputRouter::printDiagnostics(const QString &reason) const {
    qInfo().nospace() << "[InputRouter] (" << reason << ") GameState=" << gameStateName()
                      << " | Target=" << m_activeTarget
                      << " | ActiveFocus=" << m_activeFocusItem
                      << " | DrivingMode=" << m_drivingMode
                      << " | VehicleCtrlKeys=" << (keysReachVehicle() ? "ENABLED" : "BLOCKED")
                      << " | BlockingOverlay=" << m_blockingOverlay
                      << " | DeliveredKeyEvents=" << m_deliveredKeyCount;
}
