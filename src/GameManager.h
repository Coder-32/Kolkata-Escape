#pragma once

#include <QImage>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class CheckpointSystem;
class CutsceneSystem;
class DamageStateSystem;
class DialogueSystem;
class EventScheduler;
class Minimap;
class MissionSystem;
class VehicleController;
class Act0System;
class PlayerCharacter;
class NpcSystem;
class NpcTaskSystem;
class TrafficSystem;
class InvasionDirector;
class RoadObstacleSystem;
class VfxSystem;

class GameManager : public QObject {
    Q_OBJECT

    Q_PROPERTY(int state READ state NOTIFY stateChanged)
    Q_PROPERTY(int introPhase READ introPhase NOTIFY introPhaseChanged)
    Q_PROPERTY(int activeSlot READ activeSlot NOTIFY saveDataChanged)
    Q_PROPERTY(int difficulty READ difficulty NOTIFY saveDataChanged)
    Q_PROPERTY(QString difficultyLabel READ difficultyLabel NOTIFY saveDataChanged)
    Q_PROPERTY(bool storyActive READ storyActive NOTIFY stateChanged)
    Q_PROPERTY(float playTimeSec READ playTimeSec NOTIFY playTimeChanged)
    Q_PROPERTY(QVariantList saveSlots READ saveSlots NOTIFY saveDataChanged)
    Q_PROPERTY(bool hasAnySave READ hasAnySave NOTIFY saveDataChanged)
    Q_PROPERTY(QString versionString READ versionString CONSTANT)

    // Settings
    Q_PROPERTY(int graphicsPreset READ graphicsPreset WRITE setGraphicsPreset NOTIFY settingsChanged)
    Q_PROPERTY(float fovSetting READ fovSetting WRITE setFovSetting NOTIFY settingsChanged)
    Q_PROPERTY(int masterVolume READ masterVolume WRITE setMasterVolume NOTIFY settingsChanged)
    Q_PROPERTY(int musicVolume READ musicVolume WRITE setMusicVolume NOTIFY settingsChanged)
    Q_PROPERTY(int sfxVolume READ sfxVolume WRITE setSfxVolume NOTIFY settingsChanged)
    Q_PROPERTY(bool reduceMotion READ reduceMotion WRITE setReduceMotion NOTIFY settingsChanged)
    Q_PROPERTY(bool difficultyLocked READ difficultyLocked NOTIFY stateChanged)

    // Computed graphics preset parameters (60+ FPS)
    Q_PROPERTY(float presetShadowFarDriving READ presetShadowFarDriving NOTIFY settingsChanged)
    Q_PROPERTY(float presetShadowFarFreeFly READ presetShadowFarFreeFly NOTIFY settingsChanged)
    Q_PROPERTY(float presetDensityScale READ presetDensityScale NOTIFY settingsChanged)
    Q_PROPERTY(bool presetAoEnabled READ presetAoEnabled NOTIFY settingsChanged)

    // Key art paths for Briefing Screen
    Q_PROPERTY(QVariantList briefingArtUrls READ briefingArtUrls NOTIFY briefingArtChanged)
    Q_PROPERTY(QString gameOverReason READ gameOverReason NOTIFY stateChanged)

    // Part 2: Same-morning revised opening & M01 Rescue Prof. Sen state
    Q_PROPERTY(int openingStage READ openingStage NOTIFY openingStageChanged)
    Q_PROPERTY(QString timeBadgeText READ timeBadgeText NOTIFY openingStageChanged)
    Q_PROPERTY(bool attackStarted READ attackStarted NOTIFY openingStageChanged)
    Q_PROPERTY(bool cellNetworkUnavailable READ cellNetworkUnavailable NOTIFY openingStageChanged)
    Q_PROPERTY(bool phoneCallsDisabled READ phoneCallsDisabled NOTIFY openingStageChanged)
    Q_PROPERTY(bool phoneCallActive READ phoneCallActive NOTIFY openingStageChanged)
    Q_PROPERTY(QString phoneCallStatus READ phoneCallStatus NOTIFY openingStageChanged)
    Q_PROPERTY(bool showLabBenchReadout READ showLabBenchReadout NOTIFY openingStageChanged)

public:
    enum GameState {
        MainMenu = 0,
        ExploreMap = 1,
        StoryIntro = 2,
        Playing = 3,
        Paused = 4,
        Cutscene = 5,
        Dialogue = 6,
        GameOver = 7,
        LevelComplete = 8,
        Ending = 9
    };
    Q_ENUM(GameState)

    enum IntroPhase {
        IntroSlides = 0,
        IntroBaking = 1,
        IntroIncident = 2,
        IntroBriefing = 3
    };
    Q_ENUM(IntroPhase)

    enum Difficulty {
        Easy = 0,
        Normal = 1,
        Hard = 2
    };
    Q_ENUM(Difficulty)

    enum OpeningStage {
        StageNone = 0,
        StagePeacefulMorningCall1 = 1,
        StageSkyFracture = 2,
        StageEmergencyCall2 = 3,
        StageM01Active = 4,
        StageM01LabArrival = 5,
        StageM01Complete = 6
    };
    Q_ENUM(OpeningStage)

    explicit GameManager(QObject *parent = nullptr);

    void initialize(VehicleController *vehicle, MissionSystem *missions,
                    CheckpointSystem *checkpoints = nullptr,
                    DialogueSystem *dialogue = nullptr,
                    CutsceneSystem *cutscenes = nullptr,
                    EventScheduler *events = nullptr,
                    Minimap *minimap = nullptr);
    void setDamageAndAct0(DamageStateSystem *dmg, Act0System *act0) { m_damage = dmg; m_act0 = act0; }
    void setCharacterSystems(PlayerCharacter *player, NpcSystem *npcs, NpcTaskSystem *tasks) {
        m_playerChar = player;
        m_npcSys = npcs;
        m_taskSys = tasks;
    }
    void setPart2Systems(TrafficSystem *traffic, InvasionDirector *invasion,
                         RoadObstacleSystem *obstacles, VfxSystem *vfx);
    Q_INVOKABLE void tick(float dt);

    int openingStage() const { return static_cast<int>(m_openingStage); }
    QString timeBadgeText() const;
    bool attackStarted() const;
    bool cellNetworkUnavailable() const { return m_cellNetworkUnavailable; }
    bool phoneCallsDisabled() const { return m_cellNetworkUnavailable; }
    bool phoneCallActive() const { return m_phoneCallActive; }
    QString phoneCallStatus() const { return m_phoneCallStatus; }
    bool showLabBenchReadout() const { return m_showLabBenchReadout; }

    Q_INVOKABLE void onSkyFractureFinished();
    Q_INVOKABLE void skipPhoneCallAndAdvance();
    Q_INVOKABLE void triggerPhaseBSkyFracture();
    Q_INVOKABLE void beginM01RescueMission();
    Q_INVOKABLE void dismissLabCompletion();

    int state() const { return static_cast<int>(m_state); }
    int introPhase() const { return static_cast<int>(m_introPhase); }
    int activeSlot() const { return m_activeSlot; }
    int difficulty() const { return static_cast<int>(m_difficulty); }
    QString difficultyLabel() const;
    bool storyActive() const { return m_storyActive; }
    float playTimeSec() const { return m_playTimeSec; }
    QVariantList saveSlots() const { return m_saveSlots; }
    bool hasAnySave() const;
    QString versionString() const { return QStringLiteral("v0.5.0"); }

    int graphicsPreset() const { return m_graphicsPreset; }
    void setGraphicsPreset(int preset);
    float fovSetting() const { return m_fovSetting; }
    void setFovSetting(float fov);
    int masterVolume() const { return m_masterVolume; }
    void setMasterVolume(int vol);
    int musicVolume() const { return m_musicVolume; }
    void setMusicVolume(int vol);
    int sfxVolume() const { return m_sfxVolume; }
    void setSfxVolume(int vol);
    bool reduceMotion() const { return m_reduceMotion; }
    void setReduceMotion(bool reduce);
    bool difficultyLocked() const { return m_storyActive; }

    float presetShadowFarDriving() const;
    float presetShadowFarFreeFly() const;
    float presetDensityScale() const;
    bool presetAoEnabled() const;
    QVariantList briefingArtUrls() const { return m_briefingArtUrls; }

    Q_INVOKABLE void refreshSaveSlots();
    Q_INVOKABLE void startNewGame(int slotIndex, int difficultyLevel);
    Q_INVOKABLE bool continueSlot(int slotIndex);
    Q_INVOKABLE bool saveCurrentSlot();
    Q_INVOKABLE void autosaveCheckpoint();
    Q_INVOKABLE void startExploreMap(const QString &locationId);
    Q_INVOKABLE void pauseGame();
    Q_INVOKABLE void resumeGame();
    Q_INVOKABLE void triggerGameOver(const QString &reason);
    Q_INVOKABLE void startCutscene(const QString &cutsceneId);
    Q_INVOKABLE void restartFromCheckpoint();
    Q_INVOKABLE void returnToMainMenu();
    QString gameOverReason() const { return m_gameOverReason; }
    Q_INVOKABLE void setIntroPhase(int phase);
    Q_INVOKABLE void finishBriefingAndStartPrologue();
    Q_INVOKABLE void replayIntroCinematic(bool forceRebake = false);
    Q_INVOKABLE void emitMenuSound(const QString &eventName);
    Q_INVOKABLE void captureBriefingArt(int index, const QImage &grabbedImage);
    Q_INVOKABLE void captureSlotThumbnail(const QImage &grabbedImage);

signals:
    void stateChanged();
    void introPhaseChanged();
    void newIntroRequested(bool forceRebake);
    void saveDataChanged();
    void settingsChanged();
    void playTimeChanged();
    void briefingArtChanged();
    void menuSoundRequested(const QString &eventName);
    void exploreLocationRequested(float x, float y, float z, float yawDeg, float pitchDeg);
    void requestSlotThumbnailCapture();
    void sandboxResetRequested();
    void openingStageChanged();
    void phaseBSkyFractureRequested();

private:
    void loadSettings();
    void saveSettings();
    void applyDifficultyToSystems();
    QString slotJsonPath(int slotIndex) const;
    QString slotThumbPath(int slotIndex) const;
    void refreshBriefingArtUrls();

    VehicleController *m_vehicle = nullptr;
    MissionSystem *m_missions = nullptr;
    CheckpointSystem *m_checkpoints = nullptr;
    DialogueSystem *m_dialogue = nullptr;
    CutsceneSystem *m_cutscenes = nullptr;
    EventScheduler *m_events = nullptr;
    Minimap *m_minimap = nullptr;
    DamageStateSystem *m_damage = nullptr;
    Act0System *m_act0 = nullptr;
    PlayerCharacter *m_playerChar = nullptr;
    NpcSystem *m_npcSys = nullptr;
    NpcTaskSystem *m_taskSys = nullptr;
    TrafficSystem *m_traffic = nullptr;
    InvasionDirector *m_invasion = nullptr;
    RoadObstacleSystem *m_obstacles = nullptr;
    VfxSystem *m_vfx = nullptr;
    QString m_gameOverReason;

    OpeningStage m_openingStage = StageNone;
    bool m_cellNetworkUnavailable = false;
    bool m_phoneCallActive = false;
    QString m_phoneCallStatus;
    bool m_showLabBenchReadout = false;
    float m_stageTimer = 0.0f;
    bool m_warn60Sent = false;
    bool m_warn25Sent = false;

    GameState m_state = MainMenu;
    GameState m_prePauseState = Playing;
    IntroPhase m_introPhase = IntroSlides;
    int m_activeSlot = 1;
    Difficulty m_difficulty = Normal;
    bool m_storyActive = false;
    bool m_introSeen = false;
    float m_playTimeSec = 0.0f;

    int m_graphicsPreset = 1; // 0: Low, 1: Medium, 2: High
    float m_fovSetting = 68.0f;
    int m_masterVolume = 85;
    int m_musicVolume = 75;
    int m_sfxVolume = 85;
    bool m_reduceMotion = false;

    QVariantList m_saveSlots;
    QVariantList m_briefingArtUrls;
};
