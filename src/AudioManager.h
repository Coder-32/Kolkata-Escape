#pragma once

#include <QMap>
#include <QObject>
#include <QString>
#include <QUrl>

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

class AudioManager : public QObject {
    Q_OBJECT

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
    QUrl resolveAudioUrl(const QString &filename) const;
    void preloadSounds();
    QSoundEffect *getOrCreateSound(const QString &name);
    void updateEngineLayers(float rpm, float speedKmh, float throttle, bool isBraking, bool isHandbrake, bool horn);

    static AudioManager *s_instance;

    GameManager *m_gameMgr = nullptr;
    VehicleController *m_vehicle = nullptr;

    int m_musicVolume = 75;
    int m_sfxVolume = 85;
    bool m_muted = false;

    QString m_currentMusicName;
    QString m_currentAmbienceName;

    QSoundEffect *m_musicPlayer = nullptr;
    QSoundEffect *m_ambiencePlayer = nullptr;

    // Dynamic vehicle layers
    QSoundEffect *m_engineIdle = nullptr;
    QSoundEffect *m_engineLow = nullptr;
    QSoundEffect *m_engineMid = nullptr;
    QSoundEffect *m_engineHigh = nullptr;
    QSoundEffect *m_skidPlayer = nullptr;
    QSoundEffect *m_hornPlayer = nullptr;

    bool m_vehicleAudioStarted = false;
    int m_lastGear = 1;
    float m_scrapeCooldown = 0.0f;

    QMap<QString, QSoundEffect*> m_soundCache;
};
