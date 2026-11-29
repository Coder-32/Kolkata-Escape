#pragma once

#include <QColor>
#include <QObject>
#include <QString>

namespace race {

class RaceVehicle : public QObject {
    Q_OBJECT

    Q_PROPERTY(int playerIndex READ playerIndex CONSTANT)
    Q_PROPERTY(QString playerName READ playerName CONSTANT)
    Q_PROPERTY(QColor paintColor READ paintColor CONSTANT)

    // Pose & Grounding
    Q_PROPERTY(float posX READ posX NOTIFY poseChanged)
    Q_PROPERTY(float posY READ posY NOTIFY poseChanged)
    Q_PROPERTY(float posZ READ posZ NOTIFY poseChanged)
    Q_PROPERTY(float yawDeg READ yawDeg NOTIFY poseChanged)
    Q_PROPERTY(float pitchDeg READ pitchDeg NOTIFY poseChanged)
    Q_PROPERTY(float rollDeg READ rollDeg NOTIFY poseChanged)
    Q_PROPERTY(float slopePitchDeg READ slopePitchDeg NOTIFY poseChanged)
    Q_PROPERTY(float slopeRollDeg READ slopeRollDeg NOTIFY poseChanged)
    Q_PROPERTY(float steerAngleDeg READ steerAngleDeg NOTIFY poseChanged)
    Q_PROPERTY(float wheelRollDeg READ wheelRollDeg NOTIFY poseChanged)
    Q_PROPERTY(bool onGround READ onGround NOTIFY poseChanged)
    Q_PROPERTY(int currentLayer READ currentLayer NOTIFY poseChanged)
    Q_PROPERTY(QString surfaceType READ surfaceType NOTIFY poseChanged)

    // Drivetrain, Nitro & Drift
    Q_PROPERTY(float speedKmh READ speedKmh NOTIFY hudChanged)
    Q_PROPERTY(float rpm READ rpm NOTIFY hudChanged)
    Q_PROPERTY(int gear READ gear NOTIFY hudChanged)
    Q_PROPERTY(QString gearString READ gearString NOTIFY hudChanged)
    Q_PROPERTY(bool isBraking READ isBraking NOTIFY hudChanged)
    Q_PROPERTY(bool isReversing READ isReversing NOTIFY hudChanged)
    Q_PROPERTY(bool isDrifting READ isDrifting NOTIFY hudChanged)
    Q_PROPERTY(float nitro READ nitro NOTIFY hudChanged)
    Q_PROPERTY(bool nitroActive READ nitroActive NOTIFY hudChanged)
    Q_PROPERTY(float nitroBlend READ nitroBlend NOTIFY hudChanged)
    Q_PROPERTY(int driftScore READ driftScore NOTIFY hudChanged)
    Q_PROPERTY(int activeDriftCombo READ activeDriftCombo NOTIFY hudChanged)
    Q_PROPERTY(bool isDrafting READ isDrafting NOTIFY hudChanged)
    Q_PROPERTY(int takedowns READ takedowns NOTIFY hudChanged)
    Q_PROPERTY(bool isStunned READ isStunned NOTIFY hudChanged)
    Q_PROPERTY(float topSpeedKmh READ topSpeedKmh NOTIFY hudChanged)
    Q_PROPERTY(float impactFlash READ impactFlash NOTIFY hudChanged)

    // Race-Only Coin Wallet & Tactical Economy (ALWAYS 0 on race start/rematch, NEVER carried forward)
    Q_PROPERTY(int coins READ coins NOTIFY economyChanged)
    Q_PROPERTY(int coinsCollected READ coinsCollected NOTIFY economyChanged)
    Q_PROPERTY(int coinsSpent READ coinsSpent NOTIFY economyChanged)
    Q_PROPERTY(int nitroPurchases READ nitroPurchases NOTIFY economyChanged)
    Q_PROPERTY(int empAttacksUsed READ empAttacksUsed NOTIFY economyChanged)
    Q_PROPERTY(int empCountersUsed READ empCountersUsed NOTIFY economyChanged)

    // EMP Disruption & Countermeasure Status
    Q_PROPERTY(bool empActive READ empActive NOTIFY empChanged)
    Q_PROPERTY(float empRemainingSec READ empRemainingSec NOTIFY empChanged)
    Q_PROPERTY(float empAttackCooldownSec READ empAttackCooldownSec NOTIFY empChanged)
    Q_PROPERTY(float empPulseFlash READ empPulseFlash NOTIFY empChanged)
    Q_PROPERTY(bool statusBannerVisible READ statusBannerVisible NOTIFY hudChanged)
    Q_PROPERTY(QString statusBannerText READ statusBannerText NOTIFY hudChanged)
    Q_PROPERTY(QString statusBannerColor READ statusBannerColor NOTIFY hudChanged)

    // Race Progress & Intelligent Turn Navigation
    Q_PROPERTY(int racePosition READ racePosition NOTIFY navChanged)
    Q_PROPERTY(float distRemainingM READ distRemainingM NOTIFY navChanged)
    Q_PROPERTY(float progress01 READ progress01 NOTIFY navChanged)
    Q_PROPERTY(bool wrongWay READ wrongWay NOTIFY navChanged)
    Q_PROPERTY(QString turnArrow READ turnArrow NOTIFY navChanged)
    Q_PROPERTY(QString turnInstruction READ turnInstruction NOTIFY navChanged)
    Q_PROPERTY(QString turnStageText READ turnStageText NOTIFY navChanged)
    Q_PROPERTY(QString currentStreetName READ currentStreetName NOTIFY navChanged)
    Q_PROPERTY(QString nextStreetName READ nextStreetName NOTIFY navChanged)
    Q_PROPERTY(float nextTurnDistM READ nextTurnDistM NOTIFY navChanged)
    Q_PROPERTY(bool brakeWarningActive READ brakeWarningActive NOTIFY navChanged)
    Q_PROPERTY(int suggestedCornerSpeedKmh READ suggestedCornerSpeedKmh NOTIFY navChanged)
    Q_PROPERTY(bool hasFinished READ hasFinished NOTIFY finishChanged)
    Q_PROPERTY(float finishTimeSec READ finishTimeSec NOTIFY finishChanged)

    // Takedown / Action Banner
    Q_PROPERTY(bool takedownBannerVisible READ takedownBannerVisible NOTIFY hudChanged)
    Q_PROPERTY(QString takedownBannerText READ takedownBannerText NOTIFY hudChanged)

    // Independent Camera Rig
    Q_PROPERTY(int cameraMode READ cameraMode WRITE setCameraMode NOTIFY cameraChanged)
    Q_PROPERTY(float camPosX READ camPosX NOTIFY cameraChanged)
    Q_PROPERTY(float camPosY READ camPosY NOTIFY cameraChanged)
    Q_PROPERTY(float camPosZ READ camPosZ NOTIFY cameraChanged)
    Q_PROPERTY(float camYaw READ camYaw NOTIFY cameraChanged)
    Q_PROPERTY(float camPitch READ camPitch NOTIFY cameraChanged)
    Q_PROPERTY(float camFov READ camFov NOTIFY cameraChanged)

public:
    enum CameraMode {
        CameraChase = 0,
        CameraHood = 1,
        CameraCockpit = 2
    };
    Q_ENUM(CameraMode)

    explicit RaceVehicle(int playerIndex, const QString &name, const QColor &paintColor, QObject *parent = nullptr);

    void resetAtSpawn(float worldX, float worldY, float worldZ, float yawDeg, float initialNitro = 100.0f);
    void resetPositionInPlace(float worldX, float worldY, float worldZ, float yawDeg);
    void destroyRaceWallet();
    void showStatusBanner(const QString &text, const QString &colorHex, float durationSec = 1.6f);
    void emitAllSignals();

    int playerIndex() const { return m_playerIndex; }
    QString playerName() const { return m_playerName; }
    QColor paintColor() const { return m_paintColor; }

    float posX() const { return m_x; }
    float posY() const { return m_y; }
    float posZ() const { return m_z; }
    float yawDeg() const { return m_yawDeg; }
    float pitchDeg() const { return m_pitchDeg; }
    float rollDeg() const { return m_rollDeg; }
    float slopePitchDeg() const { return m_slopePitchDeg; }
    float slopeRollDeg() const { return m_slopeRollDeg; }
    float steerAngleDeg() const { return m_steerDeg; }
    float wheelRollDeg() const { return m_wheelRollDeg; }
    bool onGround() const { return m_onGround; }
    int currentLayer() const { return m_currentLayer; }
    QString surfaceType() const { return m_surfaceType; }

    float speedKmh() const { return m_speedKmh; }
    float rpm() const { return m_rpm; }
    int gear() const { return m_gear; }
    QString gearString() const;
    bool isBraking() const { return m_isBraking; }
    bool isReversing() const { return m_gear == -1; }
    bool isDrifting() const { return m_isDrifting; }
    float nitro() const { return m_nitro; }
    bool nitroActive() const { return m_nitroActive; }
    float nitroBlend() const { return m_nitroBlend; }
    int driftScore() const { return static_cast<int>(m_driftScore); }
    int activeDriftCombo() const { return static_cast<int>(m_activeDriftCombo); }
    bool isDrafting() const { return m_isDrafting; }
    int takedowns() const { return m_takedowns; }
    bool isStunned() const { return m_stunTimer > 0.0f; }
    float topSpeedKmh() const { return m_topSpeedKmh; }
    float impactFlash() const { return m_impactFlash; }

    int coins() const { return m_coins; }
    int coinsCollected() const { return m_coinsCollected; }
    int coinsSpent() const { return m_coinsSpent; }
    int nitroPurchases() const { return m_nitroPurchases; }
    int empAttacksUsed() const { return m_empAttacksUsed; }
    int empCountersUsed() const { return m_empCountersUsed; }

    bool empActive() const { return m_empRemainingSec > 0.0f; }
    float empRemainingSec() const { return m_empRemainingSec; }
    float empAttackCooldownSec() const { return m_empAttackCooldownSec; }
    float empPulseFlash() const { return m_empPulseFlash; }
    bool statusBannerVisible() const { return m_statusBannerTimer > 0.0f; }
    QString statusBannerText() const { return m_statusBannerText; }
    QString statusBannerColor() const { return m_statusBannerColor; }

    int racePosition() const { return m_racePosition; }
    float distRemainingM() const { return m_distRemainingM; }
    float progress01() const { return m_progress01; }
    bool wrongWay() const { return m_wrongWay; }
    QString turnArrow() const { return m_turnArrow; }
    QString turnInstruction() const { return m_turnInstruction; }
    QString turnStageText() const { return m_turnStageText; }
    QString currentStreetName() const { return m_currentStreetName; }
    QString nextStreetName() const { return m_nextStreetName; }
    float nextTurnDistM() const { return m_nextTurnDistM; }
    bool brakeWarningActive() const { return m_brakeWarningActive; }
    int suggestedCornerSpeedKmh() const { return m_suggestedCornerSpeedKmh; }
    bool hasFinished() const { return m_hasFinished; }
    float finishTimeSec() const { return m_finishTimeSec; }

    bool takedownBannerVisible() const { return m_takedownBannerTimer > 0.0f; }
    QString takedownBannerText() const { return m_takedownBannerText; }

    int cameraMode() const { return m_cameraMode; }
    void setCameraMode(int mode);
    Q_INVOKABLE void cycleCameraMode();

    float camPosX() const { return m_camPosX; }
    float camPosY() const { return m_camPosY; }
    float camPosZ() const { return m_camPosZ; }
    float camYaw() const { return m_camYaw; }
    float camPitch() const { return m_camPitch; }
    float camFov() const { return m_camFov; }

    // Direct physical state accessed by race subsystems
    int m_playerIndex = 0;
    QString m_playerName;
    QColor m_paintColor;

    float m_x = 0.0f, m_y = 0.0f, m_z = 0.0f;
    float m_prevX = 0.0f, m_prevY = 0.0f, m_prevZ = 0.0f;
    float m_vx = 0.0f, m_vy = 0.0f, m_vz = 0.0f;
    float m_yawDeg = 0.0f;
    float m_yawRate = 0.0f;
    float m_pitchDeg = 0.0f;
    float m_rollDeg = 0.0f;
    float m_slopePitchDeg = 0.0f;
    float m_slopeRollDeg = 0.0f;
    float m_steerDeg = 0.0f;
    float m_wheelRollDeg = 0.0f;
    bool m_onGround = true;
    int m_currentLayer = 0;
    QString m_surfaceType = QStringLiteral("Asphalt");
    float m_surfaceGrip = 1.0f;
    float m_surfaceMaxSpeedMult = 1.0f;
    float m_surfaceRollingN = 145.0f;
    float m_surfaceDragMult = 1.0f;
    float m_surfaceBumpAmp = 0.0f;

    float m_throttleSmooth = 0.0f;
    float m_brakeSmooth = 0.0f;
    float m_steerSmooth = 0.0f;
    float m_speedKmh = 0.0f;
    float m_signedSpeedMs = 0.0f;
    float m_rpm = 950.0f;
    int m_gear = 1;
    float m_shiftCooldown = 0.0f;
    bool m_isBraking = false;
    bool m_isDrifting = false;

    // Arcade Nitro (with 0.25s ramp up, 0.40s ramp down)
    float m_nitro = 100.0f;
    bool m_nitroActive = false;
    float m_nitroBlend = 0.0f;
    float m_driftScore = 0.0f;
    float m_activeDriftCombo = 0.0f;
    float m_driftComboCooldown = 0.0f;
    bool m_isDrafting = false;

    // Race-Only Coin Economy & EMP Disruption
    int m_coins = 0;
    int m_coinsCollected = 0;
    int m_coinsSpent = 0;
    int m_nitroPurchases = 0;
    int m_empAttacksUsed = 0;
    int m_empCountersUsed = 0;

    float m_empRemainingSec = 0.0f;
    float m_empBlend = 0.0f;
    bool m_empCounteredThisEffect = false;
    float m_empAttackCooldownSec = 0.0f;
    float m_empPulseFlash = 0.0f;

    float m_statusBannerTimer = 0.0f;
    QString m_statusBannerText;
    QString m_statusBannerColor = QStringLiteral("#FACC15");

    // Competitive interaction & takedowns
    int m_lastAttackerIndex = -1;
    float m_lastAttackedTimer = 0.0f;
    float m_lastAttackImpulse = 0.0f;
    float m_stunTimer = 0.0f;
    int m_takedowns = 0;
    float m_takedownBannerTimer = 0.0f;
    QString m_takedownBannerText;
    float m_impactFlash = 0.0f;
    float m_topSpeedKmh = 0.0f;

    float m_safeX = 0.0f, m_safeY = 0.0f, m_safeZ = 0.0f, m_safeYawDeg = 0.0f;

    // Race navigation & turn assist
    int m_racePosition = 1;
    float m_distRemainingM = 0.0f;
    float m_progress01 = 0.0f;
    bool m_wrongWay = false;
    QString m_turnArrow = QStringLiteral("↑");
    QString m_turnInstruction = QStringLiteral("Continue Straight");
    QString m_turnStageText;
    QString m_currentStreetName;
    QString m_nextStreetName;
    float m_nextTurnDistM = 0.0f;
    bool m_brakeWarningActive = false;
    int m_suggestedCornerSpeedKmh = 80;
    bool m_hasFinished = false;
    float m_finishTimeSec = 0.0f;

    // Camera state
    int m_cameraMode = CameraChase;
    float m_camPosX = 0.0f, m_camPosY = 3.0f, m_camPosZ = 8.0f;
    float m_camYaw = 0.0f, m_camPitch = -11.0f, m_camFov = 68.0f;
    float m_camShake = 0.0f;
    float m_camBumpY = 0.0f;
    bool m_camInitialized = false;

    float m_skidAccum = 0.0f;
    float m_smokeAccum = 0.0f;

signals:
    void poseChanged();
    void hudChanged();
    void economyChanged();
    void empChanged();
    void navChanged();
    void finishChanged();
    void cameraChanged();
};

} // namespace race
