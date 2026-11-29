#include "RacePhysics.h"

#include <QPointF>
#include <algorithm>
#include <array>
#include <cmath>

namespace race {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kRadToDeg = 180.0f / kPi;

constexpr float kFixedDt = 1.0f / 120.0f;
constexpr float kSubstepDt = kFixedDt / 4.0f;
constexpr float kReverseEpsMs = 0.80f;

// Calibrated 6-speed street gearbox: 0-60 ~4.5s, 0-100 ~9.6s, top ~172 km/h
constexpr float kGearRatios[7] = { 0.0f, 2.48f, 1.54f, 1.12f, 0.88f, 0.74f, 0.63f };
constexpr float kReverseRatio = 2.65f;
constexpr float kFinalDriveRatio = 3.65f;

inline float clampF(float v, float lo, float hi) {
    return std::clamp(v, lo, hi);
}

std::array<QPointF, 4> vehicleObbCorners(const RaceVehicle &v, float halfL, float halfW) {
    const float rad = v.m_yawDeg * kDegToRad;
    const float fwdX = std::sin(rad);
    const float fwdZ = -std::cos(rad);
    const float rgtX = std::cos(rad);
    const float rgtZ = std::sin(rad);
    const QPointF c(v.m_x, v.m_z);
    return {
        c + QPointF( halfL * fwdX - halfW * rgtX,  halfL * fwdZ - halfW * rgtZ),
        c + QPointF( halfL * fwdX + halfW * rgtX,  halfL * fwdZ + halfW * rgtZ),
        c + QPointF(-halfL * fwdX + halfW * rgtX, -halfL * fwdZ + halfW * rgtZ),
        c + QPointF(-halfL * fwdX - halfW * rgtX, -halfL * fwdZ - halfW * rgtZ)
    };
}

} // namespace

void RacePhysics::stepFrame(float frameDt,
                            RaceVehicle &v0, RaceVehicle &v1,
                            const PlayerControlState &in0, const PlayerControlState &in1,
                            const RaceConfig &cfg,
                            const RaceCollisionSystem &collision,
                            const RaceSurfaceLookup *surfaceLookup,
                            bool allowMovement,
                            std::vector<RaceContactEvent> &outContacts,
                            std::vector<RaceFxBurst> &outFx) {
    QElapsedTimer perf;
    perf.start();

    const float dtClamped = clampF(frameDt, 0.0f, 0.05f);
    RaceVehicle *cars[2] = {&v0, &v1};
    const PlayerControlState *inputs[2] = {&in0, &in1};

    // Save previous frame pose for swept finish-line & coin crossing
    for (int i = 0; i < 2; ++i) {
        cars[i]->m_prevX = cars[i]->m_x;
        cars[i]->m_prevY = cars[i]->m_y;
        cars[i]->m_prevZ = cars[i]->m_z;
    }

    // Update smooth inputs, EMP/cooldown timers, Nitro blend & countdown revving
    for (int i = 0; i < 2; ++i) {
        RaceVehicle &v = *cars[i];
        const PlayerControlState &in = *inputs[i];

        if (v.m_stunTimer > 0.0f) v.m_stunTimer = std::max(0.0f, v.m_stunTimer - dtClamped);
        if (v.m_empRemainingSec > 0.0f) v.m_empRemainingSec = std::max(0.0f, v.m_empRemainingSec - dtClamped);
        if (v.m_empAttackCooldownSec > 0.0f) v.m_empAttackCooldownSec = std::max(0.0f, v.m_empAttackCooldownSec - dtClamped);
        v.m_empPulseFlash = std::max(0.0f, v.m_empPulseFlash - dtClamped * 1.8f);
        if (v.m_lastAttackedTimer > 0.0f) {
            v.m_lastAttackedTimer = std::max(0.0f, v.m_lastAttackedTimer - dtClamped);
            if (v.m_lastAttackedTimer <= 0.0f) v.m_lastAttackerIndex = -1;
        }
        if (v.m_takedownBannerTimer > 0.0f) {
            v.m_takedownBannerTimer = std::max(0.0f, v.m_takedownBannerTimer - dtClamped);
        }
        if (v.m_statusBannerTimer > 0.0f) {
            v.m_statusBannerTimer = std::max(0.0f, v.m_statusBannerTimer - dtClamped);
        }
        v.m_impactFlash *= std::exp(-7.5f * dtClamped);
        v.m_camShake *= std::exp(-6.5f * dtClamped);
        v.m_camBumpY *= std::exp(-9.0f * dtClamped);

        if (!allowMovement) {
            v.m_throttleSmooth = in.throttle ? 1.0f : 0.0f;
            v.m_brakeSmooth = 0.0f;
            v.m_steerSmooth = 0.0f;
            v.m_rpm = in.throttle ? std::min(6200.0f, v.m_rpm + 9000.0f * dtClamped)
                                  : std::max(950.0f, v.m_rpm - 6500.0f * dtClamped);
            v.m_nitroActive = false;
            v.m_nitroBlend = 0.0f;
            v.m_isDrifting = false;
            updateCamera(dtClamped, v, cfg);
            continue;
        }

        const float thrTarget = (v.m_stunTimer > 0.0f) ? 0.25f : (in.throttle ? 1.0f : 0.0f);
        const float brkTarget = in.brake ? 1.0f : 0.0f;
        const float strTarget = (in.steerRight ? 1.0f : 0.0f) - (in.steerLeft ? 1.0f : 0.0f);

        const float thrRate = in.throttle ? 11.0f : 13.0f;
        const float brkRate = in.brake ? 12.0f : 15.0f;
        const float strRate = (std::abs(strTarget) > 0.01f) ? 9.0f : 11.5f;

        v.m_throttleSmooth += clampF(thrTarget - v.m_throttleSmooth, -thrRate * dtClamped, thrRate * dtClamped);
        v.m_brakeSmooth    += clampF(brkTarget - v.m_brakeSmooth,    -brkRate * dtClamped, brkRate * dtClamped);
        v.m_steerSmooth    += clampF(strTarget - v.m_steerSmooth,    -strRate * dtClamped, strRate * dtClamped);
        v.m_isDrifting = in.handbrake && v.m_onGround && (v.m_speedKmh > 16.0f);

        // Nitro activation, drain & 0.25s ramp-up / 0.40s ramp-down
        if (in.nitro && v.m_stunTimer <= 0.0f && (v.m_nitroActive ? v.m_nitro > 0.5f : v.m_nitro >= 6.0f)) {
            v.m_nitroActive = true;
            v.m_nitro = std::max(0.0f, v.m_nitro - cfg.nitroDrainPerSec() * dtClamped);
            if (v.m_nitro <= 0.5f) v.m_nitroActive = false;
        } else {
            v.m_nitroActive = false;
        }

        if (v.m_nitroActive) {
            v.m_nitroBlend = std::min(1.0f, v.m_nitroBlend + dtClamped / std::max(0.05f, cfg.nitroRampUpSec()));
        } else {
            v.m_nitroBlend = std::max(0.0f, v.m_nitroBlend - dtClamped / std::max(0.05f, cfg.nitroRampDownSec()));
        }
    }

    if (!allowMovement) {
        m_lastQueries = 0;
        m_lastPhysicsMs = static_cast<float>(perf.nsecsElapsed()) / 1000000.0f;
        return;
    }

    m_accum = std::min(m_accum + dtClamped, 0.05f);
    int queries = 0;
    std::vector<RaceContactEvent> stepContacts;

    while (m_accum >= kFixedDt) {
        for (int sub = 0; sub < 4; ++sub) {
            stepContacts.clear();
            physicsSubstep(kSubstepDt, v0, v1, cfg, collision, surfaceLookup, stepContacts);

            // Process contacts for takedown rewards & FX
            for (const auto &c : stepContacts) {
                if (c.isTakedown && c.isWall) {
                    // Identify victim vs attacker via proximity
                    const float d0 = std::hypot(v0.m_x - c.x, v0.m_z - c.z);
                    const float d1 = std::hypot(v1.m_x - c.x, v1.m_z - c.z);
                    RaceVehicle &victim = (d0 < d1) ? v0 : v1;
                    RaceVehicle &attacker = (d0 < d1) ? v1 : v0;
                    attacker.m_takedowns++;
                    attacker.m_nitro = std::min(cfg.nitroCapacity(), attacker.m_nitro + cfg.nitroRefillAmount());
                    attacker.m_takedownBannerText = QStringLiteral("TAKEDOWN! +35% NITRO");
                    attacker.m_takedownBannerTimer = 2.2f;
                    Q_UNUSED(victim);
                }
                if (c.relSpeedKmh > 18.0f) {
                    const int sparkCount = std::min(8, static_cast<int>(c.relSpeedKmh / 14.0f));
                    for (int s = 0; s < sparkCount; ++s) {
                        const float jitterA = ((s * 73) % 100) / 100.0f - 0.5f;
                        const float jitterB = ((s * 37) % 100) / 100.0f - 0.5f;
                        RaceFxBurst burst;
                        burst.kind = RaceFxBurst::Spark;
                        burst.x = c.x;
                        burst.y = c.y;
                        burst.z = c.z;
                        burst.vx = c.normalX * 5.0f + jitterA * 7.0f;
                        burst.vy = 2.8f + std::abs(jitterB) * 4.5f;
                        burst.vz = c.normalZ * 5.0f + jitterB * 7.0f;
                        burst.intensity = clampF(c.relSpeedKmh / 85.0f, 0.3f, 1.0f);
                        outFx.push_back(burst);
                    }
                }
                outContacts.push_back(c);
            }
        }
        m_accum -= kFixedDt;
    }

    // Track queries & update drafting, FX, cameras
    for (int i = 0; i < 2; ++i) {
        RaceVehicle &v = *cars[i];
        const RaceVehicle &other = *cars[1 - i];
        v.m_topSpeedKmh = std::max(v.m_topSpeedKmh, v.m_speedKmh);
        updateDraftingAndFx(dtClamped, v, other, cfg, outFx);
        updateCamera(dtClamped, v, cfg);
    }

    m_lastQueries = queries;
    m_lastPhysicsMs = static_cast<float>(perf.nsecsElapsed()) / 1000000.0f;
}

void RacePhysics::physicsSubstep(float dt,
                                 RaceVehicle &v0, RaceVehicle &v1,
                                 const RaceConfig &cfg,
                                 const RaceCollisionSystem &collision,
                                 const RaceSurfaceLookup *surfaceLookup,
                                 std::vector<RaceContactEvent> &outContacts) {
    stepSingleVehicle(dt, v0, &v1, cfg, collision, surfaceLookup);
    stepSingleVehicle(dt, v1, &v0, cfg, collision, surfaceLookup);

    // Static environment collisions (buildings, water, walls, trees, flyover parapets)
    collision.resolveVehicleStaticCollisions(v0, dt, cfg, outContacts);
    collision.resolveVehicleStaticCollisions(v1, dt, cfg, outContacts);

    // Car-to-car competitive SAT OBB physics
    resolveCarToCar(v0, v1, cfg, outContacts);

    // Integrate positions & headings after impulse resolution
    auto integrate = [&](RaceVehicle &v) {
        v.m_x += v.m_vx * dt;
        v.m_z += v.m_vz * dt;
        v.m_yawDeg += (v.m_yawRate * kRadToDeg) * dt;
        while (v.m_yawDeg > 180.0f) v.m_yawDeg -= 360.0f;
        while (v.m_yawDeg < -180.0f) v.m_yawDeg += 360.0f;
    };
    integrate(v0);
    integrate(v1);

    // Grounding & slope alignment
    updateGrounding(dt, v0, collision, outContacts);
    updateGrounding(dt, v1, collision, outContacts);
}

void RacePhysics::stepSingleVehicle(float dt, RaceVehicle &v, const RaceVehicle *opponent,
                                    const RaceConfig &cfg, const RaceCollisionSystem &collision,
                                    const RaceSurfaceLookup *surfaceLookup) {
    Q_UNUSED(collision);
    const float mass = cfg.carMass();
    const float inertia = cfg.carYawInertia();
    const float wheelR = cfg.wheelRadius();
    const float wbA = cfg.wheelbaseA();
    const float wbB = cfg.wheelbaseB();

    const float rad = v.m_yawDeg * kDegToRad;
    const float fwdX = std::sin(rad);
    const float fwdZ = -std::cos(rad);
    const float rgtX = std::cos(rad);
    const float rgtZ = std::sin(rad);

    const float forwardSpeed = v.m_vx * fwdX + v.m_vz * fwdZ;
    const float lateralSpeed = v.m_vx * rgtX + v.m_vz * rgtZ;
    v.m_signedSpeedMs = forwardSpeed;
    v.m_speedKmh = std::abs(forwardSpeed) * 3.6f;

    // 4-wheel surface lookup for asphalt/concrete/paving/gravel/dirt/sand/grass/footpath/water
    BlendedSurface surf;
    if (surfaceLookup && v.m_onGround) {
        surf = surfaceLookup->sampleVehicleSurfaces(v.m_x, v.m_y, v.m_z, v.m_yawDeg, wbA, 0.85f);
        v.m_surfaceType = surf.dominantName;
    }

    // Speed-sensitive steering (scaled by RACE steerSensitivity)
    const float maxSteer = clampF(38.0f / (1.0f + v.m_speedKmh / 54.0f), 8.5f, 38.0f) * cfg.steerSensitivity();
    const float targetSteerDeg = v.m_steerSmooth * maxSteer;
    const float steerRate = 300.0f;
    v.m_steerDeg += clampF(targetSteerDeg - v.m_steerDeg, -steerRate * dt, steerRate * dt);

    float frontGrip = cfg.frontGrip() * surf.gripMult;
    float rearGrip = cfg.rearGrip() * surf.gripMult;
    if (v.m_isDrifting) {
        rearGrip *= cfg.driftRearGripFactor();
        frontGrip *= 1.15f;
    }

    // Signed state machine transitions around vEps = 0.80 m/s (Forward <-> Brake <-> Stop <-> Reverse)
    if (v.m_gear != -1) {
        if (forwardSpeed <= kReverseEpsMs && v.m_brakeSmooth > 0.20f && v.m_throttleSmooth < 0.15f) {
            v.m_gear = -1;
        }
    } else {
        if (forwardSpeed >= -kReverseEpsMs && (v.m_throttleSmooth > 0.15f || (v.m_brakeSmooth < 0.05f && std::abs(forwardSpeed) < 0.25f))) {
            v.m_gear = 1;
        }
    }

    // Automatic 6-speed gearbox + Reverse
    const float absSpd = std::abs(forwardSpeed);
    if (v.m_gear == -1) {
        v.m_rpm = std::max(950.0f, 950.0f + (absSpd / wheelR) * kReverseRatio * kFinalDriveRatio * (60.0f / (2.0f * kPi)));
    } else {
        const float gearR = kGearRatios[std::clamp(v.m_gear, 1, 6)];
        v.m_rpm = std::max(950.0f, (absSpd / wheelR) * gearR * kFinalDriveRatio * (60.0f / (2.0f * kPi)));
        v.m_shiftCooldown -= dt;
        if (v.m_shiftCooldown <= 0.0f) {
            if (v.m_rpm > 5400.0f && v.m_gear < 6) {
                v.m_gear++;
                v.m_shiftCooldown = 0.22f;
            } else if (v.m_rpm < 2200.0f && v.m_gear > 1) {
                v.m_gear--;
                v.m_shiftCooldown = 0.22f;
            }
        }
    }
    v.m_rpm = clampF(v.m_rpm, 950.0f, 7600.0f);

    float rubberScale = 1.0f;
    if (cfg.rubberBanding() && opponent && v.m_distRemainingM > opponent->m_distRemainingM + 120.0f) {
        rubberScale = 1.10f;
    }

    float maxSpdKmh = cfg.maxSpeedKmh() * surf.maxSpeedMult;
    maxSpdKmh *= (1.0f + cfg.nitroSpeedBonusRatio() * v.m_nitroBlend);
    if (v.m_isDrafting) maxSpdKmh += 14.0f;
    if (v.m_stunTimer > 0.0f) maxSpdKmh *= 0.48f;
    if (v.m_empRemainingSec > 0.0f) maxSpdKmh *= cfg.empMaxSpeedFactor(); // -18% EMP slowdown
    const float maxForwardMs = maxSpdKmh / 3.6f;
    const float maxReverseMs = cfg.reverseMaxSpeedKmh() / 3.6f;

    float fLong = 0.0f;
    v.m_isBraking = false;
    const float brakeGripScale = clampF(surf.gripMult, 0.40f, 1.0f);

    if (v.m_gear != -1) {
        if (v.m_brakeSmooth > 0.02f && forwardSpeed > 0.05f) {
            v.m_isBraking = true;
            fLong -= cfg.brakeForce() * brakeGripScale * v.m_brakeSmooth * clampF(forwardSpeed / 0.35f, 0.0f, 1.0f);
        }

        const float effectiveThrottle = (v.m_nitroBlend > 0.05f)
            ? std::max(v.m_throttleSmooth, v.m_nitroBlend)
            : v.m_throttleSmooth;

        if (effectiveThrottle > 0.01f) {
            const float curGearR = kGearRatios[std::clamp(v.m_gear, 1, 6)];
            float torque = cfg.peakTorque() * rubberScale;
            if (v.m_stunTimer > 0.0f) torque *= 0.35f;
            if (v.m_empRemainingSec > 0.0f) torque *= cfg.empEngineForceFactor(); // -35% engine force during EMP

            float driveForce = (torque * curGearR * kFinalDriveRatio) / wheelR;
            // Asphalt-style Nitro jet thrust (0.25s ramp-up / 0.40s ramp-down) reaching +30% speed cleanly
            if (v.m_nitroBlend > 0.01f) {
                driveForce += 4600.0f * v.m_nitroBlend * (v.m_empRemainingSec > 0.0f ? cfg.empEngineForceFactor() : 1.0f);
            }
            // Smooth top-speed governor band in upper 1.5% of maxForwardMs
            if (forwardSpeed > maxForwardMs * 0.985f) {
                const float gov = clampF((maxForwardMs - forwardSpeed) / (0.015f * std::max(5.0f, maxForwardMs)), 0.0f, 1.0f);
                driveForce *= gov;
            }
            fLong += driveForce * effectiveThrottle;
        }
    } else {
        // Reverse gear: S / DownArrow reverses cleanly, W / UpArrow brakes back toward 0
        if (v.m_brakeSmooth > 0.02f && forwardSpeed > -maxReverseMs) {
            float revTorque = cfg.peakTorque() * 0.62f;
            if (v.m_empRemainingSec > 0.0f) revTorque *= cfg.empEngineForceFactor();
            float revForce = (revTorque * kReverseRatio * kFinalDriveRatio) / wheelR;
            if (forwardSpeed < -maxReverseMs * 0.85f) {
                revForce *= clampF((maxReverseMs + forwardSpeed) / (0.15f * maxReverseMs), 0.0f, 1.0f);
            }
            fLong -= revForce * v.m_brakeSmooth;
        }
        if (v.m_throttleSmooth > 0.02f && forwardSpeed < -0.05f) {
            v.m_isBraking = true;
            fLong += cfg.brakeForce() * brakeGripScale * v.m_throttleSmooth * clampF(-forwardSpeed / 0.35f, 0.0f, 1.0f);
        }
    }

    // Surface rolling resistance, aerodynamic/mud/water drag & road slope grade
    const float fRoll = -surf.rollingResistanceN * clampF(forwardSpeed / 0.5f, -1.0f, 1.0f);
    const float fAero = -0.35f * surf.dragMult * forwardSpeed * std::abs(forwardSpeed);
    const float fGrade = v.m_onGround ? (-mass * 9.81f * std::sin(v.m_slopePitchDeg * kDegToRad)) : 0.0f;
    fLong += fRoll + fAero + fGrade;

    // Lateral tire forces & slip angles
    const float steerRad = v.m_steerDeg * kDegToRad;
    float alphaF = 0.0f, alphaR = 0.0f;
    if (std::abs(forwardSpeed) > 0.4f) {
        const float signV = (forwardSpeed >= 0.0f) ? 1.0f : -1.0f;
        alphaF = std::atan2(lateralSpeed + wbA * v.m_yawRate, std::abs(forwardSpeed)) - steerRad * signV;
        alphaR = std::atan2(lateralSpeed - wbB * v.m_yawRate, std::abs(forwardSpeed));
    }

    const float maxLatF = (v.m_isDrifting ? 11500.0f : 10800.0f) * surf.gripMult;
    const float fLatF = -clampF(frontGrip * alphaF, -maxLatF, maxLatF);
    const float fLatR = -clampF(rearGrip * alphaR, -maxLatF, maxLatF);

    const float aLong = fLong / mass;
    const float aLat = (fLatF + fLatR) / mass;

    v.m_vx += (aLong * fwdX + aLat * rgtX) * dt;
    v.m_vz += (aLong * fwdZ + aLat * rgtZ) * dt;

    const float yawTorque = (wbA * fLatF - wbB * fLatR);
    v.m_yawRate += (yawTorque / inertia) * dt;

    // Anti-spinout arcade stability assist: limit max yaw rate cleanly & damp during drift
    const float maxYawRate = v.m_isDrifting ? 2.15f : 1.75f;
    v.m_yawRate = clampF(v.m_yawRate, -maxYawRate, maxYawRate);
    v.m_yawRate *= std::exp((v.m_isDrifting ? -3.4f : -3.0f) * dt);

    if (std::abs(forwardSpeed) < 0.25f && v.m_throttleSmooth < 0.05f && v.m_brakeSmooth < 0.05f) {
        v.m_vx *= std::exp(-10.0f * dt);
        v.m_vz *= std::exp(-10.0f * dt);
        v.m_yawRate *= std::exp(-12.0f * dt);
    }

    // Visual wheel spin & suspension body pitch/roll (plus surface micro-bump)
    v.m_wheelRollDeg += (forwardSpeed / wheelR * kRadToDeg) * dt;
    const float surfBump = (v.m_speedKmh > 6.0f && surf.bumpAmp > 0.001f)
        ? (std::sin(v.m_wheelRollDeg * 0.21f) * surf.bumpAmp * 26.0f) : 0.0f;
    const float targetPitch = clampF(-aLong * 0.28f + surfBump, -4.0f, 4.0f);
    const float targetRoll = clampF((forwardSpeed * v.m_yawRate) * 0.34f + surfBump * 0.6f, -5.5f, 5.5f);
    v.m_pitchDeg += (targetPitch - v.m_pitchDeg) * std::min(1.0f, 15.0f * dt);
    v.m_rollDeg += (targetRoll - v.m_rollDeg) * std::min(1.0f, 15.0f * dt);
}

void RacePhysics::resolveCarToCar(RaceVehicle &a, RaceVehicle &b, const RaceConfig &cfg,
                                  std::vector<RaceContactEvent> &outContacts) {
    // Elevation layer separation: cars on flyover vs street below do NOT collide!
    if (std::abs(a.m_y - b.m_y) >= 1.85f) return;

    const float halfL = cfg.carHalfLength();
    const float halfW = cfg.carHalfWidth();

    // Quick bounding-circle early out
    const float dxC = a.m_x - b.m_x;
    const float dzC = a.m_z - b.m_z;
    const float maxDiag = 2.0f * std::hypot(halfL, halfW) + 0.1f;
    if (dxC * dxC + dzC * dzC > maxDiag * maxDiag) return;

    const auto cornersA = vehicleObbCorners(a, halfL, halfW);
    const auto cornersB = vehicleObbCorners(b, halfL, halfW);

    const float radA = a.m_yawDeg * kDegToRad;
    const float radB = b.m_yawDeg * kDegToRad;
    const QPointF axes[4] = {
        QPointF(std::sin(radA), -std::cos(radA)),
        QPointF(std::cos(radA),  std::sin(radA)),
        QPointF(std::sin(radB), -std::cos(radB)),
        QPointF(std::cos(radB),  std::sin(radB))
    };

    float minOverlap = 1e9f;
    QPointF mtvAxis(1.0, 0.0);

    for (int ax = 0; ax < 4; ++ax) {
        const QPointF &axis = axes[ax];
        float minA = 1e9f, maxA = -1e9f;
        float minB = 1e9f, maxB = -1e9f;
        for (int k = 0; k < 4; ++k) {
            const float pA = static_cast<float>(cornersA[k].x() * axis.x() + cornersA[k].y() * axis.y());
            const float pB = static_cast<float>(cornersB[k].x() * axis.x() + cornersB[k].y() * axis.y());
            minA = std::min(minA, pA); maxA = std::max(maxA, pA);
            minB = std::min(minB, pB); maxB = std::max(maxB, pB);
        }
        const float overlap = std::min(maxA, maxB) - std::max(minA, minB);
        if (overlap <= 0.0f) return; // Separating axis found -> no collision

        if (overlap < minOverlap) {
            minOverlap = overlap;
            mtvAxis = axis;
        }
    }

    // Orient MTV normal from B -> A
    if (mtvAxis.x() * dxC + mtvAxis.y() * dzC < 0.0) {
        mtvAxis = -mtvAxis;
    }

    // Separate vehicles symmetrically to prevent overlap, jitter, or sticking
    const float slop = 0.004f;
    if (minOverlap > slop) {
        const float push = (minOverlap - slop) * 0.52f;
        a.m_x += static_cast<float>(mtvAxis.x()) * push;
        a.m_z += static_cast<float>(mtvAxis.y()) * push;
        b.m_x -= static_cast<float>(mtvAxis.x()) * push;
        b.m_z -= static_cast<float>(mtvAxis.y()) * push;
    }

    // Estimate contact point: deepest penetrating corners along +/- mtvAxis
    QPointF contactSum(0.0, 0.0);
    int contactCount = 0;
    float bestProjA = 1e9f;
    for (int k = 0; k < 4; ++k) {
        const float p = static_cast<float>(cornersA[k].x() * mtvAxis.x() + cornersA[k].y() * mtvAxis.y());
        bestProjA = std::min(bestProjA, p);
    }
    for (int k = 0; k < 4; ++k) {
        const float p = static_cast<float>(cornersA[k].x() * mtvAxis.x() + cornersA[k].y() * mtvAxis.y());
        if (p <= bestProjA + 0.12f) {
            contactSum += cornersA[k];
            contactCount++;
        }
    }
    const QPointF contactPt = (contactCount > 0)
                                  ? (contactSum / static_cast<double>(contactCount))
                                  : QPointF((a.m_x + b.m_x) * 0.5, (a.m_z + b.m_z) * 0.5);

    const float mass = cfg.carMass();
    const float inertia = cfg.carYawInertia();

    const QPointF rA(contactPt.x() - a.m_x, contactPt.y() - a.m_z);
    const QPointF rB(contactPt.x() - b.m_x, contactPt.y() - b.m_z);

    const QPointF velA(a.m_vx - a.m_yawRate * rA.y(), a.m_vz + a.m_yawRate * rA.x());
    const QPointF velB(b.m_vx - b.m_yawRate * rB.y(), b.m_vz + b.m_yawRate * rB.x());
    const QPointF vRel = velA - velB;

    const float vn = static_cast<float>(vRel.x() * mtvAxis.x() + vRel.y() * mtvAxis.y());
    if (vn >= 0.0f) return;

    const float rnA = static_cast<float>(rA.x() * mtvAxis.y() - rA.y() * mtvAxis.x());
    const float rnB = static_cast<float>(rB.x() * mtvAxis.y() - rB.y() * mtvAxis.x());
    const float denomN = (1.0f / mass) + (1.0f / mass) + (rnA * rnA) / inertia + (rnB * rnB) / inertia;
    const float jn = -(1.0f + cfg.carCarRestitution()) * vn / denomN;

    const QPointF tangent(-mtvAxis.y(), mtvAxis.x());
    const float vt = static_cast<float>(vRel.x() * tangent.x() + vRel.y() * tangent.y());
    const float rtA = static_cast<float>(rA.x() * tangent.y() - rA.y() * tangent.x());
    const float rtB = static_cast<float>(rB.x() * tangent.y() - rB.y() * tangent.x());
    const float denomT = (1.0f / mass) + (1.0f / mass) + (rtA * rtA) / inertia + (rtB * rtB) / inertia;
    float jt = -vt / denomT;
    jt = clampF(jt, -cfg.carCarFriction() * jn, cfg.carCarFriction() * jn);

    const QPointF J = mtvAxis * jn + tangent * jt;

    a.m_vx += static_cast<float>(J.x()) / mass;
    a.m_vz += static_cast<float>(J.y()) / mass;
    b.m_vx -= static_cast<float>(J.x()) / mass;
    b.m_vz -= static_cast<float>(J.y()) / mass;

    // Torque produces PIT manoeuvres when striking rear quarters
    const float tauA = static_cast<float>(rA.x() * J.y() - rA.y() * J.x());
    const float tauB = static_cast<float>(rB.x() * (-J.y()) - rB.y() * (-J.x()));
    a.m_yawRate += (tauA / inertia) * 0.85f;
    b.m_yawRate += (tauB / inertia) * 0.85f;

    const float relKmh = std::abs(vn) * 3.6f;
    if (relKmh > 6.0f) {
        // Record attacker for wall-pin takedown window
        const float spdA = std::hypot(a.m_vx, a.m_vz);
        const float spdB = std::hypot(b.m_vx, b.m_vz);
        if (spdA >= spdB) {
            b.m_lastAttackerIndex = a.m_playerIndex;
            b.m_lastAttackedTimer = cfg.takedownWallPinWindowSec();
            b.m_lastAttackImpulse = jn;
        } else {
            a.m_lastAttackerIndex = b.m_playerIndex;
            a.m_lastAttackedTimer = cfg.takedownWallPinWindowSec();
            a.m_lastAttackImpulse = jn;
        }

        const float shake = clampF(relKmh / 90.0f, 0.08f, 0.70f);
        a.m_camShake = std::max(a.m_camShake, shake);
        b.m_camShake = std::max(b.m_camShake, shake);

        bool directTakedown = false;
        if (jn >= cfg.takedownMinImpulse() && relKmh > 48.0f) {
            directTakedown = true;
            if (spdA >= spdB) {
                b.m_stunTimer = cfg.takedownStunSec();
                a.m_takedowns++;
                a.m_nitro = std::min(cfg.nitroCapacity(), a.m_nitro + cfg.nitroRefillAmount());
                a.m_takedownBannerText = QStringLiteral("CRUSH TAKEDOWN! +35% NITRO");
                a.m_takedownBannerTimer = 2.2f;
                b.m_takedownBannerText = QStringLiteral("TAKEDOWNED BY P1!");
                b.m_takedownBannerTimer = 1.8f;
            } else {
                a.m_stunTimer = cfg.takedownStunSec();
                b.m_takedowns++;
                b.m_nitro = std::min(cfg.nitroCapacity(), b.m_nitro + cfg.nitroRefillAmount());
                b.m_takedownBannerText = QStringLiteral("CRUSH TAKEDOWN! +35% NITRO");
                b.m_takedownBannerTimer = 2.2f;
                a.m_takedownBannerText = QStringLiteral("TAKEDOWNED BY P2!");
                a.m_takedownBannerTimer = 1.8f;
            }
        }

        RaceContactEvent evt;
        evt.x = static_cast<float>(contactPt.x());
        evt.y = (a.m_y + b.m_y) * 0.5f + 0.55f;
        evt.z = static_cast<float>(contactPt.y());
        evt.normalX = static_cast<float>(mtvAxis.x());
        evt.normalZ = static_cast<float>(mtvAxis.y());
        evt.impulse = jn;
        evt.relSpeedKmh = relKmh;
        evt.isCarToCar = true;
        evt.isTakedown = directTakedown;
        evt.otherName = QStringLiteral("Rival Car");
        outContacts.push_back(evt);
    }
}

void RacePhysics::updateGrounding(float dt, RaceVehicle &v, const RaceCollisionSystem &collision,
                                  std::vector<RaceContactEvent> &outContacts) {
    Q_UNUSED(outContacts);
    ElevationSystem::SurfaceInfo surf;
    const float targetH = collision.groundHeightAt(v.m_x, v.m_z, v.m_y, &surf);
    const float heightDiff = v.m_y - targetH;
    constexpr float kGravity = 9.81f;

    const float rad = v.m_yawDeg * kDegToRad;
    const float fwdX = std::sin(rad);
    const float fwdZ = -std::cos(rad);
    const float rgtX = std::cos(rad);
    const float rgtZ = std::sin(rad);
    const float forwardSpeed = v.m_vx * fwdX + v.m_vz * fwdZ;

    if (v.m_onGround && !surf.inOpenGap && heightDiff <= 0.35f && v.m_vy <= 1.5f) {
        v.m_y = targetH;
        v.m_vy = 0.0f;
        v.m_onGround = true;
    } else {
        if (v.m_onGround) {
            v.m_vy = clampF(forwardSpeed * std::sin(v.m_slopePitchDeg * kDegToRad), -2.0f, 4.5f);
            v.m_onGround = false;
        }
        v.m_vy -= kGravity * dt;
        v.m_y += v.m_vy * dt;

        ElevationSystem::SurfaceInfo landSurf;
        const float landH = collision.groundHeightAt(v.m_x, v.m_z, std::max(v.m_y, 0.0f) + 0.1f, &landSurf);
        if (!landSurf.inOpenGap && v.m_y <= landH) {
            const float impactSpd = std::max(0.0f, -v.m_vy);
            v.m_y = landH;
            v.m_vy = 0.0f;
            v.m_onGround = true;
            if (impactSpd > 3.0f) {
                v.m_camBumpY = -clampF(impactSpd * 0.035f, 0.04f, 0.32f);
                v.m_camShake = std::max(v.m_camShake, clampF((impactSpd - 3.0f) / 14.0f, 0.06f, 0.6f));
            }
            surf = landSurf;
        } else if (v.m_y < 0.0f) {
            v.m_y = 0.0f;
            v.m_vy = 0.0f;
            v.m_onGround = true;
        }
    }

    if (v.m_surfaceType.isEmpty()) v.m_surfaceType = surf.surfaceType;
    v.m_currentLayer = surf.layer;

    // Sample 4 wheel-axle points for exact ground/flyover pitch & roll alignment
    if (v.m_onGround) {
        auto sampleNear = [&](float wx, float wz) -> float {
            ElevationSystem::SurfaceInfo info;
            const float h = collision.groundHeightAt(wx, wz, v.m_y + 0.25f, &info);
            if (info.inOpenGap || std::abs(h - v.m_y) > 1.2f) return v.m_y;
            return h;
        };
        const float hF = sampleNear(v.m_x + fwdX * 1.20f, v.m_z + fwdZ * 1.20f);
        const float hR = sampleNear(v.m_x - fwdX * 1.20f, v.m_z - fwdZ * 1.20f);
        const float hL = sampleNear(v.m_x - rgtX * 0.85f, v.m_z - rgtZ * 0.85f);
        const float hRt = sampleNear(v.m_x + rgtX * 0.85f, v.m_z + rgtZ * 0.85f);

        const float rawPitch = std::atan2(hF - hR, 2.40f) * kRadToDeg;
        const float rawRoll  = std::atan2(hRt - hL, 1.70f) * kRadToDeg;
        const float kSmooth = 1.0f - std::exp(-18.0f * dt);
        v.m_slopePitchDeg += (rawPitch - v.m_slopePitchDeg) * kSmooth;
        v.m_slopeRollDeg  += (rawRoll  - v.m_slopeRollDeg)  * kSmooth;

        // Record last safe grounded pose for R/Backspace recovery
        if (!collision.isInsideBuildingOrWater(v.m_x, v.m_z)) {
            v.m_safeX = v.m_x;
            v.m_safeY = v.m_y;
            v.m_safeZ = v.m_z;
            v.m_safeYawDeg = v.m_yawDeg;
        }
    } else {
        const float airPitch = clampF(v.m_vy * 1.4f, -18.0f, 12.0f);
        v.m_slopePitchDeg += (airPitch - v.m_slopePitchDeg) * std::min(1.0f, 4.0f * dt);
        v.m_slopeRollDeg *= std::exp(-3.0f * dt);
    }
}

void RacePhysics::updateDraftingAndFx(float dt, RaceVehicle &v, const RaceVehicle &other,
                                      const RaceConfig &cfg, std::vector<RaceFxBurst> &outFx) {
    const float rad = v.m_yawDeg * kDegToRad;
    const float fwdX = std::sin(rad);
    const float fwdZ = -std::cos(rad);
    const float rgtX = std::cos(rad);
    const float rgtZ = std::sin(rad);

    // Slipstream / drafting detection
    v.m_isDrafting = false;
    if (v.m_speedKmh > 55.0f && other.m_speedKmh > 55.0f && std::abs(v.m_y - other.m_y) < 1.8f) {
        const float dx = other.m_x - v.m_x;
        const float dz = other.m_z - v.m_z;
        const float along = dx * fwdX + dz * fwdZ;
        const float lateral = std::abs(dx * rgtX + dz * rgtZ);
        if (along > 3.5f && along < 28.0f && lateral < 2.8f) {
            v.m_isDrafting = true;
            v.m_nitro = std::min(cfg.nitroCapacity(), v.m_nitro + cfg.nitroDraftRechargePerSec() * dt);
        }
    }

    // Drift score & nitro recharge
    const float latSpd = std::abs(v.m_vx * rgtX + v.m_vz * rgtZ);
    const bool sliding = v.m_onGround && v.m_speedKmh > 20.0f && (v.m_isDrifting || latSpd > 3.2f);
    if (sliding) {
        v.m_driftComboCooldown = 0.85f;
        const float ptsRate = (latSpd * 18.0f + v.m_speedKmh * 1.2f);
        v.m_activeDriftCombo += ptsRate * dt;
        v.m_nitro = std::min(cfg.nitroCapacity(), v.m_nitro + cfg.nitroDriftRechargePerSec() * dt);

        v.m_skidAccum += dt;
        if (v.m_skidAccum >= 0.042f) {
            v.m_skidAccum = 0.0f;
            const float rx = v.m_x - fwdX * 1.20f;
            const float rz = v.m_z - fwdZ * 1.20f;
            const float len = clampF((v.m_speedKmh / 3.6f) * 0.065f, 0.35f, 1.35f);

            RaceFxBurst skidL{RaceFxBurst::Skid, rx - rgtX * 0.76f, v.m_y + 0.02f, rz - rgtZ * 0.76f, 0, 0, 0, v.m_yawDeg, len, 0.75f};
            RaceFxBurst skidR{RaceFxBurst::Skid, rx + rgtX * 0.76f, v.m_y + 0.02f, rz + rgtZ * 0.76f, 0, 0, 0, v.m_yawDeg, len, 0.75f};
            outFx.push_back(skidL);
            outFx.push_back(skidR);

            const float smokeInt = clampF(latSpd / 7.5f, 0.35f, 1.0f);
            outFx.push_back({RaceFxBurst::Smoke, rx - rgtX * 0.76f, v.m_y + 0.18f, rz - rgtZ * 0.76f,
                             -fwdX * 1.5f, 0.9f, -fwdZ * 1.5f, 0, 0.5f, smokeInt});
            outFx.push_back({RaceFxBurst::Smoke, rx + rgtX * 0.76f, v.m_y + 0.18f, rz + rgtZ * 0.76f,
                             -fwdX * 1.5f, 0.9f, -fwdZ * 1.5f, 0, 0.5f, smokeInt});
        }
    } else if (v.m_activeDriftCombo > 0.0f) {
        v.m_driftComboCooldown -= dt;
        if (v.m_driftComboCooldown <= 0.0f) {
            v.m_driftScore += v.m_activeDriftCombo;
            v.m_activeDriftCombo = 0.0f;
        }
    }

    // Nitro exhaust burst
    if (v.m_nitroActive) {
        v.m_smokeAccum += dt;
        if (v.m_smokeAccum >= 0.03f) {
            v.m_smokeAccum = 0.0f;
            const float ex = v.m_x - fwdX * 2.05f;
            const float ez = v.m_z - fwdZ * 2.05f;
            outFx.push_back({RaceFxBurst::NitroFlame, ex - rgtX * 0.42f, v.m_y + 0.32f, ez - rgtZ * 0.42f,
                             -fwdX * 6.0f, 0.2f, -fwdZ * 6.0f, v.m_yawDeg, 0.6f, 1.0f});
            outFx.push_back({RaceFxBurst::NitroFlame, ex + rgtX * 0.42f, v.m_y + 0.32f, ez + rgtZ * 0.42f,
                             -fwdX * 6.0f, 0.2f, -fwdZ * 6.0f, v.m_yawDeg, 0.6f, 1.0f});
        }
    }
}

void RacePhysics::updateCamera(float dt, RaceVehicle &v, const RaceConfig &cfg) {
    Q_UNUSED(cfg);
    const float rad = v.m_yawDeg * kDegToRad;
    const float fwdX = std::sin(rad);
    const float fwdZ = -std::cos(rad);
    const float rgtX = std::cos(rad);
    const float rgtZ = std::sin(rad);

    // Dynamic FOV widening with speed + nitro boost
    const float spdRatio = clampF(v.m_speedKmh / 220.0f, 0.0f, 1.0f);
    const float targetFov = 66.0f + spdRatio * 10.0f + (v.m_nitroActive ? 9.5f : 0.0f);
    v.m_camFov += (targetFov - v.m_camFov) * std::min(1.0f, 7.5f * dt);

    const float shakeX = (v.m_camShake > 0.01f) ? (std::sin(v.m_wheelRollDeg * 0.37f) * v.m_camShake * 0.22f) : 0.0f;
    const float shakeY = (v.m_camShake > 0.01f) ? (std::cos(v.m_wheelRollDeg * 0.53f) * v.m_camShake * 0.16f) : 0.0f;

    if (v.m_cameraMode == RaceVehicle::CameraCockpit) {
        // Mode 2: First-Person RHD Driver's Cockpit
        // In Kolkata, vehicles are Right-Hand Drive (+0.36m offset to right of vehicle center)
        const float eyeFwd = -0.05f;
        const float eyeRight = 0.36f;
        v.m_camPosX = v.m_x + fwdX * eyeFwd + rgtX * eyeRight + shakeX * 0.4f;
        v.m_camPosY = v.m_y + 1.15f + v.m_camBumpY + shakeY * 0.4f;
        v.m_camPosZ = v.m_z + fwdZ * eyeFwd + rgtZ * eyeRight;
        v.m_camYaw = -v.m_yawDeg;
        v.m_camPitch = -4.5f + v.m_slopePitchDeg * 0.7f;
        const float cockpitFov = 74.0f + spdRatio * 9.0f + (v.m_nitroActive ? 8.5f : 0.0f);
        v.m_camFov += (cockpitFov - v.m_camFov) * std::min(1.0f, 8.0f * dt);
        return;
    }

    if (v.m_cameraMode == RaceVehicle::CameraHood) {
        // Mode 1: Bonnet / Hood Camera
        v.m_camPosX = v.m_x + fwdX * 0.55f + shakeX;
        v.m_camPosY = v.m_y + 1.28f + v.m_camBumpY + shakeY;
        v.m_camPosZ = v.m_z + fwdZ * 0.55f;
        v.m_camYaw = -v.m_yawDeg;
        v.m_camPitch = -4.0f + v.m_slopePitchDeg * 0.7f;
        return;
    }

    // Smooth Chase Camera
    const float chaseDist = 5.9f + spdRatio * 0.9f + (v.m_nitroActive ? 0.55f : 0.0f);
    const float chaseHeight = 2.25f + spdRatio * 0.25f;
    const float targetCamX = v.m_x - fwdX * chaseDist + rgtX * shakeX;
    const float targetCamY = v.m_y + chaseHeight + v.m_camBumpY + shakeY;
    const float targetCamZ = v.m_z - fwdZ * chaseDist + rgtZ * shakeX;

    if (!v.m_camInitialized) {
        v.m_camPosX = targetCamX;
        v.m_camPosY = targetCamY;
        v.m_camPosZ = targetCamZ;
        v.m_camYaw = -v.m_yawDeg;
        v.m_camPitch = -10.5f;
        v.m_camInitialized = true;
        return;
    }

    const float posBlend = 1.0f - std::exp(-14.0f * dt);
    v.m_camPosX += (targetCamX - v.m_camPosX) * posBlend;
    v.m_camPosY += (targetCamY - v.m_camPosY) * posBlend;
    v.m_camPosZ += (targetCamZ - v.m_camPosZ) * posBlend;

    // Smoothly align camera yaw behind car heading (shortest angle diff)
    const float targetYaw = -v.m_yawDeg;
    float diffYaw = targetYaw - v.m_camYaw;
    while (diffYaw > 180.0f) diffYaw -= 360.0f;
    while (diffYaw < -180.0f) diffYaw += 360.0f;
    v.m_camYaw += diffYaw * (1.0f - std::exp(-9.5f * dt));
    v.m_camPitch = -10.5f + v.m_slopePitchDeg * 0.45f;
}

} // namespace race
