#include "CutsceneSystem.h"
#include "DialogueSystem.h"

#include <QDebug>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>

namespace {
constexpr float kRadToDeg = 180.0f / 3.14159265358979323846f;

QVector3D readVec3(const QJsonArray &arr, const QVector3D &def) {
    if (arr.size() < 3) return def;
    return QVector3D(static_cast<float>(arr[0].toDouble()),
                     static_cast<float>(arr[1].toDouble()),
                     static_cast<float>(arr[2].toDouble()));
}
} // namespace

CutsceneSystem::CutsceneSystem(QObject *parent)
    : QObject(parent) {
}

void CutsceneSystem::initialize(DialogueSystem *dialogue) {
    m_dialogue = dialogue;
}

bool CutsceneSystem::loadJson(const QString &filePath) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        qWarning() << "[CutsceneSystem] Failed to open" << filePath;
        return false;
    }
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    const QJsonObject css = root.value(QStringLiteral("cutscenes")).toObject();

    m_cutscenes.clear();
    for (auto it = css.begin(); it != css.end(); ++it) {
        CutsceneDef cd;
        cd.id = it.key();
        const QJsonObject obj = it.value().toObject();
        cd.duration = std::max(0.5f, static_cast<float>(obj.value(QStringLiteral("duration")).toDouble(5.0)));
        cd.dialogueId = obj.value(QStringLiteral("dialogueId")).toString();
        for (const QJsonValue &kv : obj.value(QStringLiteral("keyframes")).toArray()) {
            const QJsonObject ko = kv.toObject();
            Keyframe kf;
            kf.t = static_cast<float>(ko.value(QStringLiteral("t")).toDouble());
            kf.pos = readVec3(ko.value(QStringLiteral("pos")).toArray(), QVector3D(-134.0f, 4.5f, -184.0f));
            kf.lookAt = readVec3(ko.value(QStringLiteral("lookAt")).toArray(), QVector3D(-120.0f, 2.0f, -174.0f));
            kf.fov = static_cast<float>(ko.value(QStringLiteral("fov")).toDouble(62.0));
            cd.keyframes.push_back(kf);
        }
        std::sort(cd.keyframes.begin(), cd.keyframes.end(),
                  [](const Keyframe &a, const Keyframe &b) { return a.t < b.t; });
        if (!cd.id.isEmpty() && !cd.keyframes.empty()) {
            m_cutscenes[cd.id] = std::move(cd);
        }
    }
    qInfo() << "[CutsceneSystem] Loaded" << m_cutscenes.size() << "cutscenes from" << filePath;
    return true;
}

bool CutsceneSystem::playCutscene(const QString &id) {
    auto it = m_cutscenes.find(id);
    if (it == m_cutscenes.end()) {
        qWarning() << "[CutsceneSystem] Unknown cutscene:" << id;
        return false;
    }
    m_current = it->second;
    m_activeId = id;
    m_elapsed = 0.0f;
    m_duration = m_current.duration;
    m_active = true;
    evaluateAt(0.0f);
    if (m_dialogue && !m_current.dialogueId.isEmpty()) {
        m_dialogue->playDialogue(m_current.dialogueId, false);
    }
    emit stateChanged();
    emit cutsceneStarted(id);
    qInfo() << "[CutsceneSystem] Started cutscene:" << id << "| duration=" << m_duration << "s";
    return true;
}

void CutsceneSystem::skip() {
    if (!m_active) return;
    qInfo() << "[CutsceneSystem] Cutscene skipped by user:" << m_activeId;
    const QString finishedId = m_activeId;
    stop();
    emit cutsceneFinished(finishedId);
}

void CutsceneSystem::stop() {
    if (!m_active) return;
    if (m_dialogue) {
        m_dialogue->clear();
    }
    m_active = false;
    m_activeId.clear();
    m_elapsed = 0.0f;
    m_duration = 0.0f;
    emit stateChanged();
}

void CutsceneSystem::tick(float dt) {
    if (!m_active) return;
    m_elapsed += dt;
    if (m_dialogue) {
        m_dialogue->tick(dt);
    }
    if (m_elapsed >= m_duration) {
        const QString finishedId = m_activeId;
        stop();
        qInfo() << "[CutsceneSystem] Finished cutscene:" << finishedId;
        emit cutsceneFinished(finishedId);
        return;
    }
    evaluateAt(m_elapsed);
}

void CutsceneSystem::evaluateAt(float t) {
    if (m_current.keyframes.empty()) return;
    size_t hi = 0;
    while (hi < m_current.keyframes.size() && m_current.keyframes[hi].t < t) hi++;
    const Keyframe &k0 = (hi == 0) ? m_current.keyframes.front() : m_current.keyframes[hi - 1];
    const Keyframe &k1 = (hi >= m_current.keyframes.size()) ? m_current.keyframes.back() : m_current.keyframes[hi];
    const float span = std::max(0.001f, k1.t - k0.t);
    const float u = std::clamp((t - k0.t) / span, 0.0f, 1.0f);
    const float eu = u * u * (3.0f - 2.0f * u);

    const QVector3D pos = k0.pos + (k1.pos - k0.pos) * eu;
    const QVector3D look = k0.lookAt + (k1.lookAt - k0.lookAt) * eu;
    const QVector3D d = look - pos;
    const float dXZ = std::max(0.1f, std::hypot(d.x(), d.z()));

    m_camX = pos.x();
    m_camY = pos.y();
    m_camZ = pos.z();
    m_camYaw = -std::atan2(d.x(), -d.z()) * kRadToDeg;
    m_camPitch = std::atan2(d.y(), dXZ) * kRadToDeg;
    m_camFov = k0.fov + (k1.fov - k0.fov) * eu;
    emit frameUpdated();
}
