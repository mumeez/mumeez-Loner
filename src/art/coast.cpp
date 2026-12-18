#include "art/coast.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "gfx/dither.h"

namespace eink::art {

namespace {

constexpr int kCanvasW = 336;
constexpr int kCanvasH = 168;

class GrayCanvas {
public:
    GrayCanvas() : px_(kCanvasW * kCanvasH, 255) {}

    void dot(int x, int y, uint8_t luma) {
        if (x < 0 || x >= kCanvasW || y < 0 || y >= kCanvasH) return;
        px_[static_cast<size_t>(y * kCanvasW + x)] = luma;
    }

    void box(double x, double y, double w, double h, uint8_t luma) {
        int x0 = static_cast<int>(std::floor(x));
        int y0 = static_cast<int>(std::floor(y));
        int cw = static_cast<int>(std::ceil(w));
        int ch = static_cast<int>(std::ceil(h));
        for (int yy = y0; yy < y0 + ch; ++yy) {
            for (int xx = x0; xx < x0 + cw; ++xx) {
                dot(xx, yy, luma);
            }
        }
    }

    void line(double x, double y, double u, double v, uint8_t luma) {
        double n = std::max({std::abs(u - x), std::abs(v - y), 1.0});
        for (int i = 0; i <= static_cast<int>(n); ++i) {
            double t = static_cast<double>(i) / n;
            dot(static_cast<int>(x + (u - x) * t), static_cast<int>(y + (v - y) * t), luma);
        }
    }

    void gradient(int y, int h, uint8_t topLuma, uint8_t botLuma) {
        for (int row = 0; row < h; ++row) {
            double t = h > 1 ? static_cast<double>(row) / (h - 1) : 0.0;
            uint8_t l = static_cast<uint8_t>(std::clamp(topLuma + (botLuma - topLuma) * t, 0.0, 255.0));
            box(0, y + row, kCanvasW, 1, l);
        }
    }

    const uint8_t* data() const { return px_.data(); }

private:
    std::vector<uint8_t> px_;
};

}  // namespace

void drawElFaroCoast(Framebuffer& fb, Rect bounds, int wavePhase) {
    Rect b = bounds.clampToScreen();
    if (b.empty()) return;

    GrayCanvas c;
    int64_t seed = 521;
    auto randf = [&]() -> double {
        seed = (seed * 16807) % 2147483647;
        return static_cast<double>(seed) / 2147483647.0;
    };

    double t = static_cast<double>(wavePhase) * 0.6;

    // Light-mode ink/tone palette (0 = solid ink, 255 = pure paper white)
    constexpr uint8_t kInk = 12;
    constexpr uint8_t kDark = 62;
    constexpr uint8_t kMid = 132;
    constexpr uint8_t kShade = 178;
    constexpr uint8_t kLight = 224;
    constexpr uint8_t kWhite = 255;

    auto ridge = [&](const std::vector<std::pair<double, double>>& pts, double bottom, uint8_t luma, double rough) {
        double jitter = 0.0;
        for (size_t i = 1; i < pts.size(); ++i) {
            auto [x, y] = pts[i - 1];
            auto [u, v] = pts[i];
            for (int j = static_cast<int>(x); j < static_cast<int>(u); ++j) {
                jitter = jitter * 0.68 + (randf() - 0.5) * rough;
                int top = static_cast<int>(std::floor(y + (v - y) * (j - x) / (u - x) + jitter));
                c.box(j, top, 1, bottom - top, luma);
            }
        }
    };

    // Bright daylight sky (light paper-friendly gradient)
    c.gradient(0, 86, 232, 252);

    // Sun halo & disc
    for (int x = -16; x <= 16; ++x) {
        for (int y = -16; y <= 16; ++y) {
            if (x * x + y * y <= 241) {
                c.dot(93 + x, 32 + y, kWhite);
            } else if (x * x + y * y <= 290 && ((x + y) & 1) == 0) {
                c.dot(93 + x, 32 + y, kLight);
            }
        }
    }

    // Soft clouds
    seed = 153;
    const double clouds[][3] = {{19, 40, 42}, {70, 51, 34}, {134, 23, 42}, {191, 56, 57}, {312, 33, 44}};
    for (const auto& cl : clouds) {
        double x = cl[0], y = cl[1], w = cl[2];
        c.box(x - w / 2, y, w, 2, kShade);
        for (int i = 0; i < 14; ++i) {
            double dx = (randf() - 0.5) * w * 0.9;
            double h = 1.0 + std::floor((1.0 - std::abs(dx) / w * 2.0) * randf() * 12.0);
            c.box(x + dx, y - h, 4.0 + randf() * 10.0, h + 1.0, kWhite);
        }
        c.box(x - w * 0.26, y + 3, w * 0.83, 1, kShade);
    }

    // Distant mainland hills
    ridge({{0, 71}, {26, 66}, {42, 72}, {54, 67}, {81, 80}, {99, 77}, {121, 82},
           {150, 73}, {161, 76}, {183, 63}, {195, 70}, {212, 66}, {242, 78}, {336, 57}},
          86, kShade, 1.0);

    // Pacific bay water + wave glints
    c.gradient(85, kCanvasH - 85, 206, 152);
    for (int i = 0; i < 420; ++i) {
        double x = randf() * kCanvasW;
        double y = randf() * 80.0;
        bool glint = std::abs(x - 93.0) < randf() * (12.0 + y * 0.34);
        double wave = std::sin(t * 1.65 + y * 0.4 + x * 0.07);
        c.box(x + std::round(wave * (1.0 + y / 32.0)), 86.0 + y,
              1.0 + randf() * (3.0 + y / 9.0), 1.0, glint ? kWhite : kMid);
    }

    // Three islands across the bay
    const double islands[][3] = {{6, 32, 8}, {44, 49, 14}, {103, 25, 7}};
    for (const auto& isl : islands) {
        double x = isl[0], w = isl[1], h = isl[2];
        ridge({{x, 87}, {x + w * 0.26, 84}, {x + w * 0.42, 87 - h},
               {x + w * 0.6, 89 - h}, {x + w * 0.77, 83}, {x + w, 88}},
              89, kDark, 1.0);
        c.box(x + 1, 89, w - 1, 1, kWhite);
    }

    // Mazatlán hotel strip along the shore
    seed = 426;
    for (int x = 135; x < 244; x += 4) {
        int h = static_cast<int>(std::floor(randf() * randf() * 17.0)) + 3;
        c.box(x, 86 - h, 4, h, kWhite);
        c.box(x + 3, 86 - h, 1, h, kMid);
        for (int y = 87 - h; y < 85; y += 3) {
            if (randf() > 0.35) c.box(x, y, 2, 1, kDark);
        }
    }
    ridge({{130, 88}, {159, 84}, {181, 89}, {195, 83}, {211, 83}, {225, 90}}, 91, kDark, 1.0);

    // Sailboat in the channel (subtle shift with wavePhase)
    double bx = std::round(3.0 * std::sin(t * 0.52));
    double by = std::round(std::sin(t * 1.65));
    c.box(115 + bx, 115 + by, 21, 2, kInk);
    c.box(118 + bx, 117 + by, 15, 2, kInk);
    c.box(125 + bx, 99 + by, 1, 16, kInk);
    for (int n = 0; n < 12; ++n) c.box(124 - n * 0.7 + bx, 102 + n + by, 1 + n * 0.7, 1, kWhite);
    for (int n = 0; n < 9; ++n) c.box(127 + bx, 105 + n + by, 1 + n * 0.55, 1, kMid);
    c.box(114 + bx, 120 + by, 27, 1, kWhite);

    // Seabirds
    const int birds[][2] = {{148, 47}, {157, 42}, {167, 46}, {176, 43}};
    for (const auto& bird : birds) {
        c.box(bird[0] - 2, bird[1], 2, 1, kInk);
        c.box(bird[0], bird[1] + 1, 1, 1, kInk);
        c.box(bird[0] + 1, bird[1], 2, 1, kInk);
    }

    // Rocky flank of Cerro del Crestón
    seed = 932;
    std::vector<std::pair<double, double>> rim = {
        {134, 157}, {156, 145}, {169, 124}, {183, 118}, {191, 95}, {206, 92},
        {219, 72}, {239, 69}, {248, 66}, {290, 66}, {304, 74}, {336, 82}};
    ridge(rim, kCanvasH, kMid, 2.0);
    for (size_t i = 1; i < rim.size(); ++i) {
        auto [x, y] = rim[i - 1];
        auto [u, v] = rim[i];
        for (int j = static_cast<int>(x); j < static_cast<int>(u); j += 2) {
            double top = y + (v - y) * (j - x) / (u - x);
            double len = randf() * 30.0 + 7.0;
            uint8_t rock = randf() > 0.5 ? kShade : kDark;
            for (int k = 0; k < static_cast<int>(len); ++k) {
                c.box(j + k * 0.26, top + k, randf() * 4.0, 1, rock);
            }
            c.box(j, top - 2 - randf() * 3.0, randf() * 6.0 + 1.0, randf() * 6.0 + 4.0, kDark);
        }
    }

    // Glass lookout
    c.line(208, 74, 219, 87, kInk);
    c.line(222, 74, 229, 81, kInk);
    c.box(204, 72, 37, 2, kInk);
    c.box(204, 68, 35, 4, kLight);
    for (int x = 204; x < 241; x += 5) c.box(x, 67, 1, 6, kInk);
    c.box(204, 67, 36, 1, kInk);

    // El Faro keeper's house & lighthouse tower
    c.box(236, 48, 55, 21, kWhite);
    c.box(276, 48, 15, 21, kShade);
    c.box(234, 47, 60, 3, kInk);
    c.box(236, 65, 55, 4, kDark);
    for (int wx : {240, 248, 267, 279, 286}) {
        c.box(wx, 54, 4, 7, kInk);
        c.box(wx + 1, 55, 2, 5, kLight);
    }
    c.box(253, 35, 14, 34, kWhite);
    c.box(263, 35, 4, 34, kShade);
    c.box(257, 57, 5, 12, kInk);
    c.box(258, 42, 3, 6, kInk);
    c.box(250, 34, 20, 3, kInk);
    for (int x = 251; x <= 269; x += 3) c.box(x, 30, 1, 4, kInk);
    c.box(250, 30, 20, 1, kInk);
    c.box(254, 23, 12, 11, kDark);
    c.box(254, 24, 12, 6, kInk);
    for (int x = 255; x <= 263; x += 4) c.box(x, 25, 3, 4, kWhite);
    c.box(252, 22, 16, 2, kInk);
    for (int j = 0; j < 5; ++j) c.box(254 + j, 21 - j, 12 - j * 2, 1, kDark);
    c.box(259, 13, 1, 5, kInk);

    // Antennas
    for (auto [x, h] : std::vector<std::pair<int, int>>{{285, 24}, {297, 38}, {302, 31}}) {
        c.line(x, h, x, 62, kInk);
        c.box(x - 2, h + 5, 5, 1, kInk);
    }

    // Foreground slope & zigzag path
    ridge({{166, 168}, {202, 135}, {226, 122}, {252, 102}, {290, 88}, {306, 69}, {336, 58}}, kCanvasH, kDark, 4.0);
    const int pathSegs[][4] = {{259, 69, 284, 84}, {284, 84, 245, 105}, {245, 105, 316, 140}};
    for (const auto& seg : pathSegs) {
        for (double p = 0.0; p <= 1.0; p += 0.016) {
            double i = seg[0] + p * (seg[2] - seg[0]);
            double j = seg[1] + p * (seg[3] - seg[1]);
            c.box(i, j, 6, 2, kWhite);
            if (static_cast<int>(p * 72) % 6 == 0) c.box(i + 5, j - 4, 1, 6, kInk);
        }
    }

    // Cacti silhouettes
    auto cactus = [&](int x, int y, int sz) {
        c.box(x, y - sz, 4, sz, kInk);
        c.box(x, y - sz, 1, sz, kShade);
        for (int sign : {-1, 1}) {
            double top = y - sz * (sign == 1 ? 0.54 : 0.76);
            c.box(x + sign * 6, top, 3, 9, kInk);
            c.box(x + (sign == 1 ? 1 : -6), top + 7, 8, 3, kInk);
        }
    };
    cactus(310, 106, 30);
    cactus(231, 139, 23);
    cactus(328, 97, 16);

    // Lower ridge + palm tree silhouette framing the left edge
    ridge({{0, 132}, {21, 131}, {49, 144}, {86, 156}, {190, 162}, {252, 135}, {316, 112}, {336, 105}},
          kCanvasH, kInk, 3.0);
    for (int i = 0; i < 48; ++i) {
        c.box(18 - i * 0.18, 97 + i, 3 + i * 0.065, 1, kInk);
    }
    const int fronds[][2] = {{-29, 11}, {-26, -10}, {-10, -23}, {18, -17}, {34, 3}, {25, 20}, {9, 24}, {-17, 23}};
    for (const auto& f : fronds) {
        for (int i = 0; i < 32; ++i) {
            double p = i / 32.0;
            double x = 19.0 + p * f[0];
            double y = 98.0 + p * f[1] - 10.0 * std::sin(p * 3.14159);
            c.box(x, y, 2, 2 + std::sin(p * 3.14159) * (i % 4 ? 6 : 2), kInk);
        }
    }

    ditherGrayTo1Bit(c.data(), kCanvasW, kCanvasH, fb, b.x, b.y, b.w, b.h, DitherMode::Atkinson);
}

static void drawWordmark(Framebuffer& fb, int x, int y, int scale, const char* const rows[]) {
    int s = std::max(1, scale);
    for (int r = 0; r < 5; ++r) {
        for (int col = 0; rows[r][col]; ++col) {
            if (rows[r][col] == '#') fb.fillRect(x + col * s, y + r * s, s, s, true);
        }
    }
}

void drawLonerWordmark(Framebuffer& fb, int x, int y, int scale) {
    static const char* rows[] = {
        "#      ###   #   #  ####  ### ",
        "#     #   #  ##  #  #     #  #",
        "#     #   #  # # #  ###   ### ",
        "#     #   #  #  ##  #     # # ",
        "####   ###   #   #  ####  #  #"
    };
    drawWordmark(fb, x, y, scale, rows);
}

void drawMumeezWordmark(Framebuffer& fb, int x, int y, int scale) {
    // 5-row crisp pixel wordmark: "mumeez"
    static const char* kRows[5] = {
        "## ##  #  #  ## ##  ####  ####  ####",
        "# # #  #  #  # # #  #     #       # ",
        "# # #  #  #  # # #  ###   ###    #  ",
        "#   #  #  #  #   #  #     #     #   ",
        "#   #   ##   #   #  ####  ####  ####"
    };
    drawWordmark(fb, x, y, scale, kRows);
}

}  // namespace eink::art
