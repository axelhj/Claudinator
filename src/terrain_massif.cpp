#include "terrain.hpp"
#include "drainage.hpp"

#include <algorithm>
#include <limits>

namespace terrain {

// Solve runoff once in the mountain's own frame. All terrain resolutions
// and collision queries then sample the same continuous incision field.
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
    // Shoulders collapse into the channel. Leave the low apron untouched.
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
