#pragma once

#include "grid.hpp"
#include "noise.hpp"

#include <glm/glm.hpp>

#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>

namespace terrain {

                                                                          
                                                                               
class ReliefMask {
public:
    void protect(glm::dvec2 lo, glm::dvec2 hi) {
        const auto first = glm::ivec2(glm::floor(lo / kPitch)), last = glm::ivec2(glm::floor(hi / kPitch));
        for (int z = first.y; z <= last.y; ++z)
            for (int x = first.x; x <= last.x; ++x) protected_.insert(grid::pack(x, z));
    }

    // Cache the distance at shared corners once per surveyed window.
    // The interpolated shoulders cross cell borders without a step.
    void shapeShoulders(std::uint64_t seed) {
        seed_=rng::hash(seed,0xF017);
        constexpr int radius=4;
        for (auto id:protected_) {
            const int x=int(std::uint32_t(id>>32)),z=int(std::uint32_t(id));
            for (int j=-radius;j<=radius;++j) for (int i=-radius;i<=radius;++i) {
                const auto distance=[](int a,int b) {
                    const float u=float(std::max({-a,a-1,0})),v=float(std::max({-b,b-1,0}));
                    return std::sqrt(u*u+v*v);
                };
                const glm::vec4 d(distance(i,j),distance(i+1,j),distance(i,j+1),distance(i+1,j+1));
                auto& item=slopes_.try_emplace(grid::pack(x+i,z+j),float(radius)).first->second;
                item=glm::min(item,d);
            }
        }
        protected_.clear();
    }

    double weight(glm::dvec2 p) const {
        if (!slopes_.empty()) {
            const auto q=p/kPitch;
            const auto cell=glm::ivec2(glm::floor(q));
            const auto it=slopes_.find(grid::pack(cell.x,cell.y));
            if (it==slopes_.end()) return 1.;
            const auto t=glm::fract(q);
            const auto h=glm::dvec4(it->second);
            const double d=glm::mix(glm::mix(h.x,h.y,t.x),glm::mix(h.z,h.w,t.x),t.y);
            if (d<=0. || d>=4.) return d<=0. ? 0. : 1.;
            const auto width=3.+noise::gradient(seed_,q/4.);
            return glm::smoothstep(0.,width,d);
        }
        if (protected_.empty()) return 0.0;
        const glm::ivec2 centre(glm::floor(p / kPitch));
        if (protected_.contains(grid::pack(centre.x, centre.y))) return 0.0;
        double distance2 = kPitch * kPitch;
        for (int z = -1; z <= 1; ++z)
            for (int x = -1; x <= 1; ++x) {
                if (x == 0 && z == 0) continue;
                const auto cell = centre + glm::ivec2(x, z);
                if (!protected_.contains(grid::pack(cell.x, cell.y))) continue;
                const auto mid = (glm::dvec2(cell) + 0.5) * kPitch;
                const auto d = glm::max(glm::abs(p - mid) - kPitch * 0.5, 0.0);
                distance2 = std::min(distance2, glm::dot(d, d));
            }
        return glm::smoothstep(0.0, kPitch * kPitch, distance2);
    }

private:
    static constexpr double kPitch = 1024.0;
    std::unordered_set<std::uint64_t> protected_;
    std::unordered_map<std::uint64_t,glm::vec4> slopes_;
    std::uint64_t seed_=0;
};

                                                                            
                                                                         


inline double ravine(std::uint64_t seed, glm::dvec2 local) {
    const double warp = 91.*noise::gradient(seed,local/glm::dvec2(850.,710.));
    const auto uv = glm::dvec2((local.x+warp)/330.,local.y/1560.);
    const double trunk = noise::gradient(seed+1,uv);
    const double branch = noise::gradient(seed+2,uv*glm::dvec2(2.4,1.7));
    const double d = std::min(std::abs(trunk),.08+std::abs(trunk+.34*branch));
    return 1.-glm::smoothstep(.0,.32,d);
}

inline double ridgeHeight(std::uint64_t seed, glm::dvec2 p, glm::dvec2 a, glm::dvec2 b,
                          double width, double scale) {
    const glm::dvec2 axis = b - a;
    const double length = glm::length(axis);
    const glm::dvec2 along = axis / length, across(-along.y, along.x);
    const glm::dvec2 local(glm::dot(p - a, along), glm::dot(p - a, across));
    const double t = glm::clamp(local.x / length, 0.0, 1.0);
    const double taper = glm::smoothstep(0.0, 0.26, t) * glm::smoothstep(0.0, 0.26, 1.0 - t);
    const double foothill = noise::fbm(rng::hash(seed, 0xA552), p / 2450.0, 3);
    if (taper <= 0.0) return 52.0 + 29.0 * foothill;
    const double offset = 0.38 * width * taper * std::sin(5.1 * t + a.x / 3900.0);
    const double slow = noise::fbm(rng::hash(seed, 0xA553), p / 2600.0, 2);
    const double d = (local.y - offset - 170.0 * slow) / width;
    const double flank = glm::mix(0.78, 1.45, glm::smoothstep(-0.25, 0.25, d));
    const double shoulder = d / flank;
    const double crest = std::exp(-shoulder * shoulder) * taper;
    if (crest <= 0.002) return 52.0 + 29.0 * foothill;
    const double aSaddle = (t - 0.38) / 0.075, bSaddle = (t - 0.73) / 0.09;
    const double saddle = 1.0 - 0.40 * std::exp(-aSaddle * aSaddle) - 0.32 * std::exp(-bSaddle * bSaddle);
    const double ribs = noise::ridged(rng::hash(seed, 0xA554), glm::dvec2(local.x / 690.0, local.y / 2400.0), 3);

    const double bed = crest + .036 * (ribs - .55) + .05 * slow;
    const double scarp = glm::smoothstep(.36, .59, bed) * (1. - glm::smoothstep(.63, .92, bed));
    const double top = 470. + 120. * slow + 105. * ribs + 115. * scarp + 64. * std::max(0., ribs - .63);
    const double cut = 53. * ravine(seed+0xA555,local) * (1.-glm::smoothstep(.65,.97,crest));
    return 52.0 + 29.0 * foothill + glm::smoothstep(0.002, 0.018, crest) * crest * saddle * scale * (top-cut);
}

}                      
