#include "terrain.hpp"
#include "terrain_outer.hpp"
#include "continental_shelves.hpp"
#include "grid.hpp"
#include "noise.hpp"
#include "rng.hpp"
#include "shore_detail.hpp"
#include <algorithm>
#include <cmath>

namespace terrain { namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kCoastNoise = 0.27, kShelf = 250.0, kBlend = 700.0;
constexpr double kFarBound = -3000.0, kFarSea = -2500.0;
constexpr std::array<double, kLandscapes> kRampWidth{700.0, 300.0, 80.0};
constexpr std::array<double, kLandscapes> kRampSlope{0.010, 0.05, 0.4};
double segmentDistance(glm::dvec2 p, glm::dvec2 a, glm::dvec2 b) {
    const glm::dvec2 ab = b - a;
    const double t = std::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0, 1.0);
    return glm::length(p - (a + ab * t));
}
double terrace(double h, double step) {
    const double t = h / step, fl = std::floor(t), f = t - fl;
    return step * (fl + 0.55 * f + 0.45 * glm::smoothstep(0.48, 0.88, f));
}
double shoreRelative(std::uint64_t seed, glm::dvec2 q) {
    const double bound = kIslandRadius * (1.0 + kCoastNoise) - glm::length(q);
    if (bound < kFarBound) return bound;
    const double wobble = 0.6 * noise::fbm(rng::hash(seed, 1), q / 2200.0, 3) +
                          0.4 * noise::fbm(rng::hash(seed, 4), q / 700.0, 4);
    return kIslandRadius * (1.0 + kCoastNoise * std::clamp(1.8 * wobble, -1.0, 1.0)) - glm::length(q);
}
double smax(double a, double b, double k, double& t) {
    t = std::clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
    return glm::mix(a, b, t) + k * t * (1.0 - t);
}
double seaFloor(double shore, double slope) {
    slope = glm::mix(slope, 0.05, glm::smoothstep(-1500.0, kFarSea, shore));
    const double drop = shore * slope + 0.04 * std::min(0.0, shore + kShelf);
    return -kSeaDepth * (1.0 - std::exp(drop / kSeaDepth));
}
}              
Island::Island(std::uint64_t seed, grid::Bounds bounds, double mainlandRadius, bool variedPlains)
    : seed_(seed), variedPlains_(variedPlains), mainlandRadius_(mainlandRadius) {
    Rng r(rng::hash(seed, 0x15A4D));
    const double angle = r.uniform() * 2.0 * kPi;
    beachDir_ = {std::cos(angle), std::sin(angle)};
    const auto coast = [&](glm::dvec2 dir) {
        double lo = 0.0, hi = 0.0;
        for (double d = 20.0; d < 2.0 * kIslandRadius; d += 20.0) {
            if (shoreRelative(seed, dir * d) < 0.0) {
                lo = d - 20.0, hi = d;
                break;
            }
        }
        for (int i = 0; i < 30; ++i) {
            const double mid = 0.5 * (lo + hi);
            (shoreRelative(seed, dir * mid) < 0.0 ? hi : lo) = mid;
        }
        return lo;
    };
    centre_ = beachDir_ * (kBeachInland - coast(beachDir_));
    const glm::dvec2 side(-beachDir_.y, beachDir_.x);
    const auto jitter = [&] {                                                             
        const double jx = r.uniform(-300.f, 300.f);
        return glm::dvec2(jx, r.uniform(-300.f, 300.f));
    };
    const glm::dvec2 mountains = centre_ - beachDir_ * (0.4 * kIslandRadius) + jitter();
    sites_[0] = {{0.0, 0.0}, Landscape::Plain};                           
    sites_[1] = {centre_ + side * (0.55 * kIslandRadius) + jitter(), Landscape::Hills};
    sites_[2] = {centre_ - side * (0.55 * kIslandRadius) + jitter(),
                 r.chance(0.5f) ? Landscape::Hills : Landscape::Plain};
    const double ridgeAngle = r.uniform(-0.5f, 0.5f);
    const glm::dvec2 ridgeDir = side * std::cos(ridgeAngle) + beachDir_ * std::sin(ridgeAngle);
    sites_[3] = {mountains, Landscape::Mountains, mountains - ridgeDir * (0.45 * kIslandRadius),
                 mountains + ridgeDir * (0.45 * kIslandRadius)};
    const glm::dvec2 join = centre_ - beachDir_ * (coast(-beachDir_) - kMainlandOverlap);
    mainCentre_ = join - beachDir_ * mainlandRadius_;
    for (int i = 0; i < 6; ++i) mainCentre_ -= beachDir_ * mainShore(join);
    placeFarIsland(bounds.half());
    Rng m(rng::hash(seed, 0x3A1A));
    const glm::dvec2 lo = glm::min(mainCentre_ - 1.3 * mainlandRadius_, farCentre_ - 1.5 * kFarIslandRadius);
    const glm::dvec2 hi = glm::max(mainCentre_ + 1.3 * mainlandRadius_, farCentre_ + 1.5 * kFarIslandRadius);
    siteLo_ = glm::ivec2(glm::floor(lo / kSitePitch));
    siteN_ = int(std::ceil(std::max(hi.x - lo.x, hi.y - lo.y) / kSitePitch)) + 2;
    for (int j = 0; j < siteN_; ++j)
        for (int i = 0; i < siteN_; ++i) {
            Site s;
            const double jx = m.uniform(0.2f, 0.8f), jz = m.uniform(0.2f, 0.8f);
            s.pos = (glm::dvec2(siteLo_ + glm::ivec2(i, j)) + glm::dvec2(jx, jz)) * kSitePitch;
            const double u = 0.5 + 0.8 * noise::fbm(rng::hash(seed, 40), s.pos / 20000.0, 2) + 0.15 * (m.uniform() - 0.5);
            const double ridgeThreshold = 0.60 - 0.045 * glm::smoothstep(30000.0, 65000.0, glm::length(s.pos - grid::kTownCentre));
            s.type = u < 0.38 ? Landscape::Plain : u < ridgeThreshold ? Landscape::Hills : Landscape::Mountains;
            if (s.type == Landscape::Mountains && glm::length(s.pos - grid::kTownCentre) < 12000.0) s.type = Landscape::Hills;
            const double a = kPi * (1.5 * noise::fbm(rng::hash(seed, 41), s.pos / 40000.0, 2) + 0.2 * m.uniform());
            const double half = m.uniform(0.6f, 1.3f) * kSitePitch;
            s.a = s.pos - glm::dvec2(std::cos(a), std::sin(a)) * half;
            s.b = s.pos + glm::dvec2(std::cos(a), std::sin(a)) * half;
            s.width = 1100.0 * m.uniform(1.6f, 2.8f);
            s.scale = m.uniform(1.6f, 2.8f);
            mainSites_.push_back(s);
        }
    plaza_ = height(grid::kTownCentre);
}
double Island::homeShore(glm::dvec2 xz) const { return planetary_ ? -1e9 : shoreRelative(seed_, xz - centre_); }
double Island::mainShore(glm::dvec2 xz) const {
    const glm::dvec2 q = xz - mainCentre_;
    const double calm = glm::smoothstep(5000.0, 11000.0, glm::length(xz - grid::kTownCentre));
    const double bound = mainlandRadius_ * (1.0 + kCoastNoise * calm) + calm * 1800.0 + 350.0 - glm::length(q);
    if (bound < kFarBound) return bound;
    const double coves = 350.0 * noise::fbm(rng::hash(seed_, 32), q / 800.0, 4) - glm::length(q);
    if (calm <= 0.0) return mainlandRadius_ + coves;                                  
    const double wobble = 0.6 * noise::fbm(rng::hash(seed_, 30), q / 22000.0, 3) +
                          0.4 * noise::fbm(rng::hash(seed_, 31), q / 6000.0, 4);
    return mainlandRadius_ * (1.0 + kCoastNoise * calm * std::clamp(2.6 * wobble, -1.0, 1.0)) +
           calm * 1800.0 * noise::fbm(rng::hash(seed_, 33), q / 2500.0, 4) + coves;
}
void Island::placeFarIsland(glm::dvec2 half) {
    Rng r(rng::hash(seed_, 0xF1A5));
    const double start = r.uniform() * 2.0 * kPi;
    for (int k = 0; k < 48; ++k) {
        const double a = start + k * kPi / 24.0;
        const glm::dvec2 dir(std::cos(a), std::sin(a));
        const double front = glm::dot(dir, beachDir_);
        if (front < 0.35 || front > 0.75) continue;
        double coast = 0.0;                                          
        for (double d = 0.5 * mainlandRadius_; d < 1.8 * mainlandRadius_; d += 50.0)
            if (mainShore(mainCentre_ + dir * d) >= 0.0) coast = d;
        straitMain_ = mainCentre_ + dir * coast;
        straitFar_ = straitMain_ + dir * kStrait;
        farCentre_ = straitFar_ + dir * kFarIslandRadius;
        for (int i = 0; i < 6; ++i) farCentre_ += dir * farShore(straitFar_);
        const glm::dvec2 far = glm::abs(farCentre_) + 1.35 * kFarIslandRadius + 3000.0;
        if (far.x < half.x && far.y < half.y) return;
    }
}
double Island::farShore(glm::dvec2 xz) const {
    const glm::dvec2 q = xz - farCentre_;
    const double bound = kFarIslandRadius * (1.0 + kCoastNoise) + 1200.0 - glm::length(q);
    if (bound < kFarBound) return bound;
    const double wobble = 0.6 * noise::fbm(rng::hash(seed_, 50), q / 9000.0, 3) +
                          0.4 * noise::fbm(rng::hash(seed_, 51), q / 3000.0, 4);
    return kFarIslandRadius * (1.0 + kCoastNoise * std::clamp(2.2 * wobble, -1.0, 1.0)) +
           900.0 * noise::fbm(rng::hash(seed_, 52), q / 1500.0, 4) + 300.0 * noise::fbm(rng::hash(seed_, 53), q / 600.0, 3) -
           glm::length(q);
}
double Island::outerShore(glm::dvec2 at) const {
    if (regional_) return outer::shelfIslands(seed_,at,outer::regionalShore(seed_,at,-beachDir_));
    if (planetary_ && connectedWorld_) return outer::planetShore(seed_,at,mainCentre_,-beachDir_);
    return outer::worldShore(seed_, at, connectedWorld_, mainCentre_, -beachDir_);
}
double Island::shore(glm::dvec2 xz) const {
    if (groundProfile_) return 1000.0;
    if (regional_) return outerShore(xz);
    double t = 0.0;
    const double core = smax(smax(homeShore(xz), mainShore(xz), 200.0, t), farShore(xz), 200.0, t);
    const double mainland = std::max(core, outerShore(xz));
    return islets_.near(xz) ? std::max(mainland,islets_.shore(xz)) : mainland;
}
double Island::groundBeforeRoadCuts(glm::dvec2 xz) const { return sampleGround(xz, false); }
double Island::sampleGround(glm::dvec2 xz, bool roadCuts) const {
    if (groundProfile_) return groundProfile_(seed_, xz);
    const double r = planetary_ ? 1.e9 : glm::length(xz - grid::kTownCentre);
    if (r <= kPadRadius) return plaza_;
    const auto coastGround = [&] {
        const double h = shore_detail::ground(seed_, xz, sample(xz), inlandLake());
        if (h <= 0.0 || h >= kCoastalClearance) return h;
        return glm::mix(h, kCoastalClearance, glm::smoothstep(0.0, kWetFringe, h));
    };
    // Crossing runways share one grade. Blend only outside both pads.
    double level=0., blend=1.;
    for (const Pad& p : padsAt(xz)) {
        if (blend<1. && level!=p.height) continue;
        const glm::dvec2 d = xz - p.centre;
        if (std::max(std::abs(d.x),std::abs(d.y))>=p.half.x+p.half.y+p.blend) continue;
        const glm::dvec2 out = glm::max(glm::abs(glm::dvec2(glm::dot(d, p.axis), d.x * p.axis.y - d.y * p.axis.x)) - p.half, 0.0);
        if (out==glm::dvec2(0)) return p.height;
        if (p.blend>0.) level=p.height, blend=std::min(blend,glm::length(out)/p.blend);
    }
    if (blend<1.) {
        const double y=glm::mix(level,coastGround(),glm::smoothstep(0.,1.,blend));
        return cut_.empty() ? y : cut_.apply(xz,y);
    }
    const double h = glm::mix(plaza_, coastGround(), glm::smoothstep(kPadRadius, kPadRadius + kPadBlend, r));
    // Cut inflowing streams through the receiving lake's graded lip.
    const double banks = watershed_.shapeGround(xz, regional_ && ponds_ ? ponds_->shapeGround(xz,h) : h);
    const double height = cut_.empty() ? banks : cut_.apply(xz, banks);
    const double cut = roadCuts && roadCuts_ && !roadCuts_->empty() ? roadCuts_->apply(xz, height) : height;
    return !regional_ && ponds_ ? ponds_->shapeGround(xz, cut) : cut;
}
glm::dvec2 Island::warp(Shared& s) const {
    if (!s.warped) {
        const glm::dvec2 p = s.xz / 2000.0;
        s.warp = 500.0 * glm::dvec2(noise::fbm(rng::hash(seed_, 2), p, 3), noise::fbm(rng::hash(seed_, 3), p, 3));
        s.warped = true;
    }
    return s.warp;
}
Island::Weighted Island::homeWeights(Shared& s) const {
    const glm::dvec2 w = s.xz + warp(s);
    Weighted out;
    std::array<double, 4> d{};
    for (std::size_t i = 0; i < sites_.size(); ++i) d[i] = glm::length(w - sites_[i].pos);
    const double nearest = *std::min_element(d.begin(), d.end());
    double total = 0.0;
    for (std::size_t i = 0; i < sites_.size(); ++i) {
        const double t = std::max(0.0, 1.0 - (d[i] - nearest) / kBlend);
        if (t <= 0.0) continue;
        out.site[std::size_t(out.n)] = &sites_[i], out.w[std::size_t(out.n++)] = t * t;
        total += t * t;
    }
    for (int i = 0; i < out.n; ++i) out.w[std::size_t(i)] /= total;
    return out;
}
Island::Weighted Island::mainWeights(Shared& s) const {
    constexpr double kMainBlend = 1500.0;
    const glm::dvec2 p2 = s.xz / 12000.0;
    const glm::dvec2 w = s.xz + warp(s) +
                         2500.0 * glm::dvec2(noise::fbm(rng::hash(seed_, 20), p2, 3), noise::fbm(rng::hash(seed_, 21), p2, 3));
    const glm::ivec2 c = glm::ivec2(glm::floor(w / kSitePitch)) - siteLo_;
    std::array<double, 9> d{};
    std::array<const Site*, 9> near{};
    int n = 0;
    double nearest = 1e18;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            const glm::ivec2 k = c + glm::ivec2(dx, dz);
            if (k.x < 0 || k.y < 0 || k.x >= siteN_ || k.y >= siteN_) continue;
            near[std::size_t(n)] = &mainSites_[std::size_t(k.y * siteN_ + k.x)];
            d[std::size_t(n)] = glm::length(w - near[std::size_t(n)]->pos);
            nearest = std::min(nearest, d[std::size_t(n++)]);
        }
    Weighted out;
    double total = 0.0;
    for (int i = 0; i < n; ++i) {
        const double t = std::max(0.0, 1.0 - (d[std::size_t(i)] - nearest) / kMainBlend);
        if (t <= 0.0) continue;
        out.site[std::size_t(out.n)] = near[std::size_t(i)], out.w[std::size_t(out.n++)] = t * t;
        total += t * t;
    }
    for (int i = 0; i < out.n; ++i) out.w[std::size_t(i)] /= total;
    return out;
}
double Island::landHeight(const Site& site, Shared& s) const {
    const glm::dvec2 xz = s.xz;
    switch (site.type) {
        case Landscape::Plain:
            if (std::isnan(s.plain)) {
                s.plain = 4.0 + 3.0 * noise::fbm(rng::hash(seed_, 10), xz / 1800.0, 3);
                const double away = glm::smoothstep(kPlainHillsFrom, kPlainHillsFrom + 2000.0, glm::length(xz));
                if (away > 0.0) {
                    const double n = noise::fbm(rng::hash(seed_, 17), xz / 1300.0, 4);
                    const double knoll = glm::smoothstep(-0.05, 0.5, n);
                    const double district = noise::fbm(rng::hash(seed_, 171), xz / 5200.0, 2);
                    const double rolling = glm::smoothstep(-0.15, 0.30, district);
                    const double inland = glm::smoothstep(6000.0, 14500.0, glm::length(xz));
                    const glm::dvec2 axis(glm::dot(xz, glm::dvec2(0.8, 0.6)), glm::dot(xz, glm::dvec2(-0.6, 0.8)));
                    const double spine = noise::ridged(rng::hash(seed_, 172), axis / glm::dvec2(3600.0, 900.0), 3);
                    const double ridge = glm::smoothstep(0.54, 0.94, spine);
                    const double peak = glm::smoothstep(0.23, 0.55, n);
                    const double upland = variedPlains_ ? glm::smoothstep(1800.0, 5500.0, mainShore(xz)) : 0.0;
                    const double rise = variedPlains_ ? inland * upland * rolling * rolling * (34.0 * knoll * knoll + 145.0 * ridge + 78.0 * peak)
                                                     : 32.0 * rolling * knoll * knoll * knoll * glm::smoothstep(6000.0, 12000.0, glm::length(xz));
                    s.plain += away * (kPlainHills * knoll * knoll + rise + 4.0 * noise::fbm(rng::hash(seed_, 18), xz / 450.0, 2));
                }
            }
            return s.plain;
        case Landscape::Hills:
            if (std::isnan(s.hills)) s.hills = 45.0 + 40.0 * noise::fbm(rng::hash(seed_, 11), xz / 1100.0, 5);
            return s.hills;
        case Landscape::Mountains: break;
    }
    if (&site != &sites_[3] && s.relief < 0.0) s.relief = reliefMask_.weight(xz);
    const double relief = &site == &sites_[3] ? 0.0 : s.relief;
    const auto compact = [&] { return ridgeHeight(seed_, xz, glm::mix(site.a, site.b, 0.14),
        glm::mix(site.b, site.a, 0.14), site.width * 0.58, site.scale); };
    if (relief >= 1.0) return compact();
    const glm::dvec2 p = xz / 1400.0;
    const glm::dvec2 q = xz + 350.0 * glm::dvec2(noise::fbm(rng::hash(seed_, 12), p, 3),
                                                 noise::fbm(rng::hash(seed_, 13), p, 3));
    const double r = segmentDistance(q, site.a, site.b) / site.width;
    const double crest = std::exp(-r * r) * site.scale;
    const double h = 60.0 + crest * (380.0 * (0.55 + 0.45 * noise::ridged(rng::hash(seed_, 14),
                                                                            q / 1800.0, 5)) +
                                     90.0 * noise::ridged(rng::hash(seed_, 15), q / 500.0, 4));
    const double bands = glm::smoothstep(0.15, 0.4, noise::fbm(rng::hash(seed_, 16), q / 900.0, 3));
    const double base = glm::mix(h, terrace(h, 24.0), bands);
    return relief <= 0.0 ? base : glm::mix(base, compact(), relief);
}
Sample Island::part(const Weighted& w, double shore, Shared& shared, double minWidth, bool coastalFoothills) const {
    Sample s;
    s.shore = shore;
    for (int i = 0; i < w.n; ++i) s.weight[std::size_t(w.site[std::size_t(i)]->type)] += w.w[std::size_t(i)];
    double width = 0.0, slope = 0.0;
    for (int l = 0; l < kLandscapes; ++l) {
        width += s.weight[l] * kRampWidth[l];
        slope += s.weight[l] * kRampSlope[l];
    }
    if (minWidth > width) slope *= width / minWidth, width = minWidth;                          
    if (s.shore < 0.0) {                                                                    
        s.height = seaFloor(s.shore, slope);
        return s;
    }
    double land = 0.0;                                                                    
    for (int i = 0; i < w.n; ++i) land += w.w[std::size_t(i)] * landHeight(*w.site[std::size_t(i)], shared);
    const double reliefWidth = coastalFoothills
        ? std::max(width, 2.8 * land * s.weight[std::size_t(Landscape::Mountains)]) : width;
    s.height = slope * std::min(s.shore, width) + land * glm::smoothstep(0.0, reliefWidth, s.shore);
    return s;
}
Sample Island::sampleBase(glm::dvec2 xz) const {
    if (groundProfile_) return {groundProfile_(seed_, xz), shore(xz), {0.0, 1.0, 0.0}};
    const bool remote = regional_ || glm::dot(xz, xz) >= outer::kCore * outer::kCore;
    double coast = remote ? outerShore(xz) : -1e9;
    if (remote && (connectedWorld_ || coast > -12000.0))
        return outer::sample(seed_, xz, coast, seaFloor(coast, .042), coast > 0.0 ? reliefMask_.weight(xz) : 0.0);
    Shared shared{.xz = xz};
    const auto get = [&](double shore, bool home, double minWidth) {
        if (shore < kFarSea || (!home && shore < 0.0)) {                                                   
            Sample s;
            s.shore = shore, s.weight[0] = 1.0, s.height = seaFloor(shore, home ? 0.0 : 0.05);
            return s;
        }
        return part(home ? homeWeights(shared) : mainWeights(shared), shore, shared, minWidth, !home);
    };
    const double hs = homeShore(xz);
    const Sample h = get(hs, true, 0.0), m = get(mainShore(xz), false, 3000.0 * glm::smoothstep(-400.0, 400.0, hs));
    const auto fuse = [](const Sample& a, const Sample& b) {
        Sample s;
        double t = 0.0;
        s.shore = smax(a.shore, b.shore, 200.0, t);
        s.height = smax(a.height, b.height, 12.0, t);
        for (int l = 0; l < kLandscapes; ++l) s.weight[l] = glm::mix(a.weight[l], b.weight[l], t);
        return s;
    };
    Sample core = fuse(fuse(h, m), get(farShore(xz), false, 0.0));
    core.height += glm::smoothstep(0.0, 1000.0, core.shore) * massif_.rise(seed_, xz);
    if (core.shore >= 3200.0 || (!connectedWorld_ && !remote)) return core;
    if (!remote) coast=outerShore(xz);
    if (coast <= -kShelf) return core;
    const Sample inland = outer::sample(seed_,xz,coast,seaFloor(coast,.042),coast>0. ? reliefMask_.weight(xz) : 0.);
    const double overlap = glm::smoothstep(-kShelf, 0.0, coast) * (1.0 - glm::smoothstep(0.0, 3200.0, core.shore));
    const Sample joined = fuse(core, inland);
    core.height = glm::mix(core.height, watershed_.valleyGrade(xz,core.height,joined.height), overlap);
    core.shore = std::max(core.shore, coast);
    for (int l = 0; l < kLandscapes; ++l) core.weight[l] = glm::mix(core.weight[l], joined.weight[l], overlap);
    return core;
}
std::vector<std::uint8_t> debugMap(const Island& island, int size, bool centre, double half, glm::dvec2 origin) {
    if (half <= 0.0) half = grid::kWorldHalf;
    const double texel = 2.0 * half / size;
    const auto at = [&](int x, int y) { return origin + glm::dvec2(-half + (x + 0.5) * texel, -half + (y + 0.5) * texel); };
    std::vector<Sample> samples(std::size_t(size) * 3);
    const auto row = [&](int y) { return std::size_t(y % 3) * size; };
    const auto load = [&](int y) {
        for (int x = 0; x < size; ++x) samples[row(y) + x] = island.sample(at(x, y));
    };
    if (size > 0) load(0);
    const auto h = [&](int x, int y) {
        x = std::clamp(x, 0, size - 1), y = std::clamp(y, 0, size - 1);
        return samples[row(y) + x].height;
    };
    constexpr std::array<glm::dvec3, kLandscapes> kLand{{{0.60, 0.70, 0.38}, {0.36, 0.55, 0.28}, {0.52, 0.45, 0.38}}};
    const glm::dvec3 light = glm::normalize(glm::dvec3(-1.0, 1.5, -1.0));
    std::vector<std::uint8_t> rgb(std::size_t(size) * size * 3);
    for (int y = 0; y < size; ++y) {
        if (y + 1 < size) load(y + 1);
        for (int x = 0; x < size; ++x) {
            const Sample& s = samples[row(y) + x];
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
                if (island.desert()) c=desert::mapTint(s.height,slope);
                else if (s.height > 175.) c = outer::mapElevation(c,s.height);
                const glm::dvec3 n = glm::normalize(glm::dvec3(-3.0 * gx, 1.0, -3.0 * gz));
                c *= 0.45 + 0.75 * std::max(0.0, glm::dot(n, light));
                const auto band = [texel](double v) { return std::floor(v / (texel > 1000. ? 250. : 50.)); };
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
}                      
