#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace TcgResample {
inline double cubic(double x) {
    x = std::abs(x);
    if (x < 1)
        return ((1.5 * x - 2.5) * x) * x + 1;
    if (x < 2)
        return ((-.5 * x + 2.5) * x - 4) * x + 2;
    return 0;
}
struct Coeff {
    int first;
    std::vector<double> weights;
};
inline std::vector<Coeff> coefficients(int in, int out) {
    if (in < 1 || out < 1)
        throw std::invalid_argument("Invalid resize dimensions");
    const double scale = double(in) / out, filterScale = std::max(scale, 1.);
    std::vector<Coeff> result;
    result.reserve(out);
    for (int p = 0; p < out; ++p) {
        const double center = (p + .5) * scale, support = 2 * filterScale;
        int first = std::max(0, int(center - support + .5));
        int last = std::min(in, int(center + support + .5));
        Coeff c{first, {}};
        double sum = 0;
        for (int j = first; j < last; ++j) {
            double v = cubic((j - center + .5) / filterScale);
            c.weights.push_back(v);
            sum += v;
        }
        if (sum != 0)
            for (auto &v : c.weights)
                v /= sum;
        result.push_back(std::move(c));
    }
    return result;
}
inline std::vector<uint8_t> resize8(const uint8_t *src, int h, int w, int oh, int ow) {
    if (h == oh && w == ow)
        return {src, src + size_t(h) * w * 3};
    const auto xs = coefficients(w, ow), ys = coefficients(h, oh);
    std::vector<uint8_t> tmp(size_t(h) * ow * 3), dst(size_t(oh) * ow * 3);
    auto fixed = [](double f) { return int32_t(f < 0 ? f * (1 << 22) - .5 : f * (1 << 22) + .5); };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < ow; ++x)
            for (int c = 0; c < 3; ++c) {
                int64_t sum = 1 << 21;
                const auto &k = xs[x];
                for (size_t j = 0; j < k.weights.size(); ++j)
                    sum +=
                        int64_t(src[(size_t(y) * w + k.first + j) * 3 + c]) * fixed(k.weights[j]);
                tmp[(size_t(y) * ow + x) * 3 + c] = uint8_t(std::clamp<int64_t>(sum >> 22, 0, 255));
            }
    for (int y = 0; y < oh; ++y)
        for (int x = 0; x < ow; ++x)
            for (int c = 0; c < 3; ++c) {
                int64_t sum = 1 << 21;
                const auto &k = ys[y];
                for (size_t j = 0; j < k.weights.size(); ++j)
                    sum +=
                        int64_t(tmp[(size_t(k.first + j) * ow + x) * 3 + c]) * fixed(k.weights[j]);
                dst[(size_t(y) * ow + x) * 3 + c] = uint8_t(std::clamp<int64_t>(sum >> 22, 0, 255));
            }
    return dst;
}

inline std::vector<Coeff> floatCoefficients(int in, int out) {
    const float scale = float(in) / out, filterScale = std::max(scale, 1.f);
    std::vector<Coeff> result;
    for (int p = 0; p < out; ++p) {
        float center = scale * (p + .5f), support = 2.f * filterScale;
        int first = std::max(0, int(center - support + .5f)),
            last = std::min(in, int(center + support + .5f));
        Coeff k{first, {}};
        float total = 0;
        for (int j = first; j < last; ++j) {
            float x = std::abs((j - center + .5f) * (1.f / filterScale));
            float v = x < 1   ? ((1.5f * x - 2.5f) * x) * x + 1.f
                      : x < 2 ? ((-.5f * x + 2.5f) * x - 4.f) * x + 2.f
                              : 0.f;
            k.weights.push_back(v);
            total += v;
        }
        if (total != 0)
            for (auto &v : k.weights)
                v = float(v) / total;
        result.push_back(std::move(k));
    }
    return result;
}
inline std::vector<float> resizeFloat(const float *src, int h, int w, int oh, int ow) {
    if (h == oh && w == ow)
        return {src, src + size_t(h) * w * 3};
    auto xs = floatCoefficients(w, ow), ys = floatCoefficients(h, oh);
    std::vector<float> tmp(size_t(h) * ow * 3), dst(size_t(oh) * ow * 3);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < ow; ++x)
            for (int c = 0; c < 3; ++c) {
                float sum = 0;
                const auto &k = xs[x];
                for (size_t j = 0; j < k.weights.size(); ++j)
                    sum += src[(size_t(y) * w + k.first + j) * 3 + c] * float(k.weights[j]);
                tmp[(size_t(y) * ow + x) * 3 + c] = sum;
            }
    for (int y = 0; y < oh; ++y)
        for (int x = 0; x < ow; ++x)
            for (int c = 0; c < 3; ++c) {
                float sum = 0;
                const auto &k = ys[y];
                for (size_t j = 0; j < k.weights.size(); ++j)
                    sum += tmp[(size_t(k.first + j) * ow + x) * 3 + c] * float(k.weights[j]);
                dst[(size_t(y) * ow + x) * 3 + c] = sum;
            }
    return dst;
}
} // namespace TcgResample
