#pragma once

#include <cstdint>

namespace race {

inline constexpr uint32_t kBakeMagic = 0x4B524332u; // "KRC2"
inline constexpr uint32_t kBakeVersion = 2u;

#pragma pack(push, 1)
struct BakedFileHeader {
    uint32_t magic = kBakeMagic;
    uint32_t version = kBakeVersion;
    uint32_t infillCount = 0;
    uint32_t wallCount = 0;
    uint32_t deadEndCount = 0;
    uint32_t skylineCount = 0;
    uint32_t treeCount = 0;
    uint32_t lampCount = 0;
    uint32_t parkedCount = 0;
    uint32_t groundGridDim = 0;
    float groundGridMin = -4400.0f;
    float groundGridCell = 100.0f;
};

struct BakedInfillBuilding {
    float x = 0.0f;
    float z = 0.0f;
    float halfW = 4.0f;
    float halfD = 4.0f;
    float height = 6.5f;
    float yawRad = 0.0f;
    uint8_t style = 0;    // 0: residential, 1: flat, 2: shopfront
    uint8_t colorIdx = 0; // palette index 0..5
    uint8_t pad[2] = {0, 0};
};

struct BakedWallSegment {
    float x0 = 0.0f;
    float z0 = 0.0f;
    float x1 = 0.0f;
    float z1 = 0.0f;
    float height = 1.8f;
    uint8_t kind = 0; // 0: compound masonry wall, 1: metal fence, 2: dead-end barricade
    uint8_t pad[3] = {0, 0, 0};
};

struct BakedSkylineBlock {
    float x = 0.0f;
    float z = 0.0f;
    float halfW = 14.0f;
    float halfD = 14.0f;
    float height = 22.0f;
    float yawRad = 0.0f;
    uint8_t colorIdx = 0;
    uint8_t pad[3] = {0, 0, 0};
};

struct BakedTree {
    float x = 0.0f;
    float z = 0.0f;
    float scale = 1.0f;
};

struct BakedLamp {
    float x = 0.0f;
    float z = 0.0f;
    float yawDeg = 0.0f;
};

struct BakedParkedVehicle {
    float x = 0.0f;
    float z = 0.0f;
    float yawDeg = 0.0f;
    uint8_t kind = 0; // 0: car, 1: yellow taxi, 2: auto, 3: bike
    uint8_t pad[3] = {0, 0, 0};
};
#pragma pack(pop)

} // namespace race
