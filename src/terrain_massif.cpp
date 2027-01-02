#include "terrain.hpp"
#include "drainage.hpp"
#include "noise.hpp"

#include <algorithm>
#include <limits>

namespace terrain {

double Massif::rise(std::uint64_t seed, glm::dvec2 at) const {
    const auto delta = at - summit;
    if (!placed || glm::dot(delta, delta) >= kReach * kReach) return 0.0;
    const glm::dvec2 across(-axis.y, axis.x);
    const glm::dvec2 p(glm::dot(delta, axis), glm::dot(delta, across));
    const double radius = glm::length(p);
    const double bearing = std::atan2(p.y, p.x);

    const double fan = bearing + 0.27 * radius / kReach;
    const double ribs = std::abs(std::cos(2.5 * fan + 0.38 * std::sin(3.0 * fan)));
    const double flank = 3550.0 + 800.0 * std::cos(bearing) + 850.0 * ribs;
    const double face = std::max(0.0, 1.0 - radius / flank);
    const double skirt = 1.0 - glm::smoothstep(2300.0, kReach, radius);
    const double gullies = noise::ridged(rng::hash(seed, 0xA138), p / 410.0, 3);
    const double erosion = glm::smoothstep(0.0, 700.0, radius) * (1.0 - glm::smoothstep(2700.0, 4400.0, radius));
    const double couloir = (1.0 - ribs) * (1.0 - ribs);
    const double upperCut = 340.0 * couloir * glm::smoothstep(0.0, 400.0, radius) * face;

    const double spur = noise::ridged(rng::hash(seed, 0xA139), {radius / 750., ribs * 4.}, 3);
    const double ribsHeight = erosion * face * (190. * spur - 60. * gullies);
    double rock = 2340.0 * face * face - upperCut + ribsHeight;
    if (radius < 4200.) {


        const double flute = noise::ridged(rng::hash(seed, 0xA13A), {p.x / 550., p.y / 145.}, 3);
        for (int i = -4; i <= 4; ++i) {
            Rng r(rng::hash(seed, 0xA13B, i));
            const double across = 590. * i + r.uniform(-110, 110);
            const double depth = r.uniform(-570, 260) + .13 * across;
            const double peak = 2190. - 175. * std::abs(i) + r.uniform(-280, 220);
            const double x = p.x - depth, y = p.y - across + .19 * x;
            const double d = std::max(.82 * std::abs(x) + .53 * std::abs(y), 1.28 * std::abs(y) + .24 * std::abs(x));
            const double wall = peak - d * 1.68;
            const double apron = .61 * peak - .63 * d;
            rock = std::max(rock, std::max(wall, apron) + (flute - .6) * 185.);
        }
        const double ledge = glm::smoothstep(80., 340., rock) * (1. - glm::smoothstep(370., 520., rock));
        rock += ledge * 95. * glm::smoothstep(.2, .8, spur);

        const double mask = glm::smoothstep(185.,460.,rock)*glm::smoothstep(70.,280.,radius)
                          * (1.-glm::smoothstep(2950.,4020.,radius));
        if (mask>0.) {
            const double bend=noise::gradient(rng::hash(seed,0xA13C),p/535.);
            const glm::dvec2 fault(p.x+.24*p.y,p.y-.26*p.x+65.*bend);
            const double joint=noise::gradient(rng::hash(seed,0xA13D),fault/glm::dvec2(410.,145.));
            const double rift=1.-glm::smoothstep(.0,.24,std::abs(joint));
            const double beds=glm::fract((rock+.16*p.x+47.*bend)/115.);
            const double step=glm::smoothstep(.24,.74,beds)-beds;
            rock+=mask*(69.*step+36.*bend-(36.+57.*spur)*rift);
        }
    }
    return rock + skirt * (150.0 - 150.0 * erosion * gullies) - cutAt(p);
}

double Massif::cutAt(glm::dvec2 local) const {
    if (incision.empty()) return 0.;
    const auto at = local/kPitch + double(kSamples/2);
    const auto cell = glm::ivec2(glm::floor(at));
    if (cell.x<0 || cell.y<0 || cell.x>=kSamples-1 || cell.y>=kSamples-1) return 0.;
    const auto f = glm::fract(at);
    const auto row = [&](int y) {
        const auto i = std::size_t(y*kSamples+cell.x);
        return glm::mix(double(incision[i]),double(incision[i+1]),f.x);
    };
    return glm::mix(row(cell.y),row(cell.y+1),f.y);
}

void Massif::erode(std::uint64_t seed) {
    incision.clear();
    constexpr int n = kSamples;
    std::vector<float> height(n*n);
    const glm::dvec2 side(-axis.y,axis.x);
    for (int z=0; z<n; ++z)
        for (int x=0; x<n; ++x) {
            const auto p = summit + kPitch*(axis*double(x-n/2)+side*double(z-n/2));
            height[z*n+x] = float(rise(seed,p));
        }
    const auto flow = town::drainHeightfield({n,n},height);
    std::vector<float> depth(n*n);
    for (std::size_t i=0; i<depth.size(); ++i) {
        const auto next = flow.downstream[i];
        if (next == town::Drainage::kOutlet) continue;
        const float grade = std::max(0.f,(height[i]-height[next])/float(kPitch));
        const float power = std::sqrt(float(flow.catchment[i]-1)) * std::sqrt(grade);
        depth[i] = 92.f * power / (power + 5.5f);
    }

    incision.resize(n*n);
    for (int z=1; z<n-1; ++z)
        for (int x=1; x<n-1; ++x) {
            const int i=z*n+x;
            const float neighbours = depth[i-n]+depth[i+n]+depth[i-1]+depth[i+1];
            const float radius = float(kPitch)*glm::length(glm::vec2(x-n/2,z-n/2));
            const float mask = glm::smoothstep(165.f,420.f,height[i]) * glm::smoothstep(80.f,300.f,radius)
                             * (1.f-glm::smoothstep(3700.f,4700.f,radius));
            incision[i] = mask * (.52f*depth[i]+.12f*neighbours);
        }
}

void Island::placeMassif() {
    if (massif_.placed) return;
    Rng random(rng::hash(seed_, 0x138));
    const auto inland = -beachDir_;
    const glm::dvec2 across(-inland.y, inland.x);
    double best = std::numeric_limits<double>::infinity();
    Massif chosen;
    for (int i = 0; i < 32; ++i) {
        const double depth = random.uniform(-0.15f, 0.40f);
        const double offset = random.uniform(-0.55f, 0.55f);
        const auto summit = mainCentre_ + mainlandRadius_ * (depth * inland + offset * across);
        const double reach = Massif::kReach;
        if (mainShore(summit) < reach + 1000.0 || glm::length(summit) < 19000.0) continue;
        for (const auto direction : {inland, -inland, across, -across}) {
            const auto valley = summit + reach * direction;
            if (mainShore(valley) < 1800.0) continue;
            const double floor = height(valley);
            const double base = height(summit);
            if (floor < 8.0 || floor > 240.0 || base > 400.0) continue;
            const double grade = std::abs(height(valley - 200.0 * direction) - floor) / 200.0;
            if (grade > 0.2) continue;
            const double score = floor + 0.35 * base + 300.0 * grade;
            if (score >= best) continue;
            best = score;
            chosen = {summit, valley, direction, true};
        }
    }
    if (chosen.placed) chosen.erode(seed_);
    massif_ = std::move(chosen);
}

}                      
