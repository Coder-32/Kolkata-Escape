#include "TextureGenerator.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QRunnable>
#include <QThreadPool>
#include <QUrl>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

#ifndef KOLKATA_CACHE_DIR
#define KOLKATA_CACHE_DIR ""
#endif

namespace {

constexpr int kTexSize = 1024;

inline float clamp01(float x) {
    return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
}

inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

inline float smoothstep(float e0, float e1, float x) {
    float t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

inline float quintic(float t) {
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

inline uint32_t hash2D(int ix, int iy, uint32_t seed) {
    uint32_t h = static_cast<uint32_t>(ix) * 374761393u +
                 static_cast<uint32_t>(iy) * 668265263u +
                 seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline float hashFloat(int ix, int iy, uint32_t seed) {
    return static_cast<float>(hash2D(ix, iy, seed) & 0xFFFFFFu) / static_cast<float>(0x1000000u);
}

inline int wrapMod(int a, int period) {
    int m = a % period;
    return m < 0 ? m + period : m;
}

float periodicValueNoise(float u, float v, int period, uint32_t seed) {
    const float x = u * static_cast<float>(period);
    const float y = v * static_cast<float>(period);
    const int x0i = static_cast<int>(std::floor(x));
    const int y0i = static_cast<int>(std::floor(y));
    const float fx = quintic(x - static_cast<float>(x0i));
    const float fy = quintic(y - static_cast<float>(y0i));

    const int ix0 = wrapMod(x0i, period);
    const int iy0 = wrapMod(y0i, period);
    const int ix1 = (ix0 + 1) % period;
    const int iy1 = (iy0 + 1) % period;

    const float v00 = hashFloat(ix0, iy0, seed);
    const float v10 = hashFloat(ix1, iy0, seed);
    const float v01 = hashFloat(ix0, iy1, seed);
    const float v11 = hashFloat(ix1, iy1, seed);

    return lerpf(lerpf(v00, v10, fx), lerpf(v01, v11, fx), fy);
}

float periodicFbm(float u, float v, int basePeriod, int octaves, uint32_t seed) {
    float sum = 0.0f;
    float amp = 0.5f;
    float norm = 0.0f;
    int period = basePeriod;
    for (int o = 0; o < octaves; ++o) {
        sum += amp * periodicValueNoise(u, v, period, seed + static_cast<uint32_t>(o) * 1013u);
        norm += amp;
        amp *= 0.5f;
        period *= 2;
    }
    return sum / norm;
}

struct WorleyResult {
    float f1;
    float f2;
    uint32_t id;
};

WorleyResult periodicWorley(float u, float v, int cells, uint32_t seed) {
    const float px = u * static_cast<float>(cells);
    const float py = v * static_cast<float>(cells);
    const int cx = static_cast<int>(std::floor(px));
    const int cy = static_cast<int>(std::floor(py));

    float d1 = 1e9f;
    float d2 = 1e9f;
    uint32_t bestId = 0;

    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int nx = cx + dx;
            const int ny = cy + dy;
            const int wx = wrapMod(nx, cells);
            const int wy = wrapMod(ny, cells);

            const uint32_t h = hash2D(wx, wy, seed);
            const float jx = static_cast<float>(h & 0xFFFu) / 4096.0f;
            const float jy = static_cast<float>((h >> 12) & 0xFFFu) / 4096.0f;

            const float fx = static_cast<float>(nx) + jx - px;
            const float fy = static_cast<float>(ny) + jy - py;
            const float dist = std::sqrt(fx * fx + fy * fy);

            if (dist < d1) {
                d2 = d1;
                d1 = dist;
                bestId = h;
            } else if (dist < d2) {
                d2 = dist;
            }
        }
    }
    return {d1, d2, bestId};
}

struct RGB {
    float r, g, b;
};

RGB mixRGB(const RGB &a, const RGB &b, float t) {
    return {lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t)};
}

struct MaterialBuffers {
    QImage base;
    std::vector<float> height;
    QImage roughness;

    MaterialBuffers()
        : base(kTexSize, kTexSize, QImage::Format_RGB888),
          height(static_cast<size_t>(kTexSize) * kTexSize, 0.5f),
          roughness(kTexSize, kTexSize, QImage::Format_RGB888) {}

    void setPixel(int x, int y, const RGB &col, float h, float rough) {
        uchar *bRow = base.scanLine(y);
        bRow[x * 3 + 0] = static_cast<uchar>(clamp01(col.r) * 255.0f + 0.5f);
        bRow[x * 3 + 1] = static_cast<uchar>(clamp01(col.g) * 255.0f + 0.5f);
        bRow[x * 3 + 2] = static_cast<uchar>(clamp01(col.b) * 255.0f + 0.5f);

        height[static_cast<size_t>(y) * kTexSize + x] = h;

        const uchar rg = static_cast<uchar>(clamp01(rough) * 255.0f + 0.5f);
        uchar *rRow = roughness.scanLine(y);
        rRow[x * 3 + 0] = rg;
        rRow[x * 3 + 1] = rg;
        rRow[x * 3 + 2] = rg;
    }

    QImage computeNormalSobel(float strength) const {
        QImage normal(kTexSize, kTexSize, QImage::Format_RGB888);
        auto sampleH = [&](int x, int y) -> float {
            const int wx = (x + kTexSize) & (kTexSize - 1);
            const int wy = (y + kTexSize) & (kTexSize - 1);
            return height[static_cast<size_t>(wy) * kTexSize + wx];
        };

        for (int y = 0; y < kTexSize; ++y) {
            uchar *row = normal.scanLine(y);
            for (int x = 0; x < kTexSize; ++x) {
                const float tl = sampleH(x - 1, y - 1);
                const float tc = sampleH(x,     y - 1);
                const float tr = sampleH(x + 1, y - 1);
                const float ml = sampleH(x - 1, y);
                const float mr = sampleH(x + 1, y);
                const float bl = sampleH(x - 1, y + 1);
                const float bc = sampleH(x,     y + 1);
                const float br = sampleH(x + 1, y + 1);

                const float gx = (tr + 2.0f * mr + br) - (tl + 2.0f * ml + bl);
                const float gy = (bl + 2.0f * bc + br) - (tl + 2.0f * tc + tr);

                float nx = -gx * strength;
                float ny = -gy * strength;
                float nz = 1.0f;
                const float invLen = 1.0f / std::sqrt(nx * nx + ny * ny + nz * nz);
                nx *= invLen;
                ny *= invLen;
                nz *= invLen;

                row[x * 3 + 0] = static_cast<uchar>(clamp01(nx * 0.5f + 0.5f) * 255.0f + 0.5f);
                row[x * 3 + 1] = static_cast<uchar>(clamp01(ny * 0.5f + 0.5f) * 255.0f + 0.5f);
                row[x * 3 + 2] = static_cast<uchar>(clamp01(nz * 0.5f + 0.5f) * 255.0f + 0.5f);
            }
        }
        return normal;
    }
};

void saveMaterialSet(const QString &dir, const QString &name, const MaterialBuffers &buf, float normalStrength) {
    buf.base.save(dir + "/" + name + "_base.png", "PNG");
    buf.computeNormalSobel(normalStrength).save(dir + "/" + name + "_normal.png", "PNG");
    buf.roughness.save(dir + "/" + name + "_roughness.png", "PNG");
}

void genAsphalt(const QString &dir) {
    MaterialBuffers buf;
    // Consistent neutral warm-grey Kolkata asphalt
    const RGB baseGrey{0.32f, 0.31f, 0.30f};
    const RGB wornGrey{0.35f, 0.34f, 0.33f};
    const RGB tarDark{0.26f, 0.25f, 0.25f};

    for (int y = 0; y < kTexSize; ++y) {
        const float v = static_cast<float>(y) / kTexSize;
        for (int x = 0; x < kTexSize; ++x) {
            const float u = static_cast<float>(x) / kTexSize;

            const float macro = periodicFbm(u, v, 4, 4, 101);
            const float grit = periodicFbm(u, v, 64, 3, 202);
            const float speckle = periodicValueNoise(u, v, 256, 303);

            // Subtle tar repair patches (kept neutral grey, never dark brown)
            const float patchNoise = periodicFbm(u, v, 3, 3, 404);
            const float isPatch = smoothstep(0.73f, 0.78f, patchNoise);

            // Fine hairline cracks via perturbed Worley edge distance
            const float warpX = (periodicFbm(u, v, 8, 2, 505) - 0.5f) * 0.08f;
            const float warpY = (periodicFbm(u, v, 8, 2, 606) - 0.5f) * 0.08f;
            const WorleyResult w = periodicWorley(u + warpX, v + warpY, 5, 707);
            const float edgeDist = w.f2 - w.f1;
            const float crack = 1.0f - smoothstep(0.008f, 0.020f, edgeDist);

            RGB col = mixRGB(baseGrey, wornGrey, smoothstep(0.45f, 0.78f, macro));
            col = mixRGB(col, tarDark, isPatch * 0.22f);

            // Fine bright/dark mineral aggregate speckle (neutral grey)
            const float agg = (speckle - 0.5f) * 0.09f + (grit - 0.5f) * 0.05f;
            col.r += agg;
            col.g += agg * 0.99f;
            col.b += agg * 0.98f;

            // Hairline cracks
            col = mixRGB(col, tarDark, crack * 0.50f);

            const float h = 0.55f + (speckle - 0.5f) * 0.13f + (grit - 0.5f) * 0.08f - crack * 0.25f - isPatch * 0.02f;
            const float rough = lerpf(0.88f, 0.79f, isPatch * 0.45f + smoothstep(0.55f, 0.8f, macro) * 0.20f)
                                + (grit - 0.5f) * 0.07f - crack * 0.08f;

            buf.setPixel(x, y, col, h, rough);
        }
    }
    saveMaterialSet(dir, "asphalt", buf, 1.5f);
}

void genConcrete(const QString &dir) {
    MaterialBuffers buf;
    const RGB baseCol{0.68f, 0.67f, 0.64f};
    const RGB stainCol{0.55f, 0.54f, 0.51f};
    const RGB poreCol{0.44f, 0.43f, 0.41f};

    for (int y = 0; y < kTexSize; ++y) {
        const float v = static_cast<float>(y) / kTexSize;
        for (int x = 0; x < kTexSize; ++x) {
            const float u = static_cast<float>(x) / kTexSize;

            const float stain = periodicFbm(u, v, 3, 4, 1101);
            const float fineGrain = periodicValueNoise(u, v, 256, 1202);
            const float micro = periodicValueNoise(u, v, 512, 1255);
            const float poreNoise = periodicValueNoise(u, v, 160, 1303);
            const float pore = 1.0f - smoothstep(0.06f, 0.11f, poreNoise);

            // Subtle formwork lines
            const float hDist = std::abs(std::fmod(v * 2.0f + 0.5f, 1.0f) - 0.5f);
            const float vDist = std::abs(std::fmod(u * 2.0f + 0.5f, 1.0f) - 0.5f);
            const float hSeam = 1.0f - smoothstep(0.003f, 0.010f, hDist);
            const float vSeam = 1.0f - smoothstep(0.003f, 0.009f, vDist);
            const float seam = std::max(hSeam, vSeam);

            RGB col = mixRGB(baseCol, stainCol, smoothstep(0.50f, 0.82f, stain) * 0.35f);
            const float g = (fineGrain - 0.5f) * 0.035f + (micro - 0.5f) * 0.025f;
            col.r += g;
            col.g += g;
            col.b += g;
            col = mixRGB(col, poreCol, pore * 0.30f + seam * 0.22f);

            const float h = 0.55f + (fineGrain - 0.5f) * 0.04f + (micro - 0.5f) * 0.03f - pore * 0.15f - seam * 0.10f;
            const float rough = 0.87f + (stain - 0.5f) * 0.07f + pore * 0.06f;

            buf.setPixel(x, y, col, h, rough);
        }
    }
    saveMaterialSet(dir, "concrete", buf, 0.85f);
}

void genPlasterVariant(const QString &dir, const QString &name, const RGB &tint, uint32_t seedOffset) {
    MaterialBuffers buf;
    const RGB dampTint{tint.r * 0.78f, tint.g * 0.78f, tint.b * 0.76f};
    const RGB undercoat{0.58f, 0.57f, 0.54f};

    for (int y = 0; y < kTexSize; ++y) {
        const float v = static_cast<float>(y) / kTexSize;
        for (int x = 0; x < kTexSize; ++x) {
            const float u = static_cast<float>(x) / kTexSize;

            // Subtle broad weathering stains + very fine lime-plaster sand grain
            const float damp = periodicFbm(u, v, 2, 3, 2100 + seedOffset);
            const float fine = periodicValueNoise(u, v, 256, 2200 + seedOffset);
            const float micro = periodicValueNoise(u, v, 512, 2300 + seedOffset);

            // Subtle worn chalky patches
            const float peelNoise = periodicFbm(u, v, 3, 4, 2400 + seedOffset);
            const float peeled = smoothstep(0.73f, 0.78f, peelNoise);

            RGB col = mixRGB(tint, dampTint, smoothstep(0.50f, 0.84f, damp) * 0.30f);
            const float sand = (fine - 0.5f) * 0.028f + (micro - 0.5f) * 0.022f;
            col.r += sand;
            col.g += sand;
            col.b += sand;

            col = mixRGB(col, undercoat, peeled * 0.38f);

            const float h = 0.55f + (fine - 0.5f) * 0.035f + (micro - 0.5f) * 0.025f - peeled * 0.07f;
            const float rough = lerpf(0.85f, 0.93f, peeled) + (damp - 0.5f) * 0.05f;

            buf.setPixel(x, y, col, h, rough);
        }
    }
    saveMaterialSet(dir, name, buf, 0.50f);
}

void genBrick(const QString &dir) {
    MaterialBuffers buf;
    // Faded, chalky, weathered Kolkata kiln brick (reduced saturation)
    const RGB brickA{0.54f, 0.41f, 0.37f};
    const RGB brickB{0.47f, 0.35f, 0.32f};
    const RGB mortarCol{0.66f, 0.64f, 0.60f};

    // 12 courses x 6 bricks per 1.25 m repeat => ~10.4 cm height x 20.8 cm length
    constexpr int rows = 12;
    constexpr int cols = 6;

    for (int y = 0; y < kTexSize; ++y) {
        const float v = static_cast<float>(y) / kTexSize;
        const float fy = v * static_cast<float>(rows);
        const int row = static_cast<int>(std::floor(fy)) % rows;
        const float ly = fy - std::floor(fy);

        for (int x = 0; x < kTexSize; ++x) {
            const float u = static_cast<float>(x) / kTexSize;
            const float offset = (row & 1) ? 0.5f : 0.0f;
            const float fx = u * static_cast<float>(cols) + offset;
            const int colIdx = wrapMod(static_cast<int>(std::floor(fx)), cols);
            const float lx = fx - std::floor(fx);

            const float edgeY = std::min(ly, 1.0f - ly);
            const float edgeX = std::min(lx, 1.0f - lx) * 2.0f;
            const float edgeDist = std::min(edgeX, edgeY);

            const float mortarMask = 1.0f - smoothstep(0.055f, 0.105f, edgeDist);

            const float brickRand = hashFloat(colIdx, row, 3101);
            const float brickRand2 = hashFloat(colIdx, row, 3102);
            const float fine = periodicValueNoise(u, v, 256, 3202);
            const float grime = periodicFbm(u, v, 3, 3, 3303);

            RGB bCol = mixRGB(brickA, brickB, brickRand);
            bCol.r += (brickRand2 - 0.5f) * 0.045f + (fine - 0.5f) * 0.035f - grime * 0.05f;
            bCol.g += (brickRand2 - 0.5f) * 0.035f + (fine - 0.5f) * 0.030f - grime * 0.04f;
            bCol.b += (brickRand2 - 0.5f) * 0.030f + (fine - 0.5f) * 0.025f - grime * 0.04f;

            RGB mCol = mortarCol;
            mCol.r += (fine - 0.5f) * 0.035f - grime * 0.05f;
            mCol.g += (fine - 0.5f) * 0.035f - grime * 0.05f;
            mCol.b += (fine - 0.5f) * 0.035f - grime * 0.05f;

            const RGB finalCol = mixRGB(bCol, mCol, mortarMask);
            const float h = lerpf(0.70f, 0.35f, mortarMask) + (fine - 0.5f) * 0.04f;
            const float rough = lerpf(0.86f, 0.94f, mortarMask) + (fine - 0.5f) * 0.04f;

            buf.setPixel(x, y, finalCol, h, rough);
        }
    }
    saveMaterialSet(dir, "brick", buf, 1.30f);
}

void genPavement(const QString &dir) {
    MaterialBuffers buf;
    // Clearly lighter warm-grey paving slabs than road asphalt
    const RGB slabA{0.78f, 0.76f, 0.72f};
    const RGB slabB{0.71f, 0.69f, 0.65f};
    const RGB groutCol{0.48f, 0.46f, 0.43f};

    constexpr int gridN = 4; // 4x4 slabs per 2 m tile => 0.5 m paving slabs

    for (int y = 0; y < kTexSize; ++y) {
        const float v = static_cast<float>(y) / kTexSize;
        const float fy = v * static_cast<float>(gridN);
        const int cy = static_cast<int>(std::floor(fy)) % gridN;
        const float ly = fy - std::floor(fy);

        for (int x = 0; x < kTexSize; ++x) {
            const float u = static_cast<float>(x) / kTexSize;
            const float fx = u * static_cast<float>(gridN);
            const int cx = static_cast<int>(std::floor(fx)) % gridN;
            const float lx = fx - std::floor(fx);

            const float edge = std::min(std::min(lx, 1.0f - lx), std::min(ly, 1.0f - ly));
            const float grout = 1.0f - smoothstep(0.015f, 0.032f, edge);
            const float bevel = smoothstep(0.025f, 0.065f, edge);

            const float slabRand = hashFloat(cx, cy, 4101);
            const float grit = periodicValueNoise(u, v, 256, 4202);
            const float wear = periodicFbm(u, v, 3, 3, 4303);

            RGB sCol = mixRGB(slabA, slabB, slabRand);
            sCol.r += (grit - 0.5f) * 0.04f + (wear - 0.5f) * 0.05f;
            sCol.g += (grit - 0.5f) * 0.04f + (wear - 0.5f) * 0.05f;
            sCol.b += (grit - 0.5f) * 0.04f + (wear - 0.5f) * 0.04f;

            const RGB finalCol = mixRGB(sCol, groutCol, grout);
            const float h = lerpf(0.28f, 0.65f + 0.10f * bevel, 1.0f - grout) + (grit - 0.5f) * 0.04f;
            const float rough = lerpf(0.78f, 0.92f, grout) + (wear - 0.5f) * 0.06f;

            buf.setPixel(x, y, finalCol, h, rough);
        }
    }
    saveMaterialSet(dir, "pavement", buf, 1.6f);
}

void genGroundVariant(const QString &dir, const QString &name, const RGB &colA, const RGB &colB, uint32_t seedOffset) {
    MaterialBuffers buf;
    for (int y = 0; y < kTexSize; ++y) {
        const float v = static_cast<float>(y) / kTexSize;
        for (int x = 0; x < kTexSize; ++x) {
            const float u = static_cast<float>(x) / kTexSize;

            // Fine dusty compacted earth / concrete grain (avoid brown cracked-mud blobs)
            const float macro = periodicFbm(u, v, 2, 3, 5100 + seedOffset);
            const float fineFbm = periodicFbm(u, v, 32, 3, 5200 + seedOffset);
            const float sand = periodicValueNoise(u, v, 256, 5300 + seedOffset);
            const float dust = periodicValueNoise(u, v, 512, 5350 + seedOffset);
            const float pebble = smoothstep(0.90f, 0.97f, periodicValueNoise(u, v, 160, 5400 + seedOffset));

            RGB col = mixRGB(colA, colB, smoothstep(0.30f, 0.70f, macro) * 0.65f);
            const float delta = (fineFbm - 0.5f) * 0.045f + (sand - 0.5f) * 0.040f +
                                (dust - 0.5f) * 0.030f + pebble * 0.045f;
            col.r += delta;
            col.g += delta * 0.99f;
            col.b += delta * 0.97f;

            const float h = 0.52f + (fineFbm - 0.5f) * 0.04f + (sand - 0.5f) * 0.05f +
                            (dust - 0.5f) * 0.04f + pebble * 0.08f;
            const float rough = 0.90f + (macro - 0.5f) * 0.05f;

            buf.setPixel(x, y, col, h, rough);
        }
    }
    saveMaterialSet(dir, name, buf, 0.70f);
}

void genGroundMask(const QString &dir) {
    QImage mask(kTexSize, kTexSize, QImage::Format_RGB888);
    for (int y = 0; y < kTexSize; ++y) {
        const float v = static_cast<float>(y) / kTexSize;
        uchar *row = mask.scanLine(y);
        for (int x = 0; x < kTexSize; ++x) {
            const float u = static_cast<float>(x) / kTexSize;
            const float r = periodicFbm(u, v, 2, 4, 5999);
            const float g = periodicFbm(u + 0.17f, v + 0.31f, 5, 3, 6017);
            const float b = periodicFbm(u + 0.53f, v + 0.71f, 11, 3, 6089);
            row[x * 3 + 0] = static_cast<uchar>(clamp01(r) * 255.0f + 0.5f);
            row[x * 3 + 1] = static_cast<uchar>(clamp01(g) * 255.0f + 0.5f);
            row[x * 3 + 2] = static_cast<uchar>(clamp01(b) * 255.0f + 0.5f);
        }
    }
    mask.save(dir + "/ground_mask.png", "PNG");
}

void genRoofConcrete(const QString &dir) {
    MaterialBuffers buf;
    // Lighter grey concrete roofs with minimal, desaturated damp/moss
    const RGB baseCol{0.71f, 0.70f, 0.68f};
    const RGB stainCol{0.60f, 0.59f, 0.56f};
    const RGB mossCol{0.58f, 0.59f, 0.54f};

    for (int y = 0; y < kTexSize; ++y) {
        const float v = static_cast<float>(y) / kTexSize;
        for (int x = 0; x < kTexSize; ++x) {
            const float u = static_cast<float>(x) / kTexSize;

            const float stain = periodicFbm(u, v, 3, 4, 6101);
            const float mossNoise = periodicFbm(u, v, 4, 4, 6202);
            const float fine = periodicValueNoise(u, v, 256, 6303);
            const float moss = smoothstep(0.75f, 0.87f, mossNoise);

            RGB col = mixRGB(baseCol, stainCol, smoothstep(0.48f, 0.80f, stain) * 0.45f);
            col = mixRGB(col, mossCol, moss * 0.25f);
            const float g = (fine - 0.5f) * 0.04f;
            col.r += g;
            col.g += g;
            col.b += g;

            const float h = 0.55f + (fine - 0.5f) * 0.05f + moss * 0.05f;
            const float rough = lerpf(0.85f, 0.93f, moss) + (stain - 0.5f) * 0.06f;

            buf.setPixel(x, y, col, h, rough);
        }
    }
    saveMaterialSet(dir, "roof_concrete", buf, 0.85f);
}

void genRoofTerracotta(const QString &dir) {
    MaterialBuffers buf;
    // Faded, chalky, desaturated weathered terracotta tiles
    const RGB clayA{0.66f, 0.54f, 0.49f};
    const RGB clayB{0.59f, 0.48f, 0.43f};
    const RGB mossCol{0.56f, 0.57f, 0.53f};

    constexpr int rows = 8;
    constexpr int cols = 8;

    for (int y = 0; y < kTexSize; ++y) {
        const float v = static_cast<float>(y) / kTexSize;
        const float fy = v * static_cast<float>(rows);
        const int row = static_cast<int>(std::floor(fy)) % rows;
        const float ly = fy - std::floor(fy);

        for (int x = 0; x < kTexSize; ++x) {
            const float u = static_cast<float>(x) / kTexSize;
            const float fx = u * static_cast<float>(cols);
            const int colIdx = static_cast<int>(std::floor(fx)) % cols;
            const float lx = fx - std::floor(fx);

            const float wave = std::sin(lx * 3.14159265f);
            const float seam = 1.0f - smoothstep(0.0f, 0.08f, ly);
            const float tileRand = hashFloat(colIdx, row, 7101);
            const float mossNoise = periodicFbm(u, v, 4, 4, 7202);
            const float fine = periodicValueNoise(u, v, 256, 7303);
            const float moss = smoothstep(0.77f, 0.89f, mossNoise);

            RGB col = mixRGB(clayA, clayB, tileRand);
            col = mixRGB(col, mossCol, moss * 0.22f + seam * 0.18f);
            col.r += (fine - 0.5f) * 0.04f;
            col.g += (fine - 0.5f) * 0.035f;
            col.b += (fine - 0.5f) * 0.03f;

            const float h = 0.45f + 0.28f * wave + 0.14f * (1.0f - ly) - seam * 0.18f + (fine - 0.5f) * 0.04f;
            const float rough = lerpf(0.78f, 0.92f, moss * 0.5f + seam * 0.4f);

            buf.setPixel(x, y, col, h, rough);
        }
    }
    saveMaterialSet(dir, "roof_terracotta", buf, 1.8f);
}

class TextureTask : public QRunnable {
public:
    explicit TextureTask(std::function<void()> fn) : m_fn(std::move(fn)) {
        setAutoDelete(true);
    }
    void run() override { m_fn(); }

private:
    std::function<void()> m_fn;
};

} // namespace

TextureGenerator::TextureGenerator(QObject *parent)
    : QObject(parent) {
    m_cacheDir = resolveCacheDir();
    m_baseUrl = QUrl::fromLocalFile(m_cacheDir).toString();
    if (!m_baseUrl.endsWith('/')) {
        m_baseUrl += '/';
    }
}

QString TextureGenerator::resolveCacheDir() const {
    QString base;
    if (strlen(KOLKATA_CACHE_DIR) > 0) {
        base = QString::fromUtf8(KOLKATA_CACHE_DIR);
    } else {
        base = QCoreApplication::applicationDirPath() + "/cache";
    }
    return QDir::cleanPath(base + "/textures");
}

bool TextureGenerator::ensureTextures() {
    QDir dir(m_cacheDir);
    if (!dir.exists() && !dir.mkpath(".")) {
        qWarning() << "Failed to create texture cache directory:" << m_cacheDir;
        return false;
    }

    const QStringList sets = {
        "asphalt",
        "concrete",
        "plaster_yellow",
        "plaster_cream",
        "plaster_blue",
        "plaster_pink",
        "brick",
        "pavement",
        "ground_earth",
        "ground_dusty",
        "roof_concrete",
        "roof_terracotta"
    };

    const QString versionStampPath = m_cacheDir + "/.partB_v1";
    const bool forceRegen = !QFile::exists(versionStampPath);

    auto setExists = [&](const QString &name) -> bool {
        if (forceRegen) return false;
        return QFile::exists(m_cacheDir + "/" + name + "_base.png") &&
               QFile::exists(m_cacheDir + "/" + name + "_normal.png") &&
               QFile::exists(m_cacheDir + "/" + name + "_roughness.png");
    };

    bool anyMissing = forceRegen || !QFile::exists(m_cacheDir + "/ground_mask.png");
    for (const QString &s : sets) {
        if (!setExists(s)) {
            anyMissing = true;
            break;
        }
    }

    if (!anyMissing) {
        qInfo() << "[TextureGenerator] Loaded cached 1024x1024 procedural textures from" << m_cacheDir;
        return true;
    }

    QElapsedTimer timer;
    timer.start();
    qInfo() << "[TextureGenerator] Generating 1024x1024 tileable PBR textures into" << m_cacheDir << "...";

    QThreadPool pool;
    auto submitIfMissing = [&](const QString &name, std::function<void()> fn) {
        if (!setExists(name)) {
            pool.start(new TextureTask(std::move(fn)));
        }
    };

    submitIfMissing("asphalt", [&]() { genAsphalt(m_cacheDir); });
    submitIfMissing("concrete", [&]() { genConcrete(m_cacheDir); });
    submitIfMissing("plaster_yellow", [&]() {
        genPlasterVariant(m_cacheDir, "plaster_yellow", {0.73f, 0.70f, 0.59f}, 11);
    });
    submitIfMissing("plaster_cream", [&]() {
        genPlasterVariant(m_cacheDir, "plaster_cream", {0.76f, 0.75f, 0.70f}, 23);
    });
    submitIfMissing("plaster_blue", [&]() {
        genPlasterVariant(m_cacheDir, "plaster_blue", {0.65f, 0.69f, 0.72f}, 37);
    });
    submitIfMissing("plaster_pink", [&]() {
        genPlasterVariant(m_cacheDir, "plaster_pink", {0.70f, 0.64f, 0.63f}, 53);
    });
    submitIfMissing("brick", [&]() { genBrick(m_cacheDir); });
    submitIfMissing("pavement", [&]() { genPavement(m_cacheDir); });
    submitIfMissing("ground_earth", [&]() {
        genGroundVariant(m_cacheDir, "ground_earth", {0.50f, 0.49f, 0.45f}, {0.42f, 0.40f, 0.37f}, 10);
    });
    submitIfMissing("ground_dusty", [&]() {
        genGroundVariant(m_cacheDir, "ground_dusty", {0.72f, 0.71f, 0.67f}, {0.63f, 0.62f, 0.58f}, 90);
    });
    submitIfMissing("roof_concrete", [&]() { genRoofConcrete(m_cacheDir); });
    submitIfMissing("roof_terracotta", [&]() { genRoofTerracotta(m_cacheDir); });

    if (forceRegen || !QFile::exists(m_cacheDir + "/ground_mask.png")) {
        pool.start(new TextureTask([&]() { genGroundMask(m_cacheDir); }));
    }

    pool.waitForDone();
    QFile stamp(versionStampPath);
    if (stamp.open(QIODevice::WriteOnly)) {
        stamp.write("v2");
        stamp.close();
    }
    qInfo() << "[TextureGenerator] Procedural texture generation complete in" << timer.elapsed() << "ms";
    return true;
}

