#include "CinematicPlayer.h"

#include <QDebug>
#include <QFile>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kRadToDeg = 180.0f / kPi;

QVector3D readVec3(const QJsonArray &arr, const QVector3D &def) {
    if (arr.size() < 3) return def;
    return QVector3D(static_cast<float>(arr[0].toDouble()),
                     static_cast<float>(arr[1].toDouble()),
                     static_cast<float>(arr[2].toDouble()));
}

TileGeometry *makeFxUnitCube() {
    MeshData m;
    auto quad = [&](float x0, float y0, float z0,
                    float x1, float y1, float z1,
                    float x2, float y2, float z2,
                    float x3, float y3, float z3,
                    float nx, float ny, float nz) {
        const uint32_t base = static_cast<uint32_t>(m.vertices.size());
        m.addVertex({x0, y0, z0, nx, ny, nz, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f});
        m.addVertex({x1, y1, z1, nx, ny, nz, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f});
        m.addVertex({x2, y2, z2, nx, ny, nz, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f});
        m.addVertex({x3, y3, z3, nx, ny, nz, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f});
        m.addTriangle(base + 0, base + 1, base + 2);
        m.addTriangle(base + 0, base + 2, base + 3);
    };
    quad(-0.5f,  0.5f,  0.5f,  0.5f,  0.5f,  0.5f,  0.5f,  0.5f, -0.5f, -0.5f,  0.5f, -0.5f,  0,  1,  0);
    quad(-0.5f, -0.5f, -0.5f,  0.5f, -0.5f, -0.5f,  0.5f, -0.5f,  0.5f, -0.5f, -0.5f,  0.5f,  0, -1,  0);
    quad(-0.5f, -0.5f,  0.5f,  0.5f, -0.5f,  0.5f,  0.5f,  0.5f,  0.5f, -0.5f,  0.5f,  0.5f,  0,  0,  1);
    quad( 0.5f, -0.5f, -0.5f, -0.5f, -0.5f, -0.5f, -0.5f,  0.5f, -0.5f,  0.5f,  0.5f, -0.5f,  0,  0, -1);
    quad( 0.5f, -0.5f,  0.5f,  0.5f, -0.5f, -0.5f,  0.5f,  0.5f, -0.5f,  0.5f,  0.5f,  0.5f,  1,  0,  0);
    quad(-0.5f, -0.5f, -0.5f, -0.5f, -0.5f,  0.5f, -0.5f,  0.5f,  0.5f, -0.5f,  0.5f, -0.5f, -1,  0,  0);
    m.finalizeBounds();

    auto *g = new TileGeometry();
    QJSEngine::setObjectOwnership(g, QJSEngine::CppOwnership);
    g->setMeshData(m);
    g->setBounds(QVector3D(-8000.0f, -50.0f, -8000.0f), QVector3D(8000.0f, 500.0f, 8000.0f));
    g->update();
    return g;
}
} // namespace

CinematicPlayer::CinematicPlayer(QObject *parent)
    : QObject(parent) {
    m_fxBatch.reserve(160);
    m_shaftBatch.reserve(24);
}

void CinematicPlayer::initialize() {
    m_fxCubeGeo = makeFxUnitCube();
    m_fxInst = new PropInstancing();
    m_shaftInst = new PropInstancing();
    QJSEngine::setObjectOwnership(m_fxInst, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(m_shaftInst, QJSEngine::CppOwnership);
}

bool CinematicPlayer::loadJson(const QString &filePath) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        qWarning() << "[CinematicPlayer] Failed to open" << filePath;
        return false;
    }

    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    const QJsonArray arr = root.value(QStringLiteral("shots")).toArray();
    m_shots.clear();
    m_totalDuration = 0.0f;

    // Active systems available in this stage: flyover=true, trainSystem=false
    auto hasSystem = [](const QString &req) -> bool {
        if (req.isEmpty()) return true;
        if (req == QLatin1String("flyover")) return true;
        if (req == QLatin1String("trainSystem")) return false;
        return false;
    };

    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        const QString req = o.value(QStringLiteral("requires")).toString();
        if (!hasSystem(req)) {
            qInfo() << "[CinematicPlayer] Skipping shot" << o.value(QStringLiteral("id")).toString()
                    << "(requires:" << req << ")";
            continue;
        }
        Shot s;
        s.id = o.value(QStringLiteral("id")).toString();
        s.name = o.value(QStringLiteral("name")).toString();
        s.duration = static_cast<float>(o.value(QStringLiteral("duration")).toDouble(6.0));
        s.pos = readVec3(o.value(QStringLiteral("pos")).toArray(), QVector3D(-130, 20, -160));
        s.lookAt = readVec3(o.value(QStringLiteral("lookAt")).toArray(), QVector3D(-120, 2, -165));
        s.endPos = readVec3(o.value(QStringLiteral("endPos")).toArray(), s.pos);
        s.endLookAt = readVec3(o.value(QStringLiteral("endLookAt")).toArray(), s.lookAt);
        s.fov = static_cast<float>(o.value(QStringLiteral("fov")).toDouble(60.0));
        s.endFov = static_cast<float>(o.value(QStringLiteral("endFov")).toDouble(s.fov));
        s.easing = o.value(QStringLiteral("easing")).toString(QStringLiteral("linear"));
        s.fadeIn = static_cast<float>(o.value(QStringLiteral("fadeIn")).toDouble(0.4));
        s.fadeOut = static_cast<float>(o.value(QStringLiteral("fadeOut")).toDouble(0.0));
        s.skyTopColor = QColor(o.value(QStringLiteral("skyTopColor")).toString(QStringLiteral("#547fae")));
        s.skyHorizonColor = QColor(o.value(QStringLiteral("skyHorizonColor")).toString(QStringLiteral("#e6d4bc")));
        s.fogColor = QColor(o.value(QStringLiteral("fogColor")).toString(QStringLiteral("#e6d4bc")));
        s.fogDensity = static_cast<float>(o.value(QStringLiteral("fogDensity")).toDouble(0.70));
        s.sunColor = QColor(o.value(QStringLiteral("sunColor")).toString(QStringLiteral("#ffe2aa")));
        s.sunElevation = static_cast<float>(o.value(QStringLiteral("sunElevation")).toDouble(18.0));
        s.text = o.value(QStringLiteral("text")).toString();
        s.subtext = o.value(QStringLiteral("subtext")).toString();
        s.soundCue = o.value(QStringLiteral("soundCue")).toString();
        s.secondaryCue = o.value(QStringLiteral("secondaryCue")).toString();
        for (const QJsonValue &ef : o.value(QStringLiteral("effects")).toArray()) {
            s.effects.append(ef.toString());
        }
        m_totalDuration += s.duration;
        m_shots.push_back(std::move(s));
    }

    emit shotChanged();
    return !m_shots.empty();
}

void CinematicPlayer::beginPreload() {
    m_preloadIdx = 0;
    m_loadingDone = m_shots.empty();
    m_loadingProgress = m_shots.empty() ? 1.0f : 0.0f;
    emit loadingChanged();
}

bool CinematicPlayer::stepPreload(TileManager *tileManager, StreetFurniture *furniture) {
    if (m_loadingDone || m_shots.empty()) return true;
    if (m_preloadIdx < static_cast<int>(m_shots.size())) {
        const Shot &s = m_shots[m_preloadIdx];
        const QVector3D d = s.lookAt - s.pos;
        const float dXZ = std::max(0.1f, std::hypot(d.x(), d.z()));
        const float yaw = -std::atan2(d.x(), -d.z()) * kRadToDeg;
        const float pitch = std::atan2(d.y(), dXZ) * kRadToDeg;
        if (tileManager) {
            tileManager->updateCameraView(s.pos.x(), s.pos.y(), s.pos.z(), yaw, pitch, 1280.0f, 800.0f, 120.0f);
        }
        if (furniture) {
            furniture->updateCamera(s.pos.x(), s.pos.y(), s.pos.z());
        }
        m_preloadIdx++;
        m_loadingProgress = static_cast<float>(m_preloadIdx) / static_cast<float>(m_shots.size());
        if (m_preloadIdx >= static_cast<int>(m_shots.size())) {
            m_loadingDone = true;
            m_loadingProgress = 1.0f;
        }
        emit loadingChanged();
    }
    return m_loadingDone;
}

void CinematicPlayer::startPlayback() {
    if (m_shots.empty()) return;
    m_active = true;
    m_shotIndex = 0;
    m_shotElapsed = 0.0f;
    m_totalElapsed = 0.0f;
    m_secondaryCueFired = false;
    m_skipHoldProgress = 0.0f;
    m_letterboxAmount = 0.0f;
    m_shotFpsSum = 0.0f;
    m_shotMinFps = 999.0f;
    m_shotFrameMsSum = 0.0f;
    m_shotTileMsSum = 0.0f;
    m_shotFurnitureMsSum = 0.0f;
    m_shotTrafficMsSum = 0.0f;
    m_shotFxMsSum = 0.0f;
    m_shotTrisSum = 0.0;
    m_shotFpsSamples = 0;
    m_shotProfiles.clear();

    if (!m_shots[0].soundCue.isEmpty()) {
        emit soundCueRequested(m_shots[0].soundCue);
    }
    applyShotState(0, 0.0f, 0.016f, false);
    emit stateChanged();
    emit shotChanged();
}

void CinematicPlayer::stop() {
    if (!m_active) return;
    m_active = false;
    m_letterboxAmount = 0.0f;
    m_fadeAlpha = 0.0f;
    m_horizonFlash = 0.0f;
    m_skipHoldProgress = 0.0f;
    emit stateChanged();
}

void CinematicPlayer::updateSkipHold(bool holdingSkip, float dt) {
    if (!m_active) return;
    if (holdingSkip) {
        m_skipHoldProgress = std::min(1.0f, m_skipHoldProgress + dt / 1.0f);
        if (m_skipHoldProgress >= 1.0f) {
            qInfo() << "[CinematicPlayer] Skipped by user hold.";
            stop();
            emit cinematicFinished();
        }
    } else {
        m_skipHoldProgress = std::max(0.0f, m_skipHoldProgress - dt * 2.5f);
    }
}

void CinematicPlayer::tick(float dt, float currentFps, bool reduceMotion) {
    if (!m_active || m_shots.empty()) return;
    const float clampedDt = std::min(dt, 0.05f);

    if (currentFps > 1.0f) {
        m_shotFpsSum += currentFps;
        m_shotFpsSamples++;
    }

    m_shotElapsed += clampedDt;
    m_totalElapsed += clampedDt;
    m_letterboxAmount = std::min(1.0f, m_letterboxAmount + clampedDt * 1.4f);

    const Shot &cur = m_shots[m_shotIndex];
    if (!m_secondaryCueFired && !cur.secondaryCue.isEmpty() && m_shotElapsed >= cur.duration * 0.45f) {
        m_secondaryCueFired = true;
        emit soundCueRequested(cur.secondaryCue);
    }

    if (m_shotElapsed >= cur.duration) {
        const int n = std::max(1, m_shotFpsSamples);
        const float avgFps = (m_shotFpsSamples > 0) ? (m_shotFpsSum / n) : currentFps;
        ShotProfile sp;
        sp.name = cur.name;
        sp.avgFps = avgFps;
        sp.minFps = (m_shotMinFps < 990.0f) ? m_shotMinFps : avgFps;
        sp.avgFrameMs = m_shotFrameMsSum / n;
        sp.avgTileMs = m_shotTileMsSum / n;
        sp.avgFurnitureMs = m_shotFurnitureMsSum / n;
        sp.avgTrafficMs = m_shotTrafficMsSum / n;
        sp.avgFxMs = m_shotFxMsSum / n;
        sp.avgTris = static_cast<float>(m_shotTrisSum / n);
        sp.shadowsOn = m_shotShadowsOn;
        sp.samples = m_shotFpsSamples;
        m_shotProfiles.push_back(sp);

        qInfo().nospace() << "[CinematicFPS] Shot #" << (m_shotIndex + 1) << " \"" << cur.name
                          << "\" AvgFPS=" << QString::number(sp.avgFps, 'f', 1)
                          << " MinFPS=" << QString::number(sp.minFps, 'f', 1)
                          << " | Frame=" << QString::number(sp.avgFrameMs, 'f', 2) << "ms"
                          << " (Tile=" << QString::number(sp.avgTileMs, 'f', 2)
                          << "ms, Furn=" << QString::number(sp.avgFurnitureMs, 'f', 2)
                          << "ms, Traf=" << QString::number(sp.avgTrafficMs, 'f', 2)
                          << "ms, FX=" << QString::number(sp.avgFxMs, 'f', 2)
                          << "ms) | Tris=" << static_cast<int>(sp.avgTris)
                          << " | Shadows=" << (sp.shadowsOn ? "ON" : "OFF");

        m_shotIndex++;
        m_shotElapsed = 0.0f;
        m_secondaryCueFired = false;
        m_shotFpsSum = 0.0f;
        m_shotMinFps = 999.0f;
        m_shotFrameMsSum = 0.0f;
        m_shotTileMsSum = 0.0f;
        m_shotFurnitureMsSum = 0.0f;
        m_shotTrafficMsSum = 0.0f;
        m_shotFxMsSum = 0.0f;
        m_shotTrisSum = 0.0;
        m_shotFpsSamples = 0;

        if (m_shotIndex >= static_cast<int>(m_shots.size())) {
            printProfilingReport();
            stop();
            emit cinematicFinished();
            return;
        }
        if (!m_shots[m_shotIndex].soundCue.isEmpty()) {
            emit soundCueRequested(m_shots[m_shotIndex].soundCue);
        }
        emit shotChanged();
    }

    const Shot &activeShot = m_shots[m_shotIndex];
    const float shotT = std::clamp(m_shotElapsed / std::max(0.1f, activeShot.duration), 0.0f, 1.0f);
    applyShotState(m_shotIndex, shotT, clampedDt, reduceMotion);
    updateCinematicFX(activeShot, shotT);
    emit frameUpdated();
}

void CinematicPlayer::tickMainMenuAmbient(float dt, float menuTime) {
    Q_UNUSED(dt);
    // Warm golden-hour dust motes, birds & sun shafts over JU campus
    m_fxBatch.clear();
    m_shaftBatch.clear();

    // 1. Warm additive light shafts over JU Gate & campus
    for (int i = 0; i < 6; ++i) {
        PropInstanceSpec sp;
        const float baseX = -150.0f + i * 24.0f + std::sin(menuTime * 0.18f + i) * 3.0f;
        const float baseZ = -195.0f + (i % 3) * 28.0f;
        sp.pos = QVector3D(baseX, 16.0f, baseZ);
        sp.scale = QVector3D(4.2f, 38.0f, 0.3f);
        sp.euler = QVector3D(18.0f, -35.0f, -24.0f);
        sp.color = QColor(255, 218, 145, 36);
        m_shaftBatch.push_back(sp);
    }

    // 2. Gliding birds over campus
    for (int b = 0; b < 14; ++b) {
        const float ang = menuTime * 0.28f + b * 0.45f;
        const float rad = 32.0f + (b % 4) * 14.0f;
        PropInstanceSpec bp;
        bp.pos = QVector3D(-120.0f + std::cos(ang) * rad,
                           24.0f + std::sin(menuTime * 1.8f + b) * 1.4f + (b % 3) * 3.0f,
                           -165.0f + std::sin(ang) * rad);
        bp.scale = QVector3D(0.55f, 0.08f, 0.25f);
        bp.euler = QVector3D(0.0f, -ang * kRadToDeg, std::sin(menuTime * 8.0f + b) * 18.0f);
        bp.color = QColor(36, 30, 28, 225);
        m_fxBatch.push_back(bp);
    }

    // 3. Drifting golden dust motes
    for (int d = 0; d < 28; ++d) {
        PropInstanceSpec dp;
        dp.pos = QVector3D(-155.0f + (d * 13 % 70) + std::sin(menuTime * 0.6f + d) * 2.5f,
                           2.5f + ((d * 7) % 14) + std::cos(menuTime * 0.4f + d) * 0.9f,
                           -195.0f + (d * 17 % 65));
        dp.scale = QVector3D(0.14f, 0.14f, 0.14f);
        dp.color = QColor(255, 224, 155, 130);
        m_fxBatch.push_back(dp);
    }

    if (m_fxInst) m_fxInst->setInstances(m_fxBatch);
    if (m_shaftInst) m_shaftInst->setInstances(m_shaftBatch);
}

void CinematicPlayer::applyShotState(int idx, float shotT, float dt, bool reduceMotion) {
    Q_UNUSED(dt);
    const Shot &s = m_shots[idx];
    const float et = easeValue(s.easing, shotT);

    const QVector3D curPos = s.pos + (s.endPos - s.pos) * et;
    const QVector3D curLook = s.lookAt + (s.endLookAt - s.lookAt) * et;

    const QVector3D dir = curLook - curPos;
    const float dXZ = std::max(0.1f, std::hypot(dir.x(), dir.z()));
    m_camX = curPos.x();
    m_camY = curPos.y();
    m_camZ = curPos.z();
    m_camYaw = -std::atan2(dir.x(), -dir.z()) * kRadToDeg;
    m_camPitch = std::atan2(dir.y(), dXZ) * kRadToDeg;
    m_camFov = s.fov + (s.endFov - s.fov) * et;

    // Tremor / camera punch shake
    if (!reduceMotion && (s.effects.contains(QStringLiteral("tremor_shake")) ||
                          (s.effects.contains(QStringLiteral("title_slam")) && m_shotElapsed > 1.0f && m_shotElapsed < 1.8f))) {
        const float shakeAmp = s.effects.contains(QStringLiteral("title_slam")) ? 0.45f : 0.25f;
        m_camX += std::sin(m_totalElapsed * 52.0f) * shakeAmp * 0.35f;
        m_camY += std::cos(m_totalElapsed * 44.0f) * shakeAmp * 0.25f;
        m_camPitch += std::sin(m_totalElapsed * 48.0f) * shakeAmp * 1.4f;
    }

    // Smooth colour grading from previous shot
    const Shot &prev = (idx > 0) ? m_shots[idx - 1] : s;
    const float gradeT = std::min(1.0f, shotT * 2.2f);
    m_skyTopColor = lerpColor(prev.skyTopColor, s.skyTopColor, gradeT);
    m_skyHorizonColor = lerpColor(prev.skyHorizonColor, s.skyHorizonColor, gradeT);
    m_fogColor = lerpColor(prev.fogColor, s.fogColor, gradeT);
    m_fogDensity = prev.fogDensity + (s.fogDensity - prev.fogDensity) * gradeT;
    m_sunColor = lerpColor(prev.sunColor, s.sunColor, gradeT);
    m_sunElevation = prev.sunElevation + (s.sunElevation - prev.sunElevation) * gradeT;

    // Cross-fade / fade-in / fade-out
    float fade = 0.0f;
    if (s.fadeIn > 0.01f && m_shotElapsed < s.fadeIn) {
        fade = 1.0f - (m_shotElapsed / s.fadeIn);
    }
    if (s.fadeOut > 0.01f && (s.duration - m_shotElapsed) < s.fadeOut) {
        fade = std::max(fade, 1.0f - ((s.duration - m_shotElapsed) / s.fadeOut));
    }
    m_fadeAlpha = std::clamp(fade, 0.0f, 1.0f);

    // Horizon flash (Shot 6) & Title Slam (Shot 8)
    m_horizonFlash = 0.0f;
    if (!reduceMotion && s.effects.contains(QStringLiteral("horizon_flash"))) {
        if (m_shotElapsed > 3.2f && m_shotElapsed < 4.4f) {
            const float ft = (m_shotElapsed - 3.2f) / 1.2f;
            m_horizonFlash = std::sin(ft * kPi) * 0.65f;
        }
    }

    m_titleSlamScale = 1.0f;
    m_titleSlamGlow = 0.0f;
    if (s.effects.contains(QStringLiteral("title_slam"))) {
        const float slamT = std::clamp((m_shotElapsed - 1.1f) / 0.35f, 0.0f, 1.0f);
        m_titleSlamScale = 2.4f - 1.4f * easeValue(QStringLiteral("easeOut"), slamT);
        m_titleSlamGlow = (m_shotElapsed >= 1.1f) ? std::max(0.2f, 1.0f - (m_shotElapsed - 1.1f) * 0.35f) : 0.0f;
        m_textOpacity = (m_shotElapsed >= 1.1f) ? std::min(1.0f, (m_shotElapsed - 1.1f) * 4.0f) : 0.0f;
        m_displayText = s.text;
        m_displaySubtext = (m_shotElapsed >= 2.0f) ? s.subtext : QString();
    } else {
        // Gradual typed narration
        if (!s.text.isEmpty()) {
            const int chars = static_cast<int>(std::clamp((m_shotElapsed - 0.5f) * 18.0f, 0.0f, static_cast<float>(s.text.length())));
            m_displayText = s.text.left(chars);
            m_displaySubtext = (m_shotElapsed > 1.8f && !s.subtext.isEmpty())
                                   ? s.subtext.left(static_cast<int>(std::clamp((m_shotElapsed - 1.8f) * 18.0f, 0.0f, static_cast<float>(s.subtext.length()))))
                                   : QString();
            m_textOpacity = std::min(1.0f, std::max(0.0f, m_shotElapsed - 0.3f) * 2.0f);
            if (s.duration - m_shotElapsed < 0.7f) {
                m_textOpacity *= std::max(0.0f, (s.duration - m_shotElapsed) / 0.7f);
            }
        } else {
            m_displayText.clear();
            m_displaySubtext.clear();
            m_textOpacity = 0.0f;
        }
    }
}

void CinematicPlayer::updateCinematicFX(const Shot &shot, float shotT) {
    m_fxBatch.clear();
    m_shaftBatch.clear();

    if (shot.effects.contains(QStringLiteral("shafts"))) {
        for (int i = 0; i < 6; ++i) {
            PropInstanceSpec sp;
            sp.pos = QVector3D(-150.0f + i * 24.0f, 16.0f, -195.0f + (i % 3) * 28.0f);
            sp.scale = QVector3D(4.2f, 38.0f, 0.3f);
            sp.euler = QVector3D(18.0f, -35.0f, -24.0f);
            sp.color = QColor(255, 218, 145, 36);
            m_shaftBatch.push_back(sp);
        }
    }

    if (shot.effects.contains(QStringLiteral("birds")) || shot.effects.contains(QStringLiteral("birds_burst"))) {
        const bool burst = shot.effects.contains(QStringLiteral("birds_burst"));
        for (int b = 0; b < 22; ++b) {
            PropInstanceSpec bp;
            const float lift = burst ? (shotT * 38.0f + (b % 5) * 2.0f) : 0.0f;
            const float ang = m_totalElapsed * (burst ? 1.8f : 0.35f) + b * 0.4f;
            bp.pos = QVector3D(-122.0f + std::cos(ang) * (18.0f + b * 1.5f),
                               12.0f + lift + std::sin(m_totalElapsed * 6.0f + b) * 1.1f,
                               -172.0f + std::sin(ang) * (18.0f + b * 1.5f));
            bp.scale = QVector3D(0.60f, 0.08f, 0.28f);
            bp.euler = QVector3D(0.0f, -ang * kRadToDeg, std::sin(m_totalElapsed * 12.0f + b) * 25.0f);
            bp.color = QColor(32, 28, 26, 230);
            m_fxBatch.push_back(bp);
        }
    }

    if (shot.effects.contains(QStringLiteral("tea_steam")) || shot.effects.contains(QStringLiteral("tea_ripple"))) {
        // Tea glass at (-122.4, 1.0, -175.0) + ripple ring + steam
        PropInstanceSpec glass;
        glass.pos = QVector3D(-122.4f, 0.96f, -175.0f);
        glass.scale = QVector3D(0.11f, 0.14f, 0.11f);
        glass.color = QColor(210, 145, 70, 230);
        m_fxBatch.push_back(glass);

        if (shot.effects.contains(QStringLiteral("tea_ripple"))) {
            const float rPhase = std::fmod(m_totalElapsed * 3.2f, 1.0f);
            PropInstanceSpec ripple;
            ripple.pos = QVector3D(-122.4f, 1.035f, -175.0f);
            ripple.scale = QVector3D(0.03f + rPhase * 0.08f, 0.008f, 0.03f + rPhase * 0.08f);
            ripple.color = QColor(255, 235, 190, static_cast<int>(210 * (1.0f - rPhase)));
            m_fxBatch.push_back(ripple);
        }
    }

    if (shot.effects.contains(QStringLiteral("pod_streaks"))) {
        // Falling burning streaks from the clouds
        for (int p = 0; p < 8; ++p) {
            const float pt = std::fmod(shotT * 1.6f + p * 0.19f, 1.0f);
            const float px = -95.0f + (p - 4) * 28.0f - pt * 35.0f;
            const float py = 110.0f - pt * 115.0f;
            const float pz = -110.0f + (p % 3) * 35.0f;
            PropInstanceSpec pod;
            pod.pos = QVector3D(px, py, pz);
            pod.scale = QVector3D(0.65f, 6.5f, 0.65f);
            pod.euler = QVector3D(15.0f, 0.0f, -22.0f);
            pod.color = QColor(255, 130, 35, 240);
            m_fxBatch.push_back(pod);
        }
    }

    if (shot.effects.contains(QStringLiteral("shockwave"))) {
        const float sw = std::fmod(shotT * 1.4f, 1.0f);
        PropInstanceSpec ring;
        ring.pos = QVector3D(-95.0f, 8.0f, -110.0f);
        ring.scale = QVector3D(10.0f + sw * 220.0f, 1.5f, 10.0f + sw * 220.0f);
        ring.color = QColor(255, 175, 95, static_cast<int>(120 * (1.0f - sw)));
        m_shaftBatch.push_back(ring);
    }

    if (shot.effects.contains(QStringLiteral("road_crack"))) {
        // Ground crack racing along Raja S.C. Mullick Road toward camera
        const int segs = static_cast<int>(std::clamp(shotT * 24.0f, 1.0f, 22.0f));
        for (int c = 0; c < segs; ++c) {
            PropInstanceSpec cr;
            const float cz = -150.0f - c * 1.75f;
            const float cx = -137.8f + std::sin(c * 1.9f) * 0.55f;
            cr.pos = QVector3D(cx, 0.05f, cz);
            cr.scale = QVector3D(0.32f, 0.05f, 1.95f);
            cr.euler = QVector3D(0.0f, std::cos(c * 1.9f) * 18.0f, 0.0f);
            cr.color = QColor(24, 16, 14, 245);
            m_fxBatch.push_back(cr);
        }
    }

    if (shot.effects.contains(QStringLiteral("dust"))) {
        for (int d = 0; d < 18; ++d) {
            PropInstanceSpec dp;
            dp.pos = QVector3D(-150.0f + (d * 17 % 75),
                               1.5f + ((d * 5) % 10) + shotT * 2.5f,
                               -190.0f + (d * 13 % 60));
            dp.scale = QVector3D(0.35f, 0.35f, 0.35f);
            dp.color = QColor(215, 165, 125, 105);
            m_fxBatch.push_back(dp);
        }
    }

    if (m_fxInst) m_fxInst->setInstances(m_fxBatch);
    if (m_shaftInst) m_shaftInst->setInstances(m_shaftBatch);
}

float CinematicPlayer::easeValue(const QString &mode, float t) const {
    if (mode == QLatin1String("easeIn")) return t * t;
    if (mode == QLatin1String("easeOut")) return 1.0f - (1.0f - t) * (1.0f - t);
    if (mode == QLatin1String("easeInOut")) return t * t * (3.0f - 2.0f * t);
    return t;
}

QColor CinematicPlayer::lerpColor(const QColor &a, const QColor &b, float t) const {
    const float u = std::clamp(t, 0.0f, 1.0f);
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * u,
                            a.greenF() + (b.greenF() - a.greenF()) * u,
                            a.blueF() + (b.blueF() - a.blueF()) * u, 1.0);
}

QString CinematicPlayer::currentShotName() const {
    if (m_shotIndex >= 0 && m_shotIndex < static_cast<int>(m_shots.size())) {
        return m_shots[m_shotIndex].name;
    }
    return QString();
}

bool CinematicPlayer::isTitleSlamShot() const {
    if (m_shotIndex >= 0 && m_shotIndex < static_cast<int>(m_shots.size())) {
        return m_shots[m_shotIndex].effects.contains(QStringLiteral("title_slam"));
    }
    return false;
}

void CinematicPlayer::printShotSchedule() const {
    qInfo() << "=========================================================================================";
    qInfo() << "                       INTRO CINEMATIC SHOT LIST (F17)                                   ";
    qInfo() << "=========================================================================================";
    float tCursor = 0.0f;
    for (int i = 0; i < static_cast<int>(m_shots.size()); ++i) {
        const Shot &s = m_shots[i];
        qInfo().nospace() << "  Shot " << (i + 1) << ": [" << QString::number(tCursor, 'f', 1) << "s - "
                          << QString::number(tCursor + s.duration, 'f', 1) << "s] ("
                          << QString::number(s.duration, 'f', 1) << "s) | " << s.name
                          << " | Cue=" << (s.soundCue.isEmpty() ? QStringLiteral("-") : s.soundCue)
                          << " | Text=\"" << s.text << "\"";
        tCursor += s.duration;
    }
    qInfo() << "  Total Duration:" << QString::number(m_totalDuration, 'f', 1) << "s";
    qInfo() << "=========================================================================================";
}

void CinematicPlayer::recordFrameProfile(float tileMs, float furnitureMs, float trafficMs,
                                           float fxMs, float frameTotalMs, int totalTris, bool shadowsOn) {
    if (!m_active) return;
    if (frameTotalMs > 0.1f) {
        const float instFps = 1000.0f / frameTotalMs;
        m_shotMinFps = std::min(m_shotMinFps, instFps);
    }
    m_shotFrameMsSum += frameTotalMs;
    m_shotTileMsSum += tileMs;
    m_shotFurnitureMsSum += furnitureMs;
    m_shotTrafficMsSum += trafficMs;
    m_shotFxMsSum += fxMs;
    m_shotTrisSum += static_cast<double>(totalTris);
    m_shotShadowsOn = shadowsOn;
}

void CinematicPlayer::printProfilingReport() const {
    qInfo() << "=========================================================================================";
    qInfo() << "                       INTRO CINEMATIC PROFILING REPORT                                  ";
    qInfo() << "=========================================================================================";
    for (int i = 0; i < static_cast<int>(m_shotProfiles.size()); ++i) {
        const ShotProfile &sp = m_shotProfiles[i];
        const float cpuTotal = sp.avgTileMs + sp.avgFurnitureMs + sp.avgTrafficMs + sp.avgFxMs;
        const float renderEstMs = std::max(0.0f, sp.avgFrameMs - cpuTotal);
        qInfo().nospace() << "  Shot #" << (i + 1) << " (" << sp.name << "): AvgFPS="
                          << QString::number(sp.avgFps, 'f', 1)
                          << (sp.avgFps < 45.0f ? " [UNDER 45]" : "")
                          << " | MinFPS=" << QString::number(sp.minFps, 'f', 1)
                          << " | Frame=" << QString::number(sp.avgFrameMs, 'f', 2) << "ms"
                          << " | TileBuild=" << QString::number(sp.avgTileMs, 'f', 2) << "ms"
                          << " | Furniture=" << QString::number(sp.avgFurnitureMs, 'f', 2) << "ms"
                          << " | Traffic/Ped=" << QString::number(sp.avgTrafficMs, 'f', 2) << "ms"
                          << " | FX=" << QString::number(sp.avgFxMs, 'f', 2) << "ms"
                          << " | Render/Shadow/GPU=" << QString::number(renderEstMs, 'f', 2) << "ms"
                          << " | Tris=" << static_cast<int>(sp.avgTris);
    }
    qInfo() << "=========================================================================================";
}
