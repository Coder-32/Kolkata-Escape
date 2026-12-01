#pragma once

#include <QMap>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVector>

class QMediaPlayer;
class QAudioOutput;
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
    void updateRaceCarsAudio(float dt, float p1Rpm, float p1SpeedKmh, float p1Throttle,
                             float p2Rpm, float p2SpeedKmh, float p2Throttle, bool isSkid);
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

    QUrl resolveAudioUrl(const QString &logicalName) const;
    QString mapLogicalSound(const QString &name) const;
    float effectiveMusicVol() const;
    float effectiveSfxVol() const;
    void updateSingleCarLayers(QMediaPlayer *idlePlayer, QAudioOutput *idleOut,
                               QMediaPlayer *racingPlayer, QAudioOutput *racingOut,
                               float rpm, float speedKmh, float throttle, float masterSfx);
    void updateEngineLayers(float rpm, float speedKmh, float throttle, bool isBraking, bool isSkid, bool horn);

    static AudioManager *s_instance;

    GameManager *m_gameMgr = nullptr;
    VehicleController *m_vehicle = nullptr;

    int m_masterVolume = 85;
    int m_musicVolume = 75;
    int m_sfxVolume = 85;
    bool m_muted = false;

    QString m_currentMusicName;
    QString m_currentAmbienceName;

    QMediaPlayer *m_musicPlayer = nullptr;
    QAudioOutput *m_musicOutput = nullptr;

    QMediaPlayer *m_ambiencePlayer = nullptr;
    QAudioOutput *m_ambienceOutput = nullptr;

    // Dynamic vehicle layers (MP3-capable QMediaPlayer)
    QMediaPlayer *m_car1IdlePlayer = nullptr;
    QAudioOutput *m_car1IdleOutput = nullptr;
    QMediaPlayer *m_car1RacingPlayer = nullptr;
    QAudioOutput *m_car1RacingOutput = nullptr;

    QMediaPlayer *m_car2IdlePlayer = nullptr;
    QAudioOutput *m_car2IdleOutput = nullptr;
    QMediaPlayer *m_car2RacingPlayer = nullptr;
    QAudioOutput *m_car2RacingOutput = nullptr;

    QMediaPlayer *m_skidPlayer = nullptr;
    QAudioOutput *m_skidOutput = nullptr;

    QMediaPlayer *m_hornPlayer = nullptr;
    QAudioOutput *m_hornOutput = nullptr;

    bool m_vehicleAudioStarted = false;
    int m_lastGear = 1;
    int m_lastBossPhase = -1;
    bool m_lastPhoneActive = false;
    float m_scrapeCooldown = 0.0f;

    // Shared polyphonic pool for one-shot SFX (supports both MP3 and WAV)
    QVector<SfxChannel> m_sfxPool;
    int m_sfxPoolCursor = 0;
};
