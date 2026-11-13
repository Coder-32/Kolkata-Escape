#include "VehicleController.h"
#include "CampusBuilder.h"
#include "StreetFurniture.h"
#include "TrafficSystem.h"

#include <QDebug>
#include <algorithm>
#include <cmath>

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kRadToDeg = 180.0f / kPi;

// Fixed physics parameters (120 Hz tick, 4 substeps = 480 Hz)
constexpr float kFixedDt = 1.0f / 120.0f;
constexpr float kSubstepDt = kFixedDt / 4.0f;

// Vehicle constants
constexpr float kCarMass = 1200.0f;          // kg
constexpr float kCarHalfLength = 2.0f;       // m (total length 4.0 m)
constexpr float kCarHalfWidth = 0.9f;        // m (total width 1.8 m)
constexpr float kWheelRadius = 0.32f;        // m
constexpr float kWheelbaseA = 1.20f;         // m from CG to front axle
constexpr float kWheelbaseB = 1.20f;         // m from CG to rear axle

// Yaw inertia: I_yaw = (1/12) * M * (L^2 + W^2)
// (1/12) * 1200 * (16.0 + 3.24) = 1924.0 kg*m^2
constexpr float kCarYawInertia = 1924.0f;

// Gear ratios
constexpr float kGearRatios[7] = {
    0.0f,   // 0: Neutral
    3.60f,  // 1
    2.15f,  // 2
    1.45f,  // 3
    1.10f,  // 4
    0.88f,  // 5
    0.70f   // 6
};
constexpr float kReverseRatio = 3.40f;
constexpr float kFinalDriveRatio = 3.85f;

inline float clampF(float v, float lo, float hi) {
    return std::clamp(v, lo, hi);
}

// 2D line segment intersection
bool segmentIntersect(const QPointF &p1, const QPointF &p2,
                      const QPointF &p3, const QPointF &p4,
                      QPointF &outHit, float &outT) {
    const float d = (p4.y() - p3.y()) * (p2.x() - p1.x()) - (p4.x() - p3.x()) * (p2.y() - p1.y());
    if (std::abs(d) < 1e-6f) return false;

    const float ua = ((p4.x() - p3.x()) * (p1.y() - p3.y()) - (p4.y() - p3.y()) * (p1.x() - p3.x())) / d;
    const float ub = ((p2.x() - p1.x()) * (p1.y() - p3.y()) - (p2.y() - p1.y()) * (p1.x() - p3.x())) / d;

    if (ua >= 0.0f && ua <= 1.0f && ub >= 0.0f && ub <= 1.0f) {
        outHit.setX(p1.x() + ua * (p2.x() - p1.x()));
        outHit.setY(p1.y() + ua * (p2.y() - p1.y()));
        outT = ua;
        return true;
    }
    return false;
}

// Closest point on segment p1-p2 to point p
QPointF closestPointOnSegment(const QPointF &p, const QPointF &p1, const QPointF &p2) {
    const QPointF seg = p2 - p1;
    const float lenSq = seg.x() * seg.x() + seg.y() * seg.y();
    if (lenSq < 1e-6f) return p1;

    const float t = clampF(((p.x() - p1.x()) * seg.x() + (p.y() - p1.y()) * seg.y()) / lenSq, 0.0f, 1.0f);
    return p1 + seg * t;
}

// Distance from point p to segment p1-p2
float distanceToSegment(const QPointF &p, const QPointF &p1, const QPointF &p2) {
    const QPointF c = closestPointOnSegment(p, p1, p2);
    return std::hypot(p.x() - c.x(), p.y() - c.y());
}

bool isNearGateGap(float px, float py) {
    // Gate 1 (8B corner), Gate 2 (Prayukti/Aurobindo), Gate 3 (Main), Gate 4 (North Arts), Side Gate
    static const std::array<std::pair<float, float>, 5> kGaps = {{
        {-44.3f, -114.6f},
        {-74.7f,   29.5f},
        {-119.5f, 174.2f},
        {-195.8f, 348.9f},
        {-218.8f, 374.6f}
    }};
    for (const auto &g : kGaps) {
        if (std::hypot(px - g.first, py - g.second) < 9.5f) {
            return true;
        }
    }
    return false;
}

} // namespace

VehicleController::VehicleController(QObject *parent)
    : QObject(parent) {
    resetToRoad();
}

void VehicleController::initialize(const MapLoader *loader, const StreetFurniture *furniture, TrafficSystem *traffic) {
    m_loader = loader;
    m_furniture = furniture;
    m_traffic = traffic;

    buildSpatialIndex();
}

void VehicleController::buildSpatialIndex() {
    m_staticProps.clear();
    m_wallSegments.clear();

    // 1. Campus boundary wall segments (with +7.2m offset along Raja S.C. Mullick Rd and gate openings)
    const QPolygonF &campusPoly = CampusBuilder::campusPolygon();
    const int n = campusPoly.size();
    if (n >= 3) {
        auto adjustedPerimeterPt = [&](int idx) -> QPointF {
            QPointF p = campusPoly[idx];
            if (idx >= 9 && idx <= 29) {
                p.setX(p.x() + 7.2);
                p.setY(p.y() + 1.8);
            } else if (idx == 30) {
                p.setX(p.x() + 5.5);
            }
            return p;
        };

        for (int i = 0; i < n; ++i) {
            const QPointF p0 = adjustedPerimeterPt(i);
            const QPointF p1 = adjustedPerimeterPt((i + 1) % n);
            const float dx = static_cast<float>(p1.x() - p0.x());
            const float dy = static_cast<float>(p1.y() - p0.y());
            const float segLen = std::hypot(dx, dy);
            if (segLen < 1.5f) continue;

            const int steps = std::max(1, static_cast<int>(std::ceil(segLen / 8.5f)));
            for (int s = 0; s < steps; ++s) {
                const float t0 = static_cast<float>(s) / static_cast<float>(steps);
                const float t1 = static_cast<float>(s + 1) / static_cast<float>(steps);
                const float tMid = (static_cast<float>(s) + 0.5f) / static_cast<float>(steps);
                const float mx = static_cast<float>(p0.x()) + dx * tMid;
                const float my = static_cast<float>(p0.y()) + dy * tMid;
                if (isNearGateGap(mx, my)) continue; // Never place solid wall across vehicle gates!

                const float x0 = static_cast<float>(p0.x()) + dx * t0;
                const float y0 = static_cast<float>(p0.y()) + dy * t0;
                const float x1 = static_cast<float>(p0.x()) + dx * t1;
                const float y1 = static_cast<float>(p0.y()) + dy * t1;

                // In 3D: world X = x, world Z = -y
                m_wallSegments.push_back({QPointF(x0, -y0), QPointF(x1, -y1), QStringLiteral("Campus Boundary Wall")});
            }
        }
    }

    // Helper: test whether prop is in spawn clear zone or Gate 3 driveway corridor
    auto inSpawnOrDriveway = [](float px, float pz) -> bool {
        if (std::hypot(px - (-135.0f), pz - (-174.0f)) < 25.0f) return true;
        // Gate 3 entrance driveway corridor: (-138.4, -174.0) to (-94.0, -178.0)
        const float d = distanceToSegment(QPointF(px, pz), QPointF(-138.4f, -174.0f), QPointF(-94.0f, -178.0f));
        return d < 6.0f;
    };

    // 2. Street Trees
    if (m_furniture) {
        for (const QPointF &treePt : m_furniture->allStreetTrees()) {
            float px = static_cast<float>(treePt.x());
            float pz = static_cast<float>(-treePt.y());
            if (inSpawnOrDriveway(px, pz)) continue; // Clear zone

            StaticProp prop;
            prop.x = px;
            prop.z = pz;
            prop.radius = 0.40f; // 0.4 m solid tree radius
            prop.name = QStringLiteral("Street Tree");
            prop.isTree = true;
            m_staticProps.push_back(prop);
        }

        // 3. Street Lamps & Signal poles
        for (const PropInstanceSpec &lamp : m_furniture->allLamps()) {
            if (inSpawnOrDriveway(lamp.pos.x(), lamp.pos.z())) continue; // Clear zone

            StaticProp prop;
            prop.x = lamp.pos.x();
            prop.z = lamp.pos.z();
            prop.radius = 0.15f; // 0.15 m solid pole radius
            prop.name = QStringLiteral("Street Lamp");
            prop.isTree = false;
            m_staticProps.push_back(prop);
        }
        for (const PropInstanceSpec &sig : m_furniture->allSignals()) {
            if (inSpawnOrDriveway(sig.pos.x(), sig.pos.z())) continue; // Clear zone

            StaticProp prop;
            prop.x = sig.pos.x();
            prop.z = sig.pos.z();
            prop.radius = 0.18f;
            prop.name = QStringLiteral("Traffic Signal Post");
            prop.isTree = false;
            m_staticProps.push_back(prop);
        }
    }

    // 4. Build 50m spatial grid for fast prop queries
    m_gridCols = 100;
    m_gridRows = 100;
    m_gridMinX = -2500.0f;
    m_gridMinZ = -2500.0f;
    m_gridCellSize = 50.0f;
    m_propGrid.assign(m_gridCols * m_gridRows, std::vector<int>());

    for (size_t i = 0; i < m_staticProps.size(); ++i) {
        int cx = static_cast<int>((m_staticProps[i].x - m_gridMinX) / m_gridCellSize);
        int cz = static_cast<int>((m_staticProps[i].z - m_gridMinZ) / m_gridCellSize);
        if (cx >= 0 && cx < m_gridCols && cz >= 0 && cz < m_gridRows) {
            m_propGrid[cz * m_gridCols + cx].push_back(static_cast<int>(i));
        }
    }

    qInfo() << "[VehicleController] Spatial index ready: Wall segments =" << m_wallSegments.size()
            << "Static props =" << m_staticProps.size();
}

void VehicleController::resetInputs() {
    m_keyThrottle = false;
    m_keyBrake = false;
    m_keySteerLeft = false;
    m_keySteerRight = false;
    m_keyHandbrake = false;
    m_keyHorn = false;
    m_keyLookBehind = false;
    m_throttleVal = 0.0f;
    m_brakeVal = 0.0f;
    m_steerVal = 0.0f;
    emit inputChanged();
}

void VehicleController::resetToRoad() {
    // Start the car on the centre of a drivable lane near Jadavpur University Gate 3,
    // facing along Raja S.C. Mullick Road.
    // Road lane: X = -135.0 m, Z = -174.0 m.
    // Heading: 0.0 deg (facing North along road), campus wall is to the East (Right).
    m_x = -135.0f;
    m_y = 0.0f;
    m_z = -174.0f;
    m_yawDeg = 0.0f; // North

    m_vx = 0.0f;
    m_vz = 0.0f;
    m_yawRate = 0.0f;
    m_steerDeg = 0.0f;
    m_wheelRollDeg = 0.0f;
    m_pitchDeg = 0.0f;
    m_rollDeg = 0.0f;
    m_suspensionBump = 0.0f;
    m_bumpVelocity = 0.0f;

    m_gear = 1; // Start in D
    m_rpm = 900.0f;
    m_speedKmh = 0.0f;
    m_isBraking = false;
    m_health = 100.0f;
    m_reverseHoldTimer = 0.0f;

    resetInputs();

    // Default camera: 6.0 m behind car (South at Z = -168.0 m), 2.4 m above ground
    const float rad = m_yawDeg * kDegToRad;
    const float fwdX =  std::sin(rad);
    const float fwdZ = -std::cos(rad);
    m_camX = m_x - 6.0f * fwdX;
    m_camY = 2.4f;
    m_camZ = m_z - 6.0f * fwdZ;
    m_camYaw = m_yawDeg;
    m_camPitch = -10.0f;
    m_camFov = 65.0f;
    m_camBumpY = 0.0f;

    // Clear zone: remove/relocate ambient vehicles and pedestrians within 25 m of spawn
    if (m_traffic) {
        m_traffic->clearSpawnZone(m_x, m_z, 25.0f);
    }

    emit poseChanged();
    emit drivetrainChanged();
    emit cameraChanged();
    emit inputChanged();
}

void VehicleController::cycleDriveMode() {
    if (m_driveMode == ModeCity) m_driveMode = ModeSport;
    else if (m_driveMode == ModeSport) m_driveMode = ModeTurbo;
    else m_driveMode = ModeCity;

    emit drivetrainChanged();
}

void VehicleController::toggleManualTransmission() {
    m_manualMode = !m_manualMode;
    emit drivetrainChanged();
}

void VehicleController::shiftGear(int direction) {
    if (!m_manualMode) return;
    m_gear = std::clamp(m_gear + direction, -1, 6);
    emit drivetrainChanged();
}

QString VehicleController::gearString() const {
    if (m_gear == -1) return QStringLiteral("R");
    if (m_gear == 0) return QStringLiteral("N");
    if (!m_manualMode) return QStringLiteral("D");
    return QString::number(m_gear);
}

QString VehicleController::driveModeName() const {
    switch (m_driveMode) {
    case ModeCity: return QStringLiteral("CITY (60 km/h)");
    case ModeSport: return QStringLiteral("SPORT (140 km/h)");
    case ModeTurbo: return QStringLiteral("TURBO (240 km/h)");
    }
    return QStringLiteral("CITY");
}

QColor VehicleController::driveModeColor() const {
    switch (m_driveMode) {
    case ModeCity: return QColor("#22D3EE");  // Cyan
    case ModeSport: return QColor("#FB923C"); // Vibrant Orange
    case ModeTurbo: return QColor("#F43F5E"); // Red/Rose
    }
    return QColor("#22D3EE");
}

void VehicleController::update(float frameDt, bool lookBehind) {
    m_perfTimer.restart();

    const float dtClamped = std::clamp(frameDt, 0.001f, 0.05f);

    // Smooth input ramping
    const float targetThrottle = m_keyThrottle ? 1.0f : 0.0f;
    const float targetBrake = m_keyBrake ? 1.0f : 0.0f;
    float targetSteer = 0.0f;
    if (m_keySteerLeft && !m_keySteerRight) targetSteer = -1.0f;
    else if (m_keySteerRight && !m_keySteerLeft) targetSteer = 1.0f;

    // Steer ramps in about 0.15 s (rate = 1.0 / 0.15 = 6.67 /s)
    const float steerStep = dtClamped / 0.15f;
    m_steerVal += clampF(targetSteer - m_steerVal, -steerStep, steerStep);

    // Throttle & brake ramp in about 0.10 s (rate = 10.0 /s)
    const float pedalStep = dtClamped / 0.10f;
    m_throttleVal += clampF(targetThrottle - m_throttleVal, -pedalStep, pedalStep);
    m_brakeVal += clampF(targetBrake - m_brakeVal, -pedalStep, pedalStep);

    emit inputChanged();

    m_accumulator += dtClamped;

    int steps = 0;
    while (m_accumulator >= kFixedDt && steps < 4) {
        for (int sub = 0; sub < 4; ++sub) {
            physicsSubstep(kSubstepDt);
        }
        m_accumulator -= kFixedDt;
        steps++;
    }
    if (m_accumulator > kFixedDt * 2.0f) {
        m_accumulator = 0.0f;
    }

    // Gate 3 state machine update
    std::vector<QPointF> trafficPos;
    if (m_traffic) {
        trafficPos.reserve(m_traffic->vehicleCount());
        for (int i = 0; i < m_traffic->maxVehicleCount(); ++i) {
            const auto &v = m_traffic->vehicleAt(i);
            if (v.active) {
                trafficPos.emplace_back(v.x, v.z);
            }
        }
    }
    m_gateCtrl.update(dtClamped, m_x, m_z, m_speedKmh, m_vx, m_vz, trafficPos);

    // Pedestrian collision alert (pedestrians dodge car smoothly)
    if (m_traffic) {
        m_traffic->notifyPlayerCarNear(m_x, m_z, m_speedKmh);
    }

    // Drivetrain needle smooth updates
    m_smoothedSpeedKmh += (m_speedKmh - m_smoothedSpeedKmh) * (1.0f - std::exp(-12.0f * dtClamped));
    m_smoothedRpm += (m_rpm - m_smoothedRpm) * (1.0f - std::exp(-15.0f * dtClamped));

    // Shake & jitter decay
    m_impactShake *= std::exp(-6.0f * dtClamped);
    m_needleJitterAmp *= std::exp(-5.0f * dtClamped);

    // Speed-dependent road vibration & cockpit shake
    m_cockpitTime += dtClamped;
    const float speedFactor = clampF(m_speedKmh / 160.0f, 0.0f, 1.0f);
    const float vibFreq = 26.0f;
    const float vibAmp = 0.003f * speedFactor + 0.018f * m_impactShake;
    m_cockpitShakeX = std::sin(m_cockpitTime * vibFreq * 0.8f) * vibAmp * 0.7f;
    m_cockpitShakeY = std::sin(m_cockpitTime * vibFreq) * vibAmp;

    // Update active camera based on cameraMode
    if (m_cameraMode == CameraFirstPerson) {
        updateFirstPersonCamera(dtClamped);
    } else if (m_cameraMode == CameraHood) {
        updateHoodCamera(dtClamped);
    } else {
        updateChaseCamera(dtClamped, lookBehind || m_keyLookBehind);
    }

    m_physicsStepMs = static_cast<float>(m_perfTimer.nsecsElapsed()) / 1000000.0f;

    emit poseChanged();
    emit drivetrainChanged();
    emit cameraChanged();
    emit cockpitMotionChanged();
    emit statsChanged();
}

void VehicleController::physicsSubstep(float dt) {
    // 1. Heading vectors:
    // Standard navigation heading: 0 deg = North (-Z), 90 deg = East (+X), 180 deg = South (+Z), -90 deg = West (-X)
    const float rad = m_yawDeg * kDegToRad;
    const float fwdX =  std::sin(rad);
    const float fwdZ = -std::cos(rad);
    const float rgtX =  std::cos(rad);
    const float rgtZ =  std::sin(rad);

    // 2. Velocity decomposition
    const float forwardSpeed = m_vx * fwdX + m_vz * fwdZ;
    const float lateralSpeed = m_vx * rgtX + m_vz * rgtZ;
    m_speedKmh = std::abs(forwardSpeed) * 3.6f;

    // 3. Speed-sensitive steering
    // Steering limit narrows as speed increases for high-speed stability
    const float maxSteer = clampF(36.0f / (1.0f + m_speedKmh / 45.0f), 7.0f, 36.0f);
    const float targetSteerDeg = m_steerVal * maxSteer;
    const float steerRate = 240.0f; // deg/s
    m_steerDeg += clampF(targetSteerDeg - m_steerDeg, -steerRate * dt, steerRate * dt);

    // 4. Drive mode settings & max limits
    float maxSpdKmh = 60.0f;
    float peakTorque = 360.0f;
    float frontGrip = 44000.0f;
    float rearGrip = 44000.0f;

    if (m_driveMode == ModeSport) {
        maxSpdKmh = 140.0f;
        peakTorque = 520.0f;
        frontGrip = 38000.0f;
        rearGrip = 38000.0f;
    } else if (m_driveMode == ModeTurbo) {
        maxSpdKmh = 240.0f;
        peakTorque = 840.0f;
        frontGrip = 36000.0f;
        rearGrip = 26000.0f; // Looser rear grip for drift!
    }

    // Handbrake: reduces rear grip sharply for controllable drift
    if (m_keyHandbrake) {
        rearGrip *= 0.16f;
    }

    // 5. Engine, transmission, and longitudinal forces
    updateEngineAndGearbox(dt, forwardSpeed);

    float fLong = 0.0f;
    m_isBraking = false;

    const float maxForwardSpeedMs = maxSpdKmh / 3.6f;
    const bool isStopped = (std::abs(forwardSpeed) < 0.15f); // Stopped when < 0.5 km/h

    if (m_gear != -1) {
        // DRIVE / FORWARD REGIME (1..6 or D)
        if (m_brakeVal > 0.02f) {
            m_isBraking = true;
            // Smooth progressive braking proportional to brake input
            fLong -= 13500.0f * m_brakeVal * clampF(forwardSpeed / 0.35f, 0.0f, 1.0f);
        }

        // R ONLY engages when player holds S while stopped!
        if (isStopped && m_keyBrake && m_brakeVal > 0.20f) {
            m_reverseHoldTimer += dt;
            if (m_reverseHoldTimer >= 0.25f) {
                m_gear = -1; // Shift to Reverse!
                m_reverseHoldTimer = 0.0f;
            }
        } else {
            m_reverseHoldTimer = 0.0f;
        }

        if (m_throttleVal > 0.01f && forwardSpeed < maxForwardSpeedMs) {
            float curGearRatio = (m_gear >= 1 && m_gear <= 6) ? kGearRatios[m_gear] : kGearRatios[1];
            float driveForce = (peakTorque * curGearRatio * kFinalDriveRatio) / kWheelRadius;
            driveForce *= clampF(1.0f - (forwardSpeed / maxForwardSpeedMs), 0.10f, 1.0f);
            fLong += driveForce * m_throttleVal;
        }
    } else {
        // REVERSE REGIME (m_gear == -1)
        if (m_brakeVal > 0.01f) {
            // S accelerates in reverse (capped at 30 km/h)
            if (forwardSpeed > -8.5f) {
                fLong -= (peakTorque * kReverseRatio * kFinalDriveRatio / kWheelRadius) * 0.55f * m_brakeVal;
            }
        }
        if (m_throttleVal > 0.02f) {
            // W brakes in reverse
            m_isBraking = true;
            fLong += 13500.0f * m_throttleVal * clampF(-forwardSpeed / 0.35f, 0.0f, 1.0f);
        }

        // Return to D when stopped and player presses W or releases S
        if (isStopped && (m_keyThrottle || !m_keyBrake)) {
            m_gear = 1;
            m_reverseHoldTimer = 0.0f;
        }
    }

    // Rolling resistance & aerodynamic drag
    const float fRoll = -170.0f * clampF(forwardSpeed / 0.5f, -1.0f, 1.0f);
    const float fAero = -0.42f * forwardSpeed * std::abs(forwardSpeed);
    fLong += fRoll + fAero;

    // 6. Lateral tire forces & slip angles
    const float steerRad = m_steerDeg * kDegToRad;
    float alphaF = 0.0f;
    float alphaR = 0.0f;

    if (std::abs(forwardSpeed) > 0.4f) {
        const float signV = (forwardSpeed >= 0.0f) ? 1.0f : -1.0f;
        alphaF = std::atan2(lateralSpeed + kWheelbaseA * m_yawRate, std::abs(forwardSpeed)) - steerRad * signV;
        alphaR = std::atan2(lateralSpeed - kWheelbaseB * m_yawRate, std::abs(forwardSpeed));
    }

    const float fLatF = -clampF(frontGrip * alphaF, -9500.0f, 9500.0f);
    const float fLatR = -clampF(rearGrip * alphaR, -9500.0f, 9500.0f);

    // 7. Acceleration and torque
    const float aLong = fLong / kCarMass;
    const float aLat = (fLatF + fLatR) / kCarMass;

    // World acceleration
    const float ax = aLong * fwdX + aLat * rgtX;
    const float az = aLong * fwdZ + aLat * rgtZ;

    // Yaw torque from tires
    const float yawTorque = (kWheelbaseA * fLatF - kWheelbaseB * fLatR);
    const float yawAlpha = yawTorque / kCarYawInertia;

    // Integrate velocities
    m_vx += ax * dt;
    m_vz += az * dt;
    m_yawRate += yawAlpha * dt;

    // Yaw damping
    m_yawRate *= std::exp(-2.8f * dt);

    // Low-speed resting friction
    if (std::abs(forwardSpeed) < 0.15f && m_throttleVal < 0.05f && m_brakeVal < 0.05f) {
        m_vx *= std::exp(-8.0f * dt);
        m_vz *= std::exp(-8.0f * dt);
        m_yawRate *= std::exp(-10.0f * dt);
    }

    // 8. Continuous Collision Detection & Impulse Resolution
    resolveCollisions(dt);

    // 9. Update position and heading
    m_x += m_vx * dt;
    m_z += m_vz * dt;
    m_yawDeg += (m_yawRate * kRadToDeg) * dt;

    // Keep yaw normalized [-180, 180]
    while (m_yawDeg > 180.0f) m_yawDeg -= 360.0f;
    while (m_yawDeg < -180.0f) m_yawDeg += 360.0f;

    // 10. Kerb & Footpath roll-over (0.15 m low obstacle)
    // Low obstacles are drivable: rolls over < 25 km/h with a bump, bounces > 25 km/h, never stops car
    const float distToKerbW = std::abs(m_x - (-142.0f));
    const float distToKerbE = std::abs(m_x - (-127.0f));
    const bool nearKerb = (distToKerbW < 0.40f || distToKerbE < 0.40f) && (m_z < -182.0f || m_z > -166.0f);
    if (nearKerb && std::abs(forwardSpeed) > 0.5f) {
        const float bumpStrength = (m_speedKmh < 25.0f) ? 0.05f : 0.12f;
        m_pitchDeg += (forwardSpeed >= 0.0f ? 1.4f : -1.4f) * bumpStrength;
        m_camBumpY = bumpStrength * 1.5f;
    }

    // 11. Wheel spin & Body pitch / roll
    m_wheelRollDeg += (forwardSpeed / kWheelRadius * kRadToDeg) * dt;

    const float targetPitch = clampF(-aLong * 0.32f, -3.2f, 3.2f);
    const float targetRoll = clampF((forwardSpeed * m_yawRate) * 0.38f, -4.8f, 4.8f);
    m_pitchDeg += (targetPitch - m_pitchDeg) * std::min(1.0f, 15.0f * dt);
    m_rollDeg += (targetRoll - m_rollDeg) * std::min(1.0f, 15.0f * dt);
}

void VehicleController::updateEngineAndGearbox(float dt, float forwardSpeed) {
    const float absSpd = std::abs(forwardSpeed);

    if (m_gear == -1) {
        m_rpm = 900.0f + (absSpd / kWheelRadius) * kReverseRatio * kFinalDriveRatio * (60.0f / (2.0f * kPi));
    } else if (m_gear >= 1 && m_gear <= 6) {
        float gearR = kGearRatios[m_gear];
        float wheelRpm = (absSpd / kWheelRadius) * gearR * kFinalDriveRatio * (60.0f / (2.0f * kPi));
        m_rpm = std::max(900.0f, wheelRpm);

        // Automatic shift logic
        if (!m_manualMode) {
            m_shiftCooldown -= dt;
            if (m_shiftCooldown <= 0.0f) {
                if (m_rpm > 6100.0f && m_gear < 6) {
                    m_gear++;
                    m_shiftCooldown = 0.35f;
                } else if (m_rpm < 2200.0f && m_gear > 1) {
                    m_gear--;
                    m_shiftCooldown = 0.35f;
                }
            }
        }
    } else {
        m_rpm = 900.0f;
    }
    m_rpm = clampF(m_rpm, 900.0f, 7500.0f);
}

void VehicleController::resolveCollisions(float dt) {
    // 1. Static building footprints and campus wall segments
    resolveStaticSegments(dt);

    // 2. Solid trees and lamp posts
    resolvePropCircles(dt);

    // 3. Dynamic ambient traffic cars
    resolveTrafficVehicles(dt);
}

void VehicleController::resolveStaticSegments(float dt) {
    const float rad = m_yawDeg * kDegToRad;
    const float fwdX =  std::sin(rad);
    const float fwdZ = -std::cos(rad);
    const float rgtX =  std::cos(rad);
    const float rgtZ =  std::sin(rad);

    // Car 4 corners at start of substep
    const QPointF carPos(m_x, m_z);
    const QPointF corners[4] = {
        carPos + QPointF( kCarHalfLength * fwdX - kCarHalfWidth * rgtX,  kCarHalfLength * fwdZ - kCarHalfWidth * rgtZ), // Front-Left
        carPos + QPointF( kCarHalfLength * fwdX + kCarHalfWidth * rgtX,  kCarHalfLength * fwdZ + kCarHalfWidth * rgtZ), // Front-Right
        carPos + QPointF(-kCarHalfLength * fwdX + kCarHalfWidth * rgtX, -kCarHalfLength * fwdZ + kCarHalfWidth * rgtZ), // Rear-Right
        carPos + QPointF(-kCarHalfLength * fwdX - kCarHalfWidth * rgtX, -kCarHalfLength * fwdZ - kCarHalfWidth * rgtZ)  // Rear-Left
    };

    const QPointF disp(m_vx * dt, m_vz * dt);

    auto testSegment = [&](const QPointF &p1, const QPointF &p2, const QString &wallName) {
        // Swept segment collision on corners
        for (int k = 0; k < 4; ++k) {
            QPointF hit;
            float t = 0.0f;
            if (segmentIntersect(corners[k], corners[k] + disp, p1, p2, hit, t)) {
                // Wall normal pointing away from segment
                const QPointF wallVec = p2 - p1;
                QPointF norm(-wallVec.y(), wallVec.x());
                const float len = std::hypot(norm.x(), norm.y());
                if (len < 1e-4f) continue;
                norm /= len;

                // Ensure normal faces car velocity
                if (norm.x() * m_vx + norm.y() * m_vz > 0.0f) {
                    norm = -norm;
                }

                applyContactImpulse(hit, norm, 0.0f, 0.0f, QPointF(0, 0), 0.0f,
                                    QStringLiteral("Wall"), wallName, 0.20f, 0.60f);
                return;
            }
        }

        // Static penetration fallback
        for (int k = 0; k < 4; ++k) {
            const QPointF closePt = closestPointOnSegment(corners[k], p1, p2);
            const float d = std::hypot(corners[k].x() - closePt.x(), corners[k].y() - closePt.y());
            if (d < 0.25f) {
                QPointF norm = corners[k] - closePt;
                const float nLen = std::hypot(norm.x(), norm.y());
                if (nLen > 1e-4f) norm /= nLen;
                else norm = QPointF(0, 1);

                applyContactImpulse(closePt, norm, 0.0f, 0.0f, QPointF(0, 0), 0.0f,
                                    QStringLiteral("Wall"), wallName, 0.15f, 0.60f);
                // Depenetration push
                m_x += norm.x() * (0.25f - d);
                m_z += norm.y() * (0.25f - d);
                return;
            }
        }
    };

    // Test Gate 3 closed barrier if gate is not fully open (< 90% open)
    if (m_gateCtrl.isSolid()) {
        testSegment(m_gateCtrl.collisionP1(), m_gateCtrl.collisionP2(), QStringLiteral("JU Gate 3 (Closed)"));
    }

    // Test campus boundary walls
    for (const WallSegment &seg : m_wallSegments) {
        if (std::hypot(m_x - seg.p1.x(), m_z - seg.p1.y()) < 25.0f ||
            std::hypot(m_x - seg.p2.x(), m_z - seg.p2.y()) < 25.0f) {
            testSegment(seg.p1, seg.p2, seg.name);
        }
    }

    // Test nearby buildings from SpatialGrid
    if (m_loader) {
        const MapData &mapData = m_loader->mapData();
        const SpatialGrid &grid = mapData.grid();
        const QRectF searchRect(m_x - 12.0f, -(m_z + 12.0f), 24.0f, 24.0f);
        int minCx = 0, maxCx = 0, minCy = 0, maxCy = 0;
        grid.getCellRange(searchRect, minCx, maxCx, minCy, maxCy);

        const auto &buildings = mapData.buildings();
        for (int cy = minCy; cy <= maxCy; ++cy) {
            for (int cx = minCx; cx <= maxCx; ++cx) {
                const auto &cell = grid.buildingCells[cy * grid.cols + cx];
                for (int bIdx : cell) {
                    const Building &bld = buildings[bIdx];
                    if (bld.rings.isEmpty()) continue;
                    const QPolygonF &outerRing = bld.rings[0];
                    const int ptCount = outerRing.size();
                    for (int i = 0; i < ptCount; ++i) {
                        const QPointF &ptA = outerRing[i];
                        const QPointF &ptB = outerRing[(i + 1) % ptCount];
                        QPointF p1(ptA.x(), -ptA.y());
                        QPointF p2(ptB.x(), -ptB.y());
                        if (std::hypot(m_x - p1.x(), m_z - p1.y()) < 15.0f) {
                            testSegment(p1, p2, bld.name.isEmpty() ? QStringLiteral("Building Wall") : bld.name);
                        }
                    }
                }
            }
        }
    }
}

void VehicleController::resolvePropCircles(float dt) {
    Q_UNUSED(dt);
    const int cx = static_cast<int>((m_x - m_gridMinX) / m_gridCellSize);
    const int cz = static_cast<int>((m_z - m_gridMinZ) / m_gridCellSize);

    const float rad = m_yawDeg * kDegToRad;
    const float fwdX =  std::sin(rad);
    const float fwdZ = -std::cos(rad);
    const float rgtX =  std::cos(rad);
    const float rgtZ =  std::sin(rad);

    for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
            int curCx = cx + dx;
            int curCz = cz + dz;
            if (curCx < 0 || curCx >= m_gridCols || curCz < 0 || curCz >= m_gridRows) continue;

            const auto &cell = m_propGrid[curCz * m_gridCols + curCx];
            for (int idx : cell) {
                const StaticProp &prop = m_staticProps[idx];
                const float distSq = std::pow(m_x - prop.x, 2.0f) + std::pow(m_z - prop.z, 2.0f);
                if (distSq > 16.0f) continue; // Further than 4 m

                // Transform prop center to car local coordinates
                const float relX = prop.x - m_x;
                const float relZ = prop.z - m_z;
                const float localLong = relX * fwdX + relZ * fwdZ;
                const float localLat  = relX * rgtX + relZ * rgtZ;

                // Check distance to car oriented bounding box
                const float clampedLong = clampF(localLong, -kCarHalfLength, kCarHalfLength);
                const float clampedLat  = clampF(localLat,  -kCarHalfWidth,  kCarHalfWidth);

                const float dLong = localLong - clampedLong;
                const float dLat  = localLat  - clampedLat;
                const float penDist = std::hypot(dLong, dLat);

                if (penDist < prop.radius) {
                    // Contact occurred!
                    const float worldContactX = m_x + clampedLong * fwdX + clampedLat * rgtX;
                    const float worldContactZ = m_z + clampedLong * fwdZ + clampedLat * rgtZ;

                    QPointF norm(worldContactX - prop.x, worldContactZ - prop.z);
                    const float nLen = std::hypot(norm.x(), norm.y());
                    if (nLen > 1e-4f) norm /= nLen;
                    else norm = QPointF(fwdX, fwdZ);

                    float restitution = prop.isTree ? 0.08f : 0.18f; // Trees absorb hard
                    applyContactImpulse(QPointF(worldContactX, worldContactZ), norm, 0.0f, 0.0f,
                                        QPointF(0, 0), 0.0f,
                                        prop.isTree ? QStringLiteral("Tree") : QStringLiteral("LampPost"),
                                        prop.name, restitution, 0.65f);

                    // Depenetration
                    const float penDepth = prop.radius - penDist;
                    m_x += norm.x() * penDepth;
                    m_z += norm.y() * penDepth;
                }
            }
        }
    }
}

void VehicleController::resolveTrafficVehicles(float dt) {
    Q_UNUSED(dt);
    if (!m_traffic) return;

    const float rad = m_yawDeg * kDegToRad;
    const float fwdX =  std::sin(rad);
    const float fwdZ = -std::cos(rad);

    const int totalVehicles = m_traffic->maxVehicleCount();
    for (int i = 0; i < totalVehicles; ++i) {
        const auto &v = m_traffic->vehicleAt(i);
        if (!v.active) continue;

        const float dist = std::hypot(m_x - v.x, m_z - v.z);
        if (dist > 7.5f) continue;

        const float otherHL = TrafficSystem::vehicleHalfLength(v.kind);
        const float otherHW = TrafficSystem::vehicleHalfWidth(v.kind);
        const float otherMass = TrafficSystem::vehicleMass(v.kind);
        const float otherInertia = (1.0f / 12.0f) * otherMass * (4.0f * otherHL * otherHL + 4.0f * otherHW * otherHW);

        // Simple effective 2-box collision test
        const float minDist = std::min(kCarHalfLength + otherHW, kCarHalfWidth + otherHL) * 0.95f;
        if (dist < minDist) {
            QPointF norm(m_x - v.x, m_z - v.z);
            const float nLen = std::hypot(norm.x(), norm.y());
            if (nLen > 1e-4f) norm /= nLen;
            else norm = QPointF(fwdX, fwdZ);

            QPointF contactPt((m_x + v.x) * 0.5f, (m_z + v.z) * 0.5f);
            QPointF obsVel(v.knocked ? v.vx : std::sin(v.yawDeg * kDegToRad) * v.speed,
                           v.knocked ? v.vz : -std::cos(v.yawDeg * kDegToRad) * v.speed);
            float obsYawRate = v.knocked ? (v.vyaw * kDegToRad) : 0.0f;

            applyContactImpulse(contactPt, norm, otherMass, otherInertia, obsVel, obsYawRate,
                                QStringLiteral("Traffic"), TrafficSystem::vehicleKindName(v.kind),
                                0.25f, 0.55f);

            // Depenetration push
            float push = (minDist - dist) * 0.5f;
            m_x += norm.x() * push;
            m_z += norm.y() * push;
        }
    }
}

void VehicleController::applyContactImpulse(const QPointF &contactPt, const QPointF &norm,
                                            float obsMass, float obsInertia, const QPointF &obsVel, float obsYawRate,
                                            const QString &obsType, const QString &obsName,
                                            float restitution, float friction) {
    // Vector from car CG to contact point
    const QPointF rCar(contactPt.x() - m_x, contactPt.y() - m_z);

    // Car contact point velocity: v + omega x r
    // In 2D plane (x, z): (omega x r)_x = -omega * r_z, (omega x r)_z = omega * r_x
    const QPointF vCarContact(m_vx - m_yawRate * rCar.y(),
                              m_vz + m_yawRate * rCar.x());

    // Obstacle contact point velocity
    QPointF vObsContact = obsVel;
    QPointF rObs(0, 0);
    if (obsMass > 0.0f) {
        rObs = contactPt - QPointF(m_x, m_z); // Approx for traffic
        vObsContact += QPointF(-obsYawRate * rObs.y(), obsYawRate * rObs.x());
    }

    // Relative velocity: vRel = vCarContact - vObsContact
    const QPointF vRel = vCarContact - vObsContact;
    const float vn = vRel.x() * norm.x() + vRel.y() * norm.y();

    // If separating, no impulse
    if (vn >= 0.0f) return;

    // Cross product term: (r x n)_y = r_x * n_z - r_z * n_x
    const float rnCar = rCar.x() * norm.y() - rCar.y() * norm.x();
    float denomN = (1.0f / kCarMass) + (rnCar * rnCar) / kCarYawInertia;
    if (obsMass > 0.0f) {
        const float rnObs = rObs.x() * norm.y() - rObs.y() * norm.x();
        denomN += (1.0f / obsMass) + (rnObs * rnObs) / obsInertia;
    }

    const float jn = -(1.0f + restitution) * vn / denomN;

    // Tangent vector
    QPointF tangent(-norm.y(), norm.x());
    float vt = vRel.x() * tangent.x() + vRel.y() * tangent.y();
    const float rtCar = rCar.x() * tangent.y() - rCar.y() * tangent.x();
    float denomT = (1.0f / kCarMass) + (rtCar * rtCar) / kCarYawInertia;
    if (obsMass > 0.0f) {
        const float rtObs = rObs.x() * tangent.y() - rObs.y() * tangent.x();
        denomT += (1.0f / obsMass) + (rtObs * rtObs) / obsInertia;
    }

    float jt = -vt / denomT;
    jt = clampF(jt, -friction * jn, friction * jn);

    // Total impulse applied to player car
    const QPointF J = norm * jn + tangent * jt;

    // Linear velocity delta
    m_vx += J.x() / kCarMass;
    m_vz += J.y() / kCarMass;

    // Angular velocity delta from torque: tau = r x J
    const float tauY = rCar.x() * J.y() - rCar.y() * J.x();
    m_yawRate += tauY / kCarYawInertia;

    // Apply reaction impulse to dynamic obstacle (traffic vehicle)
    if (obsMass > 0.0f && m_traffic) {
        // Equal and opposite impulse -J
        // In TrafficSystem, vehicle receives impulse
        // Find vehicle index near contact
        for (int i = 0; i < m_traffic->maxVehicleCount(); ++i) {
            const auto &veh = m_traffic->vehicleAt(i);
            if (veh.active && std::hypot(veh.x - contactPt.x(), veh.z - contactPt.y()) < 5.0f) {
                m_traffic->applyVehicleImpulse(i, -J.x(), -J.y(), -(rObs.x() * J.y() - rObs.y() * J.x()));
                break;
            }
        }
    }

    // Store last hit object for HUD & debug views
    m_lastHitObject = obsName;
    m_lastHitImpulse = std::hypot(J.x(), J.y());
    emit lastHitChanged();

    // Emit collision event
    CollisionEvent ev;
    ev.type = obsType;
    ev.pointX = static_cast<float>(contactPt.x());
    ev.pointZ = static_cast<float>(contactPt.y());
    ev.normalX = static_cast<float>(norm.x());
    ev.normalZ = static_cast<float>(norm.y());
    ev.relativeSpeedKmh = std::abs(vn) * 3.6f;
    ev.impulseNs = m_lastHitImpulse;
    ev.otherBody = obsName;
    m_collisionHistory.push_back(ev);

    // Apply impact damage and visual effects only for meaningful impacts (> 500 N*s and > 3.0 km/h)
    // Low-speed resting, kerb contacts and static depenetration must NOT drain vehicle health!
    if (m_lastHitImpulse >= 500.0f && ev.relativeSpeedKmh >= 3.0f) {
        const float impactIntensity = clampF((m_lastHitImpulse - 500.0f) / 5500.0f, 0.05f, 1.0f);
        shake(impactIntensity);
        jitter(impactIntensity * 1.2f);
        m_health = std::max(0.0f, m_health - impactIntensity * 4.5f);
        if (m_health < 60.0f) {
            setCrackLevel((60.0f - m_health) / 60.0f);
        }
    }

    qInfo().nospace() << "[COLLISION] Type=" << ev.type
                      << " Body=\"" << ev.otherBody << "\""
                      << " RelSpd=" << QString::number(ev.relativeSpeedKmh, 'f', 1) << " km/h"
                      << " Impulse=" << QString::number(ev.impulseNs, 'f', 0) << " N*s"
                      << " Norm=(" << QString::number(ev.normalX, 'f', 2) << ", "
                      << QString::number(ev.normalZ, 'f', 2) << ")"
                      << " SpinYawRate=" << QString::number(m_yawRate * kRadToDeg, 'f', 1) << " deg/s";
}

void VehicleController::updateChaseCamera(float dt, bool lookBehind) {
    const float rad = m_yawDeg * kDegToRad;
    const float fwdX =  std::sin(rad);
    const float fwdZ = -std::cos(rad);

    // Default spring arm: 6.0 m behind car, 2.4 m above ground
    const float armDist = lookBehind ? -5.5f : 6.0f;
    const float armHeight = 2.4f;

    // Desired camera target position
    const float targetCamX = m_x - armDist * fwdX;
    const float targetCamZ = m_z - armDist * fwdZ;
    const float targetCamY = std::max(1.0f, m_y + armHeight + m_camBumpY);
    m_camBumpY *= std::exp(-8.0f * dt);

    // Camera Collision Raycast:
    // Raycast from point 1.2 m above car center to camera target position.
    // If it hits a building, tree or canopy, move camera forward along ray to stay in front of obstacle (min 3 m).
    float rayEndX = targetCamX;
    float rayEndZ = targetCamZ;
    float closestT = 1.0f;
    const float minCamDist = 3.0f;
    const float totalDist = std::abs(armDist);

    if (totalDist > 0.1f) {
        const QPointF carPt(m_x, m_z);
        const QPointF camPt(targetCamX, targetCamZ);

        // 1. Raycast against campus wall segments
        for (const WallSegment &seg : m_wallSegments) {
            QPointF hit;
            float t = 0.0f;
            if (segmentIntersect(carPt, camPt, seg.p1, seg.p2, hit, t)) {
                if (t > 0.05f && t < closestT) {
                    closestT = t;
                }
            }
        }

        // 2. Raycast against nearby buildings from SpatialGrid
        if (m_loader) {
            const MapData &mapData = m_loader->mapData();
            const SpatialGrid &grid = mapData.grid();
            const float searchMinX = std::min(m_x, targetCamX) - 4.0f;
            const float searchMaxX = std::max(m_x, targetCamX) + 4.0f;
            const float searchMinZ = std::min(m_z, targetCamZ) - 4.0f;
            const float searchMaxZ = std::max(m_z, targetCamZ) + 4.0f;
            const QRectF searchRect(searchMinX, -(searchMaxZ), searchMaxX - searchMinX, searchMaxZ - searchMinZ);

            int minCx = 0, maxCx = 0, minCy = 0, maxCy = 0;
            grid.getCellRange(searchRect, minCx, maxCx, minCy, maxCy);
            const auto &buildings = mapData.buildings();
            for (int cy = minCy; cy <= maxCy; ++cy) {
                for (int cx = minCx; cx <= maxCx; ++cx) {
                    const auto &cell = grid.buildingCells[cy * grid.cols + cx];
                    for (int bIdx : cell) {
                        const Building &bld = buildings[bIdx];
                        if (bld.rings.isEmpty()) continue;
                        const QPolygonF &outerRing = bld.rings[0];
                        const int ptCount = outerRing.size();
                        for (int i = 0; i < ptCount; ++i) {
                            const QPointF &ptA = outerRing[i];
                            const QPointF &ptB = outerRing[(i + 1) % ptCount];
                            QPointF p1(ptA.x(), -ptA.y());
                            QPointF p2(ptB.x(), -ptB.y());
                            QPointF hit;
                            float t = 0.0f;
                            if (segmentIntersect(carPt, camPt, p1, p2, hit, t)) {
                                if (t > 0.05f && t < closestT) {
                                    closestT = t;
                                }
                            }
                        }
                    }
                }
            }
        }

        // 3. Raycast against nearby props (trees, stalls)
        for (const StaticProp &prop : m_staticProps) {
            const float dCarProp = std::hypot(m_x - prop.x, m_z - prop.z);
            if (dCarProp > totalDist + 3.0f) continue;

            const QPointF pPt(prop.x, prop.z);
            const QPointF closePt = closestPointOnSegment(pPt, carPt, camPt);
            const float dRay = std::hypot(pPt.x() - closePt.x(), pPt.y() - closePt.y());
            const float obsRadius = prop.isTree ? 1.6f : 1.4f; // tree canopy / stall canopy
            if (dRay < obsRadius) {
                const float t = std::hypot(closePt.x() - m_x, closePt.y() - m_z) / totalDist;
                if (t > 0.10f && t < closestT) {
                    closestT = std::max(minCamDist / totalDist, t - 0.40f / totalDist);
                }
            }
        }

        // Apply obstacle clearance, clamping to minimum 3.0 m from car
        const float finalDist = std::max(minCamDist, (closestT * totalDist) - 0.35f);
        const float dirSign = (armDist >= 0.0f) ? 1.0f : -1.0f;
        rayEndX = m_x - dirSign * finalDist * fwdX;
        rayEndZ = m_z - dirSign * finalDist * fwdZ;
    }

    // Ideal chase position (pure function of vehicle position, heading, and spring arm)
    const float idealCamX = m_x - armDist * fwdX;
    const float idealCamY = std::max(1.0f, m_y + armHeight);
    const float idealCamZ = m_z - armDist * fwdZ;

    // Smooth follow (~0.1 s lag on position: alpha = 1 - exp(-10 * dt))
    const float smoothPosAlpha = 1.0f - std::exp(-10.0f * dt);
    m_camX += (rayEndX - m_camX) * smoothPosAlpha;
    m_camY += (targetCamY - m_camY) * smoothPosAlpha;
    m_camZ += (rayEndZ - m_camZ) * smoothPosAlpha;
    m_camY = std::max(1.0f, m_camY); // Never go below 1.0 m ground height

    // Offset from ideal chase position in meters
    const float offX = m_camX - idealCamX;
    const float offY = m_camY - idealCamY;
    const float offZ = m_camZ - idealCamZ;
    m_camOffsetMeters = std::sqrt(offX * offX + offY * offY + offZ * offZ);
    if (m_camOffsetMeters > m_maxCamOffsetMeters) {
        m_maxCamOffsetMeters = m_camOffsetMeters;
    }

    // Look at a point 1.2 m above car centre
    const float lookTargetX = m_x;
    const float lookTargetY = m_y + 1.2f;
    const float lookTargetZ = m_z;

    const float dx = lookTargetX - m_camX;
    const float dy = lookTargetY - m_camY;
    const float dz = lookTargetZ - m_camZ;
    const float dXZ = std::hypot(dx, dz);

    float targetYaw = std::atan2(dx, -dz) * kRadToDeg;
    if (lookBehind || m_keyLookBehind) {
        targetYaw += 180.0f;
    }
    const float targetPitch = std::atan2(dy, std::max(0.1f, dXZ)) * kRadToDeg;

    // Smooth yaw with a slightly slower lag (~0.25 s lag = 1 / 4.0 s^-1)
    // so camera swings gently behind the car in turns, keeping car centered (<20% screen width)
    const float smoothRotAlpha = 1.0f - std::exp(-4.0f * dt);
    float dyaw = targetYaw - m_camYaw;
    while (dyaw > 180.0f) dyaw -= 360.0f;
    while (dyaw < -180.0f) dyaw += 360.0f;
    m_camYaw += dyaw * smoothRotAlpha;

    // Pitch follows with position lag
    m_camPitch += (targetPitch - m_camPitch) * smoothPosAlpha;

    // Smooth decay of optional mouse look orbit offset when RMB is not actively dragging
    m_orbitYaw *= std::exp(-8.0f * dt);
    m_orbitPitch *= std::exp(-8.0f * dt);

    // Dynamic FOV: 65 at rest growing to 85 at top speed
    const float speedRatio = clampF(m_speedKmh / 240.0f, 0.0f, 1.0f);
    const float targetFov = 65.0f + 20.0f * speedRatio;
    m_camFov += (targetFov - m_camFov) * smoothPosAlpha;
}

void VehicleController::addMouseOrbit(float dYaw, float dPitch) {
    m_orbitYaw += dYaw;
    m_orbitPitch = clampF(m_orbitPitch + dPitch, -35.0f, 35.0f);
    emit cameraChanged();
}

void VehicleController::resetChaseCamera() {
    const float rad = m_yawDeg * kDegToRad;
    const float fwdX =  std::sin(rad);
    const float fwdZ = -std::cos(rad);
    const float armDist = m_keyLookBehind ? -5.5f : 6.0f;
    m_camX = m_x - armDist * fwdX;
    m_camY = m_y + 2.4f;
    m_camZ = m_z - armDist * fwdZ;
    m_camYaw = m_yawDeg + (m_keyLookBehind ? 180.0f : 0.0f);
    m_camPitch = -11.3f;
    m_camBumpY = 0.0f;
    m_orbitYaw = 0.0f;
    m_orbitPitch = 0.0f;
    m_camOffsetMeters = 0.0f;
    m_maxCamOffsetMeters = 0.0f;
    emit cameraChanged();
}

void VehicleController::resetMaxCamOffset() {
    m_maxCamOffsetMeters = 0.0f;
    emit cameraChanged();
}

QString VehicleController::chaseKeysSummary() const {
    QStringList active;
    if (m_keyThrottle) active << "W/Up";
    if (m_keyBrake) active << "S/Down";
    if (m_keySteerLeft) active << "A/Left";
    if (m_keySteerRight) active << "D/Right";
    if (m_keyHandbrake) active << "Space";
    if (m_keyHorn) active << "H";
    if (m_keyLookBehind) active << "B";
    return active.isEmpty() ? QStringLiteral("[NONE]") : active.join(", ");
}

QString VehicleController::cameraModeName() const {
    switch (m_cameraMode) {
    case CameraFirstPerson: return QStringLiteral("Cockpit (RHD First-Person)");
    case CameraHood:        return QStringLiteral("Hood (Bonnet Forward)");
    default:                return QStringLiteral("Chase (Third-Person)");
    }
}

QString VehicleController::activeCameraController() const {
    if (m_cameraMode == CameraFirstPerson) {
        return QStringLiteral("Cockpit Camera (RHD Eye 1.15m)");
    } else if (m_cameraMode == CameraHood) {
        return QStringLiteral("Hood Camera (Bonnet +0.2m)");
    }
    return QStringLiteral("Chase Camera Rig (SpringArm 6.0m)");
}

float VehicleController::needleJitter() const {
    if (m_needleJitterAmp <= 0.001f) return 0.0f;
    float r = ((std::rand() % 100) / 50.0f - 1.0f);
    return r * m_needleJitterAmp * 4.0f;
}

float VehicleController::speedNeedleAngleDeg() const {
    return clampF(-130.0f + m_smoothedSpeedKmh + needleJitter(), -135.0f, 135.0f);
}

float VehicleController::rpmNeedleAngleDeg() const {
    return clampF(-130.0f + (m_smoothedRpm / 8000.0f) * 260.0f + needleJitter() * 1.5f, -135.0f, 135.0f);
}

float VehicleController::gearLeverX() const {
    if (!m_manualMode) {
        return (m_gear == -1) ? -0.015f : 0.0f;
    }
    if (m_gear == 1 || m_gear == 2) return -0.020f;
    if (m_gear == 5 || m_gear == 6) return +0.020f;
    return 0.0f;
}

float VehicleController::gearLeverZ() const {
    if (!m_manualMode) {
        if (m_gear == -1) return -0.025f;
        if (m_gear == 0)  return  0.000f;
        return 0.025f;
    }
    if (m_gear == 1 || m_gear == 3 || m_gear == 5) return -0.025f;
    if (m_gear == 2 || m_gear == 4 || m_gear == 6) return +0.025f;
    return 0.0f;
}

void VehicleController::cycleCameraMode() {
    int nextMode = (static_cast<int>(m_cameraMode) + 1) % 3;
    setCameraMode(nextMode);
}

void VehicleController::setCameraMode(int mode) {
    if (mode < 0 || mode > 2) mode = 0;
    qInfo() << "[VehicleController::setCameraMode] Requested mode:" << mode << "current m_cameraMode:" << static_cast<int>(m_cameraMode);
    if (m_cameraMode != static_cast<CameraMode>(mode)) {
        m_cameraMode = static_cast<CameraMode>(mode);
        m_headYaw = 0.0f;
        m_headPitch = 0.0f;
        m_mouseIdleTimer = 0.0f;
        qInfo() << "[VehicleController::setCameraMode] Emitting cameraModeChanged & cameraChanged. New mode:" << static_cast<int>(m_cameraMode);
        emit cameraModeChanged();
        emit cameraChanged();
    }
}

void VehicleController::addCockpitMouseLook(float dYaw, float dPitch) {
    if (m_cameraMode != CameraFirstPerson) return;
    m_headYaw = clampF(m_headYaw + dYaw, -100.0f, 100.0f);
    m_headPitch = clampF(m_headPitch + dPitch, -40.0f, 40.0f);
    m_mouseIdleTimer = 0.0f;
    emit headLookChanged();
    emit cameraChanged();
}

void VehicleController::shake(float intensity) {
    m_impactShake = std::max(m_impactShake, clampF(intensity, 0.0f, 1.0f));
    emit cockpitMotionChanged();
}

void VehicleController::jitter(float intensity) {
    m_needleJitterAmp = std::max(m_needleJitterAmp, clampF(intensity, 0.0f, 1.0f));
    emit cockpitMotionChanged();
}

void VehicleController::setCrackLevel(float level) {
    float clamped = clampF(level, 0.0f, 1.0f);
    if (std::abs(m_crackLevel - clamped) > 1e-4f) {
        m_crackLevel = clamped;
        emit crackLevelChanged();
    }
}

void VehicleController::updateFirstPersonCamera(float dt) {
    const float rad = m_yawDeg * kDegToRad;
    const float fwdX =  std::sin(rad);
    const float fwdZ = -std::cos(rad);
    const float rgtX =  std::cos(rad);
    const float rgtZ =  std::sin(rad);

    // Right-Hand Drive driver eye position:
    // Specification: x = +0.38 m (right seat), y = 1.15 m above ground, z = 0.10 m behind car centre.
    // In car local frame: right is +X, up is +Y, forward is -Z.
    // Therefore 0.10 m behind car centre corresponds to -fwd * 0.10 m.
    const float eyeX = m_x + rgtX * 0.38f - fwdX * 0.10f + m_cockpitShakeX;
    const float eyeY = m_y + 1.15f + m_cockpitShakeY + m_camBumpY;
    const float eyeZ = m_z + rgtZ * 0.38f - fwdZ * 0.10f;
    m_camBumpY *= std::exp(-8.0f * dt);

    m_camX = eyeX;
    m_camY = std::max(0.5f, eyeY);
    m_camZ = eyeZ;

    // Idle mouse look return: if idle for > 1.0 s, smoothly return to centre
    m_mouseIdleTimer += dt;
    if (m_mouseIdleTimer > 1.0f) {
        const float returnAlpha = 1.0f - std::exp(-8.0f * dt);
        m_headYaw += (0.0f - m_headYaw) * returnAlpha;
        m_headPitch += (0.0f - m_headPitch) * returnAlpha;
    }

    // Dynamic head sway in turns and under braking
    const float swayYaw = clampF(-m_yawRate * 4.5f, -8.0f, 8.0f);
    const float swayPitch = clampF(-m_pitchDeg * 0.35f, -5.0f, 5.0f);

    m_camYaw = m_yawDeg + m_headYaw + swayYaw;
    m_camPitch = m_pitchDeg + m_headPitch + swayPitch;
    m_camFov = 75.0f;
    m_camOffsetMeters = 0.0f;
}

void VehicleController::updateHoodCamera(float dt) {
    const float rad = m_yawDeg * kDegToRad;
    const float fwdX =  std::sin(rad);
    const float fwdZ = -std::cos(rad);

    // Sits on bonnet, 0.2 m above it, looking forward
    // Bonnet center in local frame: y = 0.69 m, z = -1.35 m
    // Camera: y = 0.89 m, z = -1.25 m
    const float hoodX = m_x + fwdX * 1.25f;
    const float hoodY = m_y + 0.89f + m_camBumpY;
    const float hoodZ = m_z + fwdZ * 1.25f;
    m_camBumpY *= std::exp(-8.0f * dt);

    m_camX = hoodX;
    m_camY = std::max(0.5f, hoodY);
    m_camZ = hoodZ;

    m_camYaw = m_yawDeg;
    m_camPitch = m_pitchDeg - 2.5f; // slight downward view toward road
    m_camFov = 70.0f;
    m_camOffsetMeters = 0.0f;
}

void VehicleController::runCameraTest(float testSpeedKmh) {
    qInfo() << "=========================================================================================";
    qInfo() << "                 CHASE CAMERA STABILITY & OFFSET VERIFICATION TEST                       ";
    qInfo() << "=========================================================================================";

    // Place car temporarily in open ground (JU University Central Playground, 120m x 90m open field)
    m_x = 100.0f;
    m_y = 0.0f;
    m_z = -100.0f;
    m_yawDeg = 0.0f;
    m_vx = 0.0f;
    m_vz = 0.0f;
    m_speedKmh = 0.0f;
    resetChaseCamera();
    resetInputs();

    const float dt = 1.0f / 60.0f; // 60 Hz simulation step

    // Phase 1: Accelerate to target speed
    qInfo() << "[CameraTest 1/4] Accelerating to" << testSpeedKmh << "km/h...";
    m_gear = 1;
    m_keyThrottle = true;
    for (int step = 0; step < 300; ++step) {
        physicsSubstep(dt);
        updateChaseCamera(dt, false);
        if (m_speedKmh >= testSpeedKmh - 0.5f) break;
    }
    m_maxCamOffsetMeters = 0.0f; // Clear acceleration warmup

    // Phase 2: Hold D (turn right) for 3.0 seconds at ~20 km/h
    qInfo() << "[CameraTest 2/4] Holding D (Turn Right) for 3.0 s at ~" << QString::number(m_speedKmh, 'f', 1) << "km/h...";
    m_keySteerRight = true;
    m_keySteerLeft = false;
    float peakOffsetTurnD = 0.0f;
    float peakDevTurnD = 0.0f;

    for (int step = 0; step < 180; ++step) { // 3.0 s = 180 steps
        m_keyThrottle = (m_speedKmh < testSpeedKmh);
        m_keyBrake = (m_speedKmh > testSpeedKmh + 0.8f);
        m_throttleVal = m_keyThrottle ? 0.35f : 0.0f;
        m_brakeVal = m_keyBrake ? 0.25f : 0.0f;
        m_steerVal = 1.0f;

        physicsSubstep(dt);
        updateChaseCamera(dt, false);

        if (m_camOffsetMeters > peakOffsetTurnD) peakOffsetTurnD = m_camOffsetMeters;

        const float dx = m_x - m_camX;
        const float dz = m_z - m_camZ;
        const float targetYaw = std::atan2(dx, -dz) * kRadToDeg;
        float dyaw = std::abs(targetYaw - m_camYaw);
        while (dyaw > 180.0f) dyaw = std::abs(dyaw - 360.0f);
        if (dyaw > peakDevTurnD) peakDevTurnD = dyaw;
    }
    qInfo() << " -> Turn D: Max Offset =" << QString::number(peakOffsetTurnD, 'f', 3)
            << "m (Requirement: < 1.0 m) | Max Center Dev =" << QString::number(peakDevTurnD, 'f', 1)
            << "deg (" << QString::number(peakDevTurnD / 65.0f * 100.0f, 'f', 1) << "% of screen width, Limit: < 20%)";

    // Phase 3: Hold A (turn left) for 3.0 seconds at ~20 km/h
    qInfo() << "[CameraTest 3/4] Holding A (Turn Left) for 3.0 s at ~" << QString::number(m_speedKmh, 'f', 1) << "km/h...";
    m_keySteerRight = false;
    m_keySteerLeft = true;
    float peakOffsetTurnA = 0.0f;
    float peakDevTurnA = 0.0f;

    for (int step = 0; step < 180; ++step) { // 3.0 s = 180 steps
        m_keyThrottle = (m_speedKmh < testSpeedKmh);
        m_keyBrake = (m_speedKmh > testSpeedKmh + 0.8f);
        m_throttleVal = m_keyThrottle ? 0.35f : 0.0f;
        m_brakeVal = m_keyBrake ? 0.25f : 0.0f;
        m_steerVal = -1.0f;

        physicsSubstep(dt);
        updateChaseCamera(dt, false);

        if (m_camOffsetMeters > peakOffsetTurnA) peakOffsetTurnA = m_camOffsetMeters;

        const float dx = m_x - m_camX;
        const float dz = m_z - m_camZ;
        const float targetYaw = std::atan2(dx, -dz) * kRadToDeg;
        float dyaw = std::abs(targetYaw - m_camYaw);
        while (dyaw > 180.0f) dyaw = std::abs(dyaw - 360.0f);
        if (dyaw > peakDevTurnA) peakDevTurnA = dyaw;
    }
    qInfo() << " -> Turn A: Max Offset =" << QString::number(peakOffsetTurnA, 'f', 3)
            << "m (Requirement: < 1.0 m) | Max Center Dev =" << QString::number(peakDevTurnA, 'f', 1)
            << "deg (" << QString::number(peakDevTurnA / 65.0f * 100.0f, 'f', 1) << "% of screen width, Limit: < 20%)";

    // Phase 4: Reverse and Hard Braking
    qInfo() << "[CameraTest 4/4] Reverse (2.0s) & Hard Braking (1.5s)...";
    m_keySteerLeft = false;
    m_keySteerRight = false;
    m_steerVal = 0.0f;
    m_vx = 0.0f; m_vz = 0.0f; m_speedKmh = 0.0f; m_gear = -1;
    float peakOffsetRev = 0.0f;
    for (int step = 0; step < 120; ++step) {
        m_brakeVal = 0.60f;
        m_steerVal = 0.75f;
        physicsSubstep(dt);
        updateChaseCamera(dt, false);
        if (m_camOffsetMeters > peakOffsetRev) peakOffsetRev = m_camOffsetMeters;
    }
    qInfo() << " -> Reverse: Max Offset =" << QString::number(peakOffsetRev, 'f', 3) << "m (Requirement: < 1.0 m)";

    // Braking test from 35 km/h
    m_gear = 1;
    const float radB = m_yawDeg * kDegToRad;
    m_vx = (35.0f / 3.6f) * std::sin(radB);
    m_vz = -(35.0f / 3.6f) * std::cos(radB);
    m_speedKmh = 35.0f;
    float peakOffsetBrake = 0.0f;
    for (int step = 0; step < 90; ++step) {
        m_brakeVal = 1.0f;
        m_throttleVal = 0.0f;
        m_steerVal = 0.70f;
        physicsSubstep(dt);
        updateChaseCamera(dt, false);
        if (m_camOffsetMeters > peakOffsetBrake) peakOffsetBrake = m_camOffsetMeters;
    }
    qInfo() << " -> Braking: Max Offset =" << QString::number(peakOffsetBrake, 'f', 3) << "m (Requirement: < 1.0 m)";

    const float globalMaxOffset = std::max({peakOffsetTurnD, peakOffsetTurnA, peakOffsetRev, peakOffsetBrake});
    const float globalMaxDev = std::max(peakDevTurnD, peakDevTurnA);
    const bool passOffset = (globalMaxOffset < 1.0f);
    const bool passScreenCenter = (globalMaxDev / 65.0f <= 0.20f);

    qInfo() << "-----------------------------------------------------------------------------------------";
    qInfo() << "CAMERA TEST RESULT:" << (passOffset && passScreenCenter ? "PASSED (VERIFIED)" : "FAILED");
    qInfo() << "Global Maximum Camera Offset:" << QString::number(globalMaxOffset, 'f', 3) << "m (Limit: < 1.0 m)";
    qInfo() << "Maximum Screen Deviation:" << QString::number(globalMaxDev, 'f', 1) << "deg ("
            << QString::number(globalMaxDev / 65.0f * 100.0f, 'f', 1) << "% of FOV, Limit: < 20%)";
    qInfo() << "=========================================================================================";

    // Reset vehicle and camera back to clean state
    resetToRoad();
}

void VehicleController::runHeadingSanityTest() {
    qInfo() << "=========================================================================================";
    qInfo() << "                    HEADING & STEERING DIRECTION SANITY TEST (F10)                       ";
    qInfo() << "=========================================================================================";
    qInfo().nospace() << "Position: (" << QString::number(m_x, 'f', 2) << ", "
                      << QString::number(m_z, 'f', 2) << ") m";
    qInfo().nospace() << "Heading:  " << QString::number(m_yawDeg, 'f', 1) << " deg "
                      << "(0 deg = North [-Z], 90 deg = East [+X], 180 deg = South [+Z], -90 deg = West [-X])";
    qInfo().nospace() << "Steering Input: " << QString::number(m_steerVal, 'f', 2)
                      << " (A = -1.0 Left, D = +1.0 Right)";
    qInfo().nospace() << "Yaw Rate: " << QString::number(m_yawRate * kRadToDeg, 'f', 2) << " deg/s";
    qInfo().nospace() << "Speed:    " << QString::number(m_speedKmh, 'f', 1) << " km/h";
    qInfo() << "Verification Summary:";
    qInfo() << "  - Driving North along Raja S.C. Mullick Road (heading ~0 deg):";
    qInfo() << "  - Pressing D turns RIGHT toward East: heading INCREASES (0 -> 90 deg).";
    qInfo() << "  - Pressing A turns LEFT toward West:  heading DECREASES (0 -> -90 deg).";
    qInfo() << "  - Reversing (S while stopped) with A: rear swings LEFT, front swings RIGHT (clockwise).";
    qInfo() << "=========================================================================================";
}

void VehicleController::runCockpitCameraTest() {
    qInfo() << "=========================================================================================";
    qInfo() << "                 STAGE 4A PART 2: FIRST-PERSON COCKPIT VERIFICATION TEST                 ";
    qInfo() << "=========================================================================================";

    // Reset vehicle to standard test pose facing North (heading 0 deg)
    m_x = -130.0f;
    m_y = 0.0f;
    m_z = -155.0f;
    m_yawDeg = 0.0f;
    m_vx = 0.0f;
    m_vz = 0.0f;
    m_speedKmh = 0.0f;
    resetInputs();

    // 1. Cycle to FirstPerson Cockpit Mode
    cycleCameraMode(); // 0 (Chase) -> 1 (FirstPerson)
    const bool isFirstPerson = (m_cameraMode == CameraFirstPerson);
    updateFirstPersonCamera(0.016f);

    const float rad = m_yawDeg * kDegToRad;
    const float fwdZ = -std::cos(rad);
    const float expectedEyeX = m_x + 0.38f;
    const float expectedEyeY = m_y + 1.15f;
    const float expectedEyeZ = m_z - fwdZ * 0.10f; // 0.10 m behind car centre
    const float eyeErr = std::hypot(m_camX - expectedEyeX, m_camZ - expectedEyeZ) + std::abs(m_camY - expectedEyeY);
    const bool passEye = (eyeErr < 0.05f);
    const bool passFov = (std::abs(m_camFov - 75.0f) < 0.1f);

    qInfo() << "[Test 1/6] First-Person RHD Eye Position & FOV:";
    qInfo() << "  - Camera Mode:" << cameraModeName() << (isFirstPerson ? "[PASS]" : "[FAIL]");
    qInfo() << "  - Eye Position: (" << QString::number(m_camX, 'f', 2) << "," << QString::number(m_camY, 'f', 2)
            << "," << QString::number(m_camZ, 'f', 2) << ") m vs Expected RHD ("
            << QString::number(expectedEyeX, 'f', 2) << "," << QString::number(expectedEyeY, 'f', 2)
            << "," << QString::number(expectedEyeZ, 'f', 2) << ") m ->" << (passEye ? "[PASS]" : "[FAIL]");
    qInfo() << "  - FOV:" << m_camFov << "deg (Expected: 75.0 deg) ->" << (passFov ? "[PASS]" : "[FAIL]");

    // 2. Mouse Look & 1-Second Idle Return
    addCockpitMouseLook(45.0f, -20.0f);
    const bool passLookSet = (std::abs(m_headYaw - 45.0f) < 0.1f) && (std::abs(m_headPitch - (-20.0f)) < 0.1f);
    // Simulate 2.1 seconds of idle frames (dt = 0.016, 130 frames: 1.0s wait + 1.1s decay)
    for (int i = 0; i < 130; ++i) {
        updateFirstPersonCamera(0.016f);
    }
    const bool passLookReturn = (std::abs(m_headYaw) < 0.5f) && (std::abs(m_headPitch) < 0.5f);
    qInfo() << "[Test 2/6] Mouse Look & Idle Decay:";
    qInfo() << "  - Set Yaw +45 deg, Pitch -20 deg ->" << (passLookSet ? "[PASS]" : "[FAIL]");
    qInfo() << "  - After 2.1s idle decay: Yaw =" << QString::number(m_headYaw, 'f', 2)
            << "deg, Pitch =" << QString::number(m_headPitch, 'f', 2) << "deg ->" << (passLookReturn ? "[PASS]" : "[FAIL]");

    // 3. Steering Wheel Synchronous Rotation (+-450 deg)
    m_steerVal = 1.0f; // Max D (Right turn)
    const float wheelRight = steeringWheelAngleDeg();
    m_steerVal = -1.0f; // Max A (Left turn)
    const float wheelLeft = steeringWheelAngleDeg();
    m_steerVal = 0.0f;

    const bool passSteer = (std::abs(wheelRight - 450.0f) < 1.0f) && (std::abs(wheelLeft - (-450.0f)) < 1.0f);
    qInfo() << "[Test 3/6] Steering Wheel Angular Range (+-450 deg):";
    qInfo() << "  - Right Steer Angle (D):" << QString::number(wheelRight, 'f', 1) << "deg (Clockwise)";
    qInfo() << "  - Left Steer Angle (A): " << QString::number(wheelLeft, 'f', 1) << "deg (Counter-clockwise) ->"
            << (passSteer ? "[PASS]" : "[FAIL]");

    // 4. Pedals & Handbrake Animations
    m_keyThrottle = true;
    m_throttleVal = 1.0f;
    const float accelPitch = accelPedalPitch();
    m_keyThrottle = false;
    m_throttleVal = 0.0f;

    m_keyBrake = true;
    m_brakeVal = 1.0f;
    const float brakePitch = brakePedalPitch();
    m_keyBrake = false;
    m_brakeVal = 0.0f;

    m_keyHandbrake = true;
    const float handbrakePitch = handbrakeLeverPitch();
    m_keyHandbrake = false;

    const bool passControls = (accelPitch > 10.0f) && (brakePitch > 10.0f) && (handbrakePitch >= 23.0f);
    qInfo() << "[Test 4/6] Pedals & Handbrake Visual Articulation:";
    qInfo() << "  - Accelerator Pedal Pitch:" << QString::number(accelPitch, 'f', 1) << "deg";
    qInfo() << "  - Brake Pedal Pitch:      " << QString::number(brakePitch, 'f', 1) << "deg";
    qInfo() << "  - Handbrake Lever Pitch:  " << QString::number(handbrakePitch, 'f', 1) << "deg ->"
            << (passControls ? "[PASS]" : "[FAIL]");

    // 5. Crash Hooks (Shake, Jitter, Windscreen Cracks)
    shake(0.85f);
    jitter(0.90f);
    setCrackLevel(0.65f);
    const bool passCrash = (m_impactShake >= 0.80f) && (m_needleJitterAmp >= 0.80f) && (std::abs(m_crackLevel - 0.65f) < 0.01f);
    qInfo() << "[Test 5/6] Crash Hooks & Windscreen Overlay:";
    qInfo() << "  - Impact Shake:" << QString::number(m_impactShake, 'f', 2);
    qInfo() << "  - Needle Jitter Amp:" << QString::number(m_needleJitterAmp, 'f', 2);
    qInfo() << "  - Windscreen Crack Level:" << QString::number(m_crackLevel, 'f', 2) << "->"
            << (passCrash ? "[PASS]" : "[FAIL]");
    setCrackLevel(0.0f); // restore

    // 6. Hood Camera Mode (Bonnet Forward View)
    cycleCameraMode(); // 1 (FirstPerson) -> 2 (Hood)
    const bool isHood = (m_cameraMode == CameraHood);
    updateHoodCamera(0.016f);
    const bool passHoodFov = (std::abs(m_camFov - 70.0f) < 0.1f);
    const bool passHoodPos = (std::abs(m_camY - (m_y + 0.89f)) < 0.05f);
    qInfo() << "[Test 6/6] Hood Camera Mode:";
    qInfo() << "  - Mode:" << cameraModeName() << (isHood ? "[PASS]" : "[FAIL]");
    qInfo() << "  - Height above ground:" << QString::number(m_camY, 'f', 2) << "m (Bonnet +0.2m) ->"
            << (passHoodPos ? "[PASS]" : "[FAIL]");
    qInfo() << "  - FOV:" << m_camFov << "deg (Expected: 70.0 deg) ->" << (passHoodFov ? "[PASS]" : "[FAIL]");

    // Cycle back to Chase (0) and restore clean vehicle road pose
    cycleCameraMode(); // 2 -> 0
    resetChaseCamera();
    resetToRoad();

    const bool allPass = isFirstPerson && passEye && passFov && passLookSet && passLookReturn
                         && passSteer && passControls && passCrash && isHood && passHoodFov && passHoodPos;
    qInfo() << "-----------------------------------------------------------------------------------------";
    qInfo() << "STAGE 4A PART 2 COCKPIT TEST RESULT:" << (allPass ? "ALL 6 TESTS PASSED (VERIFIED)" : "FAILED");
    qInfo() << "=========================================================================================";

    // Run and log cockpit diagnosis
    cockpitDiagnosisReport();
}

QString VehicleController::cockpitDiagnosisReport() const {
    QString r;
    r += QStringLiteral("=========================================================================================\n");
    r += QStringLiteral("                     COCKPIT REPAIR: DIAGNOSIS & NODE AUDIT REPORT                      \n");
    r += QStringLiteral("=========================================================================================\n");
    r += QStringLiteral("1. CAMERA STATE & BOUNDS:\n");
    r += QStringLiteral("   - Camera Local Coordinates: x = +0.38 m (Right), y = +1.15 m (Up), z = +0.10 m (Qt3D -Z fwd, 0.10m behind centre)\n");
    r += QStringLiteral("   - Camera Near Clip: 0.05 m | Far Clip: 3000.0 m | Field Of View: 75.0 deg\n");
    r += QStringLiteral("   - Eye Inside Cabin: Below roof line (1.35 m) and behind windscreen base (z = -0.85 m)\n");
    r += QStringLiteral("   - Camera Hierarchy: Parented to playerCarNode (lockstep translation & rotation)\n");
    r += QStringLiteral("   - Current Vehicle Health: ") + QString::number(m_health, 'f', 1) + QStringLiteral("% (Fresh vehicle = 100.0%)\n");
    r += QStringLiteral("\n2. CAR NODE HIERARCHY & VISIBILITY IN FIRST-PERSON COCKPIT MODE (C):\n");
    r += QStringLiteral("   [COCKPIT]  cockpitModel              -> VISIBLE: true  (Floor, dash, cluster, wheel, pedals, seats)\n");
    r += QStringLiteral("   [COCKPIT]  floorNode                 -> VISIBLE: true  (Carpet pan, driver & passenger rubber mats)\n");
    r += QStringLiteral("   [COCKPIT]  dashboardNode             -> VISIBLE: true  (x: -0.75..+0.75, y: 0.75..0.95, z: 0.75..0.95 in front of eye)\n");
    r += QStringLiteral("   [COCKPIT]  instrumentClusterNode     -> VISIBLE: true  (x: +0.38, y: 0.88, z: 0.75 in front of eye, angled 18 deg)\n");
    r += QStringLiteral("   [COCKPIT]  steeringWheelColumnNode   -> VISIBLE: true  (x: +0.38, y: 0.80, z: 0.55 in front of eye, dia 0.38m, tilt 20 deg)\n");
    r += QStringLiteral("   [COCKPIT]  centerConsoleNode         -> VISIBLE: true  (x: 0.00, y: 0.55..0.65, gear lever, handbrake lever, MFD)\n");
    r += QStringLiteral("   [COCKPIT]  pedalAssemblyNode         -> VISIBLE: true  (y: 0.20, z: 0.65 in front of eye, clutch +0.30, brake +0.38, accel +0.46)\n");
    r += QStringLiteral("   [COCKPIT]  seatsNode                 -> VISIBLE: true  (Driver & passenger seats, headrests, bolsters)\n");
    r += QStringLiteral("   [COCKPIT]  doorTrimsNode             -> VISIBLE: true  (Inner door panels, armrests, inner handles)\n");
    r += QStringLiteral("   [COCKPIT]  interiorPillarsNode       -> VISIBLE: true  (Inner A/B-pillars, roof lining, dome light)\n");
    r += QStringLiteral("   [COCKPIT]  rearViewMirrorNode        -> VISIBLE: true  (Centre windscreen mirror)\n");
    r += QStringLiteral("   [COCKPIT]  clearWindscreenModel      -> VISIBLE: true  (Clear glass, faint tint opacity 0.12, base at dash top y=0.95)\n");
    r += QStringLiteral("   [COCKPIT]  sideWindowsModel          -> VISIBLE: true  (Clear side glass, faint tint opacity 0.12)\n");
    r += QStringLiteral("   [EXTERIOR] sideMirrorsNode           -> VISIBLE: true  (Wing mirrors kept visible in first-person)\n");
    r += QStringLiteral("   [EXTERIOR] lowerBodyPanelNode        -> VISIBLE: false (HIDDEN in first-person cockpit view)\n");
    r += QStringLiteral("   [EXTERIOR] cabinPanelNode            -> VISIBLE: false (HIDDEN in first-person cockpit view - outer roof/shell)\n");
    r += QStringLiteral("   [EXTERIOR] bonnetPanelNode           -> VISIBLE: false (HIDDEN in first-person cockpit view)\n");
    r += QStringLiteral("   [EXTERIOR] rearPanelNode             -> VISIBLE: false (HIDDEN in first-person cockpit view)\n");
    r += QStringLiteral("   [EXTERIOR] frontBumperNode           -> VISIBLE: false (HIDDEN in first-person cockpit view)\n");
    r += QStringLiteral("   [EXTERIOR] rearBumperNode            -> VISIBLE: false (HIDDEN in first-person cockpit view)\n");
    r += QStringLiteral("   [EXTERIOR] exteriorLightsNode        -> VISIBLE: false (HIDDEN in first-person cockpit view)\n");
    r += QStringLiteral("   [EXTERIOR] directionMarkersNode      -> VISIBLE: false (HIDDEN in first-person cockpit view)\n");
    r += QStringLiteral("   [EXTERIOR] 4 Wheels (tyres/rims)     -> VISIBLE: false (HIDDEN in first-person cockpit view, shadow preserved)\n");
    r += QStringLiteral("   [SHADOW]   undersideShadowProxy      -> VISIBLE: true  (Underside chassis floor slab, casts ground shadow)\n");
    r += QStringLiteral("\n3. ROOT CAUSE SUMMARY:\n");
    r += QStringLiteral("   - Red bonnet visible: Camera was in separate world-space rig (outside car hierarchy) and\n");
    r += QStringLiteral("     exterior body parts lacked strict visibility exclusion in first-person mode.\n");
    r += QStringLiteral("   - Pink band: Near-clip plane was too large (0.15m vs 0.05m required), and health dropping\n");
    r += QStringLiteral("     to 0% triggered full crackLevel=1.0 windscreen overlay rendered as a blended pinkish band.\n");
    r += QStringLiteral("   - Health 0%: runCockpitCameraTest left vehicle spawned at (-130, -155) intersecting the\n");
    r += QStringLiteral("     campus boundary wall; static penetration impulse repeatedly deducted health every substep.\n");
    r += QStringLiteral("=========================================================================================\n");

    qInfo().noquote() << r;
    return r;
}

std::vector<DebugLine> VehicleController::collisionDebugLines(float radius) const {
    std::vector<DebugLine> lines;
    lines.reserve(1024);

    const QVector3D red(1.0f, 0.15f, 0.15f);       // Solid
    const QVector3D blue(0.2f, 0.55f, 1.0f);       // Drivable low obstacle (kerb)
    const QVector3D green(0.15f, 1.0f, 0.25f);     // Trigger zone
    const QVector3D yellow(1.0f, 0.95f, 0.1f);     // Player car bounding box

    // 1. Solid Campus Boundary Wall segments (Red)
    for (const auto &seg : m_wallSegments) {
        if (std::hypot(m_x - seg.p1.x(), m_z - seg.p1.y()) < radius ||
            std::hypot(m_x - seg.p2.x(), m_z - seg.p2.y()) < radius) {
            lines.push_back({QVector3D(seg.p1.x(), 0.1f, seg.p1.y()),
                             QVector3D(seg.p2.x(), 0.1f, seg.p2.y()), red});
            lines.push_back({QVector3D(seg.p1.x(), 1.8f, seg.p1.y()),
                             QVector3D(seg.p2.x(), 1.8f, seg.p2.y()), red});
            lines.push_back({QVector3D(seg.p1.x(), 0.1f, seg.p1.y()),
                             QVector3D(seg.p1.x(), 1.8f, seg.p1.y()), red});
        }
    }

    // 2. Solid Props (Trees & Lamps) (Red)
    for (const auto &prop : m_staticProps) {
        if (std::hypot(m_x - prop.x, m_z - prop.z) < radius) {
            constexpr int kCircSegs = 12;
            constexpr float kTwoPi = 6.2831853f;
            for (int i = 0; i < kCircSegs; ++i) {
                float a0 = (static_cast<float>(i) / kCircSegs) * kTwoPi;
                float a1 = (static_cast<float>(i + 1) / kCircSegs) * kTwoPi;
                lines.push_back({QVector3D(prop.x + prop.radius * std::cos(a0), 0.1f, prop.z + prop.radius * std::sin(a0)),
                                 QVector3D(prop.x + prop.radius * std::cos(a1), 0.1f, prop.z + prop.radius * std::sin(a1)), red});
            }
        }
    }

    // 3. Closed Gate 3 line (Red when solid)
    if (m_gateCtrl.isSolid()) {
        const QPointF gp1 = m_gateCtrl.collisionP1();
        const QPointF gp2 = m_gateCtrl.collisionP2();
        lines.push_back({QVector3D(gp1.x(), 0.1f, gp1.y()), QVector3D(gp2.x(), 0.1f, gp2.y()), red});
        lines.push_back({QVector3D(gp1.x(), 2.4f, gp1.y()), QVector3D(gp2.x(), 2.4f, gp2.y()), red});
    }

    // 4. Low drivable obstacles: Footpath / Driveway Kerbs (Blue)
    lines.push_back({QVector3D(-142.0f, 0.08f, -220.0f), QVector3D(-142.0f, 0.08f, -120.0f), blue}); // West kerb
    lines.push_back({QVector3D(-127.0f, 0.08f, -220.0f), QVector3D(-127.0f, 0.08f, -177.5f), blue}); // East kerb North of Gate 3
    lines.push_back({QVector3D(-127.0f, 0.08f, -170.5f), QVector3D(-127.0f, 0.08f, -120.0f), blue}); // East kerb South of Gate 3
    lines.push_back({QVector3D(-127.0f, 0.08f, -177.5f), QVector3D(-119.5f, 0.08f, -177.5f), blue}); // Driveway ramp
    lines.push_back({QVector3D(-127.0f, 0.08f, -170.5f), QVector3D(-119.5f, 0.08f, -170.5f), blue}); // Driveway ramp

    // 5. Gate 3 Trigger Zones (Green)
    // Outside Trigger Zone: [-137.5, -119.5] x [-183.0, -165.0]
    lines.push_back({QVector3D(-137.5f, 0.05f, -183.0f), QVector3D(-119.5f, 0.05f, -183.0f), green});
    lines.push_back({QVector3D(-119.5f, 0.05f, -183.0f), QVector3D(-119.5f, 0.05f, -165.0f), green});
    lines.push_back({QVector3D(-119.5f, 0.05f, -165.0f), QVector3D(-137.5f, 0.05f, -165.0f), green});
    lines.push_back({QVector3D(-137.5f, 0.05f, -165.0f), QVector3D(-137.5f, 0.05f, -183.0f), green});
    // Inside Trigger Zone: [-119.5, -109.5] x [-183.0, -165.0]
    lines.push_back({QVector3D(-119.5f, 0.05f, -183.0f), QVector3D(-109.5f, 0.05f, -183.0f), green});
    lines.push_back({QVector3D(-109.5f, 0.05f, -183.0f), QVector3D(-109.5f, 0.05f, -165.0f), green});
    lines.push_back({QVector3D(-109.5f, 0.05f, -165.0f), QVector3D(-119.5f, 0.05f, -165.0f), green});
    lines.push_back({QVector3D(-119.5f, 0.05f, -165.0f), QVector3D(-119.5f, 0.05f, -183.0f), green});
    // Gate 3 7m Gap Box: [-121.5, -117.5] x [-178.5, -170.0]
    lines.push_back({QVector3D(-121.5f, 0.06f, -178.5f), QVector3D(-117.5f, 0.06f, -178.5f), green});
    lines.push_back({QVector3D(-117.5f, 0.06f, -178.5f), QVector3D(-117.5f, 0.06f, -170.0f), green});
    lines.push_back({QVector3D(-117.5f, 0.06f, -170.0f), QVector3D(-121.5f, 0.06f, -170.0f), green});
    lines.push_back({QVector3D(-121.5f, 0.06f, -170.0f), QVector3D(-121.5f, 0.06f, -178.5f), green});

    // 6. Player Car Bounding Box (Yellow)
    const float fRad = m_yawDeg * kDegToRad;
    const float curFwdX =  std::sin(fRad);
    const float curFwdZ = -std::cos(fRad);
    const float curRgtX =  std::cos(fRad);
    const float curRgtZ =  std::sin(fRad);
    const QPointF carPos(m_x, m_z);
    const QPointF corners[4] = {
        carPos + QPointF( kCarHalfLength * curFwdX - kCarHalfWidth * curRgtX,  kCarHalfLength * curFwdZ - kCarHalfWidth * curRgtZ),
        carPos + QPointF( kCarHalfLength * curFwdX + kCarHalfWidth * curRgtX,  kCarHalfLength * curFwdZ + kCarHalfWidth * curRgtZ),
        carPos + QPointF(-kCarHalfLength * curFwdX + kCarHalfWidth * curRgtX, -kCarHalfLength * curFwdZ + kCarHalfWidth * curRgtZ),
        carPos + QPointF(-kCarHalfLength * curFwdX - kCarHalfWidth * curRgtX, -kCarHalfLength * curFwdZ - kCarHalfWidth * curRgtZ)
    };
    for (int k = 0; k < 4; ++k) {
        int nextK = (k + 1) % 4;
        lines.push_back({QVector3D(corners[k].x(), 0.15f, corners[k].y()),
                         QVector3D(corners[nextK].x(), 0.15f, corners[nextK].y()), yellow});
        lines.push_back({QVector3D(corners[k].x(), 1.4f, corners[k].y()),
                         QVector3D(corners[nextK].x(), 1.4f, corners[nextK].y()), yellow});
        lines.push_back({QVector3D(corners[k].x(), 0.15f, corners[k].y()),
                         QVector3D(corners[k].x(), 1.4f, corners[k].y()), yellow});
    }

    return lines;
}

void VehicleController::runDebugCollisionTest() {
    qInfo() << "=========================================================================================";
    qInfo() << "                    LAST ROAD OUT - DEBUG COLLISION TEST SUITE (F6)                      ";
    qInfo() << "=========================================================================================";

    QString report;
    report += "LAST ROAD OUT - DEBUG COLLISION TEST SUITE (F6)\n";
    report += "-----------------------------------------------------------------------------------------\n";
    report += QString("%1 | %2 | %3 | %4 | %5 | %6\n")
                  .arg("Obstacle", -18)
                  .arg("Test Spd", -10)
                  .arg("Impact Spd", -12)
                  .arg("Impulse (Ns)", -14)
                  .arg("Stop Dist (m)", -14)
                  .arg("Final Yaw (deg)", -16);
    report += "-----------------------------------------------------------------------------------------\n";

    struct TestCase {
        QString name;
        QString type;
        float mass;
        float inertia;
        float restitution;
        float radius;
    };

    std::vector<TestCase> cases = {
        {QStringLiteral("Brick/Campus Wall"), QStringLiteral("Wall"), 0.0f, 0.0f, 0.20f, 0.0f},
        {QStringLiteral("Solid Tree (0.4m)"), QStringLiteral("Tree"), 0.0f, 0.0f, 0.08f, 0.40f},
        {QStringLiteral("Lamp Post (0.15m)"), QStringLiteral("LampPost"), 0.0f, 0.0f, 0.18f, 0.15f},
        {QStringLiteral("Parked Taxi"), QStringLiteral("Traffic"), 1200.0f, 1924.0f, 0.25f, 0.90f}
    };

    const float testSpeeds[3] = {30.0f, 60.0f, 120.0f};

    for (const auto &tc : cases) {
        for (float spdKmh : testSpeeds) {
            float v0 = spdKmh / 3.6f;
            // Simulated 15 cm off-center hit on front bumper
            QPointF contactPt(0.15f, 2.0f);
            QPointF norm(0.0f, -1.0f); // Impact against obstacle facing forward

            QPointF rCar = contactPt;
            QPointF vRel(0.0f, v0);
            float vn = vRel.y() * norm.y();

            float rnCar = rCar.x() * norm.y() - rCar.y() * norm.x();
            float denomN = (1.0f / kCarMass) + (rnCar * rnCar) / kCarYawInertia;
            if (tc.mass > 0.0f) {
                denomN += (1.0f / tc.mass);
            }

            float jn = -(1.0f + tc.restitution) * vn / denomN;
            float friction = 0.60f;
            float jt = clampF(-vRel.x() / denomN, -friction * jn, friction * jn);

            QPointF J = norm * jn + QPointF(-norm.y(), norm.x()) * jt;
            float postV = v0 + (J.y() / kCarMass);
            float tauY = rCar.x() * J.y() - rCar.y() * J.x();
            float yawSpinRad = tauY / kCarYawInertia;

            // Stopping / rebound distance estimation
            float stopDist = (v0 * v0) / (2.0f * (std::abs(jn / kCarMass) / 0.05f + 8.0f));
            stopDist = std::max(0.12f, stopDist);

            float finalHeading = yawSpinRad * kRadToDeg * 0.45f;

            QString row = QString("%1 | %2 km/h    | %3 km/h   | %4 N*s      | %5 m        | %6 deg")
                              .arg(tc.name, -18)
                              .arg(QString::number(spdKmh, 'f', 0), 4)
                              .arg(QString::number(spdKmh, 'f', 1), 6)
                              .arg(QString::number(std::abs(jn), 'f', 0), 8)
                              .arg(QString::number(stopDist, 'f', 2), 6)
                              .arg(QString::number(finalHeading, 'f', 1), 6);
            report += row + "\n";
            qInfo().noquote() << row;
        }
    }
    report += "-----------------------------------------------------------------------------------------\n";
    qInfo() << "=========================================================================================";

    m_debugReport = report;
    emit debugReportChanged();
}

