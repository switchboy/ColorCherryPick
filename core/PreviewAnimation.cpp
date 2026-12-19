#include "core/PreviewAnimation.h"

#include <algorithm>
#include <cmath>

namespace ccp {

namespace {

constexpr double kPi = 3.14159265358979323846;

double speedFactor(proto::Speed s) {
    switch (s) {
    case proto::Speed::VeryFast: return 2.0;
    case proto::Speed::Fast: return 1.5;
    case proto::Speed::Medium: return 1.0;
    case proto::Speed::Slow: return 0.65;
    case proto::Speed::VerySlow: return 0.4;
    }
    return 1.0;
}

double frac(double v) { return v - std::floor(v); }

// 0 -> 1 -> 0 over one period: a head that goes out and comes back without jumping.
double pingPong(double v) { return 1.0 - std::fabs(2.0 * frac(v) - 1.0); }

// Ripples: the front travels at 12 key units per second (scaled by speed); once it has
// reached the farthest corner of the keyboard everything fades, over 0.5 s (scaled by speed).
constexpr double kRippleFrontSpeed = 12.0;
constexpr double kRippleFadeSeconds = 0.5;

Rgb scaled(Rgb c, double k) {
    k = std::clamp(k, 0.0, 1.0);
    auto s = [k](std::uint8_t v) { return static_cast<std::uint8_t>(std::lround(v * k)); };
    return {s(c.r), s(c.g), s(c.b)};
}

Rgb fromHue(double hue) {
    const double h = frac(hue) * 6.0;
    const double x = 1.0 - std::fabs(std::fmod(h, 2.0) - 1.0);
    double r = 0, g = 0, b = 0;
    switch (static_cast<int>(h)) {
    case 0: r = 1; g = x; break;
    case 1: r = x; g = 1; break;
    case 2: g = 1; b = x; break;
    case 3: g = x; b = 1; break;
    case 4: r = x; b = 1; break;
    default: r = 1; b = x; break;
    }
    auto q = [](double v) { return static_cast<std::uint8_t>(std::lround(v * 255.0)); };
    return {q(r), q(g), q(b)};
}

// Strongest effect of any press on this key, 0..1.
template <typename F>
double strongest(const std::vector<PreviewPress> &presses, double time, F intensityFor) {
    double best = 0;
    for (const PreviewPress &p : presses) {
        const double age = time - p.time;
        if (age < 0) continue;
        best = std::max(best, intensityFor(p, age));
    }
    return best;
}

} // namespace

double previewPressLifetime(proto::Mode mode, proto::Speed speed, const LayoutBounds &bounds) {
    const double f = speedFactor(speed);
    switch (mode) {
    case proto::Mode::Radiation: return std::max(bounds.width(), 1e-6) / (6.0 * f) + 1.0;
    case proto::Mode::Ripples:
        // Worst case: a press in a corner, the front crossing the whole diagonal.
        return std::hypot(bounds.width(), bounds.height()) / (kRippleFrontSpeed * f) +
               kRippleFadeSeconds / f + 0.5;
    case proto::Mode::SingleKey: return 1.8;
    default: return 0;
    }
}

double previewBrightnessFactor(proto::Brightness b) {
    static const double table[] = {0.0, 0.3, 0.55, 0.8, 1.0};
    return table[std::min<std::size_t>(static_cast<std::size_t>(b), 4)];
}

Rgb previewKeyColor(const PreviewParams &p, const PreviewKey &key, double t,
                    const std::vector<PreviewPress> &presses) {
    const double f = speedFactor(p.speed);
    const LayoutBounds &box = p.bounds;
    // Never divide by an empty box (0/0 is NaN, and converting NaN to a colour byte is undefined behaviour).
    const double boxW = std::max(box.width(), 1e-6), boxH = std::max(box.height(), 1e-6);
    // Moving effects are drawn relative to the box around the visible keys, so a smaller board shows the whole effect.
    const double relX = key.x - box.minX, relY = key.y - box.minY;
    switch (p.mode) {
    case proto::Mode::Static:
    case proto::Mode::Custom:
        return p.color;

    case proto::Mode::Wave: {
        const double phase = relX / boxW - t * f * 0.5;
        if (p.rainbow) return fromHue(phase);
        const double k = 0.5 + 0.5 * std::cos(2 * kPi * phase);
        return scaled(p.color, 0.15 + 0.85 * k);
    }
    case proto::Mode::Spectrum:
        return fromHue(t * f * 0.1);

    case proto::Mode::Breathing: {
        const double k = 0.5 - 0.5 * std::cos(2 * kPi * t * f * 0.25);
        return scaled(p.color, 0.05 + 0.95 * k);
    }
    case proto::Mode::Rolling:
        return fromHue(relY / boxH - t * f * 0.2);

    case proto::Mode::Curve: {
        // Snake path: even rows left to right, odd rows right to left.
        const int row = static_cast<int>(relY);
        const double along = (row % 2 == 0) ? relX / boxW : 1.0 - relX / boxW;
        const double pos = row + along;
        const double head = frac(t * f * 0.2) * boxH;
        double d = head - pos;
        if (d < 0) d += boxH;
        return scaled(p.color, d < 1.5 ? 1.0 - d / 1.5 : 0.0);
    }
    case proto::Mode::Scan: {
        const double s = (relX / boxW + relY / boxH) / 2.0;
        // Corner to corner and back (one way takes 2.5 s).
        const double d = std::fabs(s - pingPong(t * 0.2));
        return scaled(p.color, 1.0 - d / 0.12);
    }
    case proto::Mode::Radiation: {
        // Only the pressed key's row. A thin front travels outwards, dark behind it.
        const double life = previewPressLifetime(p.mode, p.speed, box);
        return scaled(p.color, strongest(presses, t, [&](const PreviewPress &pr, double age) {
                          if (std::fabs(key.y - pr.y) > 0.5 || age > life) return 0.0;
                          const double front = age * 6.0 * f;
                          const double band = 1.0 - std::fabs(std::fabs(key.x - pr.x) - front) / 0.9;
                          return std::max(0.0, band) * (1.0 - age / life);
                      }));
    }
    case proto::Mode::Ripples: {
        // All rows. Everything the front has passed stays lit until the front reaches the
        // farthest corner, then the whole lit area fades out together.
        const double fade = kRippleFadeSeconds / f;
        return scaled(p.color, strongest(presses, t, [&](const PreviewPress &pr, double age) {
                          double farthest = 0;
                          for (double cx : {box.minX, box.maxX})
                              for (double cy : {box.minY, box.maxY})
                                  farthest = std::max(farthest, std::hypot(cx - pr.x, cy - pr.y));
                          const double reach = farthest / (kRippleFrontSpeed * f);
                          const double front = age * kRippleFrontSpeed * f;
                          if (std::hypot(key.x - pr.x, key.y - pr.y) > front) return 0.0;
                          return std::clamp(1.0 - (age - reach) / fade, 0.0, 1.0);
                      }));
    }
    case proto::Mode::SingleKey: {
        constexpr double kFade = 1.8;
        return scaled(p.color, strongest(presses, t, [&](const PreviewPress &pr, double age) {
                          const bool hit = std::fabs(pr.x - key.x) <= key.w / 2 &&
                                           std::fabs(pr.y - key.y) <= key.h / 2;
                          return hit && age < kFade ? 1.0 - age / kFade : 0.0;
                      }));
    }
    }
    return {};
}

} // namespace ccp
