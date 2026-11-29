#pragma once

#include <QObject>
#include <QString>

namespace race {

class RaceConfig : public QObject {
    Q_OBJECT

    Q_PROPERTY(int qualityPreset READ qualityPreset WRITE setQualityPreset NOTIFY configChanged)
    Q_PROPERTY(QString qualityLabel READ qualityLabel NOTIFY configChanged)
    Q_PROPERTY(bool splitHorizontal READ splitHorizontal WRITE setSplitHorizontal NOTIFY configChanged)
    Q_PROPERTY(bool shadowsEnabled READ shadowsEnabled NOTIFY configChanged)
    Q_PROPERTY(float shadowFar READ shadowFar NOTIFY configChanged)
    Q_PROPERTY(float tileShowRadius READ tileShowRadius NOTIFY configChanged)
    Q_PROPERTY(float tileUnloadRadius READ tileUnloadRadius NOTIFY configChanged)
    Q_PROPERTY(bool rubberBanding READ rubberBanding WRITE setRubberBanding NOTIFY configChanged)
    Q_PROPERTY(bool audioEnabled READ audioEnabled WRITE setAudioEnabled NOTIFY configChanged)
    Q_PROPERTY(bool navAudioEnabled READ navAudioEnabled WRITE setNavAudioEnabled NOTIFY configChanged)

    // Powertrain & Handling Tuning ("RACE" preset calibrated to V2 spec targets)
    Q_PROPERTY(float maxSpeedKmh READ maxSpeedKmh WRITE setMaxSpeedKmh NOTIFY configChanged)
    Q_PROPERTY(float reverseMaxSpeedKmh READ reverseMaxSpeedKmh CONSTANT)
    Q_PROPERTY(float nitroSpeedBonusRatio READ nitroSpeedBonusRatio CONSTANT)
    Q_PROPERTY(float peakTorque READ peakTorque WRITE setPeakTorque NOTIFY configChanged)
    Q_PROPERTY(float brakeForce READ brakeForce WRITE setBrakeForce NOTIFY configChanged)
    Q_PROPERTY(float steerSensitivity READ steerSensitivity WRITE setSteerSensitivity NOTIFY configChanged)
    Q_PROPERTY(float frontGrip READ frontGrip WRITE setFrontGrip NOTIFY configChanged)
    Q_PROPERTY(float rearGrip READ rearGrip WRITE setRearGrip NOTIFY configChanged)
    Q_PROPERTY(float driftRearGripFactor READ driftRearGripFactor WRITE setDriftRearGripFactor NOTIFY configChanged)
    Q_PROPERTY(float carMass READ carMass CONSTANT)

    // Coin Economy & Tactical Ability Pricing
    Q_PROPERTY(int nitroRefillCost READ nitroRefillCost CONSTANT)
    Q_PROPERTY(float nitroRefillAmount READ nitroRefillAmount CONSTANT)
    Q_PROPERTY(float nitroInitialAmount READ nitroInitialAmount CONSTANT)
    Q_PROPERTY(int empAttackCost READ empAttackCost CONSTANT)
    Q_PROPERTY(float empDurationSec READ empDurationSec CONSTANT)
    Q_PROPERTY(float empCooldownSec READ empCooldownSec CONSTANT)
    Q_PROPERTY(float empMaxSpeedFactor READ empMaxSpeedFactor CONSTANT)
    Q_PROPERTY(float empEngineForceFactor READ empEngineForceFactor CONSTANT)
    Q_PROPERTY(int empCounterCost READ empCounterCost CONSTANT)

public:
    enum QualityPreset {
        QualityLow = 0,
        QualityMedium = 1,
        QualityHigh = 2
    };
    Q_ENUM(QualityPreset)

    explicit RaceConfig(QObject *parent = nullptr);

    int qualityPreset() const { return m_qualityPreset; }
    void setQualityPreset(int preset);
    QString qualityLabel() const;

    bool splitHorizontal() const { return m_splitHorizontal; }
    void setSplitHorizontal(bool horizontal);

    bool shadowsEnabled() const { return m_qualityPreset >= QualityMedium; }
    float shadowFar() const;
    float tileShowRadius() const;
    float tileUnloadRadius() const;

    bool rubberBanding() const { return m_rubberBanding; }
    void setRubberBanding(bool enabled);

    bool audioEnabled() const { return m_audioEnabled; }
    void setAudioEnabled(bool enabled);

    bool navAudioEnabled() const { return m_navAudioEnabled; }
    void setNavAudioEnabled(bool enabled);

    // Powertrain parameters
    float maxSpeedKmh() const { return m_maxSpeedKmh; }
    void setMaxSpeedKmh(float v);
    float reverseMaxSpeedKmh() const { return 35.0f; }
    float nitroSpeedBonusRatio() const { return 0.30f; } // +30% top speed potential (~224 km/h)
    float peakTorque() const { return m_peakTorque; }
    void setPeakTorque(float v);
    float brakeForce() const { return m_brakeForce; }
    void setBrakeForce(float v);
    float steerSensitivity() const { return m_steerSensitivity; }
    void setSteerSensitivity(float v);
    float frontGrip() const { return m_frontGrip; }
    void setFrontGrip(float v);
    float rearGrip() const { return m_rearGrip; }
    void setRearGrip(float v);
    float driftRearGripFactor() const { return m_driftRearGripFactor; }
    void setDriftRearGripFactor(float v);

    float carMass() const { return 1200.0f; }
    float carHalfLength() const { return 2.0f; }
    float carHalfWidth() const { return 0.9f; }
    float wheelRadius() const { return 0.32f; }
    float wheelbaseA() const { return 1.20f; }
    float wheelbaseB() const { return 1.20f; }
    float carYawInertia() const { return 1924.0f; }

    float wallRestitution() const { return 0.22f; }
    float wallFriction() const { return 0.18f; }
    float carCarRestitution() const { return 0.38f; }
    float carCarFriction() const { return 0.42f; }

    // Nitro parameters (~3.5s continuous burn from 100%, 0.25s ramp-up, 0.40s ramp-down)
    float nitroCapacity() const { return 100.0f; }
    float nitroInitialAmount() const { return 100.0f; }
    float nitroForceMult() const { return 2.38f; }
    float nitroDrainPerSec() const { return 28.5f; }
    float nitroRampUpSec() const { return 0.25f; }
    float nitroRampDownSec() const { return 0.40f; }
    float nitroDriftRechargePerSec() const { return 8.0f; }
    float nitroDraftRechargePerSec() const { return 6.0f; }

    // Economy & Tactical Abilities
    int nitroRefillCost() const { return 30; }
    float nitroRefillAmount() const { return 35.0f; }

    int empAttackCost() const { return 50; }
    float empDurationSec() const { return 5.0f; }
    float empCooldownSec() const { return 20.0f; }
    float empMaxSpeedFactor() const { return 0.82f; }    // -18% speed limit
    float empEngineForceFactor() const { return 0.65f; } // -35% engine force

    int empCounterCost() const { return 15; }

    // Competitive takedowns
    float takedownMinImpulse() const { return 7800.0f; }
    float takedownWallPinImpulse() const { return 4200.0f; }
    float takedownWallPinWindowSec() const { return 1.8f; }
    float takedownStunSec() const { return 1.15f; }

    Q_INVOKABLE void cycleQualityPreset();

signals:
    void configChanged();

private:
    int m_qualityPreset = QualityMedium;
    bool m_splitHorizontal = false;
    bool m_rubberBanding = false;
    bool m_audioEnabled = true;
    bool m_navAudioEnabled = true;

    // Calibrated RACE defaults:
    // 0-60 km/h ~ 4.5s | 0-100 km/h ~ 9.5-10.5s | top speed ~ 172 km/h | 100-0 brake ~ 40m
    float m_maxSpeedKmh = 172.0f;
    float m_peakTorque = 166.0f;
    float m_brakeForce = 11400.0f;
    float m_steerSensitivity = 1.04f;
    float m_frontGrip = 42000.0f;
    float m_rearGrip = 38500.0f;
    float m_driftRearGripFactor = 0.24f;
};

} // namespace race
