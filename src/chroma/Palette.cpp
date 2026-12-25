#include "Palette.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace argos::chroma {
namespace {
double linear(int channel) {
    static const auto table = [] {
        std::array<double,256> values{};
        for (int i = 0; i < 256; ++i) {
            double x = i / 255.;
            values[i] = x <= .04045 ? x / 12.92 : std::pow((x + .055) / 1.055, 2.4);
        }
        return values;
    }();
    return table[channel];
}

struct Point {
    double r, g, b;
    double distance(Point p) const {
        return (r-p.r)*(r-p.r) + (g-p.g)*(g-p.g) + (b-p.b)*(b-p.b);
    }
};

// Four linear RGB means, farthest-first seeds and stable first-wins ties.
RGBA dominant(const RGBA* pixels, size_t count, RGBA fallback) {
    std::vector<Point> samples;
    samples.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        auto p = pixels[i];
        if (p.a) samples.push_back({linear(p.r), linear(p.g), linear(p.b)});
    }
    if (samples.empty()) return fallback;
    Point centers[4] = {samples.front()};
    int k = 1;
    auto nearest = [&](Point p) {
        int best = 0;
        for (int i = 1; i < k; ++i)
            if (p.distance(centers[i]) < p.distance(centers[best])) best = i;
        return best;
    };
    for (; k < 4; ++k) {
        double far = 0;
        for (auto p : samples) {
            double d = p.distance(centers[nearest(p)]);
            if (d > far) {
                far = d;
                centers[k] = p;
            }
        }
        if (!far) break;
    }
    int winner = 0;
    for (int pass = 0; pass < 6; ++pass) {
        Point sums[4]{};
        size_t n[4]{};
        for (auto p : samples) {
            int i = nearest(p);
            ++n[i];
            sums[i].r += p.r;
            sums[i].g += p.g;
            sums[i].b += p.b;
        }
        bool stable = true;
        for (int i = 0; i < k; ++i) {
            if (!n[i]) continue;
            if (n[i] > n[winner]) winner = i;
            Point mean{sums[i].r/n[i], sums[i].g/n[i], sums[i].b/n[i]};
            stable &= mean.distance(centers[i]) < 1e-10;
            centers[i] = mean;
        }
        if (stable) break;
    }
    auto encode = [](double x) {
        return static_cast<uint8_t>(std::round(255 * (x <= .0031308 ? 12.92*x :
            1.055*std::pow(x, 1/2.4)-.055)));
    };
    auto c = centers[winner];
    return {encode(c.r), encode(c.g), encode(c.b)};
}

RGBA mix(RGBA c, int gray, double weight) {
    auto blend = [&](int x) { return static_cast<uint8_t>(gray + weight*(x-gray)); };
    return {blend(c.r), blend(c.g), blend(c.b)};
}

double luminance(RGBA c) {
    return .2126*linear(c.r) + .7152*linear(c.g) + .0722*linear(c.b);
}
}

Palette extract(const RGBA* pixels, size_t count, RGBA fallback) {
    auto tint = dominant(pixels, pixels ? count : 0, fallback);
    auto surface = mix(tint, 255, .12);
    surface.a = 199;
    // Light glass with dark ink. Black behind the glass gives the minimum
    // luminance. Round down in sRGB, conservative also for linear blending.
    double floor = luminance(mix(surface, 0, surface.a/255.));
    auto ink = [floor](RGBA color, double ratio) {
        for (int i = 100; i > 0; --i) {
            auto candidate = mix(color, 0, i/100.);
            if (floor + .05 >= ratio*(luminance(candidate)+.05)) return candidate;
        }
        return RGBA{0,0,0};
    };
    auto accent = ink(mix(tint, 90, .88), 3);
    return {mix(tint, 248, .14), surface, mix(accent, 255, .35),
            ink(mix(tint, 20, .08), 4.5), ink(mix(tint, 110, .25), 4.5),
            accent, mix(accent, 255, .18)};
}
}
