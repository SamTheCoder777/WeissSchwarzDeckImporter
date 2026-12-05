#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace TcgGeometry {
inline int roundEven(double x)
{
    const double f = std::floor(x), r = x - f;
    return static_cast<int>(r < .5   ? f
                            : r > .5 ? f + 1
                                     : (static_cast<int64_t>(f) % 2 == 0 ? f : f + 1));
}
inline std::pair<int, int> hw(int w, int h, int longest = 336, int minimum = 32)
{
    if (w <= 0 || h <= 0 || minimum < 16 || minimum % 16 || longest < minimum || longest % 16)
        throw std::invalid_argument("Invalid image dimensions / patch alignment");
    const double raw = std::max(1., std::min(w, h) * (longest / double(std::max(w, h))) / 16.);
    const int shortSide = std::clamp(roundEven(raw), minimum / 16, longest / 16) * 16;
    return h >= w ? std::make_pair(longest, shortSide) : std::make_pair(shortSide, longest);
}
struct Layout
{
    std::vector<int> grids;
    double cellWin = 1.3;
    std::vector<double> fractions, centers;
    double overlap = .2;
    bool partial = false, axisSpecific = false;
    std::vector<double> fractionsX, fractionsY;
    std::vector<std::string> sides{"top", "bottom", "left", "right"};
};
using Box = std::array<int, 4>;
inline std::vector<Box> windows(int gy, int gx, const Layout &c)
{
    if (gy < 1 || gx < 1 || !(c.overlap >= 0 && c.overlap < 1) || !(c.cellWin > 0))
        throw std::invalid_argument("Invalid region layout");
    for (const auto &side : c.sides)
        if (side != "top" && side != "bottom" && side != "left" && side != "right")
            throw std::invalid_argument("Unknown strip side");
    auto validate = [](const std::vector<double> &fs) {
        for (double f : fs)
            if (!(f > 0 && f <= .5))
                throw std::invalid_argument("Invalid strip fraction");
    };
    validate(c.fractions);
    validate(c.fractionsX);
    validate(c.fractionsY);
    for (double center : c.centers)
        if (!(center >= 0 && center <= 1))
            throw std::invalid_argument("Invalid interior center");
    std::vector<Box> out;
    std::set<Box> seen;
    auto add = [&](int y1, int y2, int x1, int x2) {
        Box b{y1, y2, x1, x2};
        if (y2 > y1 && x2 > x1 && seen.insert(b).second)
            out.push_back(b);
    };
    add(0, gy, 0, gx);
    for (int g : c.grids) {
        if (g < 1)
            throw std::invalid_argument("Invalid grid");
        double hw = (c.cellWin / g) / 2.;
        for (int iy = 0; iy < g; ++iy)
            for (int ix = 0; ix < g; ++ix) {
                const double cy = (iy + .5) / g, cx = (ix + .5) / g;
                add(std::max(0, int(std::floor((cy - hw) * gy))),
                    std::min(gy, int(std::ceil((cy + hw) * gy))),
                    std::max(0, int(std::floor((cx - hw) * gx))),
                    std::min(gx, int(std::ceil((cx + hw) * gx))));
            }
    }
    const double L = 1. / (2. - c.overlap);
    std::vector<std::pair<double, double>> segments{{0, 1}};
    if (c.partial) {
        segments.emplace_back(0, L);
        segments.emplace_back(1 - L, 1);
    }
    const std::set<std::string> all{"top", "bottom", "left", "right"};
    const bool separate = c.axisSpecific
                          || std::set<std::string>(c.sides.begin(), c.sides.end()) != all;
    auto has = [&](const char *s) {
        return std::find(c.sides.begin(), c.sides.end(), s) != c.sides.end();
    };
    if (separate) {
        for (double f : c.fractionsY) {
            int sh = std::max(1, roundEven(gy * f));
            for (auto seg : segments) {
                int x1 = roundEven(seg.first * gx), x2 = roundEven(seg.second * gx);
                if (has("top"))
                    add(0, sh, x1, x2);
                if (has("bottom"))
                    add(gy - sh, gy, x1, x2);
            }
            for (double center : c.centers) {
                int y = std::clamp(roundEven(center * gy - sh / 2.), 0, gy - sh);
                add(y, y + sh, 0, gx);
            }
        }
        for (double f : c.fractionsX) {
            int sw = std::max(1, roundEven(gx * f));
            for (auto seg : segments) {
                int y1 = roundEven(seg.first * gy), y2 = roundEven(seg.second * gy);
                if (has("left"))
                    add(y1, y2, 0, sw);
                if (has("right"))
                    add(y1, y2, gx - sw, gx);
            }
            for (double center : c.centers) {
                int x = std::clamp(roundEven(center * gx - sw / 2.), 0, gx - sw);
                add(0, gy, x, x + sw);
            }
        }
    } else
        for (double f : c.fractions) {
            int sh = std::max(1, roundEven(gy * f)), sw = std::max(1, roundEven(gx * f));
            for (auto seg : segments) {
                int x1 = roundEven(seg.first * gx), x2 = roundEven(seg.second * gx);
                int y1 = roundEven(seg.first * gy), y2 = roundEven(seg.second * gy);
                add(0, sh, x1, x2);
                add(gy - sh, gy, x1, x2);
                add(y1, y2, 0, sw);
                add(y1, y2, gx - sw, gx);
            }
            for (double center : c.centers) {
                int y = std::clamp(roundEven(center * gy - sh / 2.), 0, gy - sh);
                int x = std::clamp(roundEven(center * gx - sw / 2.), 0, gx - sw);
                add(y, y + sh, 0, gx);
                add(0, gy, x, x + sw);
            }
        }
    return out;
}
} // namespace TcgGeometry
