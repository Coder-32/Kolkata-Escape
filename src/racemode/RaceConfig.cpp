#include "RaceConfig.h"
#include <algorithm>

namespace race {

RaceConfig::RaceConfig(QObject *parent)
    : QObject(parent) {
}

void RaceConfig::setQualityPreset(int preset) {
    const int clamped = std::clamp(preset, static_cast<int>(QualityLow), static_cast<int>(QualityHigh));
    if (m_qualityPreset != clamped) {
        m_qualityPreset = clamped;
        emit configChanged();
    }
}

QString RaceConfig::qualityLabel() const {
    switch (m_qualityPreset) {
    case QualityLow:    return QStringLiteral("LOW");
    case QualityHigh:   return QStringLiteral("HIGH");
    case QualityMedium:
    default:            return QStringLiteral("MEDIUM");
    }
}

void RaceConfig::setSplitHorizontal(bool horizontal) {
    if (m_splitHorizontal != horizontal) {
        m_splitHorizontal = horizontal;
        emit configChanged();
    }
}

float RaceConfig::shadowFar() const {
    switch (m_qualityPreset) {
    case QualityLow:    return 0.0f;
    case QualityHigh:   return 95.0f;
    case QualityMedium:
    default:            return 55.0f;
    }
}

float RaceConfig::tileShowRadius() const {
    switch (m_qualityPreset) {
    case QualityLow:    return 800.0f;
    case QualityHigh:   return 1400.0f;
    case QualityMedium:
    default:            return 1050.0f;
    }
}

float RaceConfig::tileUnloadRadius() const {
    switch (m_qualityPreset) {
    case QualityLow:    return 1150.0f;
    case QualityHigh:   return 1850.0f;
    case QualityMedium:
    default:            return 1450.0f;
    }
}

void RaceConfig::setRubberBanding(bool enabled) {
    if (m_rubberBanding != enabled) {
        m_rubberBanding = enabled;
        emit configChanged();
    }
}

void RaceConfig::setAudioEnabled(bool enabled) {
    if (m_audioEnabled != enabled) {
        m_audioEnabled = enabled;
        emit configChanged();
    }
}

void RaceConfig::setNavAudioEnabled(bool enabled) {
    if (m_navAudioEnabled != enabled) {
        m_navAudioEnabled = enabled;
        emit configChanged();
    }
}

void RaceConfig::setMaxSpeedKmh(float v) {
    m_maxSpeedKmh = std::clamp(v, 80.0f, 340.0f);
    emit configChanged();
}

void RaceConfig::setPeakTorque(float v) {
    m_peakTorque = std::clamp(v, 60.0f, 1500.0f);
    emit configChanged();
}

void RaceConfig::setBrakeForce(float v) {
    m_brakeForce = std::clamp(v, 4000.0f, 30000.0f);
    emit configChanged();
}

void RaceConfig::setSteerSensitivity(float v) {
    m_steerSensitivity = std::clamp(v, 0.5f, 2.0f);
    emit configChanged();
}

void RaceConfig::setFrontGrip(float v) {
    m_frontGrip = std::clamp(v, 15000.0f, 80000.0f);
    emit configChanged();
}

void RaceConfig::setRearGrip(float v) {
    m_rearGrip = std::clamp(v, 12000.0f, 80000.0f);
    emit configChanged();
}

void RaceConfig::setDriftRearGripFactor(float v) {
    m_driftRearGripFactor = std::clamp(v, 0.08f, 0.65f);
    emit configChanged();
}

void RaceConfig::cycleQualityPreset() {
    setQualityPreset((m_qualityPreset + 1) % 3);
}

} // namespace race
