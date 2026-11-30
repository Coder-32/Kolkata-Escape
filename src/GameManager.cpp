#include "GameManager.h"
#include "Act0System.h"
#include "CheckpointSystem.h"
#include "CutsceneSystem.h"
#include "DamageStateSystem.h"
#include "DialogueSystem.h"
#include "EventScheduler.h"
#include "InvasionDirector.h"
#include "Minimap.h"
#include "MissionSystem.h"
#include "NpcSystem.h"
#include "NpcTaskSystem.h"
#include "PlayerCharacter.h"
#include "RoadObstacleSystem.h"
#include "TrafficSystem.h"
#include "VehicleController.h"
#include "VfxSystem.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QUrl>

GameManager::GameManager(QObject *parent)
    : QObject(parent) {
    QDir().mkpath(QStringLiteral("saves"));
    QDir().mkpath(QStringLiteral("cache"));
    loadSettings();
    refreshSaveSlots();
    refreshBriefingArtUrls();
}

void GameManager::initialize(VehicleController *vehicle, MissionSystem *missions,
                             CheckpointSystem *checkpoints, DialogueSystem *dialogue,
                             CutsceneSystem *cutscenes, EventScheduler *events, Minimap *minimap) {
    m_vehicle = vehicle;
    m_missions = missions;
    m_checkpoints = checkpoints;
    m_dialogue = dialogue;
    m_cutscenes = cutscenes;
    m_events = events;
    m_minimap = minimap;

    if (m_missions) {
        if (m_minimap) m_missions->setMinimap(m_minimap);
        if (m_dialogue) m_missions->setDialogueSystem(m_dialogue);

        connect(m_missions, &MissionSystem::missionStarted, this, [this](const QString &mid, const QString &) {
            if (m_storyActive && m_state == Playing) {
                if (m_checkpoints) m_checkpoints->recordMissionStart(m_vehicle, m_missions, static_cast<int>(m_difficulty));
                if (m_events) {
                    m_events->resetForMission(mid);
                    m_events->notifyMissionState(mid, QStringLiteral("on_start"));
                }
                autosaveCheckpoint();
            }
        });
        connect(m_missions, &MissionSystem::midMissionReached, this, [this](const QString &mid) {
            if (m_storyActive && m_state == Playing) {
                if (m_checkpoints && m_checkpoints->recordMidMission(m_vehicle, m_missions, static_cast<int>(m_difficulty))) {
                    autosaveCheckpoint();
                }
                if (m_events) m_events->notifyMissionState(mid, QStringLiteral("on_mid"));
            }
        });
        connect(m_missions, &MissionSystem::missionCompleted, this, [this](const QString &mid, const QString &) {
            if (m_storyActive && m_events) {
                m_events->notifyMissionState(mid, QStringLiteral("on_complete"));
            }
            if (m_storyActive && mid == QLatin1String("M01_RESCUE_SEN") && m_openingStage == StageM01Active) {
                m_openingStage = StageM01LabArrival;
                m_stageTimer = 0.0f;
                m_showLabBenchReadout = true;
                m_missions->setTimerPaused(true);
                if (m_npcSys) {
                    m_npcSys->commandAlightVehicle(QStringLiteral("prof_sen"), true);
                    m_npcSys->commandNavigateTo(QStringLiteral("prof_sen"), 18.0f, -49.0f, 0.0f);
                }
                if (m_vfx) {
                    m_vfx->spawnSparks(QVector3D(18.0f, 3.2f, -49.0f), QVector3D(0, 1, 0), 20, QColor(80, 235, 255));
                }
                if (m_dialogue) {
                    m_dialogue->playDialogue(QStringLiteral("DLG_M01_LAB_ARRIVAL"), false);
                }
                emit openingStageChanged();
                qInfo() << "[GameManager] M01 arrived at Prajukti Bhavan — starting Signal Processing Lab scene.";
            }
        });
        connect(m_missions, &MissionSystem::missionFailed, this, [this](const QString &, const QString &reason) {
            if (m_storyActive && m_state == Playing) {
                triggerGameOver(reason);
            }
        });
    }

    if (m_vehicle) {
        connect(m_vehicle, &VehicleController::vehicleDestroyed, this, [this]() {
            if (m_storyActive && m_state == Playing) {
                triggerGameOver(QStringLiteral("Vehicle Destroyed"));
            }
        });
    }

    if (m_cutscenes) {
        connect(m_cutscenes, &CutsceneSystem::cutsceneFinished, this, [this](const QString &) {
            if (m_state == Cutscene) {
                m_state = Playing;
                emit stateChanged();
            }
        });
    }

    applyDifficultyToSystems();
}

void GameManager::setPart2Systems(TrafficSystem *traffic, InvasionDirector *invasion,
                                  RoadObstacleSystem *obstacles, VfxSystem *vfx) {
    m_traffic = traffic;
    m_invasion = invasion;
    m_obstacles = obstacles;
    m_vfx = vfx;
}

QString GameManager::timeBadgeText() const {
    if (m_openingStage == StagePeacefulMorningCall1 || m_openingStage == StageSkyFracture) {
        return QStringLiteral("08:12 AM — ATTACK DAY");
    }
    if (m_openingStage == StageEmergencyCall2) {
        return QStringLiteral("08:14 AM — ATTACK BEGINNING");
    }
    if (m_openingStage >= StageM01Active) {
        return QStringLiteral("08:15 AM — ATTACK DAY");
    }
    return QStringLiteral("08:12 AM — FRIDAY");
}

bool GameManager::attackStarted() const {
    return m_openingStage >= StageEmergencyCall2 || m_openingStage == StageNone;
}

void GameManager::tick(float dt) {
    if (m_state == Playing || m_state == ExploreMap) {
        m_playTimeSec += dt;
        emit playTimeChanged();
    }
    if (m_state == Playing && m_storyActive) {
        if (m_difficulty == Easy && m_vehicle) {
            m_vehicle->applyEasyRegen(dt);
        }
        if (m_dialogue) {
            m_dialogue->tick(dt);
        }

        // Part 2 Same-Morning Revised Opening & M01 Progression
        if (m_openingStage == StagePeacefulMorningCall1) {
            if (!m_dialogue || !m_dialogue->active()) {
                m_stageTimer += dt;
                if (m_stageTimer >= 0.8f) {
                    triggerPhaseBSkyFracture();
                    return;
                }
            }
        } else if (m_openingStage == StageEmergencyCall2) {
            if (m_dialogue && m_dialogue->active() &&
                m_dialogue->speaker().contains(QLatin1String("Static")) && !m_cellNetworkUnavailable) {
                m_phoneCallStatus = QStringLiteral("SIGNAL INTERFERENCE • CONNECTION DEGRADING...");
                emit openingStageChanged();
            }
            if (!m_dialogue || !m_dialogue->active()) {
                if (!m_cellNetworkUnavailable) {
                    m_cellNetworkUnavailable = true;
                    m_phoneCallActive = false;
                    m_phoneCallStatus = QStringLiteral("CELLULAR NETWORK UNAVAILABLE — MOBILE CALLS DISABLED");
                    m_stageTimer = 0.0f;
                    emit openingStageChanged();
                    qInfo() << "[GameManager] Phase C cellular network failure triggered.";
                }
                m_stageTimer += dt;
                if (m_stageTimer >= 1.5f) {
                    beginM01RescueMission();
                    return;
                }
            }
        } else if (m_openingStage == StageM01Active) {
            if (m_missions && m_missions->missionId() == QLatin1String("M01_RESCUE_SEN") &&
                m_missions->sequencePhase() == MissionSystem::SeqActiveStep) {
                const float rem = m_missions->timeRemainingSec();
                if (!m_warn60Sent && rem <= 60.0f && rem > 0.0f) {
                    m_warn60Sent = true;
                    if (m_vfx && m_vehicle) {
                        m_vfx->spawnDust(QVector3D(m_vehicle->posX(), m_vehicle->posY(), m_vehicle->posZ()), 1.4f, 12);
                    }
                    if (m_dialogue) {
                        m_dialogue->enqueueLine(QStringLiteral("Emergency Alert"),
                                                QStringLiteral("Ranikuthi grid buckling — under 60 seconds to reach or extract Prof. Sen!"),
                                                3.4f, true);
                    }
                }
                if (!m_warn25Sent && rem <= 25.0f && rem > 0.0f) {
                    m_warn25Sent = true;
                    if (m_vehicle) m_vehicle->shake(0.45f);
                    if (m_dialogue) {
                        m_dialogue->enqueueLine(QStringLiteral("Emergency Alert"),
                                                QStringLiteral("CRITICAL: 25 seconds remaining before collapse isolates the zone!"),
                                                3.2f, true);
                    }
                }
            }
        } else if (m_openingStage == StageM01LabArrival) {
            if (!m_dialogue || !m_dialogue->active()) {
                m_stageTimer += dt;
                if (m_stageTimer >= 1.0f) {
                    m_openingStage = StageM01Complete;
                    m_showLabBenchReadout = false;
                    emit openingStageChanged();
                    saveCurrentSlot();
                    qInfo() << "[GameManager] M01_RESCUE_SEN complete cleanly at Signal Processing Laboratory.";
                }
            }
        }

        if (attackStarted() && m_events && m_vehicle && m_missions && !m_missions->campaignComplete()) {
            m_events->tick(dt, m_vehicle->posX(), -m_vehicle->posZ(), m_missions->missionId());
        }
        if (m_vehicle && m_vehicle->health() <= 0.01f) {
            triggerGameOver(QStringLiteral("Vehicle Destroyed"));
        }
    } else if (m_state == Cutscene && m_cutscenes) {
        m_cutscenes->tick(dt);
    }
}

QString GameManager::difficultyLabel() const {
    switch (m_difficulty) {
    case Easy:   return QStringLiteral("Easy");
    case Hard:   return QStringLiteral("Hard");
    default:     return QStringLiteral("Normal");
    }
}

bool GameManager::hasAnySave() const {
    for (const QVariant &v : m_saveSlots) {
        if (v.toMap().value(QStringLiteral("exists")).toBool()) return true;
    }
    return false;
}

float GameManager::presetShadowFarDriving() const {
    if (m_graphicsPreset <= 0) return 40.0f;
    if (m_graphicsPreset >= 2) return 90.0f;
    return 60.0f;
}

float GameManager::presetShadowFarFreeFly() const {
    if (m_graphicsPreset <= 0) return 80.0f;
    if (m_graphicsPreset >= 2) return 210.0f;
    return 150.0f;
}

float GameManager::presetDensityScale() const {
    if (m_graphicsPreset <= 0) return 0.45f;
    if (m_graphicsPreset >= 2) return 1.0f;
    return 0.75f;
}

bool GameManager::presetAoEnabled() const {
    return m_graphicsPreset >= 1;
}

void GameManager::setGraphicsPreset(int preset) {
    const int clamped = std::clamp(preset, 0, 2);
    if (m_graphicsPreset != clamped) {
        m_graphicsPreset = clamped;
        saveSettings();
        emit settingsChanged();
    }
}

void GameManager::setFovSetting(float fov) {
    const float clamped = std::clamp(fov, 55.0f, 95.0f);
    if (std::abs(m_fovSetting - clamped) > 0.1f) {
        m_fovSetting = clamped;
        saveSettings();
        emit settingsChanged();
    }
}

void GameManager::setMasterVolume(int vol) {
    const int clamped = std::clamp(vol, 0, 100);
    if (m_masterVolume != clamped) {
        m_masterVolume = clamped;
        saveSettings();
        emit settingsChanged();
    }
}

void GameManager::setMusicVolume(int vol) {
    const int clamped = std::clamp(vol, 0, 100);
    if (m_musicVolume != clamped) {
        m_musicVolume = clamped;
        saveSettings();
        emit settingsChanged();
    }
}

void GameManager::setSfxVolume(int vol) {
    const int clamped = std::clamp(vol, 0, 100);
    if (m_sfxVolume != clamped) {
        m_sfxVolume = clamped;
        saveSettings();
        emit settingsChanged();
    }
}

void GameManager::setReduceMotion(bool reduce) {
    if (m_reduceMotion != reduce) {
        m_reduceMotion = reduce;
        saveSettings();
        emit settingsChanged();
    }
}

QString GameManager::slotJsonPath(int slotIndex) const {
    return QStringLiteral("saves/slot_%1.json").arg(std::clamp(slotIndex, 1, 3));
}

QString GameManager::slotThumbPath(int slotIndex) const {
    return QStringLiteral("saves/slot_%1.png").arg(std::clamp(slotIndex, 1, 3));
}

void GameManager::refreshSaveSlots() {
    m_saveSlots.clear();
    for (int s = 1; s <= 3; ++s) {
        QVariantMap m;
        m[QStringLiteral("slot")] = s;
        const QString p = slotJsonPath(s);
        QFile f(p);
        if (f.exists() && f.open(QIODevice::ReadOnly)) {
            const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
            m[QStringLiteral("exists")] = true;
            m[QStringLiteral("act")] = obj.value(QStringLiteral("act")).toString(QStringLiteral("Prologue"));
            m[QStringLiteral("missionId")] = obj.value(QStringLiteral("missionId")).toString(QStringLiteral("M01"));
            m[QStringLiteral("missionTitle")] = obj.value(QStringLiteral("missionTitle")).toString(QStringLiteral("Morning Check-In"));
            m[QStringLiteral("checkpoint")] = obj.value(QStringLiteral("checkpoint")).toInt(0);
            m[QStringLiteral("health")] = obj.value(QStringLiteral("health")).toDouble(100.0);
            m[QStringLiteral("passengers")] = obj.value(QStringLiteral("passengers")).toInt(0);
            const int diff = obj.value(QStringLiteral("difficulty")).toInt(1);
            m[QStringLiteral("difficulty")] = diff;
            m[QStringLiteral("difficultyLabel")] = (diff == 0) ? QStringLiteral("Easy") : ((diff == 2) ? QStringLiteral("Hard") : QStringLiteral("Normal"));
            m[QStringLiteral("playTimeSec")] = obj.value(QStringLiteral("playTimeSec")).toDouble(0.0);
            m[QStringLiteral("timestamp")] = obj.value(QStringLiteral("timestamp")).toString();
            m[QStringLiteral("introSeen")] = obj.value(QStringLiteral("introSeen")).toBool(false);
            const QString tp = slotThumbPath(s);
            m[QStringLiteral("thumbnailUrl")] = QFileInfo::exists(tp) ? QUrl::fromLocalFile(QFileInfo(tp).absoluteFilePath()).toString() : QString();
        } else {
            m[QStringLiteral("exists")] = false;
            m[QStringLiteral("act")] = QStringLiteral("Empty Slot");
            m[QStringLiteral("missionTitle")] = QStringLiteral("No Saved Data");
            m[QStringLiteral("difficultyLabel")] = QStringLiteral("-");
            m[QStringLiteral("playTimeSec")] = 0.0;
            m[QStringLiteral("timestamp")] = QStringLiteral("");
            m[QStringLiteral("thumbnailUrl")] = QString();
        }
        m_saveSlots.append(m);
    }
    emit saveDataChanged();
}

void GameManager::applyDifficultyToSystems() {
    if (m_vehicle) {
        const float scale = (m_difficulty == Easy) ? 0.5f : ((m_difficulty == Hard) ? 1.5f : 1.0f);
        m_vehicle->setDamageDifficultyScale(scale);
    }
    if (m_missions) {
        m_missions->setDifficulty(static_cast<int>(m_difficulty));
    }
    if (m_events) {
        m_events->setDifficulty(static_cast<int>(m_difficulty));
    }
}

void GameManager::startNewGame(int slotIndex, int difficultyLevel) {
    m_activeSlot = std::clamp(slotIndex, 1, 3);
    m_difficulty = static_cast<Difficulty>(std::clamp(difficultyLevel, 0, 2));
    m_storyActive = true;
    m_introSeen = false;
    m_playTimeSec = 0.0f;

    if (m_vehicle) {
        m_vehicle->repairVehicle();
        m_vehicle->resetToRoad();
    }
    if (m_playerChar) {
        m_playerChar->forceReturnToCarImmediate();
    }
    if (m_npcSys && m_vehicle) {
        m_npcSys->spawnDefaultStoryCast(m_vehicle->posX(), m_vehicle->posZ());
        m_npcSys->spawnNpc(QStringLiteral("prof_sen"), QStringLiteral("Professor Sen"),
                           QStringLiteral("Signal Processing Prof."),
                           -1917.6f, 1638.5f, QColor(QStringLiteral("#E2E8F0")), false, true);
        if (auto *sen = m_npcSys->findNpc(QStringLiteral("prof_sen"))) {
            sen->hairColor = QColor(QStringLiteral("#E5E7EB"));
            sen->pantsColor = QColor(QStringLiteral("#334155"));
            sen->badgeColor = QColor(QStringLiteral("#FBBF24"));
        }
    }
    if (m_taskSys) {
        m_taskSys->resetAllTasks();
    }
    if (m_dialogue) m_dialogue->clear();
    if (m_events) m_events->clearOverrides();
    if (m_checkpoints) m_checkpoints->clear();
    if (m_traffic) {
        m_traffic->setEmergencyState(TrafficSystem::EmergencyNormal);
    }
    if (m_damage) {
        m_damage->setActLevel(-1);
    }
    if (m_vfx) {
        m_vfx->clearAll();
        m_vfx->setVeilGameplayEnabled(false);
    }
    if (m_obstacles) {
        m_obstacles->resetAllObstacles();
    }
    if (m_missions) {
        m_missions->restartCampaign();
        m_missions->setTimerPaused(true);
        m_missions->setSequencePhase(MissionSystem::SeqIdle);
        m_missions->setDynamicBlockedEdges({});
    }
    applyDifficultyToSystems();

    // Part 2 Revised Same-Morning Opening: Start live 08:12 AM morning at JU Gate 3 with Prof. Sen's 1st call
    m_openingStage = StagePeacefulMorningCall1;
    m_cellNetworkUnavailable = false;
    m_phoneCallActive = true;
    m_phoneCallStatus = QStringLiteral("CONNECTED • PROF. SEN (08:12 AM)");
    m_showLabBenchReadout = false;
    m_stageTimer = 0.0f;
    m_warn60Sent = false;
    m_warn25Sent = false;
    m_introSeen = false;

    m_state = Playing;
    if (m_dialogue) {
        m_dialogue->playDialogue(QStringLiteral("DLG_PHASE_A_CALL1"), false);
    }
    saveCurrentSlot();
    emit saveDataChanged();
    emit openingStageChanged();
    emit stateChanged();
    qInfo() << "[GameManager] New Game started (Phase A: 08:12 AM Morning + 1st Call) | Slot:" << m_activeSlot << "| Difficulty:" << difficultyLabel();
}

bool GameManager::continueSlot(int slotIndex) {
    const QString p = slotJsonPath(slotIndex);
    QFile f(p);
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) return false;

    const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
    m_activeSlot = std::clamp(slotIndex, 1, 3);
    m_difficulty = static_cast<Difficulty>(std::clamp(obj.value(QStringLiteral("difficulty")).toInt(1), 0, 2));
    m_playTimeSec = static_cast<float>(obj.value(QStringLiteral("playTimeSec")).toDouble(0.0));
    m_introSeen = obj.value(QStringLiteral("introSeen")).toBool(true);
    m_storyActive = true;

    if (m_dialogue) m_dialogue->clear();
    if (m_events) m_events->clearOverrides();

    if (m_damage && obj.contains(QStringLiteral("damageState"))) {
        m_damage->fromJson(obj.value(QStringLiteral("damageState")).toObject());
    }
    if (m_checkpoints && obj.contains(QStringLiteral("checkpointData"))) {
        m_checkpoints->fromJson(obj.value(QStringLiteral("checkpointData")).toObject());
    } else if (m_checkpoints) {
        m_checkpoints->clear();
    }

    if (m_missions) {
        m_missions->restartCampaign();
        m_missions->setPassengersCount(obj.value(QStringLiteral("passengers")).toInt(0));
        const QString savedMid = obj.value(QStringLiteral("missionId")).toString();
        if (savedMid.isEmpty() || !m_missions->activateMissionById(savedMid, true)) {
            const int cp = obj.value(QStringLiteral("checkpoint")).toInt(0);
            for (int i = 0; i < cp; ++i) {
                m_missions->skipCurrentMission();
            }
        }
    }
    if (m_vehicle) {
        m_vehicle->repairVehicle();
        if (obj.contains(QStringLiteral("posX")) && obj.contains(QStringLiteral("posZ"))) {
            const float px = static_cast<float>(obj.value(QStringLiteral("posX")).toDouble(-138.4));
            const float py = static_cast<float>(obj.value(QStringLiteral("posY")).toDouble(0.0));
            const float pz = static_cast<float>(obj.value(QStringLiteral("posZ")).toDouble(-174.0));
            const float yaw = static_cast<float>(obj.value(QStringLiteral("yawDeg")).toDouble(-158.8));
            m_vehicle->teleportToPose(px, py, pz, yaw);
        } else {
            m_vehicle->resetToRoad();
        }
        const float hp = static_cast<float>(obj.value(QStringLiteral("health")).toDouble(100.0));
        const QJsonArray z = obj.value(QStringLiteral("zoneDamage")).toArray();
        const float fD = z.size() > 0 ? static_cast<float>(z[0].toDouble(0.0)) : 0.0f;
        const float rD = z.size() > 1 ? static_cast<float>(z[1].toDouble(0.0)) : 0.0f;
        const float lD = z.size() > 2 ? static_cast<float>(z[2].toDouble(0.0)) : 0.0f;
        const float riD = z.size() > 3 ? static_cast<float>(z[3].toDouble(0.0)) : 0.0f;
        const float minHp = CheckpointSystem::minRestoreHealthForDifficulty(static_cast<int>(m_difficulty));
        m_vehicle->setHealthAndZones(std::max(hp, minHp), fD, rD, lD, riD);
    }
    applyDifficultyToSystems();
    if (m_playerChar) {
        if (obj.contains(QStringLiteral("characterState"))) {
            m_playerChar->fromJson(obj.value(QStringLiteral("characterState")).toObject());
        } else {
            m_playerChar->forceReturnToCarImmediate();
        }
    }
    if (m_npcSys) {
        if (obj.contains(QStringLiteral("npcState"))) {
            m_npcSys->fromJson(obj.value(QStringLiteral("npcState")).toObject());
        } else if (m_vehicle) {
            m_npcSys->spawnDefaultStoryCast(m_vehicle->posX(), m_vehicle->posZ());
        }
    }
    if (m_taskSys) {
        if (obj.contains(QStringLiteral("taskState"))) {
            m_taskSys->fromJson(obj.value(QStringLiteral("taskState")).toObject());
        } else {
            m_taskSys->resetAllTasks();
        }
    }
    if (m_checkpoints && !m_checkpoints->hasCheckpoint()) {
        m_checkpoints->recordMissionStart(m_vehicle, m_missions, static_cast<int>(m_difficulty));
    }

    m_state = Playing;
    emit saveDataChanged();
    emit stateChanged();
    qInfo() << "[GameManager] Loaded Slot" << m_activeSlot << "| Difficulty:" << difficultyLabel();
    return true;
}

bool GameManager::saveCurrentSlot() {
    if (!m_storyActive) return false;
    QDir().mkpath(QStringLiteral("saves"));

    QJsonObject obj;
    obj[QStringLiteral("slot")] = m_activeSlot;
    obj[QStringLiteral("difficulty")] = static_cast<int>(m_difficulty);
    obj[QStringLiteral("playTimeSec")] = static_cast<double>(m_playTimeSec);
    obj[QStringLiteral("timestamp")] = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd hh:mm"));
    obj[QStringLiteral("introSeen")] = m_introSeen;
    obj[QStringLiteral("act")] = m_missions ? m_missions->actName() : QStringLiteral("Prologue");
    obj[QStringLiteral("missionId")] = m_missions ? m_missions->missionId() : QStringLiteral("M01");
    obj[QStringLiteral("missionTitle")] = m_missions ? m_missions->missionTitle() : QStringLiteral("Morning Check-In");
    obj[QStringLiteral("checkpoint")] = m_missions ? m_missions->missionIndex() : 0;
    obj[QStringLiteral("passengers")] = m_missions ? m_missions->passengersCount() : 0;
    if (m_damage) {
        obj[QStringLiteral("damageState")] = m_damage->toJson();
    }
    if (m_checkpoints && m_checkpoints->hasCheckpoint()) {
        obj[QStringLiteral("checkpointData")] = m_checkpoints->toJson();
    }
    if (m_playerChar) {
        obj[QStringLiteral("characterState")] = m_playerChar->toJson();
    }
    if (m_npcSys) {
        obj[QStringLiteral("npcState")] = m_npcSys->toJson();
    }
    if (m_taskSys) {
        obj[QStringLiteral("taskState")] = m_taskSys->toJson();
    }

    if (m_vehicle) {
        obj[QStringLiteral("health")] = static_cast<double>(m_vehicle->health());
        obj[QStringLiteral("posX")] = static_cast<double>(m_vehicle->posX());
        obj[QStringLiteral("posY")] = static_cast<double>(m_vehicle->posY());
        obj[QStringLiteral("posZ")] = static_cast<double>(m_vehicle->posZ());
        obj[QStringLiteral("yawDeg")] = static_cast<double>(m_vehicle->yawDeg());
        QJsonArray zones;
        zones.append(static_cast<double>(m_vehicle->frontDamage()));
        zones.append(static_cast<double>(m_vehicle->rearDamage()));
        zones.append(static_cast<double>(m_vehicle->leftDamage()));
        zones.append(static_cast<double>(m_vehicle->rightDamage()));
        obj[QStringLiteral("zoneDamage")] = zones;
    }

    QFile f(slotJsonPath(m_activeSlot));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    f.close();

    emit requestSlotThumbnailCapture();
    refreshSaveSlots();
    qInfo() << "[GameManager] Saved Slot" << m_activeSlot << "to" << slotJsonPath(m_activeSlot);
    return true;
}

void GameManager::autosaveCheckpoint() {
    if (m_storyActive && m_state == Playing) {
        saveCurrentSlot();
    }
}

void GameManager::captureSlotThumbnail(const QImage &grabbedImage) {
    if (grabbedImage.isNull()) return;
    QDir().mkpath(QStringLiteral("saves"));
    const QImage thumb = grabbedImage.scaled(320, 180, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    thumb.save(slotThumbPath(m_activeSlot), "PNG");
    refreshSaveSlots();
}

void GameManager::startExploreMap(const QString &locationId) {
    m_storyActive = false;
    m_openingStage = StageNone;
    m_cellNetworkUnavailable = false;
    m_phoneCallActive = false;
    m_showLabBenchReadout = false;
    m_state = ExploreMap;
    if (m_act0) m_act0->stopAct0();
    if (m_traffic) m_traffic->setEmergencyState(TrafficSystem::EmergencyNormal);
    if (m_damage) m_damage->setActLevel(-1);
    if (m_obstacles) m_obstacles->resetAllObstacles();
    if (m_missions) m_missions->setDynamicBlockedEdges({});
    if (m_dialogue) m_dialogue->clear();
    if (m_events) m_events->clearOverrides();
    if (m_minimap) m_minimap->cancelRoute();
    if (m_vehicle) {
        m_vehicle->repairVehicle();
        m_vehicle->gateController()->forceOpen();
    }
    if (m_playerChar) {
        m_playerChar->forceReturnToCarImmediate();
    }
    if (m_npcSys && m_vehicle) {
        m_npcSys->spawnDefaultStoryCast(-130.0f, -155.0f);
    }
    if (m_taskSys) {
        m_taskSys->resetAllTasks();
    }
    emit sandboxResetRequested();
    emit stateChanged();

    if (locationId == QLatin1String("ju_gate")) {
        emit exploreLocationRequested(-130.0f, 30.0f, -155.0f, -162.0f, -12.0f);
    } else if (locationId == QLatin1String("8b_terminal")) {
        emit exploreLocationRequested(-86.0f, 32.0f, 115.0f, -15.0f, -16.0f);
    } else if (locationId == QLatin1String("jadavpur_station")) {
        emit exploreLocationRequested(345.0f, 38.0f, 180.0f, 65.0f, -18.0f);
    } else if (locationId == QLatin1String("lake")) {
        emit exploreLocationRequested(-1350.0f, 55.0f, -1080.0f, 130.0f, -18.0f);
    } else if (locationId == QLatin1String("gariahat")) {
        emit exploreLocationRequested(-590.0f, 65.0f, -3060.0f, 165.0f, -20.0f);
    }
    qInfo() << "[GameManager] Explore Map started at:" << locationId;
}

void GameManager::pauseGame() {
    if (m_state == Playing || m_state == ExploreMap) {
        m_prePauseState = m_state;
        m_state = Paused;
        emit stateChanged();
    }
}

void GameManager::resumeGame() {
    if (m_state == Paused) {
        m_state = m_prePauseState;
        emit stateChanged();
        emit menuSoundRequested(QStringLiteral("game_resume"));
    }
}

void GameManager::triggerGameOver(const QString &reason) {
    if (m_state == GameOver) return;
    m_gameOverReason = reason.isEmpty() ? QStringLiteral("Mission Failed") : reason;
    if (m_vehicle) m_vehicle->resetInputs();
    m_state = GameOver;
    emit stateChanged();
    emit menuSoundRequested(QStringLiteral("game_over"));
    qWarning() << "[GameManager] GAME OVER:" << m_gameOverReason;
}

void GameManager::startCutscene(const QString &cutsceneId) {
    if (!m_cutscenes) return;
    if (m_cutscenes->playCutscene(cutsceneId)) {
        if (m_vehicle) m_vehicle->resetInputs();
        m_state = Cutscene;
        emit stateChanged();
    }
}

void GameManager::restartFromCheckpoint() {
    if (m_storyActive) {
        if (m_openingStage == StageM01Active || m_missions->missionId() == QLatin1String("M01_RESCUE_SEN")) {
            m_openingStage = StageM01Active;
            m_warn60Sent = false;
            m_warn25Sent = false;
            m_showLabBenchReadout = false;
            if (m_vehicle) {
                m_vehicle->repairVehicle();
                m_vehicle->resetToRoad();
            }
            if (m_playerChar) m_playerChar->forceReturnToCarImmediate();
            if (m_npcSys && m_vehicle) {
                m_npcSys->spawnDefaultStoryCast(m_vehicle->posX(), m_vehicle->posZ());
                m_npcSys->spawnNpc(QStringLiteral("prof_sen"), QStringLiteral("Professor Sen"),
                                   QStringLiteral("Signal Processing Prof."),
                                   -1917.6f, 1638.5f, QColor(QStringLiteral("#E2E8F0")), false, true);
                if (auto *sen = m_npcSys->findNpc(QStringLiteral("prof_sen"))) {
                    sen->hairColor = QColor(QStringLiteral("#E5E7EB"));
                    sen->pantsColor = QColor(QStringLiteral("#334155"));
                    sen->badgeColor = QColor(QStringLiteral("#FBBF24"));
                }
            }
            if (m_obstacles) m_obstacles->resetAllObstacles();
            beginM01RescueMission();
            m_state = Playing;
            emit openingStageChanged();
            emit stateChanged();
            return;
        }
        if (m_checkpoints && m_checkpoints->hasCheckpoint()) {
            m_checkpoints->respawnAtCheckpoint(m_vehicle, m_missions, static_cast<int>(m_difficulty));
            if (m_dialogue) m_dialogue->clear();
            if (m_events && m_missions) m_events->resetForMission(m_missions->missionId());
            m_state = Playing;
            emit stateChanged();
        } else {
            continueSlot(m_activeSlot);
        }
    } else if (m_vehicle) {
        m_vehicle->repairVehicle();
        m_vehicle->resetToRoad();
        m_state = ExploreMap;
        emit stateChanged();
    }
}

void GameManager::returnToMainMenu() {
    if (m_storyActive) {
        saveCurrentSlot();
    }
    if (m_act0) m_act0->stopAct0();
    if (m_traffic) m_traffic->setEmergencyState(TrafficSystem::EmergencyNormal);
    if (m_damage) m_damage->setActLevel(-1);
    if (m_dialogue) m_dialogue->clear();
    if (m_events) m_events->clearOverrides();
    if (m_minimap) m_minimap->cancelRoute();
    if (m_playerChar) m_playerChar->forceReturnToCarImmediate();
    emit sandboxResetRequested();
    m_storyActive = false;
    m_openingStage = StageNone;
    m_cellNetworkUnavailable = false;
    m_phoneCallActive = false;
    m_showLabBenchReadout = false;
    m_state = MainMenu;
    emit openingStageChanged();
    emit stateChanged();
    qInfo() << "[GameManager] Returned to Main Menu";
}

void GameManager::triggerPhaseBSkyFracture() {
    m_openingStage = StageSkyFracture;
    m_phoneCallActive = false;
    m_phoneCallStatus.clear();
    m_stageTimer = 0.0f;
    m_introPhase = IntroBaking;
    m_state = StoryIntro;
    emit openingStageChanged();
    emit introPhaseChanged();
    emit stateChanged();
    emit phaseBSkyFractureRequested();
    qInfo() << "[GameManager] Phase B: Reusing existing IncidentPlayer sky-fracture sequence!";
}

void GameManager::onSkyFractureFinished() {
    if (m_openingStage == StageSkyFracture) {
        m_openingStage = StageEmergencyCall2;
        m_stageTimer = 0.0f;
        m_cellNetworkUnavailable = false;
        m_phoneCallActive = true;
        m_phoneCallStatus = QStringLiteral("URGENT CALL • PROF. SEN (RANIKUTHI)");
        m_introSeen = true;

        if (m_traffic) m_traffic->setEmergencyState(TrafficSystem::CityUnderAttack);
        if (m_damage) m_damage->setActLevel(1);
        if (m_vfx) m_vfx->setVeilGameplayEnabled(true);
        if (m_obstacles && m_missions) {
            m_obstacles->resetAllObstacles();
            m_missions->setDynamicBlockedEdges(m_obstacles->blockedEdges());
        }
        if (m_dialogue) {
            m_dialogue->clear();
            m_dialogue->playDialogue(QStringLiteral("DLG_PHASE_C_CALL2"), false);
        }

        m_state = Playing;
        emit openingStageChanged();
        emit stateChanged();
        qInfo() << "[GameManager] Phase C: Emergency evacuation active + 2nd Urgent Call from Ranikuthi.";
    } else if (m_state == StoryIntro) {
        setIntroPhase(IntroBriefing);
    }
}

void GameManager::skipPhoneCallAndAdvance() {
    if (m_dialogue) m_dialogue->clear();
    if (m_openingStage == StagePeacefulMorningCall1) {
        triggerPhaseBSkyFracture();
    } else if (m_openingStage == StageEmergencyCall2) {
        m_cellNetworkUnavailable = true;
        m_phoneCallActive = false;
        m_phoneCallStatus = QStringLiteral("CELLULAR NETWORK UNAVAILABLE — MOBILE CALLS DISABLED");
        beginM01RescueMission();
    } else if (m_openingStage == StageM01LabArrival) {
        m_openingStage = StageM01Complete;
        m_showLabBenchReadout = false;
        emit openingStageChanged();
    }
}

void GameManager::beginM01RescueMission() {
    m_openingStage = StageM01Active;
    m_introSeen = true;
    m_phoneCallActive = false;
    m_cellNetworkUnavailable = true;
    m_phoneCallStatus = QStringLiteral("CELLULAR NETWORK UNAVAILABLE — MOBILE CALLS DISABLED");
    m_warn60Sent = false;
    m_warn25Sent = false;
    m_state = Playing;

    if (m_traffic) m_traffic->setEmergencyState(TrafficSystem::CityUnderAttack);
    if (m_damage) m_damage->setActLevel(1);
    if (m_vfx) m_vfx->setVeilGameplayEnabled(true);
    if (m_npcSys && !m_npcSys->findNpc(QStringLiteral("prof_sen"))) {
        m_npcSys->spawnNpc(QStringLiteral("prof_sen"), QStringLiteral("Professor Sen"),
                           QStringLiteral("Signal Processing Prof."),
                           -1917.6f, 1638.5f, QColor(QStringLiteral("#E2E8F0")), false, true);
        if (auto *sen = m_npcSys->findNpc(QStringLiteral("prof_sen"))) {
            sen->hairColor = QColor(QStringLiteral("#E5E7EB"));
            sen->pantsColor = QColor(QStringLiteral("#334155"));
            sen->badgeColor = QColor(QStringLiteral("#FBBF24"));
        }
    }
    if (m_missions) {
        m_missions->activateMissionById(QStringLiteral("M01_RESCUE_SEN"), true);
        if (m_obstacles) {
            m_missions->setDynamicBlockedEdges(m_obstacles->blockedEdges());
        }
        m_missions->setTimerPaused(false);
        m_missions->setSequencePhase(MissionSystem::SeqActiveStep);
    }
    if (m_checkpoints && m_missions) {
        m_checkpoints->recordMissionStart(m_vehicle, m_missions, static_cast<int>(m_difficulty));
    }
    if (m_events && m_missions) {
        m_events->resetForMission(m_missions->missionId());
        m_events->notifyMissionState(m_missions->missionId(), QStringLiteral("on_start"));
    }
    if (m_dialogue) {
        m_dialogue->playDialogue(QStringLiteral("DLG_M01_START"), true);
    }
    saveCurrentSlot();
    emit openingStageChanged();
    emit stateChanged();
    qInfo() << "[GameManager] M01_RESCUE_SEN active (Emergency Evacuation + In-Car Winch + Timer Active).";
}

void GameManager::dismissLabCompletion() {
    if (m_openingStage == StageM01Complete) {
        m_openingStage = StageNone;
        emit openingStageChanged();
        returnToMainMenu();
    }
}

void GameManager::setIntroPhase(int phase) {
    const IntroPhase next = static_cast<IntroPhase>(std::clamp(phase, 0, 3));
    if (m_introPhase != next) {
        m_introPhase = next;
        emit introPhaseChanged();
    }
}

void GameManager::finishBriefingAndStartPrologue() {
    m_introSeen = true;
    m_state = Playing;
    if (m_storyActive && m_missions) {
        if (m_act0) {
            m_act0->startAct0();
        } else {
            m_missions->beginPrologueSequence();
        }
        if (m_checkpoints) {
            m_checkpoints->recordMissionStart(m_vehicle, m_missions, static_cast<int>(m_difficulty));
        }
        if (m_events) {
            m_events->resetForMission(m_missions->missionId());
            m_events->notifyMissionState(m_missions->missionId(), QStringLiteral("on_start"));
        }
        saveCurrentSlot();
    }
    emit stateChanged();
    qInfo() << "[GameManager] Prologue started at JU Gate 3 (no markers until first Mission Card)!";
}

void GameManager::replayIntroCinematic(bool forceRebake) {
    m_introPhase = IntroSlides;
    m_state = StoryIntro;
    emit introPhaseChanged();
    emit stateChanged();
    emit newIntroRequested(forceRebake);
}

void GameManager::emitMenuSound(const QString &eventName) {
    emit menuSoundRequested(eventName);
}

void GameManager::refreshBriefingArtUrls() {
    m_briefingArtUrls.clear();
    const QString custom = QStringLiteral("assets/story_intro.png");
    if (QFileInfo::exists(custom)) {
        m_briefingArtUrls.append(QUrl::fromLocalFile(QFileInfo(custom).absoluteFilePath()).toString());
    } else {
        for (int i = 1; i <= 3; ++i) {
            const QString p = QStringLiteral("cache/intro_art_%1.png").arg(i);
            if (QFileInfo::exists(p)) {
                m_briefingArtUrls.append(QUrl::fromLocalFile(QFileInfo(p).absoluteFilePath()).toString());
            }
        }
    }
    emit briefingArtChanged();
}

void GameManager::captureBriefingArt(int index, const QImage &grabbedImage) {
    if (grabbedImage.isNull() || index < 1 || index > 3) return;
    QDir().mkpath(QStringLiteral("cache"));

    QImage graded = grabbedImage.scaled(1280, 720, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QPainter p(&graded);
    p.setRenderHint(QPainter::Antialiasing, true);

    // Subtle colour grade tint & cinematic vignette
    if (index == 1) {
        p.fillRect(graded.rect(), QColor(255, 200, 120, 24));
    } else if (index == 2) {
        p.fillRect(graded.rect(), QColor(255, 110, 40, 38));
    } else {
        p.fillRect(graded.rect(), QColor(180, 55, 35, 36));
    }
    QRadialGradient vig(graded.width() * 0.5, graded.height() * 0.5, graded.width() * 0.68);
    vig.setColorAt(0.45, QColor(0, 0, 0, 0));
    vig.setColorAt(1.0,  QColor(0, 0, 0, 175));
    p.fillRect(graded.rect(), vig);
    p.end();

    const QString outPath = QStringLiteral("cache/intro_art_%1.png").arg(index);
    graded.save(outPath, "PNG");
    refreshBriefingArtUrls();
    qInfo() << "[GameManager] Saved graded key art still:" << outPath;
}

void GameManager::loadSettings() {
    QFile f(QStringLiteral("saves/settings.json"));
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) return;
    const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
    m_graphicsPreset = std::clamp(obj.value(QStringLiteral("graphicsPreset")).toInt(1), 0, 2);
    m_fovSetting = std::clamp(static_cast<float>(obj.value(QStringLiteral("fov")).toDouble(68.0)), 55.0f, 95.0f);
    m_masterVolume = std::clamp(obj.value(QStringLiteral("masterVolume")).toInt(85), 0, 100);
    m_musicVolume = std::clamp(obj.value(QStringLiteral("musicVolume")).toInt(75), 0, 100);
    m_sfxVolume = std::clamp(obj.value(QStringLiteral("sfxVolume")).toInt(85), 0, 100);
    m_reduceMotion = obj.value(QStringLiteral("reduceMotion")).toBool(false);
}

void GameManager::saveSettings() {
    QDir().mkpath(QStringLiteral("saves"));
    QJsonObject obj;
    obj[QStringLiteral("graphicsPreset")] = m_graphicsPreset;
    obj[QStringLiteral("fov")] = static_cast<double>(m_fovSetting);
    obj[QStringLiteral("masterVolume")] = m_masterVolume;
    obj[QStringLiteral("musicVolume")] = m_musicVolume;
    obj[QStringLiteral("sfxVolume")] = m_sfxVolume;
    obj[QStringLiteral("reduceMotion")] = m_reduceMotion;
    QFile f(QStringLiteral("saves/settings.json"));
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
        f.close();
    }
}
