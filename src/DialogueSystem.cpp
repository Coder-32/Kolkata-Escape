#include "DialogueSystem.h"

#include <QDebug>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

DialogueSystem::DialogueSystem(QObject *parent)
    : QObject(parent) {
}

bool DialogueSystem::loadJson(const QString &filePath) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        qWarning() << "[DialogueSystem] Failed to open" << filePath;
        return false;
    }
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    const QJsonObject dlgs = root.value(QStringLiteral("dialogues")).toObject();

    m_sequences.clear();
    for (auto it = dlgs.begin(); it != dlgs.end(); ++it) {
        Sequence seq;
        seq.id = it.key();
        const QJsonObject obj = it.value().toObject();
        seq.radio = obj.value(QStringLiteral("radio")).toBool(false);
        const QJsonArray arr = obj.value(QStringLiteral("lines")).toArray();
        for (const QJsonValue &lv : arr) {
            const QJsonObject lo = lv.toObject();
            Line ln;
            ln.speaker = lo.value(QStringLiteral("speaker")).toString();
            ln.text = lo.value(QStringLiteral("text")).toString();
            ln.duration = std::max(0.5f, static_cast<float>(lo.value(QStringLiteral("duration")).toDouble(3.5)));
            ln.radio = lo.contains(QStringLiteral("radio")) ? lo.value(QStringLiteral("radio")).toBool(false) : seq.radio;
            if (!ln.text.isEmpty()) seq.lines.push_back(ln);
        }
        if (!seq.id.isEmpty() && !seq.lines.empty()) {
            m_sequences[seq.id] = std::move(seq);
        }
    }
    qInfo() << "[DialogueSystem] Loaded" << m_sequences.size() << "dialogue sequences from" << filePath;
    return true;
}

bool DialogueSystem::playDialogue(const QString &id, bool forceRadio) {
    auto it = m_sequences.find(id);
    if (it == m_sequences.end()) {
        qWarning() << "[DialogueSystem] Unknown dialogue id:" << id;
        return false;
    }
    m_queue.clear();
    for (Line ln : it->second.lines) {
        if (forceRadio) ln.radio = true;
        m_queue.push_back(std::move(ln));
    }
    m_currentId = id;
    advanceNext();
    return true;
}

void DialogueSystem::enqueueLine(const QString &speaker, const QString &text, float durationSec, bool radio) {
    if (text.isEmpty()) return;
    m_queue.push_back({speaker, text, std::max(0.5f, durationSec), radio});
    if (!m_active) {
        m_currentId = QStringLiteral("inline");
        advanceNext();
    }
}

void DialogueSystem::skipCurrentLine() {
    if (!m_active) return;
    qInfo() << "[DialogueSystem] Line skipped:" << m_current.speaker;
    advanceNext();
}

void DialogueSystem::clear() {
    m_queue.clear();
    const bool wasActive = m_active;
    m_active = false;
    m_current = Line{};
    m_currentId.clear();
    m_elapsedSec = 0.0f;
    m_remainingSec = 0.0f;
    if (wasActive) {
        emit lineChanged();
        emit progressChanged();
        emit stateChanged();
    }
}

void DialogueSystem::tick(float dt) {
    if (!m_active) return;
    m_elapsedSec += dt;
    m_remainingSec = std::max(0.0f, m_current.duration - m_elapsedSec);
    emit progressChanged();
    if (m_remainingSec <= 0.0f) {
        advanceNext();
    }
}

float DialogueSystem::progress() const {
    if (!m_active || m_current.duration <= 0.01f) return 0.0f;
    return std::clamp(m_elapsedSec / m_current.duration, 0.0f, 1.0f);
}

void DialogueSystem::advanceNext() {
    if (m_queue.empty()) {
        const QString finishedId = m_currentId;
        m_active = false;
        m_current = Line{};
        m_currentId.clear();
        m_elapsedSec = 0.0f;
        m_remainingSec = 0.0f;
        emit lineChanged();
        emit progressChanged();
        emit stateChanged();
        if (!finishedId.isEmpty()) {
            emit dialogueFinished(finishedId);
        }
        return;
    }

    m_current = std::move(m_queue.front());
    m_queue.pop_front();
    m_elapsedSec = 0.0f;
    m_remainingSec = m_current.duration;
    const bool becameActive = !m_active;
    m_active = true;
    qInfo().noquote() << QStringLiteral("[Dialogue] %1%2: \"%3\"")
                             .arg(m_current.radio ? QStringLiteral("[RADIO] ") : QString())
                             .arg(m_current.speaker)
                             .arg(m_current.text);
    if (becameActive) emit stateChanged();
    emit lineChanged();
    emit progressChanged();
}
