#pragma once

#include "RaceCollisionSystem.h"
#include "RaceConfig.h"
#include "RaceInputManager.h"
#include "RaceSurfaceLookup.h"
#include "RaceVehicle.h"

#include <QElapsedTimer>
#include <vector>

namespace race {

struct RaceFxBurst {
    enum Kind { Smoke, Spark, NitroFlame, Skid };
    Kind kind = Smoke;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;
    float yawDeg = 0.0f;
    float length = 0.6f;
    float intensity = 1.0f;
};

class RacePhysics {
public:
    RacePhysics() = default;

    // Step authoritative dual-car simulation at 120 Hz fixed timestep (4 substeps)
    void stepFrame(float frameDt,
                   RaceVehicle &v0, RaceVehicle &v1,
                   const PlayerControlState &in0, const PlayerControlState &in1,
                   const RaceConfig &cfg,
                   const RaceCollisionSystem &collision,
                   const RaceSurfaceLookup *surfaceLookup,
                   bool allowMovement,
                   std::vector<RaceContactEvent> &outContacts,
                   std::vector<RaceFxBurst> &outFx);

    float lastPhysicsMs() const { return m_lastPhysicsMs; }
    int lastCollisionQueries() const { return m_lastQueries; }

private:
    void physicsSubstep(float dt,
                        RaceVehicle &v0, RaceVehicle &v1,
                        const RaceConfig &cfg,
                        const RaceCollisionSystem &collision,
                        const RaceSurfaceLookup *surfaceLookup,
                        std::vector<RaceContactEvent> &outContacts);

    void stepSingleVehicle(float dt, RaceVehicle &v, const RaceVehicle *opponent,
                           const RaceConfig &cfg, const RaceCollisionSystem &collision,
                           const RaceSurfaceLookup *surfaceLookup);

    void resolveCarToCar(RaceVehicle &a, RaceVehicle &b, const RaceConfig &cfg,
                         std::vector<RaceContactEvent> &outContacts);

    void updateCamera(float dt, RaceVehicle &v, const RaceConfig &cfg);
    void updateGrounding(float dt, RaceVehicle &v, const RaceCollisionSystem &collision,
                         std::vector<RaceContactEvent> &outContacts);
    void updateDraftingAndFx(float dt, RaceVehicle &v, const RaceVehicle &other,
                             const RaceConfig &cfg, std::vector<RaceFxBurst> &outFx);

    float m_accum = 0.0f;
    float m_lastPhysicsMs = 0.0f;
    int m_lastQueries = 0;
};

} // namespace race
