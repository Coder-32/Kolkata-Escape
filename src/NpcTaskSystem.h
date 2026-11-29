#pragma once

#include "NavigationSystem.h"
#include "NpcSystem.h"

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVector3D>
#include <vector>

class Act0System;
class DialogueSystem;
class MissionSystem;
class PlayerCharacter;
class VehicleController;
class VfxSystem;

class NpcTaskSystem : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString contextPrompt READ contextPrompt NOTIFY uiChanged)
    Q_PROPERTY(bool contextPromptVisible READ contextPromptVisible NOTIFY uiChanged)
    Q_PROPERTY(QString activeTaskTitle READ activeTaskTitle NOTIFY tasksChanged)
    Q_PROPERTY(float activeTaskProgress READ activeTaskProgress NOTIFY progressChanged)
    Q_PROPERTY(QString lastCompletionBanner READ lastCompletionBanner NOTIFY tasksChanged)
    Q_PROPERTY(QVariantList worldTaskProps READ worldTaskProps NOTIFY tasksChanged)
    Q_PROPERTY(QVariantList debugTaskMarkers READ debugTaskMarkers NOTIFY tasksChanged)
    Q_PROPERTY(int completedTaskCount READ completedTaskCount NOTIFY tasksChanged)

public:
    enum TaskType {
        OpenGateOrShutter = 0,
        PushBarricade = 1,
        TreatInjured = 2,
        HackPanel = 3,
        CarryStretcher = 4,
        RepairCar = 5,
        ClearDebris = 6,
        FireFlare = 7,
        TalkToPerson = 8
    };
    Q_ENUM(TaskType)

    enum TaskState {
        TaskAvailable = 0,
        TaskAssigned = 1,
        TaskInProgress = 2,
        TaskCompleted = 3,
        TaskFailed = 4
    };
    Q_ENUM(TaskState)

    struct TaskDef {
        QString id;
        QString typeStr;
        TaskType type = OpenGateOrShutter;
        QString title;
        QString interactPrompt;
        QString locationId; // Resolved through MissionSystem / mission_map.json
        float offsetEastM = 0.0f;
        float offsetNorthM = 0.0f;
        QString requiredNpc;
        QString secondaryNpc;
        QString targetNpcId;
        int requiredNpcCount = 1;
        float durationSec = 3.0f;
        QString preconditionTaskId;
        QString dialogueId;
        float rewardHealHp = 0.0f;
        bool blocksNav = false;

        // Runtime state
        TaskState state = TaskAvailable;
        QVector3D worldPos;
        float elapsedSec = 0.0f;
        float visualOffsetM = 0.0f;
        bool propClearedOrOpen = false;
        QString assignedNpc1;
        QString assignedNpc2;
        QVector3D carryDestWorld;
    };

    explicit NpcTaskSystem(QObject *parent = nullptr);

    void initialize(NavigationSystem *nav, NpcSystem *npcs, PlayerCharacter *player,
                    VehicleController *vehicle, MissionSystem *missions,
                    DialogueSystem *dialogue, VfxSystem *vfx = nullptr,
                    Act0System *act0 = nullptr);

    Q_INVOKABLE bool loadJson(const QString &filePath);

    QString contextPrompt() const { return m_contextPrompt; }
    bool contextPromptVisible() const { return !m_contextPrompt.isEmpty(); }
    QString activeTaskTitle() const { return m_activeTaskTitle; }
    float activeTaskProgress() const { return m_activeTaskProgress; }
    QString lastCompletionBanner() const { return m_completionBanner; }
    QVariantList worldTaskProps() const { return m_worldTaskPropList; }
    QVariantList debugTaskMarkers() const { return m_debugMarkerList; }
    int completedTaskCount() const;

    // Contextual E-key handler (Enter/Exit Vehicle, Board, or Nearest Valid Task)
    Q_INVOKABLE bool handlePrimaryInteract();

    // Dispatch & testing invokables
    Q_INVOKABLE bool activateTaskByPlayer(const QString &taskId);
    Q_INVOKABLE bool assignTaskToNpc(const QString &taskId, const QString &npcId = QString());
    Q_INVOKABLE int getTaskState(const QString &taskId) const;
    Q_INVOKABLE void relocateTaskNearPlayer(const QString &taskId, float offsetFwdM = 5.0f, float offsetRgtM = 0.0f);
    Q_INVOKABLE void resetAllTasks();

    Q_INVOKABLE void tick(float dt);

    QJsonObject toJson() const;
    void fromJson(const QJsonObject &obj);

signals:
    void uiChanged();
    void tasksChanged();
    void progressChanged();
    void taskCompleted(const QString &taskId);
    void taskFailed(const QString &taskId, const QString &reason);

private:
    TaskDef *findTask(const QString &id);
    const TaskDef *findTask(const QString &id) const;
    bool preconditionsMet(const TaskDef &t) const;
    void resolveAllTaskPositions();
    void completeTask(TaskDef &t);
    void failTask(TaskDef &t, const QString &reason);
    void updateContextPrompt();
    void rebuildPropModels();
    static TaskType parseTaskType(const QString &s);

    NavigationSystem *m_nav = nullptr;
    NpcSystem *m_npcs = nullptr;
    PlayerCharacter *m_player = nullptr;
    VehicleController *m_vehicle = nullptr;
    MissionSystem *m_missions = nullptr;
    DialogueSystem *m_dialogue = nullptr;
    VfxSystem *m_vfx = nullptr;
    Act0System *m_act0 = nullptr;

    std::vector<TaskDef> m_tasks;
    QString m_contextPrompt;
    QString m_contextAction; // "exit_car", "enter_car", "task:<id>", "board:<npcId>"
    QString m_activeTaskTitle;
    float m_activeTaskProgress = 0.0f;
    QString m_completionBanner;
    float m_bannerTimer = 0.0f;

    QVariantList m_worldTaskPropList;
    QVariantList m_debugMarkerList;
};
