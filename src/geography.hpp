#pragma once

#include "noise.hpp"
#include "rng.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace terrain::geography {

// Relative weights, not percentages. Local soils, slopes and weather
// still decide where a field can be planted or a particular tree grows.
struct Profile {
    double cities,farms,wild,mountains,plains,cliffs,hills,woods,pines,palms;
};
inline constexpr std::array<Profile,5> profiles{{
    // cities farms  wild  mtns plains cliffs hills woods pine  palm
    {  1.24, 1.78,  .34,  .43, 1.74,  .38,  .54,  .72, .58, 1.05}, // croplands
    {   .41,  .53, 1.62, 1.59,  .34, 1.68, 1.48, 1.21, 1.41, .05}, // upland wilderness
    {  1.65, 1.18,  .62,  .53, 1.19,  .45,  .68,  .83, .32, 1.96}, // settled coasts
    {   .65,  .77, 1.38, 1.14,  .62,  .88, 1.66, 1.65, 1.31, .68}, // forested hills
    {  1.05, 1.39,  .81, 1.31,  .86, 1.61,  .69,  .44, .54, 1.12}  // open highlands
}};

using Point=glm::dvec2;
struct Areas {
    std::uint64_t seed;
    std::array<Point,5> sites;

    explicit Areas(std::uint64_t key) : seed(key) {
        Rng r(rng::hash(key,0xF176));
        const double turn=r.uniform(-3.14f,3.14f);
        sites[0]={r.uniform(-.75f,.75f),r.uniform(-.75f,.75f)};
        for (int i=1;i<=4;++i) {
            const double a=turn+1.570796327*i+r.uniform(-.35f,.35f);
            sites[i]=Point(std::sin(a),std::cos(a))*double(r.uniform(2.6f,4.7f));
        }
        for (int i=4;i>0;--i) std::swap(sites[i],sites[r.below(i+1)]);
    }
};

inline Profile at(std::uint64_t seed,Point p) {
    // All five regions cross province boundaries. Warp the watersheds
    // and blend overlapping neighbours, including at a three-way join.
    static thread_local Areas areas(seed);
    if (areas.seed!=seed) areas=Areas(seed);
    auto q=p/1800000.;
    const auto salt=rng::hash(seed,0x59F2);
    q+=Point(noise::gradient(salt,q*.83),noise::gradient(salt+1,q*.68))*.48;
    std::array<double,5> distance;
    double nearest=1.e30;
    for (int i=0;i<5;++i) {
        const auto d=q-areas.sites[i];
        nearest=std::min(nearest,distance[i]=glm::dot(d,d));
    }
    Profile result{};
    double sum=0.;
    for (int i=0;i<5;++i) {
        const double w=1.-glm::smoothstep(0.,2.55,distance[i]-nearest);
        if (w<=0.) continue;
        const auto& a=profiles[i];
        result.cities+=w*a.cities;
        result.farms+=w*a.farms;
        result.wild+=w*a.wild;
        result.mountains+=w*a.mountains;
        result.plains+=w*a.plains;
        result.cliffs+=w*a.cliffs;
        result.hills+=w*a.hills;
        result.woods+=w*a.woods;
        result.pines+=w*a.pines;
        result.palms+=w*a.palms;
        sum+=w;
    }
    if (sum==1.) return result;
    return {result.cities/sum,result.farms/sum,result.wild/sum,result.mountains/sum,result.plains/sum,
            result.cliffs/sum,result.hills/sum,result.woods/sum,result.pines/sum,result.palms/sum};
}

// The higher wooded slopes favour pines even in broadleaf country.
// Use the same rule for individual trees and the distant canopy.
inline float conifers(float base,float elevation,double weight) {
    const auto blend=glm::smoothstep(425.f,785.f,elevation);
    return glm::clamp(base*glm::mix(float(weight),1.f,blend),.02f,.975f);
}

}
