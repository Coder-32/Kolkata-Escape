#include "MarkerVisibility.h"
#include "GameManager.h"
#include "MissionSystem.h"
#include <QDebug>

MarkerVisibility::MarkerVisibility(QObject *parent)
    : QObject(parent) {
}

void MarkerVisibility::initialize(GameManager *gameMgr, MissionSystem *missions) {
    m_gameMgr = gameMgr;
    m_missions = missions;
    if (m_gameMgr) {
        connect(m_gameMgr, &GameManager::stateChanged, this, &MarkerVisibility::visibilityChanged);
        connect(m_gameMgr, &GameManager::introPhaseChanged, this, &MarkerVisibility::visibilityChanged);
    }
    if (m_missions) {
        connect(m_missions, &MissionSystem::sequenceChanged, this, &MarkerVisibility::visibilityChanged);
        connect(m_missions, &MissionSystem::missionChanged, this, &MarkerVisibility::visibilityChanged);
    }
    emit visibilityChanged();
}

bool MarkerVisibility::worldMarkersVisible() const {
    if (m_carViewerActive) return false;
    if (m_galleryOverride) return true;
    if (!m_gameMgr || m_gameMgr->state() != GameManager::Playing) return false;
    if (m_missions && !m_missions->markersAllowed()) return false;
    return true;
}

bool MarkerVisibility::routeChevronsVisible() const {
    if (m_carViewerActive) return false;
    if (m_galleryOverride) return false;
    if (!m_gameMgr || m_gameMgr->state() != GameManager::Playing) return false;
    if (m_missions && !m_missions->markersAllowed()) return false;
    return true;
}

bool MarkerVisibility::checkMarkerRule() const {
    const bool visible = worldMarkersVisible();
    if (visible && !m_galleryOverride && m_missions && !m_missions->hasActiveStep()) {
        qCritical() << "[MarkerRuleViolation] ERROR: World marker visible without an active mission step!";
        return false;
    }
    return true;
}

bool MarkerVisibility::dangerMarkersVisible() const {
    return worldMarkersVisible();
}

void MarkerVisibility::setGalleryOverride(bool overrideOn) {
    if (m_galleryOverride != overrideOn) {
        m_galleryOverride = overrideOn;
        emit visibilityChanged();
    }
}

void MarkerVisibility::setCarViewerActive(bool active) {
    if (m_carViewerActive != active) {
        m_carViewerActive = active;
        emit visibilityChanged();
    }
}

bool MarkerVisibility::isObjectiveVisible(const QString &id, bool isActiveObjective, float distanceM) const {
    Q_UNUSED(id);
    if (!worldMarkersVisible()) return false;
    if (m_galleryOverride) return true;
    return isActiveObjective || (distanceM <= 60.0f);
}
