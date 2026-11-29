#include "AudioManager.h"
#include "GameManager.h"
#include "VehicleController.h"
#include "CheckpointSystem.h"
#include "MissionSystem.h"
#include "RailwaySystem.h"
#include "InvasionDirector.h"
#include "StorySlidePlayer.h"
#include "CinematicPlayer.h"
#include "IncidentPlayer.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QMediaDevices>
#include <QAudioDevice>
#include <QSoundEffect>
#include <algorithm>
#include <cmath>

AudioManager *AudioManager::s_instance = nullptr;

AudioManager *AudioManager::instance() {
    return s_instance;
}

AudioManager::AudioManager(QObject *parent)
    : QObject(parent) {
    s_instance = this;

    const QAudioDevice dev = QMediaDevices::defaultAudioOutput();
    qInfo() << "[AudioManager] Audio output device:" << dev.description()
            << "isNull:" << dev.isNull()
            << "preferredRate:" << dev.preferredFormat().sampleRate()
            << "preferredChannels:" << dev.preferredFormat().channelCount()
            << "sampleFormat:" << dev.preferredFormat().sampleFormat();

    m_musicPlayer = new QSoundEffect(this);
    m_musicPlayer->setLoopCount(QSoundEffect::Infinite);

    m_ambiencePlayer = new QSoundEffect(this);
    m_ambiencePlayer->setLoopCount(QSoundEffect::Infinite);

    // Initialize engine loops
    m_engineIdle = new QSoundEffect(this);
    m_engineIdle->setLoopCount(QSoundEffect::Infinite);
    m_engineIdle->setSource(resolveAudioUrl(QStringLiteral("engine_idle")));

    m_engineLow = new QSoundEffect(this);
    m_engineLow->setLoopCount(QSoundEffect::Infinite);
    m_engineLow->setSource(resolveAudioUrl(QStringLiteral("engine_low")));

    m_engineMid = new QSoundEffect(this);
    m_engineMid->setLoopCount(QSoundEffect::Infinite);
    m_engineMid->setSource(resolveAudioUrl(QStringLiteral("engine_mid")));

    m_engineHigh = new QSoundEffect(this);
    m_engineHigh->setLoopCount(QSoundEffect::Infinite);
    m_engineHigh->setSource(resolveAudioUrl(QStringLiteral("engine_high")));

    m_skidPlayer = new QSoundEffect(this);
    m_skidPlayer->setLoopCount(QSoundEffect::Infinite);
    m_skidPlayer->setSource(resolveAudioUrl(QStringLiteral("tire_skid")));

    m_hornPlayer = new QSoundEffect(this);
    m_hornPlayer->setLoopCount(QSoundEffect::Infinite);
    m_hornPlayer->setSource(resolveAudioUrl(QStringLiteral("car_horn")));

    preloadSounds();
}

AudioManager::~AudioManager() {
    stopMusic();
    stopAmbience();
    stopVehicleAudio();
    if (s_instance == this) s_instance = nullptr;
}

QUrl AudioManager::resolveAudioUrl(const QString &filename) const {
    QString name = filename;
    if (!name.endsWith(QLatin1String(".wav"), Qt::CaseInsensitive)) {
        name += QLatin1String(".wav");
    }

    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidatePaths = {
        QStringLiteral("assets/audio/") + name,
        appDir + QStringLiteral("/assets/audio/") + name,
        appDir + QStringLiteral("/../assets/audio/") + name,
        appDir + QStringLiteral("/../../assets/audio/") + name,
#ifdef KOLKATA_ASSETS_DIR
        QStringLiteral(KOLKATA_ASSETS_DIR "/audio/") + name,
#endif
#ifdef KOLKATA_DATA_DIR
        QStringLiteral(KOLKATA_DATA_DIR "/../assets/audio/") + name,
#endif
    };

    for (const QString &cand : candidatePaths) {
        if (QFileInfo::exists(cand)) {
            return QUrl::fromLocalFile(QFileInfo(cand).absoluteFilePath());
        }
    }

    // Try Qt resource path fallback
    const QString qrcPath = QStringLiteral("qrc:/assets/audio/") + name;
    return QUrl(qrcPath);
}

void AudioManager::preloadSounds() {
    const QStringList commonSounds = {
        QStringLiteral("menu_move"),
        QStringLiteral("menu_select"),
        QStringLiteral("menu_back"),
        QStringLiteral("menu_slider"),
        QStringLiteral("game_pause"),
        QStringLiteral("game_resume"),
        QStringLiteral("game_over"),
        QStringLiteral("checkpoint"),
        QStringLiteral("lap_complete"),
        QStringLiteral("sfx_step_complete"),
        QStringLiteral("sfx_pickup_arrived"),
        QStringLiteral("race_finish"),
        QStringLiteral("crash_building"),
        QStringLiteral("crash_tree"),
        QStringLiteral("crash_lamppost"),
        QStringLiteral("crash_traffic"),
        QStringLiteral("crash_scrape"),
        QStringLiteral("crash_landing"),
        QStringLiteral("crash_prop"),
        QStringLiteral("glass_shatter"),
        QStringLiteral("gear_shift"),
        QStringLiteral("engine_stall"),
        QStringLiteral("sfx_crossing_bell"),
        QStringLiteral("sfx_train_horn"),
        QStringLiteral("sfx_distant_explosion"),
        QStringLiteral("sfx_siren"),
        QStringLiteral("nitro_burst"),
        QStringLiteral("coin_pickup"),
        QStringLiteral("emp_pulse"),
        QStringLiteral("emp_counter")
    };

    for (const QString &snd : commonSounds) {
        getOrCreateSound(snd);
    }
}

QSoundEffect *AudioManager::getOrCreateSound(const QString &name) {
    if (m_soundCache.contains(name)) {
        return m_soundCache.value(name);
    }

    QUrl url = resolveAudioUrl(name);
    QSoundEffect *effect = new QSoundEffect(this);
    effect->setSource(url);
    m_soundCache.insert(name, effect);
    return effect;
}

void AudioManager::initialize(GameManager *gameMgr, VehicleController *vehicle) {
    m_gameMgr = gameMgr;
    m_vehicle = vehicle;

    if (m_gameMgr) {
        m_musicVolume = m_gameMgr->musicVolume();
        m_sfxVolume = m_gameMgr->sfxVolume();

        connect(m_gameMgr, &GameManager::settingsChanged, this, [this]() {
            setMusicVolume(m_gameMgr->musicVolume());
            setSfxVolume(m_gameMgr->sfxVolume());
        });
        connect(m_gameMgr, &GameManager::stateChanged, this, &AudioManager::onGameStateChanged);
        connect(m_gameMgr, &GameManager::menuSoundRequested, this, &AudioManager::onMenuSoundRequested);
    }

    if (m_vehicle) {
        connect(m_vehicle, &VehicleController::audioEventRequested, this, &AudioManager::onAudioEventRequested);
        connect(m_vehicle, &VehicleController::vehicleDestroyed, this, [this]() {
            playSound(QStringLiteral("engine_stall"), 1.0f);
            playSound(QStringLiteral("game_over"), 1.0f);
        });
    }

    // Start initial music state based on current game state
    onGameStateChanged();
}

void AudioManager::hookCheckpointSystem(CheckpointSystem *chk) {
    if (!chk) return;
    connect(chk, &CheckpointSystem::checkpointSaved, this, [this](const QString &, bool) {
        playSound(QStringLiteral("checkpoint"), 0.9f);
    });
    connect(chk, &CheckpointSystem::checkpointRespawned, this, [this](const QString &, float) {
        playSound(QStringLiteral("checkpoint"), 0.9f);
    });
}

void AudioManager::hookMissionSystem(MissionSystem *ms) {
    if (!ms) return;
    connect(ms, &MissionSystem::stepCompleted, this, [this](const QString &, const QString &, const QString &cue) {
        playCue(cue.isEmpty() ? QStringLiteral("sfx_step_complete") : cue, 0.95f);
    });
    connect(ms, &MissionSystem::objectiveArrived, this, [this](const QString &, const QString &, const QString &, const QString &cue) {
        playCue(cue.isEmpty() ? QStringLiteral("sfx_pickup_arrived") : cue, 0.95f);
    });
}

void AudioManager::hookRailwaySystem(RailwaySystem *rs) {
    if (!rs) return;
    connect(rs, &RailwaySystem::audioCueRequested, this, [this](const QString &cue, float vol) {
        playCue(cue, vol);
    });
}

void AudioManager::hookInvasionDirector(InvasionDirector *id) {
    if (!id) return;
    connect(id, &InvasionDirector::audioCueRequested, this, [this](const QString &cue, float vol) {
        playCue(cue, vol);
    });
}

void AudioManager::hookStorySlidePlayer(StorySlidePlayer *sp) {
    if (!sp) return;
    connect(sp, &StorySlidePlayer::soundCueRequested, this, &AudioManager::onSoundCueRequested);
}

void AudioManager::hookCinematicPlayer(CinematicPlayer *cp) {
    if (!cp) return;
    connect(cp, &CinematicPlayer::soundCueRequested, this, &AudioManager::onSoundCueRequested);
}

void AudioManager::hookIncidentPlayer(IncidentPlayer *ip) {
    if (!ip) return;
    connect(ip, &IncidentPlayer::soundCueRequested, this, &AudioManager::onSoundCueRequested);
}

void AudioManager::setMusicVolume(int vol) {
    int clamped = std::clamp(vol, 0, 100);
    if (m_musicVolume != clamped) {
        m_musicVolume = clamped;
        if (m_musicPlayer) {
            m_musicPlayer->setVolume(m_muted ? 0.0f : (m_musicVolume / 100.0f) * 0.75f);
        }
        if (m_ambiencePlayer) {
            m_ambiencePlayer->setVolume(m_muted ? 0.0f : (m_musicVolume / 100.0f) * 0.60f);
        }
        emit volumeChanged();
    }
}

void AudioManager::setSfxVolume(int vol) {
    int clamped = std::clamp(vol, 0, 100);
    if (m_sfxVolume != clamped) {
        m_sfxVolume = clamped;
        emit volumeChanged();
    }
}

void AudioManager::setMuted(bool mute) {
    if (m_muted != mute) {
        m_muted = mute;
        setMusicVolume(m_musicVolume);
        emit volumeChanged();
    }
}

void AudioManager::playSound(const QString &name, float intensity) {
    if (m_muted || m_sfxVolume <= 0) return;

    QSoundEffect *effect = getOrCreateSound(name);
    if (!effect) return;

    const float baseVolume = (m_sfxVolume / 100.0f);
    const float effVol = std::clamp(baseVolume * intensity, 0.01f, 1.0f);
    effect->setVolume(effVol);
    effect->play();
}

void AudioManager::playMenuSound(const QString &name) {
    QString soundName = name;
    if (name == QLatin1String("menu_click") || name == QLatin1String("button_click")) {
        soundName = QStringLiteral("menu_select");
    }
    playSound(soundName, 0.75f);
}

void AudioManager::playCue(const QString &cueName, float volumeScale) {
    if (cueName.isEmpty()) return;

    // Check custom mappings for story and cinematic cues
    QString mappedSound = cueName;
    if (cueName == QLatin1String("slide_dawn") || cueName == QLatin1String("slide_campus") || cueName == QLatin1String("station_ambience")) {
        playAmbience(QStringLiteral("ambient_city"));
        return;
    } else if (cueName == QLatin1String("sky_omen") || cueName == QLatin1String("distant_hum") || cueName == QLatin1String("incident_lead")) {
        playAmbience(QStringLiteral("ambient_intro"));
        return;
    } else if (cueName == QLatin1String("intro_music_start")) {
        playMusic(QStringLiteral("music_menu"));
        return;
    } else if (cueName == QLatin1String("intro_end")) {
        stopMusic();
        return;
    } else if (cueName == QLatin1String("fly_over")) {
        mappedSound = QStringLiteral("ship_pass");
    } else if (cueName == QLatin1String("rumble")) {
        mappedSound = QStringLiteral("tremor");
    } else if (cueName == QLatin1String("impact")) {
        mappedSound = QStringLiteral("crash_building");
    } else if (cueName == QLatin1String("crack")) {
        mappedSound = QStringLiteral("crash_scrape");
    } else if (cueName == QLatin1String("title_hit")) {
        mappedSound = QStringLiteral("race_finish");
    } else if (cueName == QLatin1String("pod_fall")) {
        mappedSound = QStringLiteral("shockwave");
    }

    playSound(mappedSound, volumeScale);
}

void AudioManager::playMusic(const QString &trackName, bool loop) {
    if (m_currentMusicName == trackName && m_musicPlayer && m_musicPlayer->isPlaying()) {
        return;
    }

    m_currentMusicName = trackName;
    if (m_musicPlayer) {
        m_musicPlayer->stop();
        m_musicPlayer->setSource(resolveAudioUrl(trackName));
        m_musicPlayer->setLoopCount(loop ? QSoundEffect::Infinite : 1);
        m_musicPlayer->setVolume(m_muted ? 0.0f : (m_musicVolume / 100.0f) * 0.75f);
        m_musicPlayer->play();
    }
    emit musicChanged();
}

void AudioManager::stopMusic() {
    m_currentMusicName.clear();
    if (m_musicPlayer) {
        m_musicPlayer->stop();
    }
    emit musicChanged();
}

void AudioManager::playAmbience(const QString &ambienceName, bool loop) {
    if (m_currentAmbienceName == ambienceName && m_ambiencePlayer && m_ambiencePlayer->isPlaying()) {
        return;
    }

    m_currentAmbienceName = ambienceName;
    if (m_ambiencePlayer) {
        m_ambiencePlayer->stop();
        m_ambiencePlayer->setSource(resolveAudioUrl(ambienceName));
        m_ambiencePlayer->setLoopCount(loop ? QSoundEffect::Infinite : 1);
        m_ambiencePlayer->setVolume(m_muted ? 0.0f : (m_musicVolume / 100.0f) * 0.60f);
        m_ambiencePlayer->play();
    }
}

void AudioManager::stopAmbience() {
    m_currentAmbienceName.clear();
    if (m_ambiencePlayer) {
        m_ambiencePlayer->stop();
    }
}

void AudioManager::onGameStateChanged() {
    if (!m_gameMgr) return;

    const int state = m_gameMgr->state();
    switch (state) {
    case GameManager::MainMenu:
        playMusic(QStringLiteral("music_menu"));
        stopAmbience();
        stopVehicleAudio();
        break;

    case GameManager::StoryIntro:
        stopMusic();
        playAmbience(QStringLiteral("ambient_intro"));
        stopVehicleAudio();
        break;

    case GameManager::Playing:
        playMusic(QStringLiteral("music_gameplay"));
        playAmbience(QStringLiteral("ambient_city"));
        break;

    case GameManager::Paused:
        if (m_musicPlayer && m_musicPlayer->isPlaying()) {
            // Duck music volume by half while paused
            m_musicPlayer->setVolume((m_musicVolume / 100.0f) * 0.35f);
        }
        playSound(QStringLiteral("game_pause"), 0.85f);
        break;

    case GameManager::GameOver:
        stopMusic();
        stopAmbience();
        stopVehicleAudio();
        playSound(QStringLiteral("game_over"), 1.0f);
        break;

    default:
        break;
    }
}

void AudioManager::onAudioEventRequested(const QString &eventName, float intensity) {
    playSound(eventName, intensity);
}

void AudioManager::onMenuSoundRequested(const QString &eventName) {
    playMenuSound(eventName);
}

void AudioManager::onSoundCueRequested(const QString &cueName) {
    playCue(cueName);
}

void AudioManager::updateVehicleAudio(float dt) {
    if (!m_vehicle || !m_gameMgr) return;
    if (m_gameMgr->state() != GameManager::Playing) {
        if (m_vehicleAudioStarted) stopVehicleAudio();
        return;
    }

    const float rpm = m_vehicle->rpm();
    const float speedKmh = std::abs(m_vehicle->speedKmh());
    const float throttle = m_vehicle->inputThrottle();
    const bool isBraking = m_vehicle->isBraking();
    const bool isHandbrake = m_vehicle->keyHandbrake();
    const bool isHorn = m_vehicle->isHornActive();
    const int gear = m_vehicle->gear();

    // Check gear change
    if (gear != m_lastGear && speedKmh > 5.0f) {
        playSound(QStringLiteral("gear_shift"), 0.70f);
        m_lastGear = gear;
    }

    updateEngineLayers(rpm, speedKmh, throttle, isBraking, isHandbrake, isHorn);

    // Cooldown for continuous scrapes
    if (m_scrapeCooldown > 0.0f) {
        m_scrapeCooldown -= dt;
    }
}

void AudioManager::updateEngineLayers(float rpm, float speedKmh, float throttle, bool isBraking, bool isHandbrake, bool isHorn) {
    if (m_muted || m_sfxVolume <= 0) {
        stopVehicleAudio();
        return;
    }

    if (!m_vehicleAudioStarted) {
        m_engineIdle->play();
        m_engineLow->play();
        m_engineMid->play();
        m_engineHigh->play();
        m_vehicleAudioStarted = true;
    }

    // RPM crossfade calculations
    // Idle: 900-1800
    // Low: 1500-3600
    // Mid: 3000-5800
    // High: 5200-7500
    float wIdle = 0.0f, wLow = 0.0f, wMid = 0.0f, wHigh = 0.0f;

    if (rpm < 1800.0f) {
        wIdle = std::clamp((1800.0f - rpm) / 900.0f, 0.0f, 1.0f);
        wLow = 1.0f - wIdle;
    } else if (rpm < 3600.0f) {
        wLow = std::clamp((3600.0f - rpm) / 1800.0f, 0.0f, 1.0f);
        wMid = 1.0f - wLow;
    } else if (rpm < 5600.0f) {
        wMid = std::clamp((5600.0f - rpm) / 2000.0f, 0.0f, 1.0f);
        wHigh = 1.0f - wMid;
    } else {
        wHigh = 1.0f;
    }

    const float masterSfx = (m_sfxVolume / 100.0f) * 0.65f;
    const float loadFactor = 0.70f + 0.30f * std::clamp(throttle, 0.0f, 1.0f);

    m_engineIdle->setVolume(wIdle * masterSfx * 0.75f);
    m_engineLow->setVolume(wLow * masterSfx * loadFactor);
    m_engineMid->setVolume(wMid * masterSfx * loadFactor);
    m_engineHigh->setVolume(wHigh * masterSfx * loadFactor);

    // Tire skid on handbrake or sharp braking at speed
    const bool isSkidding = (isHandbrake && speedKmh > 18.0f) || (isBraking && speedKmh > 45.0f);
    if (isSkidding) {
        const float skidVol = std::clamp(speedKmh / 80.0f, 0.25f, 0.85f) * masterSfx;
        m_skidPlayer->setVolume(skidVol);
        if (!m_skidPlayer->isPlaying()) m_skidPlayer->play();
    } else {
        if (m_skidPlayer->isPlaying()) m_skidPlayer->stop();
    }

    // Car horn
    if (isHorn) {
        m_hornPlayer->setVolume(masterSfx * 0.95f);
        if (!m_hornPlayer->isPlaying()) m_hornPlayer->play();
    } else {
        if (m_hornPlayer->isPlaying()) m_hornPlayer->stop();
    }
}

void AudioManager::stopVehicleAudio() {
    if (m_engineIdle && m_engineIdle->isPlaying()) m_engineIdle->stop();
    if (m_engineLow && m_engineLow->isPlaying()) m_engineLow->stop();
    if (m_engineMid && m_engineMid->isPlaying()) m_engineMid->stop();
    if (m_engineHigh && m_engineHigh->isPlaying()) m_engineHigh->stop();
    if (m_skidPlayer && m_skidPlayer->isPlaying()) m_skidPlayer->stop();
    if (m_hornPlayer && m_hornPlayer->isPlaying()) m_hornPlayer->stop();
    m_vehicleAudioStarted = false;
}
