#include "terrain.hpp"

#include "grid.hpp"
#include "noise.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace terrain {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kCoastNoise = 0.27;  // max coast wobble as a fraction of the radius
constexpr double kShelf = 250.0;      // m offshore where the sea floor steepens
constexpr double kBlend = 700.0;     // landscape transition width, m

// Per landscape: shore ramp width (m) and slope over it. Long and gentle on the plain (the
// beach), short and steep in the mountains (cliffs straight into the sea).
constexpr std::array<double, kLandscapes> kRampWidth{700.0, 300.0, 80.0};
constexpr std::array<double, kLandscapes> kRampSlope{0.010, 0.05, 0.4};

double segmentDistance(glm::dvec2 p, glm::dvec2 a, glm::dvec2 b) {
    const glm::dvec2 ab = b - a;
    const double t = std::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0, 1.0);
    return glm::length(p - (a + ab * t));
}

// Flat steps with short steep risers; continuous (s(0) = 0, s(1) = 1).
double terrace(double h, double step) {
    const double t = h / step, fl = std::floor(t), f = t - fl;
    return step * (fl + 0.3 * f + 0.7 * glm::smoothstep(0.65, 0.85, f));
}

// Shore distance in coordinates relative to the island centre.
double shoreRelative(std::uint64_t seed, glm::dvec2 q) {
    // Broad headlands and bays plus smaller coves; scaled up (fBm rarely nears ±1), clamped so
    // the coast always stays within kCoastNoise of the radius.
    const double wobble = 0.6 * noise::fbm(rng::hash(seed, 1), q / 2200.0, 3) +
                          0.4 * noise::fbm(rng::hash(seed, 4), q / 700.0, 4);
    return kIslandRadius * (1.0 + kCoastNoise * std::clamp(1.8 * wobble, -1.0, 1.0)) - glm::length(q);
}

}  // namespace

Island::Island(std::uint64_t seed) : seed_(seed) {
    Rng r(rng::hash(seed, 0x15A4D));
    const double angle = r.uniform() * 2.0 * kPi;
    beachDir_ = {std::cos(angle), std::sin(angle)};

    // Find the coast along beachDir from the centre, then slide the island so that coast lies
    // kBeachInland past the origin.
    double lo = 0.0, hi = 0.0;
    for (double d = 20.0; d < 2.0 * kIslandRadius; d += 20.0) {
        if (shoreRelative(seed, beachDir_ * d) < 0.0) {
            lo = d - 20.0, hi = d;
            break;
        }
    }
    for (int i = 0; i < 30; ++i) {
        const double mid = 0.5 * (lo + hi);
        (shoreRelative(seed, beachDir_ * mid) < 0.0 ? hi : lo) = mid;
    }
    centre_ = beachDir_ * (kBeachInland - lo);

    const glm::dvec2 side(-beachDir_.y, beachDir_.x);
    const auto jitter = [&] {  // two statements: argument evaluation order is unspecified
        const double jx = r.uniform(-300.f, 300.f);
        return glm::dvec2(jx, r.uniform(-300.f, 300.f));
    };
    const glm::dvec2 mountains = centre_ - beachDir_ * (0.4 * kIslandRadius) + jitter();
    sites_[0] = {{0.0, 0.0}, Landscape::Plain};  // downtown and its beach
    sites_[1] = {centre_ + side * (0.55 * kIslandRadius) + jitter(), Landscape::Hills};
    sites_[2] = {centre_ - side * (0.55 * kIslandRadius) + jitter(),
                 r.chance(0.5f) ? Landscape::Hills : Landscape::Plain};
    sites_[3] = {mountains, Landscape::Mountains};

    const double ridgeAngle = r.uniform(-0.5f, 0.5f);
    const glm::dvec2 ridgeDir = side * std::cos(ridgeAngle) + beachDir_ * std::sin(ridgeAngle);
    ridgeA_ = mountains - ridgeDir * (0.45 * kIslandRadius);
    ridgeB_ = mountains + ridgeDir * (0.45 * kIslandRadius);
    plaza_ = height(grid::kTownCentre);
}

double Island::shore(glm::dvec2 xz) const { return shoreRelative(seed_, xz - centre_); }

double Island::ground(glm::dvec2 xz) const {
    const double r = glm::length(xz - grid::kTownCentre);
    if (r <= kPadRadius) return plaza_;
    const double h = height(xz);
    return glm::mix(plaza_, h, glm::smoothstep(kPadRadius, kPadRadius + kPadBlend, r));
}

// Soft Voronoi on a warped position: each site's weight falls from 1 at the nearest site's
// distance to 0 at kBlend further, so far landscapes are exactly 0 and can be skipped.
std::array<double, kLandscapes> Island::weights(glm::dvec2 xz) const {
    const glm::dvec2 p = xz / 2000.0;
    const glm::dvec2 w = xz + 500.0 * glm::dvec2(noise::fbm(rng::hash(seed_, 2), p, 3),
                                                 noise::fbm(rng::hash(seed_, 3), p, 3));
    std::array<double, std::tuple_size_v<decltype(sites_)>> d{};
    for (std::size_t i = 0; i < sites_.size(); ++i) d[i] = glm::length(w - sites_[i].pos);
    const double nearest = *std::min_element(d.begin(), d.end());
    std::array<double, kLandscapes> out{};
    double total = 0.0;
    for (std::size_t i = 0; i < sites_.size(); ++i) {
        const double t = std::max(0.0, 1.0 - (d[i] - nearest) / kBlend);
        out[static_cast<int>(sites_[i].type)] += t * t;
        total += t * t;
    }
    for (double& v : out) v /= total;
    return out;
}

double Island::landHeight(Landscape type, glm::dvec2 xz) const {
    switch (type) {
        case Landscape::Plain: return 4.0 + 3.0 * noise::fbm(rng::hash(seed_, 10), xz / 1800.0, 3);
        case Landscape::Hills:
            return 45.0 + 40.0 * noise::fbm(rng::hash(seed_, 11), xz / 1100.0, 5);
        case Landscape::Mountains: break;
    }
    // Ridged noise along a warped ridge line, terraced into cliffs in places.
    const glm::dvec2 p = xz / 1400.0;
    const glm::dvec2 q = xz + 350.0 * glm::dvec2(noise::fbm(rng::hash(seed_, 12), p, 3),
                                                 noise::fbm(rng::hash(seed_, 13), p, 3));
    const double r = segmentDistance(q, ridgeA_, ridgeB_) / 1100.0;
    const double crest = std::exp(-r * r);
    const double h = 60.0 + crest * (380.0 * (0.55 + 0.45 * noise::ridged(rng::hash(seed_, 14),
                                                                            q / 1800.0, 5)) +
                                     90.0 * noise::ridged(rng::hash(seed_, 15), q / 500.0, 4));
    // Terraced cliffs only in a few noisy bands; elsewhere the slopes stay smooth.
    const double bands = glm::smoothstep(0.15, 0.4, noise::fbm(rng::hash(seed_, 16), q / 900.0, 3));
    return glm::mix(h, terrace(h, 35.0), bands);
}

Sample Island::sample(glm::dvec2 xz) const {
    Sample s;
    s.shore = shore(xz);
    s.weight = weights(xz);
    double width = 0.0, slope = 0.0;
    for (int l = 0; l < kLandscapes; ++l) {
        width += s.weight[l] * kRampWidth[l];
        slope += s.weight[l] * kRampSlope[l];
    }
    if (s.shore < 0.0) {  // sea floor: continues the shore slope, drops past the shelf, and
                          // levels off at kSeaDepth
        const double drop = s.shore * slope + 0.04 * std::min(0.0, s.shore + kShelf);
        s.height = -kSeaDepth * (1.0 - std::exp(drop / kSeaDepth));
        return s;
    }
    double land = 0.0;  // every landscape height is > 0, so land never dips below the sea
    for (int l = 0; l < kLandscapes; ++l)
        if (s.weight[l] > 0.0) land += s.weight[l] * landHeight(static_cast<Landscape>(l), xz);
    s.height = slope * std::min(s.shore, width) + land * glm::smoothstep(0.0, width, s.shore);
    return s;
}

std::vector<std::uint8_t> debugMap(const Island& island, int size, bool centre) {
    const double texel = 2.0 * grid::kWorldHalf / size;
    const auto at = [&](int x, int y) {
        return glm::dvec2(-grid::kWorldHalf + (x + 0.5) * texel,
                          -grid::kWorldHalf + (y + 0.5) * texel);
    };
    std::vector<Sample> samples(static_cast<std::size_t>(size) * size);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) samples[std::size_t(y) * size + x] = island.sample(at(x, y));
    const auto h = [&](int x, int y) {
        x = std::clamp(x, 0, size - 1), y = std::clamp(y, 0, size - 1);
        return samples[std::size_t(y) * size + x].height;
    };

    constexpr std::array<glm::dvec3, kLandscapes> kLand{
        {{0.60, 0.70, 0.38}, {0.36, 0.55, 0.28}, {0.52, 0.45, 0.38}}};
    const glm::dvec3 light = glm::normalize(glm::dvec3(-1.0, 1.5, -1.0));
    std::vector<std::uint8_t> rgb(samples.size() * 3);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const Sample& s = samples[std::size_t(y) * size + x];
            const double gx = (h(x + 1, y) - h(x - 1, y)) / (2.0 * texel);
            const double gz = (h(x, y + 1) - h(x, y - 1)) / (2.0 * texel);
            glm::dvec3 c;
            if (s.height < 0.0) {
                c = glm::mix(glm::dvec3(0.25, 0.60, 0.68), glm::dvec3(0.06, 0.16, 0.36),
                             std::min(1.0, -s.height / 40.0));
            } else {
                c = glm::dvec3(0.0);
                for (int l = 0; l < kLandscapes; ++l) c += s.weight[l] * kLand[l];
                const double slope = std::sqrt(gx * gx + gz * gz);
                if (slope > 0.5) c = glm::dvec3(0.42, 0.40, 0.38);
                else if (s.height < 2.5) c = glm::dvec3(0.88, 0.82, 0.62);
                const glm::dvec3 n = glm::normalize(glm::dvec3(-3.0 * gx, 1.0, -3.0 * gz));
                c *= 0.45 + 0.75 * std::max(0.0, glm::dot(n, light));
                const auto band = [](double v) { return std::floor(v / 50.0); };
                if (band(s.height) != band(h(x + 1, y)) || band(s.height) != band(h(x, y + 1)))
                    c *= 0.7;
            }
            const glm::dvec2 p = at(x, y);
            if (centre && glm::length(p - grid::kTownCentre) < 2.5 * texel) c = {0.9, 0.1, 0.1};
            for (int k = 0; k < 3; ++k)
                rgb[(std::size_t(y) * size + x) * 3 + k] =
                    static_cast<std::uint8_t>(std::clamp(c[k], 0.0, 1.0) * 255.0 + 0.5);
        }
    }
    return rgb;
}

}  // namespace terrain
