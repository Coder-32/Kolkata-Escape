#pragma once

#include "StreetFurniture.h"
#include "TileBuilder.h"
#include <QColor>
#include <QObject>
#include <QQuick3DGeometry>
#include <QQuick3DInstancing>
#include <QString>
#include <QStringList>
#include <QVector3D>
#include <vector>

class CinematicPlayer : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool active READ active NOTIFY stateChanged)
    Q_PROPERTY(int currentShotIndex READ currentShotIndex NOTIFY shotChanged)
    Q_PROPERTY(int totalShots READ totalShots NOTIFY shotChanged)
    Q_PROPERTY(QString currentShotName READ currentShotName NOTIFY shotChanged)
    Q_PROPERTY(float elapsedTime READ elapsedTime NOTIFY frameUpdated)
    Q_PROPERTY(float totalDuration READ totalDuration NOTIFY shotChanged)

    // Pre-loading state
    Q_PROPERTY(bool loadingDone READ loadingDone NOTIFY loadingChanged)
    Q_PROPERTY(float loadingProgress READ loadingProgress NOTIFY loadingChanged)

    // Camera & Grading properties
    Q_PROPERTY(float camX READ camX NOTIFY frameUpdated)
    Q_PROPERTY(float camY READ camY NOTIFY frameUpdated)
    Q_PROPERTY(float camZ READ camZ NOTIFY frameUpdated)
    Q_PROPERTY(float camYaw READ camYaw NOTIFY frameUpdated)
    Q_PROPERTY(float camPitch READ camPitch NOTIFY frameUpdated)
    Q_PROPERTY(float camFov READ camFov NOTIFY frameUpdated)

    Q_PROPERTY(QColor skyTopColor READ skyTopColor NOTIFY frameUpdated)
    Q_PROPERTY(QColor skyHorizonColor READ skyHorizonColor NOTIFY frameUpdated)
    Q_PROPERTY(QColor fogColor READ fogColor NOTIFY frameUpdated)
    Q_PROPERTY(float fogDensity READ fogDensity NOTIFY frameUpdated)
    Q_PROPERTY(QColor sunColor READ sunColor NOTIFY frameUpdated)
    Q_PROPERTY(float sunElevation READ sunElevation NOTIFY frameUpdated)

    // Overlay & Title Slam properties
    Q_PROPERTY(float fadeAlpha READ fadeAlpha NOTIFY frameUpdated)
    Q_PROPERTY(float letterboxAmount READ letterboxAmount NOTIFY frameUpdated)
    Q_PROPERTY(QString displayText READ displayText NOTIFY frameUpdated)
    Q_PROPERTY(QString displaySubtext READ displaySubtext NOTIFY frameUpdated)
    Q_PROPERTY(float textOpacity READ textOpacity NOTIFY frameUpdated)
    Q_PROPERTY(bool isTitleSlamShot READ isTitleSlamShot NOTIFY shotChanged)
    Q_PROPERTY(float titleSlamScale READ titleSlamScale NOTIFY frameUpdated)
    Q_PROPERTY(float titleSlamGlow READ titleSlamGlow NOTIFY frameUpdated)
    Q_PROPERTY(float horizonFlash READ horizonFlash NOTIFY frameUpdated)
    Q_PROPERTY(bool showSkipHint READ showSkipHint NOTIFY frameUpdated)
    Q_PROPERTY(float skipHoldProgress READ skipHoldProgress NOTIFY frameUpdated)

    // Pooled 3D Menu/Cinematic FX Instancing (light shafts, birds, dust, fireball pods, shockwave, road crack, tea ripple)
    Q_PROPERTY(QQuick3DGeometry *fxCubeGeo READ fxCubeGeo CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *fxInstancing READ fxInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *shaftInstancing READ shaftInstancing CONSTANT)

public:
    struct Shot {
        QString id;
        QString name;
        float duration = 6.0f;
        QVector3D pos;
        QVector3D lookAt;
        QVector3D endPos;
        QVector3D endLookAt;
        float fov = 60.0f;
        float endFov = 60.0f;
        QString easing = QStringLiteral("linear");
        float fadeIn = 0.5f;
        float fadeOut = 0.0f;
        QColor skyTopColor{QStringLiteral("#46709F")};
        QColor skyHorizonColor{QStringLiteral("#F2C98A")};
        QColor fogColor{QStringLiteral("#ECC68D")};
        float fogDensity = 0.65f;
        QColor sunColor{QStringLiteral("#FFD280")};
        float sunElevation = 18.0f;
        QString text;
        QString subtext;
        QString soundCue;
        QString secondaryCue;
        QStringList effects;
    };

    explicit CinematicPlayer(QObject *parent = nullptr);

    void initialize();
    Q_INVOKABLE bool loadJson(const QString &filePath);
    Q_INVOKABLE void beginPreload();
    Q_INVOKABLE bool stepPreload(TileManager *tileManager, StreetFurniture *furniture);
    Q_INVOKABLE void startPlayback();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void tick(float dt, float currentFps, bool reduceMotion);
    Q_INVOKABLE void tickMainMenuAmbient(float dt, float menuTime);
    Q_INVOKABLE void updateSkipHold(bool holdingSkip, float dt);
    Q_INVOKABLE void printShotSchedule() const;
    Q_INVOKABLE void recordFrameProfile(float tileMs, float furnitureMs, float trafficMs,
                                          float fxMs, float frameTotalMs, int totalTris, bool shadowsOn);
    Q_INVOKABLE void printProfilingReport() const;

    bool active() const { return m_active; }
    int currentShotIndex() const { return m_shotIndex; }
    int totalShots() const { return static_cast<int>(m_shots.size()); }
    QString currentShotName() const;
    float elapsedTime() const { return m_totalElapsed; }
    float totalDuration() const { return m_totalDuration; }
    bool loadingDone() const { return m_loadingDone; }
    float loadingProgress() const { return m_loadingProgress; }

    float camX() const { return m_camX; }
    float camY() const { return m_camY; }
    float camZ() const { return m_camZ; }
    float camYaw() const { return m_camYaw; }
    float camPitch() const { return m_camPitch; }
    float camFov() const { return m_camFov; }

    QColor skyTopColor() const { return m_skyTopColor; }
    QColor skyHorizonColor() const { return m_skyHorizonColor; }
    QColor fogColor() const { return m_fogColor; }
    float fogDensity() const { return m_fogDensity; }
    QColor sunColor() const { return m_sunColor; }
    float sunElevation() const { return m_sunElevation; }

    float fadeAlpha() const { return m_fadeAlpha; }
    float letterboxAmount() const { return m_letterboxAmount; }
    QString displayText() const { return m_displayText; }
    QString displaySubtext() const { return m_displaySubtext; }
    float textOpacity() const { return m_textOpacity; }
    bool isTitleSlamShot() const;
    float titleSlamScale() const { return m_titleSlamScale; }
    float titleSlamGlow() const { return m_titleSlamGlow; }
    float horizonFlash() const { return m_horizonFlash; }
    bool showSkipHint() const { return m_active && m_totalElapsed >= 2.0f; }
    float skipHoldProgress() const { return m_skipHoldProgress; }

    QQuick3DGeometry *fxCubeGeo() const { return m_fxCubeGeo; }
    QQuick3DInstancing *fxInstancing() const { return m_fxInst; }
    QQuick3DInstancing *shaftInstancing() const { return m_shaftInst; }

    const std::vector<Shot> &shots() const { return m_shots; }

signals:
    void stateChanged();
    void shotChanged();
    void loadingChanged();
    void frameUpdated();
    void soundCueRequested(const QString &cueName);
    void cinematicFinished();

private:
    void applyShotState(int idx, float shotT, float dt, bool reduceMotion);
    void updateCinematicFX(const Shot &shot, float shotT);
    float easeValue(const QString &mode, float t) const;
    QColor lerpColor(const QColor &a, const QColor &b, float t) const;

    std::vector<Shot> m_shots;
    bool m_active = false;
    int m_shotIndex = 0;
    float m_shotElapsed = 0.0f;
    float m_totalElapsed = 0.0f;
    float m_totalDuration = 0.0f;
    bool m_secondaryCueFired = false;

    // Preload state
    int m_preloadIdx = 0;
    bool m_loadingDone = false;
    float m_loadingProgress = 0.0f;

    // Interpolated camera & grade
    float m_camX = -130.0f, m_camY = 30.0f, m_camZ = -155.0f;
    float m_camYaw = -162.0f, m_camPitch = -12.0f, m_camFov = 62.0f;
    QColor m_skyTopColor{QStringLiteral("#547fae")};
    QColor m_skyHorizonColor{QStringLiteral("#e6d4bc")};
    QColor m_fogColor{QStringLiteral("#e6d4bc")};
    float m_fogDensity = 0.70f;
    QColor m_sunColor{QStringLiteral("#ffe2aa")};
    float m_sunElevation = 22.0f;

    float m_fadeAlpha = 0.0f;
    float m_letterboxAmount = 0.0f;
    QString m_displayText;
    QString m_displaySubtext;
    float m_textOpacity = 0.0f;
    float m_titleSlamScale = 1.0f;
    float m_titleSlamGlow = 0.0f;
    float m_horizonFlash = 0.0f;
    float m_skipHoldProgress = 0.0f;

    // Per-shot FPS & frame-time breakdown profiling
    struct ShotProfile {
        QString name;
        float avgFps = 0.0f;
        float minFps = 999.0f;
        float avgFrameMs = 0.0f;
        float avgTileMs = 0.0f;
        float avgFurnitureMs = 0.0f;
        float avgTrafficMs = 0.0f;
        float avgFxMs = 0.0f;
        float avgTris = 0.0f;
        bool shadowsOn = true;
        int samples = 0;
    };
    std::vector<ShotProfile> m_shotProfiles;
    float m_shotFpsSum = 0.0f;
    float m_shotMinFps = 999.0f;
    float m_shotFrameMsSum = 0.0f;
    float m_shotTileMsSum = 0.0f;
    float m_shotFurnitureMsSum = 0.0f;
    float m_shotTrafficMsSum = 0.0f;
    float m_shotFxMsSum = 0.0f;
    double m_shotTrisSum = 0.0;
    int m_shotFpsSamples = 0;
    bool m_shotShadowsOn = true;

    // Pooled 3D FX
    TileGeometry *m_fxCubeGeo = nullptr;
    PropInstancing *m_fxInst = nullptr;
    PropInstancing *m_shaftInst = nullptr;
    std::vector<PropInstanceSpec> m_fxBatch;
    std::vector<PropInstanceSpec> m_shaftBatch;
};
