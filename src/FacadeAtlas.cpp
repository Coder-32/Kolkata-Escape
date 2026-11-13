#include "FacadeAtlas.h"

#include <QColor>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QUrl>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#ifndef KOLKATA_CACHE_DIR
#define KOLKATA_CACHE_DIR ""
#endif

namespace {

constexpr int kCellSize = 512;
constexpr int kFacadeCols = 4;
constexpr int kFacadeRows = 4;
constexpr int kShopCols = 4;
constexpr int kShopRows = 2;

inline float clamp01(float x) {
    return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
}

inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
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

inline float valueNoise1D(int x, uint32_t seed) {
    return static_cast<float>(hash2D(x, 0, seed) & 0xFFFFFFu) / static_cast<float>(0x1000000u);
}

struct CellBuffers {
    QImage base;
    std::vector<float> height;
    QImage roughness;

    CellBuffers()
        : base(kCellSize, kCellSize, QImage::Format_RGB888),
          height(static_cast<size_t>(kCellSize) * kCellSize, 0.55f),
          roughness(kCellSize, kCellSize, QImage::Format_RGB888) {
        base.fill(QColor(192, 188, 178));
        roughness.fill(QColor(220, 220, 220));
    }

    void fillFromTexture(const QImage &srcBase, const QImage &srcRough, int offsetX, int offsetY) {
        const int sw = srcBase.width();
        const int sh = srcBase.height();
        if (sw <= 0 || sh <= 0) return;

        for (int y = 0; y < kCellSize; ++y) {
            const int sy = (y * 2 + offsetY) % sh;
            const uchar *sB = srcBase.constScanLine(sy);
            const uchar *sR = srcRough.isNull() ? nullptr : srcRough.constScanLine(sy);
            uchar *dB = base.scanLine(y);
            uchar *dR = roughness.scanLine(y);
            for (int x = 0; x < kCellSize; ++x) {
                const int sx = (x * 2 + offsetX) % sw;
                dB[x * 3 + 0] = sB[sx * 3 + 0];
                dB[x * 3 + 1] = sB[sx * 3 + 1];
                dB[x * 3 + 2] = sB[sx * 3 + 2];

                const uchar rVal = sR ? sR[sx * 3 + 0] : 220;
                dR[x * 3 + 0] = rVal;
                dR[x * 3 + 1] = rVal;
                dR[x * 3 + 2] = rVal;
                height[static_cast<size_t>(y) * kCellSize + x] = 0.55f;
            }
        }
    }

    void setHeightRect(int x0, int y0, int w, int h, float val) {
        const int x1 = std::min(kCellSize, x0 + w);
        const int y1 = std::min(kCellSize, y0 + h);
        for (int y = std::max(0, y0); y < y1; ++y) {
            for (int x = std::max(0, x0); x < x1; ++x) {
                height[static_cast<size_t>(y) * kCellSize + x] = val;
            }
        }
    }

    void addHeightRect(int x0, int y0, int w, int h, float delta) {
        const int x1 = std::min(kCellSize, x0 + w);
        const int y1 = std::min(kCellSize, y0 + h);
        for (int y = std::max(0, y0); y < y1; ++y) {
            for (int x = std::max(0, x0); x < x1; ++x) {
                float &hv = height[static_cast<size_t>(y) * kCellSize + x];
                hv = clamp01(hv + delta);
            }
        }
    }

    void setRoughRect(int x0, int y0, int w, int h, uchar rVal) {
        const int x1 = std::min(kCellSize, x0 + w);
        const int y1 = std::min(kCellSize, y0 + h);
        for (int y = std::max(0, y0); y < y1; ++y) {
            uchar *row = roughness.scanLine(y);
            for (int x = std::max(0, x0); x < x1; ++x) {
                row[x * 3 + 0] = rVal;
                row[x * 3 + 1] = rVal;
                row[x * 3 + 2] = rVal;
            }
        }
    }

    void applyMonsoonStreaks(int startY, int maxDrop, uint32_t seed, float strength) {
        for (int x = 0; x < kCellSize; ++x) {
            const float n1 = hashFloat(x / 6, 1, seed);
            const float n2 = hashFloat(x / 2, 2, seed + 77);
            const float streakChance = n1 * 0.65f + n2 * 0.35f;
            if (streakChance < 0.56f) continue;

            const int drop = static_cast<int>(maxDrop * (0.35f + 0.65f * ((streakChance - 0.56f) / 0.44f)));
            for (int dy = 0; dy < drop; ++dy) {
                const int y = startY + dy;
                if (y < 0 || y >= kCellSize) continue;
                const float fade = (1.0f - static_cast<float>(dy) / static_cast<float>(std::max(1, drop)));
                const float k = clamp01(strength * fade * fade * (0.7f + 0.3f * n2));
                uchar *row = base.scanLine(y);
                row[x * 3 + 0] = static_cast<uchar>(row[x * 3 + 0] * (1.0f - 0.42f * k));
                row[x * 3 + 1] = static_cast<uchar>(row[x * 3 + 1] * (1.0f - 0.43f * k));
                row[x * 3 + 2] = static_cast<uchar>(row[x * 3 + 2] * (1.0f - 0.45f * k));
            }
        }
    }

    QImage computeNormalSobel(float strength) const {
        QImage normal(kCellSize, kCellSize, QImage::Format_RGB888);
        auto sampleH = [&](int x, int y) -> float {
            const int wx = (x + kCellSize) & (kCellSize - 1);
            const int wy = (y + kCellSize) & (kCellSize - 1);
            return height[static_cast<size_t>(wy) * kCellSize + wx];
        };

        for (int y = 0; y < kCellSize; ++y) {
            uchar *row = normal.scanLine(y);
            for (int x = 0; x < kCellSize; ++x) {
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

struct WallMaterials {
    QImage creamBase, creamRough;
    QImage yellowBase, yellowRough;
    QImage blueBase, blueRough;
    QImage pinkBase, pinkRough;
    QImage concreteBase, concreteRough;
    QImage brickBase, brickRough;
};

WallMaterials loadWallBaseTextures(const QString &dir) {
    WallMaterials wm;
    auto loadPair = [&](const QString &name, QImage &b, QImage &r) {
        b = QImage(dir + "/" + name + "_base.png").convertToFormat(QImage::Format_RGB888);
        r = QImage(dir + "/" + name + "_roughness.png").convertToFormat(QImage::Format_RGB888);
    };
    loadPair("plaster_cream", wm.creamBase, wm.creamRough);
    loadPair("plaster_yellow", wm.yellowBase, wm.yellowRough);
    loadPair("plaster_blue", wm.blueBase, wm.blueRough);
    loadPair("plaster_pink", wm.pinkBase, wm.pinkRough);
    loadPair("concrete", wm.concreteBase, wm.concreteRough);
    loadPair("brick", wm.brickBase, wm.brickRough);
    return wm;
}

void drawShutteredWindow(CellBuffers &cb, QPainter &p, int wx, int wy, int ww, int wh,
                         const QColor &shutterCol, const QColor &frameCol, bool hasBars, bool arched = false,
                         int shutterMode = 0, const QColor &curtainCol = QColor()) {
    // Concrete chhajja / lintel hood above window
    p.fillRect(wx - 8, wy - 14, ww + 16, 12, frameCol);
    p.fillRect(wx - 8, wy - 2, ww + 16, 5, QColor(78, 76, 72)); // underside shadow
    cb.setHeightRect(wx - 8, wy - 14, ww + 16, 12, 0.85f);

    // Sill ledge below window
    p.fillRect(wx - 5, wy + wh, ww + 10, 9, frameCol);
    cb.setHeightRect(wx - 5, wy + wh, ww + 10, 9, 0.78f);

    // Dark recessed interior / glass
    if (arched) {
        QPainterPath path;
        const int r = ww / 2;
        path.moveTo(wx, wy + wh);
        path.lineTo(wx, wy + r);
        path.arcTo(wx, wy, ww, ww, 180.0, -180.0);
        path.lineTo(wx + ww, wy + wh);
        path.closeSubpath();

        p.fillPath(path, QColor(42, 46, 50));
        p.setPen(QPen(frameCol, 5));
        p.drawPath(path);
        p.setPen(QPen(QColor(210, 206, 196), 2));
        p.drawLine(wx + ww / 2, wy + 4, wx + ww / 2, wy + wh);
        p.drawLine(wx + 4, wy + r + 14, wx + ww - 4, wy + r + 14);
        cb.setHeightRect(wx + 4, wy + 8, ww - 8, wh - 12, 0.25f);
        cb.setRoughRect(wx + 4, wy + 8, ww - 8, wh - 12, 55);
        return;
    }

    p.fillRect(wx, wy, ww, wh, QColor(36, 40, 44));
    cb.setHeightRect(wx, wy, ww, wh, 0.20f);
    cb.setRoughRect(wx, wy, ww, wh, 62);

    // Optional interior curtain drape visible behind glass
    if (curtainCol.isValid() && shutterMode != 2) {
        const int cw = (ww - 8) / 2;
        p.fillRect(wx + 4, wy + 4, cw, wh - 10, curtainCol);
        p.setPen(QPen(curtainCol.darker(120), 2));
        for (int fx = wx + 8; fx < wx + 4 + cw - 2; fx += 8) {
            p.drawLine(fx, wy + 6, fx + 2, wy + wh - 8);
        }
    }

    // Outer masonry reveal frame
    p.setPen(QPen(frameCol, 4));
    p.setBrush(Qt::NoBrush);
    p.drawRect(wx, wy, ww, wh);

    // Left and right louvered shutters (0=open outer, 1=left closed half, 2=both closed, 3=right ajar)
    const int sw = std::max(14, ww / 4);
    const int halfW = std::max(16, (ww - 8) / 2);
    auto drawLouverLeaf = [&](int sx, int lw) {
        p.fillRect(sx, wy + 3, lw, wh - 6, shutterCol);
        p.setPen(QPen(shutterCol.darker(135), 1));
        for (int ly = wy + 10; ly < wy + wh - 8; ly += 6) {
            p.drawLine(sx + 3, ly, sx + lw - 3, ly);
        }
        p.setPen(QPen(shutterCol.lighter(115), 1));
        p.drawRect(sx, wy + 3, lw, wh - 6);
        cb.setHeightRect(sx, wy + 3, lw, wh - 6, 0.62f);
        cb.setRoughRect(sx, wy + 3, lw, wh - 6, 145);
    };

    if (shutterMode == 2) {
        drawLouverLeaf(wx + 3, halfW);
        drawLouverLeaf(wx + ww - halfW - 3, halfW);
    } else if (shutterMode == 1) {
        drawLouverLeaf(wx + 3, halfW);
        drawLouverLeaf(wx + ww - sw - 3, sw);
    } else if (shutterMode == 3) {
        drawLouverLeaf(wx + 3, sw);
        drawLouverLeaf(wx + ww - sw - 8, sw + 4);
    } else {
        drawLouverLeaf(wx + 3, sw);
        drawLouverLeaf(wx + ww - sw - 3, sw);
    }

    // Window pane divider & optional Kolkata iron security grille
    p.fillRect(wx + ww / 2 - 2, wy + 3, 4, wh - 6, QColor(68, 66, 62));
    p.fillRect(wx + 3, wy + wh / 2 - 2, ww - 6, 4, QColor(68, 66, 62));

    if (hasBars && shutterMode != 2) {
        p.setPen(QPen(QColor(52, 54, 58), 2));
        const int xStart = (shutterMode == 1) ? (wx + halfW + 8) : (wx + sw + 10);
        for (int bx = xStart; bx < wx + ww - sw - 6; bx += 11) {
            p.drawLine(bx, wy + 4, bx, wy + wh - 4);
        }
    }
}

void drawModernWindowAndAC(CellBuffers &cb, QPainter &p, int wx, int wy, int ww, int wh, bool drawAC, int acOffset) {
    // Concrete frame & dark tinted sliding glass
    p.fillRect(wx - 4, wy - 6, ww + 8, 6, QColor(175, 173, 168));
    cb.setHeightRect(wx - 4, wy - 6, ww + 8, 6, 0.72f);

    p.fillRect(wx, wy, ww, wh, QColor(48, 58, 66));
    // Subtle sky gradient reflection on window glass
    QLinearGradient refl(wx, wy, wx, wy + wh);
    refl.setColorAt(0.0, QColor(88, 102, 114, 150));
    refl.setColorAt(0.6, QColor(52, 62, 70, 180));
    refl.setColorAt(1.0, QColor(36, 42, 48, 210));
    p.fillRect(wx + 3, wy + 3, ww - 6, wh - 6, refl);

    // Aluminum mullions
    p.fillRect(wx, wy, ww, 4, QColor(82, 86, 90));
    p.fillRect(wx, wy + wh - 4, ww, 4, QColor(82, 86, 90));
    p.fillRect(wx + ww / 2 - 2, wy, 4, wh, QColor(82, 86, 90));
    p.fillRect(wx + ww / 4 - 1, wy, 2, wh, QColor(96, 100, 104));
    p.fillRect(wx + (3 * ww) / 4 - 1, wy, 2, wh, QColor(96, 100, 104));

    cb.setHeightRect(wx + 3, wy + 3, ww - 6, wh - 6, 0.30f);
    cb.setRoughRect(wx + 3, wy + 3, ww - 6, wh - 6, 48);

    if (drawAC) {
        const int ax = wx + acOffset;
        const int ay = wy + wh + 14;
        const int aw = 68;
        const int ah = 46;
        // Shadow under AC unit
        p.fillRect(ax + 4, ay + 6, aw, ah, QColor(70, 68, 64, 110));
        // Outdoor AC box
        p.fillRect(ax, ay, aw, ah, QColor(198, 196, 188));
        p.setPen(QPen(QColor(140, 138, 132), 2));
        p.drawRect(ax, ay, aw, ah);
        // Dark round condenser fan grille
        p.setBrush(QColor(58, 60, 62));
        p.drawEllipse(ax + 6, ay + 6, 32, 32);
        // Side vent louvers
        p.setPen(QPen(QColor(130, 128, 122), 1));
        for (int ly = ay + 10; ly < ay + ah - 8; ly += 5) {
            p.drawLine(ax + 44, ly, ax + aw - 6, ly);
        }
        cb.setHeightRect(ax, ay, aw, ah, 0.88f);
        cb.setRoughRect(ax, ay, aw, ah, 125);
        cb.applyMonsoonStreaks(ay + ah, 45, static_cast<uint32_t>(ax * 17 + 9), 0.45f);
    }
}

void drawBalconyRailing(CellBuffers &cb, QPainter &p, int bx, int by, int bw, int bh,
                        const QColor &wallCol, bool concreteParapet) {
    // Shadowed balcony alcove above parapet
    p.fillRect(bx, by, bw, bh, QColor(58, 58, 56, 175));
    cb.setHeightRect(bx, by, bw, bh, 0.25f);

    if (concreteParapet) {
        const int parH = bh / 2;
        p.fillRect(bx - 4, by + bh - parH, bw + 8, parH, wallCol.lighter(104));
        p.fillRect(bx - 6, by + bh - parH - 6, bw + 12, 8, QColor(168, 165, 158));
        cb.setHeightRect(bx - 4, by + bh - parH - 6, bw + 12, parH + 6, 0.85f);
    } else {
        // Vertical iron bars + top handrail
        p.fillRect(bx - 4, by + bh - 12, bw + 8, 12, QColor(150, 147, 140));
        p.setPen(QPen(QColor(46, 50, 54), 3));
        p.drawLine(bx, by + 26, bx + bw, by + 26);
        p.drawLine(bx, by + bh - 12, bx + bw, by + bh - 12);
        for (int rx = bx + 6; rx <= bx + bw - 6; rx += 14) {
            p.drawLine(rx, by + 26, rx, by + bh - 12);
        }
        cb.setHeightRect(bx, by + 24, bw, 6, 0.78f);
    }
}

void buildFacadeVariant(int idx, const WallMaterials &wm, CellBuffers &cb) {
    // Pick base material texture matching variant character
    const QImage *bSrc = &wm.creamBase;
    const QImage *rSrc = &wm.creamRough;
    switch (idx) {
    case 0: case 6: case 15: bSrc = &wm.creamBase; rSrc = &wm.creamRough; break;
    case 1: case 7: case 14: bSrc = &wm.yellowBase; rSrc = &wm.yellowRough; break;
    case 2: case 10:         bSrc = &wm.blueBase; rSrc = &wm.blueRough; break;
    case 3:                  bSrc = &wm.pinkBase; rSrc = &wm.pinkRough; break;
    case 4: case 8: case 9: case 11: case 12: case 13:
                             bSrc = &wm.concreteBase; rSrc = &wm.concreteRough; break;
    case 5:                  bSrc = &wm.brickBase; rSrc = &wm.brickRough; break;
    }
    cb.fillFromTexture(*bSrc, *rSrc, idx * 97, idx * 53);

    QPainter p(&cb.base);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QColor stoneTrim(178, 175, 167);
    const QColor greenShutter(64, 86, 70);
    const QColor brownShutter(88, 68, 54);
    const QColor blueGreyFrame(86, 98, 108);

    // Top horizontal floor slab cornice / molding (tileable seam along y = 0..18)
    p.fillRect(0, 0, kCellSize, 14, QColor(172, 169, 162, 165));
    p.fillRect(0, 14, kCellSize, 5, QColor(88, 86, 82, 130));
    cb.setHeightRect(0, 0, kCellSize, 14, 0.72f);

    if (idx <= 7) {
        // Old Kolkata residential variants (0..7) with varied window sizes, shutters, curtains, AC & railings
        if (idx == 0 || idx == 2) {
            const QColor shCol = (idx == 0) ? greenShutter : QColor(58, 78, 72);
            drawShutteredWindow(cb, p, 64, 124, 124, 228, shCol, stoneTrim, true, false, idx == 0 ? 0 : 1,
                                QColor(148, 142, 128, 175));
            drawShutteredWindow(cb, p, 322, 134, 114, 210, shCol, stoneTrim, true, false, idx == 0 ? 2 : 0);
            cb.applyMonsoonStreaks(360, 130, static_cast<uint32_t>(idx * 300 + 64), 0.55f);
        } else if (idx == 1 || idx == 4 || idx == 5) {
            p.fillRect(0, 392, kCellSize, 10, stoneTrim);
            cb.setHeightRect(0, 392, kCellSize, 10, 0.70f);
            const QColor shCol = (idx == 1) ? brownShutter : greenShutter;
            const int modes[3] = {idx == 1 ? 1 : 0, 0, idx == 4 ? 2 : 3};
            const QColor curt[3] = {QColor(), QColor(126, 136, 132, 165), QColor(156, 140, 124, 165)};
            const int xs[3] = {34, 206, 378};
            for (int w = 0; w < 3; ++w) {
                drawShutteredWindow(cb, p, xs[w], 142 + (w == 1 ? 8 : 0), 100, 184 - (w == 1 ? 12 : 0),
                                    shCol, stoneTrim, idx != 5, false, modes[w], curt[w]);
                cb.applyMonsoonStreaks(338, 120, static_cast<uint32_t>(idx * 500 + xs[w]), 0.50f);
            }
        } else if (idx == 3 || idx == 6) {
            const QColor shCol = (idx == 3) ? brownShutter : greenShutter;
            const QColor wallC = (idx == 3) ? QColor(176, 162, 159) : QColor(192, 188, 176);
            drawShutteredWindow(cb, p, 80, 108, 126, 290, shCol, stoneTrim, false, false, 1,
                                QColor(154, 144, 130, 170));
            drawShutteredWindow(cb, p, 306, 108, 126, 290, shCol, stoneTrim, false, false, 0);
            drawBalconyRailing(cb, p, 40, 286, 432, 214, wallC, idx == 6);
            cb.applyMonsoonStreaks(485, 25, static_cast<uint32_t>(idx * 900), 0.45f);
        } else {
            const QColor lintelCol(156, 128, 114);
            drawShutteredWindow(cb, p, 70, 138, 122, 206, brownShutter, lintelCol, true, false, 0,
                                QColor(142, 132, 116, 160));
            drawShutteredWindow(cb, p, 318, 138, 122, 206, brownShutter, lintelCol, true, false, 1);
            cb.applyMonsoonStreaks(352, 140, 774u, 0.65f);
        }
        cb.applyMonsoonStreaks(19, 95, static_cast<uint32_t>(100 + idx * 31), 0.42f);
    } else if (idx <= 11) {
        // Modern apartment variants (8..11)
        const bool isBalconyType = (idx == 9 || idx == 11);
        p.fillRect(0, 488, kCellSize, 24, QColor(168, 166, 160));
        cb.setHeightRect(0, 488, kCellSize, 24, 0.72f);

        if (isBalconyType) {
            drawModernWindowAndAC(cb, p, 48, 110, 190, 210, idx == 9, 108);
            drawModernWindowAndAC(cb, p, 274, 118, 186, 196, idx == 11, 16);
            drawBalconyRailing(cb, p, 30, 316, 452, 174, QColor(186, 184, 178), idx == 9);
        } else {
            drawModernWindowAndAC(cb, p, 36, 122, 204, 182, true, 12);
            drawModernWindowAndAC(cb, p, 272, 128, 196, 172, idx == 8, 116);
        }
        cb.applyMonsoonStreaks(19, 65, static_cast<uint32_t>(400 + idx * 17), 0.28f);
    } else if (idx <= 13) {
        // Commercial variants (12..13): wide glass + signboard/spandrel band
        p.fillRect(0, 22, kCellSize, 94, (idx == 12) ? QColor(156, 162, 168) : QColor(186, 182, 172));
        p.setPen(QPen(blueGreyFrame, 3));
        p.drawLine(0, 116, kCellSize, 116);
        cb.setHeightRect(0, 22, kCellSize, 94, 0.68f);

        drawModernWindowAndAC(cb, p, 24, 146, 218, 250, false, 0);
        drawModernWindowAndAC(cb, p, 270, 146, 218, 250, false, 0);
        // Pilasters
        p.fillRect(0, 116, 16, 396, QColor(168, 166, 160));
        p.fillRect(246, 116, 20, 396, QColor(168, 166, 160));
        p.fillRect(496, 116, 16, 396, QColor(168, 166, 160));
        cb.applyMonsoonStreaks(116, 70, static_cast<uint32_t>(800 + idx), 0.25f);
    } else {
        // Institutional (14..15): cream/ochre, arched or tall regular windows + distinct lower plinth band
        const bool arched = (idx == 14);
        // Plinth / string course at floor base
        p.fillRect(0, 444, kCellSize, 68, QColor(154, 150, 140));
        p.fillRect(0, 440, kCellSize, 6, QColor(190, 186, 176));
        cb.setHeightRect(0, 440, kCellSize, 72, 0.74f);

        // Regular pilasters
        p.fillRect(0, 18, 22, 426, QColor(196, 192, 182, 180));
        p.fillRect(245, 18, 22, 426, QColor(196, 192, 182, 180));
        p.fillRect(490, 18, 22, 426, QColor(196, 192, 182, 180));

        drawShutteredWindow(cb, p, 68, 114, 134, 270, greenShutter, stoneTrim, false, arched);
        drawShutteredWindow(cb, p, 310, 114, 134, 270, greenShutter, stoneTrim, false, arched);
        cb.applyMonsoonStreaks(19, 80, static_cast<uint32_t>(1100 + idx), 0.30f);
    }
}

struct ShopSpec {
    QString bengali;
    QString english;
    QColor boardColor;
    QColor shutterColor;
    bool partialOpen;
};

QString findBengaliFontFamily() {
    const QStringList bengaliFamilies = QFontDatabase::families(QFontDatabase::Bengali);
    if (bengaliFamilies.isEmpty()) {
        return {};
    }
    const QStringList preferred = {"Nirmala UI", "Noto Sans Bengali", "Shonar Bangla", "Vrinda"};
    for (const QString &pref : preferred) {
        for (const QString &f : bengaliFamilies) {
            if (f.compare(pref, Qt::CaseInsensitive) == 0) {
                return f;
            }
        }
    }
    return bengaliFamilies.first();
}

void buildShopfrontBay(int idx, const WallMaterials &wm, const QString &bengaliFont, CellBuffers &cb) {
    static const std::array<ShopSpec, 8> kShops = {{
        {QString::fromUtf8("নিউ স্টোরস"),        "NEW STORES",       QColor(46, 82, 68),   QColor(102, 128, 132), false},
        {QString::fromUtf8("কলকাতা বেকারি"),     "KOLKATA BAKERY",   QColor(126, 62, 54),  QColor(156, 152, 142), false},
        {QString::fromUtf8("শ্যামল ফার্মেসি"),    "SHYAMAL PHARMACY", QColor(42, 74, 108),  QColor(112, 136, 118), true},
        {QString::fromUtf8("দত্ত পুস্তকালয়"),    "DUTTA BOOKS",      QColor(152, 120, 62), QColor(98, 112, 128),  false},
        {QString::fromUtf8("মা টেলিকম"),         "MA TELECOM",       QColor(56, 72, 92),   QColor(136, 114, 92),  false},
        {QString::fromUtf8("বাংলার মিষ্টি"),      "BANGLA SWEETS",    QColor(138, 72, 56),  QColor(148, 142, 128), false},
        {QString::fromUtf8("জয় গুরু হার্ডওয়্যার"), "HARDWARE STORES",  QColor(68, 78, 66),   QColor(120, 108, 96),  true},
        {QString::fromUtf8("বন্ধু টি স্টল"),       "FRIENDS TEA",      QColor(118, 92, 54),  QColor(92, 110, 102),  false},
    }};

    const ShopSpec &spec = kShops[idx % 8];
    cb.fillFromTexture(wm.concreteBase, wm.concreteRough, idx * 71, idx * 43);

    QPainter p(&cb.base);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    // Side concrete pillars framing the 4 m bay
    const QColor pillarCol(176, 172, 164);
    p.fillRect(0, 0, 26, kCellSize, pillarCol);
    p.fillRect(kCellSize - 26, 0, 26, kCellSize, pillarCol);
    p.fillRect(0, 0, kCellSize, 96, QColor(182, 178, 170));
    cb.setHeightRect(0, 0, kCellSize, 96, 0.68f);

    // Signboard band (y = 98 .. 198)
    const int sbX = 24, sbY = 98, sbW = kCellSize - 48, sbH = 100;
    p.fillRect(sbX, sbY, sbW, sbH, spec.boardColor);
    p.setPen(QPen(QColor(225, 220, 205), 3));
    p.drawRect(sbX + 4, sbY + 4, sbW - 8, sbH - 8);
    cb.setHeightRect(sbX, sbY, sbW, sbH, 0.80f);
    cb.setRoughRect(sbX, sbY, sbW, sbH, 115);

    p.setPen(QColor(238, 234, 224));
    if (!bengaliFont.isEmpty()) {
        QFont bnFont(bengaliFont, 24, QFont::Bold);
        p.setFont(bnFont);
        p.drawText(QRect(sbX + 10, sbY + 10, sbW - 20, 46), Qt::AlignCenter, spec.bengali);

        QFont enFont("Arial", 16, QFont::Bold);
        p.setFont(enFont);
        p.drawText(QRect(sbX + 10, sbY + 56, sbW - 20, 34), Qt::AlignCenter, spec.english);
    } else {
        QFont enFont("Arial", 22, QFont::Bold);
        p.setFont(enFont);
        p.drawText(QRect(sbX + 10, sbY + 14, sbW - 20, sbH - 28), Qt::AlignCenter, spec.english);
    }

    // Rolled-down corrugated steel shutter (y = 204 .. 512)
    const int shX = 32, shY = 204, shW = kCellSize - 64;
    const int shBottom = spec.partialOpen ? 404 : kCellSize;

    // Shutter box housing
    p.fillRect(shX - 4, shY, shW + 8, 22, spec.shutterColor.darker(130));
    cb.setHeightRect(shX - 4, shY, shW + 8, 22, 0.85f);

    for (int y = shY + 22; y < shBottom; ++y) {
        const float wave = 0.5f + 0.5f * std::sin(static_cast<float>(y) * 0.45f);
        const float shade = 0.84f + 0.24f * wave;
        // Street grime near bottom
        const float grime = (y > 430) ? (1.0f - 0.25f * static_cast<float>(y - 430) / 82.0f) : 1.0f;
        const QColor slatCol(
            std::clamp(static_cast<int>(spec.shutterColor.red() * shade * grime), 0, 255),
            std::clamp(static_cast<int>(spec.shutterColor.green() * shade * grime), 0, 255),
            std::clamp(static_cast<int>(spec.shutterColor.blue() * shade * grime), 0, 255));
        p.setPen(slatCol);
        p.drawLine(shX, y, shX + shW, y);
        for (int x = shX; x < shX + shW; ++x) {
            cb.height[static_cast<size_t>(y) * kCellSize + x] = 0.42f + 0.22f * wave;
        }
    }
    cb.setRoughRect(shX, shY + 22, shW, shBottom - (shY + 22), 145);

    // Bottom lock bar on shutter
    p.fillRect(shX, shBottom - 12, shW, 10, spec.shutterColor.darker(150));
    p.fillRect(shX + shW / 2 - 22, shBottom - 14, 44, 12, QColor(65, 65, 68));

    if (spec.partialOpen) {
        // Warm dimly lit open shop mouth underneath raised shutter
        QLinearGradient shopMouth(0, shBottom, 0, kCellSize);
        shopMouth.setColorAt(0.0, QColor(34, 30, 24));
        shopMouth.setColorAt(0.4, QColor(86, 72, 52));
        shopMouth.setColorAt(1.0, QColor(48, 44, 38));
        p.fillRect(shX, shBottom, shW, kCellSize - shBottom, shopMouth);
        cb.setHeightRect(shX, shBottom, shW, kCellSize - shBottom, 0.15f);
        cb.setRoughRect(shX, shBottom, shW, kCellSize - shBottom, 210);
    }

    // Monsoon drip streaks down from lintel
    cb.applyMonsoonStreaks(96, 65, static_cast<uint32_t>(5000 + idx * 41), 0.35f);
}

void copyCellToAtlas(const QImage &src, QImage &dst, int col, int row) {
    const int ox = col * kCellSize;
    const int oy = row * kCellSize;
    for (int y = 0; y < kCellSize; ++y) {
        const uchar *sRow = src.constScanLine(y);
        uchar *dRow = dst.scanLine(oy + y) + ox * 3;
        std::memcpy(dRow, sRow, static_cast<size_t>(kCellSize) * 3);
    }
}

} // namespace

FacadeAtlas::FacadeAtlas(QObject *parent)
    : QObject(parent) {
    m_cacheDir = resolveCacheDir();
    m_baseUrl = QUrl::fromLocalFile(m_cacheDir).toString();
    if (!m_baseUrl.endsWith('/')) {
        m_baseUrl += '/';
    }
}

QString FacadeAtlas::resolveCacheDir() const {
    QString base;
    if (strlen(KOLKATA_CACHE_DIR) > 0) {
        base = QString::fromUtf8(KOLKATA_CACHE_DIR);
    } else {
        base = QCoreApplication::applicationDirPath() + "/cache";
    }
    return QDir::cleanPath(base + "/textures");
}

bool FacadeAtlas::ensureAtlases() {
    QDir dir(m_cacheDir);
    if (!dir.exists() && !dir.mkpath(".")) {
        qWarning() << "Failed to create texture cache directory for FacadeAtlas:" << m_cacheDir;
        return false;
    }

    const QString stampPath = m_cacheDir + "/.partB_v1";
    const bool ready = QFile::exists(stampPath) &&
                       QFile::exists(m_cacheDir + "/facade_atlas_base.png") &&
                       QFile::exists(m_cacheDir + "/facade_atlas_normal.png") &&
                       QFile::exists(m_cacheDir + "/facade_atlas_roughness.png") &&
                       QFile::exists(m_cacheDir + "/shopfront_atlas_base.png") &&
                       QFile::exists(m_cacheDir + "/shopfront_atlas_normal.png") &&
                       QFile::exists(m_cacheDir + "/shopfront_atlas_roughness.png");

    if (ready) {
        qInfo() << "[FacadeAtlas] Loaded cached 16-variant facade atlas & 8-bay shopfront atlas from" << m_cacheDir;
        return true;
    }

    QElapsedTimer timer;
    timer.start();

    const WallMaterials wm = loadWallBaseTextures(m_cacheDir);
    const QString bengaliFont = findBengaliFontFamily();
    if (bengaliFont.isEmpty()) {
        qInfo() << "[FacadeAtlas] No Bengali font found; using English signboard fallback";
    } else {
        qInfo() << "[FacadeAtlas] Using Bengali font for shopfront signs:" << bengaliFont;
    }

    const int fW = kFacadeCols * kCellSize;
    const int fH = kFacadeRows * kCellSize;
    QImage facadeBase(fW, fH, QImage::Format_RGB888);
    QImage facadeNormal(fW, fH, QImage::Format_RGB888);
    QImage facadeRough(fW, fH, QImage::Format_RGB888);

    for (int i = 0; i < 16; ++i) {
        CellBuffers cb;
        buildFacadeVariant(i, wm, cb);
        const int col = i % kFacadeCols;
        const int row = i / kFacadeCols;
        copyCellToAtlas(cb.base, facadeBase, col, row);
        copyCellToAtlas(cb.computeNormalSobel(2.4f), facadeNormal, col, row);
        copyCellToAtlas(cb.roughness, facadeRough, col, row);
    }

    facadeBase.save(m_cacheDir + "/facade_atlas_base.png", "PNG");
    facadeNormal.save(m_cacheDir + "/facade_atlas_normal.png", "PNG");
    facadeRough.save(m_cacheDir + "/facade_atlas_roughness.png", "PNG");

    const int sW = kShopCols * kCellSize;
    const int sH = kShopRows * kCellSize;
    QImage shopBase(sW, sH, QImage::Format_RGB888);
    QImage shopNormal(sW, sH, QImage::Format_RGB888);
    QImage shopRough(sW, sH, QImage::Format_RGB888);

    for (int i = 0; i < 8; ++i) {
        CellBuffers cb;
        buildShopfrontBay(i, wm, bengaliFont, cb);
        const int col = i % kShopCols;
        const int row = i / kShopCols;
        copyCellToAtlas(cb.base, shopBase, col, row);
        copyCellToAtlas(cb.computeNormalSobel(2.2f), shopNormal, col, row);
        copyCellToAtlas(cb.roughness, shopRough, col, row);
    }

    shopBase.save(m_cacheDir + "/shopfront_atlas_base.png", "PNG");
    shopNormal.save(m_cacheDir + "/shopfront_atlas_normal.png", "PNG");
    shopRough.save(m_cacheDir + "/shopfront_atlas_roughness.png", "PNG");

    QFile stamp(stampPath);
    if (stamp.open(QIODevice::WriteOnly)) {
        stamp.write("v1");
        stamp.close();
    }

    qInfo() << "[FacadeAtlas] Generated 16-variant facade atlas (2048x2048) & 8-bay shopfront atlas (2048x1024) in"
            << timer.elapsed() << "ms";
    return true;
}

