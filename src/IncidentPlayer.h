#pragma once

#include "StreetFurniture.h"
#include "TileBuilder.h"
#include <QColor>
#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QPointer>
#include <QQuick3DGeometry>
#include <QQuick3DInstancing>
#include <QQuickImageProvider>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QQuickWindow>
#include <QSharedPointer>
#include <QString>
#include <QVector3D>
#include <array>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

class IncidentPlayer;

class IncidentImageProvider : public QQuickImageProvider {
public:
    explicit IncidentImageProvider(IncidentPlayer *player);
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    IncidentPlayer *m_player = nullptr;
};

class IncidentPlayer : public QObject {
    Q_OBJECT

    Q_PROPERTY(int mode READ mode NOTIFY modeChanged) // 0=Idle, 1=Prewarming, 2=Baking, 3=PlayingBaked, 4=PlayingLive
    Q_PROPERTY(bool active READ active NOTIFY modeChanged)
    Q_PROPERTY(bool cacheValid READ cacheValid NOTIFY cacheChanged)
    Q_PROPERTY(float bakeProgress READ bakeProgress NOTIFY bakeProgressChanged)
    Q_PROPERTY(int bakeFrameIndex READ bakeFrameIndex NOTIFY bakeProgressChanged)
    Q_PROPERTY(int totalFrames READ totalFrames CONSTANT)
    Q_PROPERTY(float cacheSizeMb READ cacheSizeMb NOTIFY cacheChanged)
    Q_PROPERTY(float lastBakeSec READ lastBakeSec NOTIFY cacheChanged)
    Q_PROPERTY(QString loadingStatus READ loadingStatus NOTIFY bakeProgressChanged)

    // Playback state
    Q_PROPERTY(int currentFrameIndex READ currentFrameIndex NOTIFY frameUpdated)
    Q_PROPERTY(QString currentFrameUrl READ currentFrameUrl NOTIFY frameUpdated)
    Q_PROPERTY(float currentTime READ currentTime NOTIFY frameUpdated)
    Q_PROPERTY(float duration READ duration CONSTANT)

    // Deterministic Timeline Camera & Grading (for Baking & Live Adaptive Fallback)
    Q_PROPERTY(float camX READ camX NOTIFY timelineUpdated)
    Q_PROPERTY(float camY READ camY NOTIFY timelineUpdated)
    Q_PROPERTY(float camZ READ camZ NOTIFY timelineUpdated)
    Q_PROPERTY(float camYaw READ camYaw NOTIFY timelineUpdated)
    Q_PROPERTY(float camPitch READ camPitch NOTIFY timelineUpdated)
    Q_PROPERTY(float camFov READ camFov NOTIFY timelineUpdated)

    Q_PROPERTY(QColor skyTopColor READ skyTopColor NOTIFY timelineUpdated)
    Q_PROPERTY(QColor skyHorizonColor READ skyHorizonColor NOTIFY timelineUpdated)
    Q_PROPERTY(QColor fogColor READ fogColor NOTIFY timelineUpdated)
    Q_PROPERTY(float fogDensity READ fogDensity NOTIFY timelineUpdated)
    Q_PROPERTY(QColor sunColor READ sunColor NOTIFY timelineUpdated)
    Q_PROPERTY(float sunElevation READ sunElevation NOTIFY timelineUpdated)
    Q_PROPERTY(float sunBrightness READ sunBrightness NOTIFY timelineUpdated)

    // Overlays, Title Slam & Skip
    Q_PROPERTY(float horizonFlash READ horizonFlash NOTIFY timelineUpdated)
    Q_PROPERTY(float vignetteStrength READ vignetteStrength NOTIFY timelineUpdated)
    Q_PROPERTY(float fadeBlackAlpha READ fadeBlackAlpha NOTIFY timelineUpdated)
    Q_PROPERTY(bool titleVisible READ titleVisible NOTIFY timelineUpdated)
    Q_PROPERTY(float titleScale READ titleScale NOTIFY timelineUpdated)
    Q_PROPERTY(float titleGlow READ titleGlow NOTIFY timelineUpdated)
    Q_PROPERTY(float gatePillarLeanDeg READ gatePillarLeanDeg NOTIFY timelineUpdated)
    Q_PROPERTY(float stallShakeX READ stallShakeX NOTIFY timelineUpdated)
    Q_PROPERTY(bool showSkipHint READ showSkipHint NOTIFY frameUpdated)
    Q_PROPERTY(float skipHoldProgress READ skipHoldProgress NOTIFY frameUpdated)

    // Procedural VFX texture URLs (soft particles, portal vortex, mothership shadow)
    Q_PROPERTY(QString portalVortexUrl READ portalVortexUrl CONSTANT)
    Q_PROPERTY(QString softParticleUrl READ softParticleUrl CONSTANT)
    Q_PROPERTY(QString shadowDecalUrl READ shadowDecalUrl CONSTANT)

    // Pooled instancing & procedural geometries for 3D timeline (Baking & Live Fallback)
    Q_PROPERTY(QQuick3DGeometry *fxCubeGeo READ fxCubeGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *fxQuadGeo READ fxQuadGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *fxShardGeo READ fxShardGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *mothershipGeo READ mothershipGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *shipGeo READ shipGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *spireGeo READ spireGeo CONSTANT)
    Q_PROPERTY(QQuick3DGeometry *warlordGeo READ warlordGeo CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *fxInstancing READ fxInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *glowInstancing READ glowInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *portalInstancing READ portalInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *softParticleInstancing READ softParticleInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *shadowInstancing READ shadowInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *mothershipInstancing READ mothershipInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *armadaInstancing READ armadaInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *spireInstancing READ spireInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *warlordInstancing READ warlordInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *vehicleInstancing READ vehicleInstancing CONSTANT)
    Q_PROPERTY(QQuick3DInstancing *pedInstancing READ pedInstancing CONSTANT)

public:
    enum PlayMode {
        ModeIdle = 0,
        ModePrewarming = 1,
        ModeBaking = 2,
        ModePlayingBaked = 3,
        ModePlayingLive = 4
    };
    Q_ENUM(PlayMode)

    explicit IncidentPlayer(QObject *parent = nullptr);
    ~IncidentPlayer() override;

    void initialize();
    void setTargetWindow(QQuickWindow *win) { m_targetWindow = win; }
    void setView3DItem(QQuickItem *item) { m_view3dItem = item; }
    Q_INVOKABLE bool loadTimeline(const QString &path);
    Q_INVOKABLE bool validateCache();
    Q_INVOKABLE void startSequence(bool forceRebake = false, bool reduceMotion = false);
    Q_INVOKABLE void startLiveFallback(bool reduceMotion = false);
    Q_INVOKABLE bool stepPrewarm(TileManager *tileManager, StreetFurniture *furniture);
    Q_INVOKABLE void evaluateAtTime(float t, bool reduceMotion = false);
    Q_INVOKABLE void captureBakeFrame(int frameIdx);
    Q_INVOKABLE void captureWindowFrame(int frameIdx);
    Q_INVOKABLE void submitBakedFrame(int frameIdx, const QImage &grabbed);
    Q_INVOKABLE void abortBakeToLive();
    Q_INVOKABLE void tickPlayback(float dt, float uiFps, bool reduceMotion);
    Q_INVOKABLE void updateSkipHold(bool holdingSkip, float dt);
    Q_INVOKABLE void stop();

    // Thread-safe frame retrieval for IncidentImageProvider
    QImage fetchRingFrame(int frameIdx);

    int mode() const { return static_cast<int>(m_mode); }
    bool active() const { return m_mode != ModeIdle; }
    bool cacheValid() const { return m_cacheValid; }
    float bakeProgress() const { return m_bakeProgress; }
    int bakeFrameIndex() const { return m_bakeFrameIdx; }
    int totalFrames() const { return m_totalFrames; }
    float cacheSizeMb() const { return m_cacheSizeMb; }
    float lastBakeSec() const { return m_lastBakeSec; }
    QString loadingStatus() const { return m_loadingStatus; }

    int currentFrameIndex() const { return m_curFrameIdx; }
    QString currentFrameUrl() const;
    float currentTime() const { return m_curTime; }
    float duration() const { return m_duration; }

    float camX() const { return m_camX; }
    float camY() const { return m_camY; }
    float camZ() const { return m_camZ; }
    float camYaw() const { return m_camYaw; }
    float camPitch() const { return m_camPitch; }
    float camFov() const { return m_camFov; }

    QColor skyTopColor() const { return m_skyTop; }
    QColor skyHorizonColor() const { return m_skyHor; }
    QColor fogColor() const { return m_fogCol; }
    float fogDensity() const { return m_fogDens; }
    QColor sunColor() const { return m_sunCol; }
    float sunElevation() const { return m_sunElev; }
    float sunBrightness() const { return m_sunBrightness; }

    float horizonFlash() const { return m_horizonFlash; }
    float vignetteStrength() const { return m_vignetteStrength; }
    float fadeBlackAlpha() const { return m_fadeBlackAlpha; }
    bool titleVisible() const { return m_titleVisible; }
    float titleScale() const { return m_titleScale; }
    float titleGlow() const { return m_titleGlow; }
    float gatePillarLeanDeg() const { return m_gatePillarLeanDeg; }
    float stallShakeX() const { return m_stallShakeX; }
    bool showSkipHint() const { return (m_mode == ModePlayingBaked || m_mode == ModePlayingLive) && m_curTime >= 2.0f; }
    float skipHoldProgress() const { return m_skipHoldProgress; }

    QString portalVortexUrl() const { return m_portalVortexUrl; }
    QString softParticleUrl() const { return m_softParticleUrl; }
    QString shadowDecalUrl() const { return m_shadowDecalUrl; }

    QQuick3DGeometry *fxCubeGeo() const { return m_fxCubeGeo; }
    QQuick3DGeometry *fxQuadGeo() const { return m_fxQuadGeo; }
    QQuick3DGeometry *fxShardGeo() const { return m_fxShardGeo; }
    QQuick3DGeometry *mothershipGeo() const { return m_mothershipGeo; }
    QQuick3DGeometry *shipGeo() const { return m_shipGeo; }
    QQuick3DGeometry *spireGeo() const { return m_spireGeo; }
    QQuick3DGeometry *warlordGeo() const { return m_warlordGeo; }
    QQuick3DInstancing *fxInstancing() const { return m_fxInst; }
    QQuick3DInstancing *glowInstancing() const { return m_glowInst; }
    QQuick3DInstancing *portalInstancing() const { return m_portalInst; }
    QQuick3DInstancing *softParticleInstancing() const { return m_softParticleInst; }
    QQuick3DInstancing *shadowInstancing() const { return m_shadowInst; }
    QQuick3DInstancing *mothershipInstancing() const { return m_mothershipInst; }
    QQuick3DInstancing *armadaInstancing() const { return m_armadaInst; }
    QQuick3DInstancing *spireInstancing() const { return m_spireInst; }
    QQuick3DInstancing *warlordInstancing() const { return m_warlordInst; }
    QQuick3DInstancing *vehicleInstancing() const { return m_vehInst; }
    QQuick3DInstancing *pedInstancing() const { return m_pedInst; }

signals:
    void modeChanged();
    void cacheChanged();
    void bakeProgressChanged();
    void frameUpdated();
    void timelineUpdated();
    void soundCueRequested(const QString &cueName);
    void readyToGrabBakeFrame(int frameIdx);
    void incidentFinished();

private:
    struct CamKey { float t; QVector3D pos; QVector3D lookAt; float fov; };
    struct GradeKey { float t; QColor skyTop, skyHor, fog, sun; float fogDens, sunElev; };
    struct CueEvent { float t; QString cue; bool fired = false; };

    struct RingSlot {
        int frameIdx = -1;
        QImage image;
    };

    void ensureVfxTextures();
    QString computeCacheHash() const;
    QString frameFilePath(int idx) const;
    void startLoaderThread();
    void stopLoaderThread();
    void loaderLoop();
    void startSaveThread();
    void flushAndStopSaveThread();
    void saveLoop();
    void fireCuesUpTo(float t);
    void finishBakeSuccess();
    static QColor lerpCol(const QColor &a, const QColor &b, float u);

    std::vector<CamKey> m_camKeys;
    std::vector<GradeKey> m_gradeKeys;
    std::vector<CueEvent> m_cues;
    float m_duration = 26.0f;
    int m_fps = 30;
    int m_totalFrames = 780;
    int m_maxVehicles = 25;
    int m_maxPeople = 40;
    QString m_timelinePath;
    QString m_expectedHash;

    PlayMode m_mode = ModeIdle;
    bool m_cacheValid = false;
    float m_cacheSizeMb = 0.0f;
    float m_lastBakeSec = 0.0f;
    qint64 m_bakeBytesAccum = 0;

    // Prewarm & Bake state
    QPointer<QQuickWindow> m_targetWindow;
    QPointer<QQuickItem> m_view3dItem;
    QSharedPointer<QQuickItemGrabResult> m_activeGrab;
    bool m_cacheWarmupOnly = false;
    QElapsedTimer m_cacheWarmupTimer;
    QString m_loadingStatus{QStringLiteral("Preparing cinematic cache...")};
    int m_prewarmStep = 0;
    int m_bakeFrameIdx = 0;
    float m_bakeProgress = 0.0f;
    QElapsedTimer m_bakeTimer;

    // Playback state
    QElapsedTimer m_wallClock;
    float m_curTime = 0.0f;
    int m_curFrameIdx = 0;
    int m_lastDrawnFrame = -1;
    int m_droppedFrames = 0;
    double m_uiFpsSum = 0.0;
    int m_uiFpsSamples = 0;
    bool m_reduceMotion = false;
    float m_skipHoldProgress = 0.0f;
    bool m_adaptiveLowDetail = false;

    // Deterministic visual outputs
    float m_camX = -131.5f, m_camY = 1.7f, m_camZ = -184.5f;
    float m_camYaw = 0.0f, m_camPitch = 0.0f, m_camFov = 56.0f;
    QColor m_skyTop{QStringLiteral("#46709F")};
    QColor m_skyHor{QStringLiteral("#F2C98A")};
    QColor m_fogCol{QStringLiteral("#ECC68D")};
    float m_fogDens = 0.58f;
    QColor m_sunCol{QStringLiteral("#FFD280")};
    float m_sunElev = 16.0f;
    float m_sunBrightness = 1.80f;

    float m_horizonFlash = 0.0f;
    float m_vignetteStrength = 0.25f;
    float m_fadeBlackAlpha = 0.0f;
    bool m_titleVisible = false;
    float m_titleScale = 1.0f;
    float m_titleGlow = 0.0f;
    float m_gatePillarLeanDeg = 0.0f;
    float m_stallShakeX = 0.0f;

    QString m_portalVortexUrl;
    QString m_softParticleUrl;
    QString m_shadowDecalUrl;

    // Pooled 3D instancing
    TileGeometry *m_fxCubeGeo = nullptr;
    TileGeometry *m_fxQuadGeo = nullptr;
    TileGeometry *m_fxShardGeo = nullptr;
    TileGeometry *m_mothershipGeo = nullptr;
    TileGeometry *m_shipGeo = nullptr;
    TileGeometry *m_spireGeo = nullptr;
    TileGeometry *m_warlordGeo = nullptr;
    PropInstancing *m_fxInst = nullptr;
    PropInstancing *m_glowInst = nullptr;
    PropInstancing *m_portalInst = nullptr;
    PropInstancing *m_softParticleInst = nullptr;
    PropInstancing *m_shadowInst = nullptr;
    PropInstancing *m_mothershipInst = nullptr;
    PropInstancing *m_armadaInst = nullptr;
    PropInstancing *m_spireInst = nullptr;
    PropInstancing *m_warlordInst = nullptr;
    PropInstancing *m_vehInst = nullptr;
    PropInstancing *m_pedInst = nullptr;
    std::vector<PropInstanceSpec> m_fxBatch;
    std::vector<PropInstanceSpec> m_glowBatch;
    std::vector<PropInstanceSpec> m_portalBatch;
    std::vector<PropInstanceSpec> m_softParticleBatch;
    std::vector<PropInstanceSpec> m_shadowBatch;
    std::vector<PropInstanceSpec> m_mothershipBatch;
    std::vector<PropInstanceSpec> m_armadaBatch;
    std::vector<PropInstanceSpec> m_spireBatch;
    std::vector<PropInstanceSpec> m_warlordBatch;
    std::vector<PropInstanceSpec> m_vehBatch;
    std::vector<PropInstanceSpec> m_pedBatch;

    // 60-frame async loader ring buffer
    static constexpr int kRingSize = 60;
    std::array<RingSlot, kRingSize> m_ring;
    std::mutex m_ringMutex;
    std::condition_variable m_ringCv;
    std::atomic<int> m_requestedCenterFrame{0};
    std::atomic<bool> m_loaderRunning{false};
    std::thread m_loaderThread;

    // Async JPEG bake writer thread (overlaps disk/JPEG encoding with GPU grab)
    struct PendingSave {
        int frameIdx = 0;
        int quality = 88;
        QImage image;
    };
    std::mutex m_saveMutex;
    std::condition_variable m_saveCv;
    std::deque<PendingSave> m_saveQueue;
    std::atomic<bool> m_saveRunning{false};
    std::thread m_saveThread;
};
