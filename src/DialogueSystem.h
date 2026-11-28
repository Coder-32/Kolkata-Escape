#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>
#include <deque>
#include <unordered_map>
#include <vector>

class DialogueSystem : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool active READ active NOTIFY stateChanged)
    Q_PROPERTY(QString speaker READ speaker NOTIFY lineChanged)
    Q_PROPERTY(QString text READ text NOTIFY lineChanged)
    Q_PROPERTY(bool radioStyle READ radioStyle NOTIFY lineChanged)
    Q_PROPERTY(float remainingSec READ remainingSec NOTIFY progressChanged)
    Q_PROPERTY(float progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString currentDialogueId READ currentDialogueId NOTIFY stateChanged)

public:
    struct Line {
        QString speaker;
        QString text;
        float duration = 3.5f;
        bool radio = false;
    };

    struct Sequence {
        QString id;
        bool radio = false;
        std::vector<Line> lines;
    };

    explicit DialogueSystem(QObject *parent = nullptr);

    Q_INVOKABLE bool loadJson(const QString &filePath);
    Q_INVOKABLE bool playDialogue(const QString &id, bool forceRadio = false);
    Q_INVOKABLE void enqueueLine(const QString &speaker, const QString &text, float durationSec = 3.5f, bool radio = true);
    Q_INVOKABLE void skipCurrentLine();
    Q_INVOKABLE void clear();
    Q_INVOKABLE void tick(float dt);

    bool active() const { return m_active; }
    QString speaker() const { return m_current.speaker; }
    QString text() const { return m_current.text; }
    bool radioStyle() const { return m_current.radio; }
    float remainingSec() const { return m_remainingSec; }
    float progress() const;
    QString currentDialogueId() const { return m_currentId; }
    int sequenceCount() const { return static_cast<int>(m_sequences.size()); }

signals:
    void stateChanged();
    void lineChanged();
    void progressChanged();
    void dialogueFinished(const QString &id);

private:
    void advanceNext();

    std::unordered_map<QString, Sequence> m_sequences;
    std::deque<Line> m_queue;
    Line m_current;
    QString m_currentId;
    bool m_active = false;
    float m_elapsedSec = 0.0f;
    float m_remainingSec = 0.0f;
};
