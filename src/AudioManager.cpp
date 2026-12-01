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
#include "DialogueSystem.h"
#include "RoadObstacleSystem.h"

#include <QAudioDevice>
#include <QAudioOutput>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QMediaDevices>
#include <QMediaPlayer>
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
            << "isNull:" << dev.isNull();

    // Music player (MP3 + WAV)
    m_musicOutput = new QAudioOutput(dev, this);
    m_musicPlayer = new QMediaPlayer(this);
    m_musicPlayer->setAudioOutput(m_musicOutput);
    m_musicPlayer->setLoops(QMediaPlayer::Infinite);

    // Ambience player (MP3 + WAV)
    m_ambienceOutput = new QAudioOutput(dev, this);
    m_ambiencePlayer = new QMediaPlayer(this);
    m_ambiencePlayer->setAudioOutput(m_ambienceOutput);
    m_ambiencePlayer->setLoops(QMediaPlayer::Infinite);

    // Dynamic vehicle layers: Car 1 (used in Story, Explore, and Race P1) & Car 2 (Race P2)
    m_car1IdleOutput = new QAudioOutput(dev, this);
    m_car1IdlePlayer = new QMediaPlayer(this);
    m_car1IdlePlayer->setAudioOutput(m_car1IdleOutput);
    m_car1IdlePlayer->setLoops(QMediaPlayer::Infinite);
    m_car1IdlePlayer->setSource(resolveAudioUrl(QStringLiteral("car-idle")));

    m_car1RacingOutput = new QAudioOutput(dev, this);
    m_car1RacingPlayer = new QMediaPlayer(this);
    m_car1RacingPlayer->setAudioOutput(m_car1RacingOutput);
    m_car1RacingPlayer->setLoops(QMediaPlayer::Infinite);
    m_car1RacingPlayer->setSource(resolveAudioUrl(QStringLiteral("car-racing")));

    m_car2IdleOutput = new QAudioOutput(dev, this);
    m_car2IdlePlayer = new QMediaPlayer(this);
    m_car2IdlePlayer->setAudioOutput(m_car2IdleOutput);
    m_car2IdlePlayer->setLoops(QMediaPlayer::Infinite);
    m_car2IdlePlayer->setSource(resolveAudioUrl(QStringLiteral("car-idle-2")));

    m_car2RacingOutput = new QAudioOutput(dev, this);
    m_car2RacingPlayer = new QMediaPlayer(this);
    m_car2RacingPlayer->setAudioOutput(m_car2RacingOutput);
    m_car2RacingPlayer->setLoops(QMediaPlayer::Infinite);
    m_car2RacingPlayer->setSource(resolveAudioUrl(QStringLiteral("car-racing-2")));

    m_skidOutput = new QAudioOutput(dev, this);
    m_skidPlayer = new QMediaPlayer(this);
    m_skidPlayer->setAudioOutput(m_skidOutput);
    m_skidPlayer->setLoops(QMediaPlayer::Infinite);
    m_skidPlayer->setSource(resolveAudioUrl(QStringLiteral("drift")));

    m_hornOutput = new QAudioOutput(dev, this);
    m_hornPlayer = new QMediaPlayer(this);
    m_hornPlayer->setAudioOutput(m_hornOutput);
    m_hornPlayer->setLoops(QMediaPlayer::Infinite);
    m_hornPlayer->setSource(resolveAudioUrl(QStringLiteral("horn")));

    // Shared 16-channel polyphonic SFX pool
    constexpr int kPoolSize = 16;
    m_sfxPool.resize(kPoolSize);
    for (int i = 0; i < kPoolSize; ++i) {
        m_sfxPool[i].output = new QAudioOutput(dev, this);
        m_sfxPool[i].player = new QMediaPlayer(this);
        m_sfxPool[i].player->setAudioOutput(m_sfxPool[i].output);
    }
}

AudioManager::~AudioManager() {
    stopMusic();
    stopAmbience();
    stopVehicleAudio();
    for (auto &ch : m_sfxPool) {
        if (ch.player) ch.player->stop();
    }
    if (s_instance == this) s_instance = nullptr;
}

QString AudioManager::mapLogicalSound(const QString &name) const {
    // Music
    if (name == QLatin1String("music_menu")) return QStringLiteral("menu-music");
    if (name == QLatin1String("music_gameplay")) return QStringLiteral("driving-music");
    if (name == QLatin1String("music_race")) return QStringLiteral("race-music");
    if (name == QLatin1String("music_win") || name == QLatin1String("all_laps_cleared")) return QStringLiteral("all-laps-cleared-or-won-the-game");

    // Ambience
    if (name == QLatin1String("ambient_city")) return QStringLiteral("traffic-sounds");
    if (name == QLatin1String("ambient_intro")) return QStringLiteral("alien-spaceship");

    // Menu & UI
    if (name == QLatin1String("menu_move") || name == QLatin1String("menu_slider")) return QStringLiteral("select");
    if (name == QLatin1String("menu_select") || name == QLatin1String("menu_click") || name == QLatin1String("button_click")) return QStringLiteral("select-button");
    if (name == QLatin1String("menu_item")) return QStringLiteral("select-item");

    // Vehicle
    if (name == QLatin1String("car_horn")) return QStringLiteral("horn");
    if (name == QLatin1String("tire_skid")) return QStringLiteral("drift");

    // Collisions
    if (name == QLatin1String("crash_building") || name == QLatin1String("crash_tree") || name == QLatin1String("crash_landing")) {
        return QStringLiteral("car-crash-or-collision");
    }
    if (name == QLatin1String("crash_traffic")) {
        return QStringLiteral("car-collision");
    }
    if (name == QLatin1String("crash_lamppost") || name == QLatin1String("crash_prop") || name == QLatin1String("crash_scrape")) {
        return QStringLiteral("car-collision-when-hit");
    }

    // Checkpoints, Laps, Coins & Victory
    if (name == QLatin1String("checkpoint") || name == QLatin1String("coin_pickup")) {
        return QStringLiteral("coin-collision");
    }
    if (name == QLatin1String("lap_complete") || name == QLatin1String("sfx_step_complete") ||
        name == QLatin1String("sfx_pickup_arrived") || name == QLatin1String("purchase_success")) {
        return QStringLiteral("win-music");
    }
    if (name == QLatin1String("race_finish") || name == QLatin1String("game_win")) {
        return QStringLiteral("all-laps-cleared-or-won-the-game");
    }

    // Alien Spaceship & Story FX
    if (name == QLatin1String("alien_spaceship") || name == QLatin1String("portal_open") || name == QLatin1String("ship_pass")) {
        return QStringLiteral("alien-spaceship");
    }

    return name;
}

QUrl AudioManager::resolveAudioUrl(const QString &logicalName) const {
    const QString mapped = mapLogicalSound(logicalName);

    QStringList namesToTry;
    if (mapped.endsWith(QLatin1String(".mp3"), Qt::CaseInsensitive) ||
        mapped.endsWith(QLatin1String(".wav"), Qt::CaseInsensitive)) {
        namesToTry << mapped;
    } else {
        namesToTry << (mapped + QLatin1String(".mp3"))
                   << (mapped + QLatin1String(".wav"));
    }

    const QString appDir = QCoreApplication::applicationDirPath();
    for (const QString &fname : namesToTry) {
        const QStringList candidatePaths = {
            QStringLiteral("assets/audio/") + fname,
            appDir + QStringLiteral("/assets/audio/") + fname,
            appDir + QStringLiteral("/../assets/audio/") + fname,
            appDir + QStringLiteral("/../../assets/audio/") + fname,
#ifdef KOLKATA_ASSETS_DIR
            QStringLiteral(KOLKATA_ASSETS_DIR "/audio/") + fname,
#endif
#ifdef KOLKATA_DATA_DIR
            QStringLiteral(KOLKATA_DATA_DIR "/../assets/audio/") + fname,
#endif
        };

        for (const QString &cand : candidatePaths) {
            if (QFileInfo::exists(cand)) {
                return QUrl::fromLocalFile(QFileInfo(cand).absoluteFilePath());
            }
        }
    }

    return QUrl(QStringLiteral("qrc:/assets/audio/") + namesToTry.first());
}

float AudioManager::effectiveMusicVol() const {
    if (m_muted) return 0.0f;
    return (m_masterVolume / 100.0f) * (m_musicVolume / 100.0f) * 0.65f;
}

float AudioManager::effectiveSfxVol() const {
    if (m_muted) return 0.0f;
    return (m_masterVolume / 100.0f) * (m_sfxVolume / 100.0f);
}

void AudioManager::initialize(GameManager *gameMgr, VehicleController *vehicle) {
    m_gameMgr = gameMgr;
    m_vehicle = vehicle;

    if (m_gameMgr) {
        m_masterVolume = m_gameMgr->masterVolume();
        m_musicVolume = m_gameMgr->musicVolume();
        m_sfxVolume = m_gameMgr->sfxVolume();

        connect(m_gameMgr, &GameManager::settingsChanged, this, [this]() {
            setMasterVolume(m_gameMgr->masterVolume());
            setMusicVolume(m_gameMgr->musicVolume());
            setSfxVolume(m_gameMgr->sfxVolume());
        });
        connect(m_gameMgr, &GameManager::stateChanged, this, &AudioManager::onGameStateChanged);
        connect(m_gameMgr, &GameManager::menuSoundRequested, this, &AudioManager::onMenuSoundRequested);
        connect(m_gameMgr, &GameManager::phaseBSkyFractureRequested, this, [this]() {
            playSound(QStringLiteral("alien-spaceship"), 1.0f);
            playSound(QStringLiteral("tremor"), 0.9f);
        });
        connect(m_gameMgr, &GameManager::openingStageChanged, this, [this]() {
            if (!m_gameMgr) return;
            const bool phoneNow = m_gameMgr->phoneCallActive();
            if (phoneNow && !m_lastPhoneActive) {
                playSound(QStringLiteral("phone_ring"), 0.85f);
            }
            m_lastPhoneActive = phoneNow;

            const int st = m_gameMgr->openingStage();
            if (st == GameManager::StageM02KaelVorBroadcast) {
                playSound(QStringLiteral("alien-spaceship"), 1.0f);
            } else if (st == GameManager::StageM01Complete || st == GameManager::StageM02Complete) {
                playSound(QStringLiteral("win-music"), 1.0f);
            }
        });
        connect(m_gameMgr, &GameManager::finalBossChanged, this, [this]() {
            if (!m_gameMgr) return;
            if (!m_gameMgr->finalBossEncounterActive()) {
                m_lastBossPhase = -1;
                return;
            }
            const int ph = m_gameMgr->finalBossPhase();
            if (ph != m_lastBossPhase) {
                m_lastBossPhase = ph;
                if (ph == 0) {
                    playSound(QStringLiteral("alien-spaceship"), 1.0f);
                } else if (ph == 2 || ph == 4 || ph == 6) {
                    playSound(QStringLiteral("shockwave"), 0.95f);
                } else if (ph == 8) {
                    playSound(QStringLiteral("all-laps-cleared-or-won-the-game"), 1.0f);
                }
            }
        });
    }

    if (m_vehicle) {
        connect(m_vehicle, &VehicleController::audioEventRequested, this, &AudioManager::onAudioEventRequested);
        connect(m_vehicle, &VehicleController::vehicleDestroyed, this, [this]() {
            playSound(QStringLiteral("engine_stall"), 1.0f);
            playSound(QStringLiteral("game_over"), 1.0f);
        });
    }

    onGameStateChanged();
}

void AudioManager::hookCheckpointSystem(CheckpointSystem *chk) {
    if (!chk) return;
    connect(chk, &CheckpointSystem::checkpointSaved, this, [this](const QString &, bool) {
        playSound(QStringLiteral("checkpoint"), 0.95f);
    });
    connect(chk, &CheckpointSystem::checkpointRespawned, this, [this](const QString &, float) {
        playSound(QStringLiteral("checkpoint"), 0.95f);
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
    connect(ms, &MissionSystem::missionCompleted, this, [this](const QString &, const QString &) {
        playSound(QStringLiteral("all-laps-cleared-or-won-the-game"), 1.0f);
    });
    connect(ms, &MissionSystem::missionFailed, this, [this](const QString &, const QString &) {
        playSound(QStringLiteral("game_over"), 1.0f);
    });
    connect(ms, &MissionSystem::midMissionReached, this, [this](const QString &) {
        playSound(QStringLiteral("checkpoint"), 0.95f);
    });
    connect(ms, &MissionSystem::actChanged, this, [this](const QString &) {
        playSound(QStringLiteral("win-music"), 1.0f);
    });
    connect(ms, &MissionSystem::garageRequested, this, [this](const QString &) {
        playSound(QStringLiteral("win-music"), 0.9f);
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

void AudioManager::hookDialogueSystem(DialogueSystem *ds) {
    if (!ds) return;
    connect(ds, &DialogueSystem::lineChanged, this, [this, ds]() {
        if (ds->active()) {
            if (ds->radioStyle()) {
                playSound(QStringLiteral("phone_ring"), 0.70f);
            }
            if (m_musicOutput && m_musicPlayer && m_musicPlayer->playbackState() == QMediaPlayer::PlayingState) {
                m_musicOutput->setVolume(effectiveMusicVol() * 0.40f);
            }
        }
    });
    connect(ds, &DialogueSystem::dialogueFinished, this, [this](const QString &) {
        if (m_musicOutput && m_musicPlayer && m_musicPlayer->playbackState() == QMediaPlayer::PlayingState) {
            m_musicOutput->setVolume(effectiveMusicVol());
        }
    });
}

void AudioManager::hookRoadObstacleSystem(RoadObstacleSystem *ros) {
    if (!ros) return;
    connect(ros, &RoadObstacleSystem::obstacleCleared, this, [this](const QString &, const QString &) {
        playSound(QStringLiteral("car-collision-when-hit"), 0.85f);
        playSound(QStringLiteral("win-music"), 0.75f);
    });
}

void AudioManager::setMasterVolume(int vol) {
    int clamped = std::clamp(vol, 0, 100);
    if (m_masterVolume != clamped) {
        m_masterVolume = clamped;
        if (m_musicOutput) m_musicOutput->setVolume(effectiveMusicVol());
        if (m_ambienceOutput) m_ambienceOutput->setVolume(effectiveSfxVol() * 0.45f);
        emit volumeChanged();
    }
}

void AudioManager::setMusicVolume(int vol) {
    int clamped = std::clamp(vol, 0, 100);
    if (m_musicVolume != clamped) {
        m_musicVolume = clamped;
        if (m_musicOutput) m_musicOutput->setVolume(effectiveMusicVol());
        emit volumeChanged();
    }
}

void AudioManager::setSfxVolume(int vol) {
    int clamped = std::clamp(vol, 0, 100);
    if (m_sfxVolume != clamped) {
        m_sfxVolume = clamped;
        if (m_ambienceOutput) m_ambienceOutput->setVolume(effectiveSfxVol() * 0.45f);
        emit volumeChanged();
    }
}

void AudioManager::setMuted(bool mute) {
    if (m_muted != mute) {
        m_muted = mute;
        if (m_musicOutput) m_musicOutput->setVolume(effectiveMusicVol());
        if (m_ambienceOutput) m_ambienceOutput->setVolume(effectiveSfxVol() * 0.45f);
        emit volumeChanged();
    }
}

void AudioManager::playSound(const QString &name, float intensity) {
    if (m_muted || m_sfxVolume <= 0 || m_masterVolume <= 0 || m_sfxPool.isEmpty()) return;

    const QUrl url = resolveAudioUrl(name);
    const float effVol = std::clamp(effectiveSfxVol() * intensity, 0.02f, 1.0f);

    // Prefer an idle channel that already has this URL loaded, else any idle channel, else round-robin
    int chosen = -1;
    for (int i = 0; i < m_sfxPool.size(); ++i) {
        if (m_sfxPool[i].player->playbackState() != QMediaPlayer::PlayingState &&
            m_sfxPool[i].loadedUrl == url) {
            chosen = i;
            break;
        }
    }
    if (chosen < 0) {
        for (int i = 0; i < m_sfxPool.size(); ++i) {
            if (m_sfxPool[i].player->playbackState() != QMediaPlayer::PlayingState) {
                chosen = i;
                break;
            }
        }
    }
    if (chosen < 0) {
        chosen = m_sfxPoolCursor;
        m_sfxPoolCursor = (m_sfxPoolCursor + 1) % m_sfxPool.size();
    }

    SfxChannel &ch = m_sfxPool[chosen];
    if (ch.loadedUrl != url) {
        ch.player->setSource(url);
        ch.loadedUrl = url;
    } else {
        ch.player->setPosition(0);
    }
    ch.output->setVolume(effVol);
    ch.player->play();
}

void AudioManager::playMenuSound(const QString &name) {
    playSound(name, 0.85f);
}

void AudioManager::playCue(const QString &cueName, float volumeScale) {
    if (cueName.isEmpty()) return;

    QString mappedSound = cueName;
    if (cueName == QLatin1String("slide_dawn") || cueName == QLatin1String("slide_campus") || cueName == QLatin1String("station_ambience")) {
        playAmbience(QStringLiteral("ambient_city"));
        return;
    } else if (cueName == QLatin1String("sky_omen") || cueName == QLatin1String("distant_hum") || cueName == QLatin1String("incident_lead")) {
        playAmbience(QStringLiteral("alien-spaceship"));
        return;
    } else if (cueName == QLatin1String("intro_music_start")) {
        playMusic(QStringLiteral("music_menu"));
        return;
    } else if (cueName == QLatin1String("intro_end")) {
        stopMusic();
        return;
    } else if (cueName == QLatin1String("fly_over")) {
        mappedSound = QStringLiteral("alien-spaceship");
    } else if (cueName == QLatin1String("rumble")) {
        mappedSound = QStringLiteral("tremor");
    } else if (cueName == QLatin1String("impact")) {
        mappedSound = QStringLiteral("car-crash-or-collision");
    } else if (cueName == QLatin1String("crack")) {
        mappedSound = QStringLiteral("car-collision-when-hit");
    } else if (cueName == QLatin1String("title_hit")) {
        mappedSound = QStringLiteral("win-music");
    } else if (cueName == QLatin1String("pod_fall")) {
        mappedSound = QStringLiteral("shockwave");
    }

    playSound(mappedSound, volumeScale);
}

void AudioManager::playMusic(const QString &trackName, bool loop) {
    if (m_currentMusicName == trackName && m_musicPlayer &&
        m_musicPlayer->playbackState() == QMediaPlayer::PlayingState) {
        if (m_musicOutput) m_musicOutput->setVolume(effectiveMusicVol());
        return;
    }

    m_currentMusicName = trackName;
    if (m_musicPlayer && m_musicOutput) {
        m_musicPlayer->stop();
        m_musicPlayer->setSource(resolveAudioUrl(trackName));
        m_musicPlayer->setLoops(loop ? QMediaPlayer::Infinite : 1);
        m_musicOutput->setVolume(effectiveMusicVol());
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
    if (m_currentAmbienceName == ambienceName && m_ambiencePlayer &&
        m_ambiencePlayer->playbackState() == QMediaPlayer::PlayingState) {
        if (m_ambienceOutput) m_ambienceOutput->setVolume(effectiveSfxVol() * 0.45f);
        return;
    }

    m_currentAmbienceName = ambienceName;
    if (m_ambiencePlayer && m_ambienceOutput) {
        m_ambiencePlayer->stop();
        m_ambiencePlayer->setSource(resolveAudioUrl(ambienceName));
        m_ambiencePlayer->setLoops(loop ? QMediaPlayer::Infinite : 1);
        m_ambienceOutput->setVolume(effectiveSfxVol() * 0.45f);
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
        playAmbience(QStringLiteral("alien-spaceship"));
        stopVehicleAudio();
        break;

    case GameManager::ExploreMap:
        playMusic(QStringLiteral("music_gameplay"));
        stopAmbience();
        break;

    case GameManager::Playing:
        playMusic(QStringLiteral("music_gameplay"));
        playAmbience(QStringLiteral("ambient_city"));
        break;

    case GameManager::Paused:
        if (m_musicOutput && m_musicPlayer && m_musicPlayer->playbackState() == QMediaPlayer::PlayingState) {
            m_musicOutput->setVolume(effectiveMusicVol() * 0.35f);
        }
        playSound(QStringLiteral("game_pause"), 0.85f);
        break;

    case GameManager::Cutscene:
        if (m_musicOutput && m_musicPlayer && m_musicPlayer->playbackState() == QMediaPlayer::PlayingState) {
            m_musicOutput->setVolume(effectiveMusicVol() * 0.30f);
        }
        stopVehicleAudio();
        break;

    case GameManager::Dialogue:
        if (m_musicOutput && m_musicPlayer && m_musicPlayer->playbackState() == QMediaPlayer::PlayingState) {
            m_musicOutput->setVolume(effectiveMusicVol() * 0.40f);
        }
        break;

    case GameManager::GameOver:
        stopMusic();
        stopAmbience();
        stopVehicleAudio();
        playSound(QStringLiteral("game_over"), 1.0f);
        break;

    case GameManager::LevelComplete:
    case GameManager::Ending:
        stopMusic();
        stopAmbience();
        stopVehicleAudio();
        playSound(QStringLiteral("all-laps-cleared-or-won-the-game"), 1.0f);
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
    const int st = m_gameMgr->state();
    if ((st != GameManager::Playing && st != GameManager::ExploreMap) || !m_vehicle->driverSeated()) {
        if (m_vehicleAudioStarted) stopVehicleAudio();
        return;
    }

    const float rpm = m_vehicle->rpm();
    const float speedKmh = std::abs(m_vehicle->speedKmh());
    const float throttle = m_vehicle->inputThrottle();
    const bool isBraking = m_vehicle->isBraking();
    const bool isHandbrake = m_vehicle->keyHandbrake();
    const bool isHorn = (st == GameManager::Playing) && m_vehicle->keyHorn();
    const int gear = m_vehicle->gear();

    if (gear != m_lastGear && speedKmh > 5.0f) {
        playSound(QStringLiteral("gear_shift"), 0.70f);
        m_lastGear = gear;
    }

    const float rad = m_vehicle->yawDeg() * 0.0174532925f;
    const float fwdX = std::sin(rad);
    const float fwdZ = -std::cos(rad);
    const float rgtX = -fwdZ;
    const float rgtZ = fwdX;
    const float latSpd = std::abs(m_vehicle->vx() * rgtX + m_vehicle->vz() * rgtZ);
    const bool isSkid = (isHandbrake && speedKmh > 15.0f) || (isBraking && speedKmh > 38.0f) || (latSpd > 2.8f && speedKmh > 20.0f);

    updateEngineLayers(rpm, speedKmh, throttle, isBraking, isSkid, isHorn);

    if (m_scrapeCooldown > 0.0f) {
        m_scrapeCooldown -= dt;
    }
}

void AudioManager::updateCustomEngineAudio(float dt, float rpm, float speedKmh, float throttle, bool isBraking, bool isSkid, bool horn) {
    Q_UNUSED(dt);
    if (m_muted || m_sfxVolume <= 0 || m_masterVolume <= 0) {
        stopVehicleAudio();
        return;
    }
    updateEngineLayers(rpm, speedKmh, throttle, isBraking, isSkid, horn);
}

void AudioManager::updateRaceCarsAudio(float dt, float p1Rpm, float p1SpeedKmh, float p1Throttle,
                                       float p2Rpm, float p2SpeedKmh, float p2Throttle, bool isSkid) {
    Q_UNUSED(dt);
    if (m_muted || m_sfxVolume <= 0 || m_masterVolume <= 0) {
        stopVehicleAudio();
        return;
    }

    const float masterSfx = effectiveSfxVol() * 0.50f;
    updateSingleCarLayers(m_car1IdlePlayer, m_car1IdleOutput,
                          m_car1RacingPlayer, m_car1RacingOutput,
                          p1Rpm, p1SpeedKmh, p1Throttle, masterSfx);
    updateSingleCarLayers(m_car2IdlePlayer, m_car2IdleOutput,
                          m_car2RacingPlayer, m_car2RacingOutput,
                          p2Rpm, p2SpeedKmh, p2Throttle, masterSfx);
    m_vehicleAudioStarted = true;

    if (m_skidPlayer && m_skidOutput) {
        const float maxSpd = std::max(p1SpeedKmh, p2SpeedKmh);
        if (isSkid) {
            const float skidVol = std::clamp(maxSpd / 75.0f, 0.30f, 0.90f) * effectiveSfxVol() * 0.60f;
            m_skidOutput->setVolume(skidVol);
            if (m_skidPlayer->playbackState() != QMediaPlayer::PlayingState) {
                m_skidPlayer->play();
            }
        } else {
            if (m_skidPlayer->playbackState() == QMediaPlayer::PlayingState) {
                m_skidPlayer->stop();
            }
        }
    }
}

void AudioManager::updateAmbientSoundscape(float dt) {
    Q_UNUSED(dt);
}

void AudioManager::updateSingleCarLayers(QMediaPlayer *idlePlayer, QAudioOutput *idleOut,
                                         QMediaPlayer *racingPlayer, QAudioOutput *racingOut,
                                         float rpm, float speedKmh, float throttle, float masterSfx) {
    const bool isMoving = (speedKmh >= 3.0f) || (throttle > 0.05f);
    if (!isMoving) {
        if (racingPlayer && racingPlayer->playbackState() == QMediaPlayer::PlayingState) {
            racingPlayer->stop();
        }
        if (idlePlayer && idleOut) {
            idleOut->setVolume(std::clamp(masterSfx * 0.70f, 0.05f, 0.85f));
            if (idlePlayer->playbackState() != QMediaPlayer::PlayingState) {
                idlePlayer->play();
            }
        }
    } else {
        if (idlePlayer && idlePlayer->playbackState() == QMediaPlayer::PlayingState) {
            idlePlayer->stop();
        }
        if (racingPlayer && racingOut) {
            const float rpmNorm = std::clamp((rpm - 900.0f) / 6700.0f, 0.0f, 1.0f);
            const float loadFactor = 0.45f + 0.40f * std::clamp(throttle, 0.0f, 1.0f) + 0.25f * rpmNorm;
            racingOut->setVolume(std::clamp(masterSfx * loadFactor, 0.05f, 0.90f));
            racingPlayer->setPlaybackRate(0.78 + rpmNorm * 0.82);
            if (racingPlayer->playbackState() != QMediaPlayer::PlayingState) {
                racingPlayer->play();
            }
        }
    }
}

void AudioManager::updateEngineLayers(float rpm, float speedKmh, float throttle, bool isBraking, bool isSkid, bool isHorn) {
    Q_UNUSED(isBraking);
    if (m_muted || m_sfxVolume <= 0 || m_masterVolume <= 0) {
        stopVehicleAudio();
        return;
    }

    const float masterSfx = effectiveSfxVol() * 0.60f;
    updateSingleCarLayers(m_car1IdlePlayer, m_car1IdleOutput,
                          m_car1RacingPlayer, m_car1RacingOutput,
                          rpm, speedKmh, throttle, masterSfx);
    m_vehicleAudioStarted = true;

    if (m_skidPlayer && m_skidOutput) {
        if (isSkid) {
            const float skidVol = std::clamp(speedKmh / 75.0f, 0.30f, 0.90f) * masterSfx;
            m_skidOutput->setVolume(skidVol);
            if (m_skidPlayer->playbackState() != QMediaPlayer::PlayingState) {
                m_skidPlayer->play();
            }
        } else {
            if (m_skidPlayer->playbackState() == QMediaPlayer::PlayingState) {
                m_skidPlayer->stop();
            }
        }
    }

    if (m_hornPlayer && m_hornOutput) {
        if (isHorn) {
            m_hornOutput->setVolume(masterSfx * 0.95f);
            if (m_hornPlayer->playbackState() != QMediaPlayer::PlayingState) {
                m_hornPlayer->play();
            }
        } else {
            if (m_hornPlayer->playbackState() == QMediaPlayer::PlayingState) {
                m_hornPlayer->stop();
            }
        }
    }
}

void AudioManager::stopVehicleAudio() {
    if (m_car1IdlePlayer && m_car1IdlePlayer->playbackState() == QMediaPlayer::PlayingState) m_car1IdlePlayer->stop();
    if (m_car1RacingPlayer && m_car1RacingPlayer->playbackState() == QMediaPlayer::PlayingState) m_car1RacingPlayer->stop();
    if (m_car2IdlePlayer && m_car2IdlePlayer->playbackState() == QMediaPlayer::PlayingState) m_car2IdlePlayer->stop();
    if (m_car2RacingPlayer && m_car2RacingPlayer->playbackState() == QMediaPlayer::PlayingState) m_car2RacingPlayer->stop();
    if (m_skidPlayer && m_skidPlayer->playbackState() == QMediaPlayer::PlayingState) m_skidPlayer->stop();
    if (m_hornPlayer && m_hornPlayer->playbackState() == QMediaPlayer::PlayingState) m_hornPlayer->stop();
    m_vehicleAudioStarted = false;
}
