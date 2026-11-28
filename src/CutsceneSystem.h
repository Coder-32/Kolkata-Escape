#pragma once

#include <QObject>
#include <QString>
#include <QVector3D>
#include <unordered_map>
#include <vector>

class DialogueSystem;

class CutsceneSystem : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool active READ active NOTIFY stateChanged)
    Q_PROPERTY(QString currentCutsceneId READ currentCutsceneId NOTIFY stateChanged)
    Q_PROPERTY(float elapsedTime READ elapsedTime NOTIFY frameUpdated)
    Q_PROPERTY(float duration READ duration NOTIFY stateChanged)
    Q_PROPERTY(float camX READ camX NOTIFY frameUpdated)
    Q_PROPERTY(float camY READ camY NOTIFY frameUpdated)
    Q_PROPERTY(float camZ READ camZ NOTIFY frameUpdated)
    Q_PROPERTY(float camYaw READ camYaw NOTIFY frameUpdated)
    Q_PROPERTY(float camPitch READ camPitch NOTIFY frameUpdated)
    Q_PROPERTY(float camFov READ camFov NOTIFY frameUpdated)

public:
    struct Keyframe {
        float t = 0.0f;
        QVector3D pos;
        QVector3D lookAt;
        float fov = 60.0f;
    };

    struct CutsceneDef {
        QString id;
        float duration = 5.0f;
        QString dialogueId;
        std::vector<Keyframe> keyframes;
    };

    explicit CutsceneSystem(QObject *parent = nullptr);

    void initialize(DialogueSystem *dialogue);
    Q_INVOKABLE bool loadJson(const QString &filePath);
    Q_INVOKABLE bool playCutscene(const QString &id);
    Q_INVOKABLE void skip();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void tick(float dt);

    bool active() const { return m_active; }
    QString currentCutsceneId() const { return m_activeId; }
    float elapsedTime() const { return m_elapsed; }
    float duration() const { return m_duration; }
    float camX() const { return m_camX; }
    float camY() const { return m_camY; }
    float camZ() const { return m_camZ; }
    float camYaw() const { return m_camYaw; }
    float camPitch() const { return m_camPitch; }
    float camFov() const { return m_camFov; }
    int cutsceneCount() const { return static_cast<int>(m_cutscenes.size()); }

signals:
    void stateChanged();
    void frameUpdated();
    void cutsceneStarted(const QString &id);
    void cutsceneFinished(const QString &id);

private:
    void evaluateAt(float t);

    DialogueSystem *m_dialogue = nullptr;
    std::unordered_map<QString, CutsceneDef> m_cutscenes;
    CutsceneDef m_current;
    QString m_activeId;
    bool m_active = false;
    float m_elapsed = 0.0f;
    float m_duration = 0.0f;

    float m_camX = -134.0f, m_camY = 4.5f, m_camZ = -184.0f;
    float m_camYaw = 0.0f, m_camPitch = -6.0f, m_camFov = 62.0f;
};
