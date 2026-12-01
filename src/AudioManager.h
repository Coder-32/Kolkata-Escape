#pragma once

#include <QMap>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVector>

class QMediaPlayer;
class QAudioOutput;
class QSoundEffect;
class VehicleController;
class GameManager;
class CheckpointSystem;
class MissionSystem;
class RailwaySystem;
class InvasionDirector;
class StorySlidePlayer;
class CinematicPlayer;
class IncidentPlayer;
class DialogueSystem;
class RoadObstacleSystem;

class AudioManager : public QObject {
    Q_OBJECT

    Q_PROPERTY(int masterVolume READ masterVolume WRITE setMasterVolume NOTIFY volumeChanged)
    Q_PROPERTY(int musicVolume READ musicVolume WRITE setMusicVolume NOTIFY volumeChanged)
    Q_PROPERTY(int sfxVolume READ sfxVolume WRITE setSfxVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ isMuted WRITE setMuted NOTIFY volumeChanged)
    Q_PROPERTY(QString currentMusic READ currentMusic NOTIFY musicChanged)

public:
    static AudioManager *instance();
    explicit AudioManager(QObject *parent = nullptr);
    ~AudioManager() override;

    void initialize(GameManager *gameMgr, VehicleController *vehicle);
    void hookCheckpointSystem(CheckpointSystem *chk);
    void hookMissionSystem(MissionSystem *ms);
    void hookRailwaySystem(RailwaySystem *rs);
    void hookInvasionDirector(InvasionDirector *id);
    void hookStorySlidePlayer(StorySlidePlayer *sp);
    void hookCinematicPlayer(CinematicPlayer *cp);
    void hookIncidentPlayer(IncidentPlayer *ip);
    void hookDialogueSystem(DialogueSystem *ds);
    void hookRoadObstacleSystem(RoadObstacleSystem *ros);

    // Keeps Race Mode isolated on its pre-PR#2 QSoundEffect (.wav) pipeline.
    void setRaceActive(bool active);
    bool isRaceActive() const { return m_raceActive; }
    bool isStoryAudioActive() const;
    bool isStoryVehicleAudioActive() const { return m_vehicleAudioStarted; }
    bool isLegacyVehicleAudioActive() const { return m_legacyVehicleAudioStarted; }
    QString currentAmbience() const { return m_currentAmbienceName; }

    int masterVolume() const { return m_masterVolume; }
    void setMasterVolume(int vol);

    int musicVolume() const { return m_musicVolume; }
    void setMusicVolume(int vol);

    int sfxVolume() const { return m_sfxVolume; }
    void setSfxVolume(int vol);

    bool isMuted() const { return m_muted; }
    void setMuted(bool mute);

    QString currentMusic() const { return m_currentMusicName; }

    // Sound effect & cue playback (callable from QML and C++)
    Q_INVOKABLE void playSound(const QString &name, float intensity = 1.0f);
    Q_INVOKABLE void playMenuSound(const QString &name);
    Q_INVOKABLE void playCue(const QString &cueName, float volumeScale = 1.0f);

    // Music & Ambience
    Q_INVOKABLE void playMusic(const QString &trackName, bool loop = true);
    Q_INVOKABLE void stopMusic();
    Q_INVOKABLE void playAmbience(const QString &ambienceName, bool loop = true);
    Q_INVOKABLE void stopAmbience();

    // Vehicle engine, tire skid, and horn updates
    void updateVehicleAudio(float dt);
    void updateCustomEngineAudio(float dt, float rpm, float speedKmh, float throttle, bool isBraking, bool isSkid, bool horn);
    void updateAmbientSoundscape(float dt);
    void stopVehicleAudio();

signals:
    void volumeChanged();
    void musicChanged();

public slots:
    void onGameStateChanged();
    void onAudioEventRequested(const QString &eventName, float intensity);
    void onMenuSoundRequested(const QString &eventName);
    void onSoundCueRequested(const QString &cueName);

private:
    struct SfxChannel {
        QMediaPlayer *player = nullptr;
        QAudioOutput *output = nullptr;
        QUrl loadedUrl;
    };

    bool isExploreContext() const;
    bool isStoryGameplayContext() const;

    // Story Mode (PR #2 QMediaPlayer MP3 + WAV fallback)
    QUrl resolveAudioUrl(const QString &logicalName) const;
    QString mapLogicalSound(const QString &name) const;
    float effectiveMusicVol() const;
    float effectiveLegacyMusicVol() const;
    float effectiveSfxVol() const;
    void updateSingleCarLayers(QMediaPlayer *idlePlayer, QAudioOutput *idleOut,
                               QMediaPlayer *racingPlayer, QAudioOutput *racingOut,
                               float rpm, float speedKmh, float throttle, float masterSfx);
    void updateStoryEngineLayers(float rpm, float speedKmh, float throttle, bool isSkid, bool isHorn);
    void stopStoryAudio();
    void stopStoryVehicleAudio();

    // Legacy Race Mode (pre-PR#2 QSoundEffect WAV pipeline)
    QUrl resolveLegacyWavUrl(const QString &filename) const;
    QString resolveLegacyVariation(const QString &baseName) const;
    void preloadLegacySounds();
    QSoundEffect *getOrCreateLegacySound(const QString &name);
    void playLegacySound(const QString &name, float intensity);
    void playLegacyMusic(const QString &trackName, bool loop);
    void playLegacyAmbience(const QString &ambienceName, bool loop);
    void updateLegacyEngineLayers(float rpm, float speedKmh, float throttle, bool isSkid, bool isHorn);
    void stopLegacyVehicleAudio();
    void stopLegacyAudio();

    static AudioManager *s_instance;

    GameManager *m_gameMgr = nullptr;
    VehicleController *m_vehicle = nullptr;

    bool m_raceActive = false;

    int m_masterVolume = 85;
    int m_musicVolume = 75;
    int m_sfxVolume = 85;
    bool m_muted = false;

    QString m_currentMusicName;
    QString m_currentAmbienceName;

    // Story Mode QMediaPlayer layers
    QMediaPlayer *m_musicPlayer = nullptr;
    QAudioOutput *m_musicOutput = nullptr;

    QMediaPlayer *m_ambiencePlayer = nullptr;
    QAudioOutput *m_ambienceOutput = nullptr;

    QMediaPlayer *m_car1IdlePlayer = nullptr;
    QAudioOutput *m_car1IdleOutput = nullptr;
    QMediaPlayer *m_car1RacingPlayer = nullptr;
    QAudioOutput *m_car1RacingOutput = nullptr;

    QMediaPlayer *m_skidPlayer = nullptr;
    QAudioOutput *m_skidOutput = nullptr;

    QMediaPlayer *m_hornPlayer = nullptr;
    QAudioOutput *m_hornOutput = nullptr;

    bool m_vehicleAudioStarted = false;
    int m_lastGear = 1;
    int m_lastBossPhase = -1;
    bool m_lastPhoneActive = false;
    float m_scrapeCooldown = 0.0f;

    QVector<SfxChannel> m_sfxPool;
    int m_sfxPoolCursor = 0;

    // Legacy Race Mode QSoundEffect layers
    QSoundEffect *m_legacyMusicPlayer = nullptr;
    QSoundEffect *m_legacyAmbiencePlayer = nullptr;
    QSoundEffect *m_legacyEngineIdle = nullptr;
    QSoundEffect *m_legacyEngineLow = nullptr;
    QSoundEffect *m_legacyEngineMid = nullptr;
    QSoundEffect *m_legacyEngineHigh = nullptr;
    QSoundEffect *m_legacySkidPlayer = nullptr;
    QSoundEffect *m_legacyHornPlayer = nullptr;
    bool m_legacyVehicleAudioStarted = false;
    float m_legacyAmbientTimer = 0.0f;
    float m_legacyNextAmbientInterval = 14.0f;
    QMap<QString, QVector<QSoundEffect*>> m_legacySoundPools;
    QMap<QString, int> m_legacySoundPoolIndices;
};
