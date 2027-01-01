#pragma once

#include "province_survey.hpp"
#include "noise.hpp"
#include "geography.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace town::province {

// Select the few broad plains once per continent. Site them on dry
// lowlands from the same first survey that places towns and runways.
// No neighbouring province or arrival order can spend another slot.
class Plains {
public:
    struct Plain {
        Key key;
        Point at,axis;
        double reach,height;
        std::optional<std::uint64_t> city;
        double weight(Point p) const {
            const auto v=(p-at)/reach;
            if (glm::dot(v,v)>=1.) return 0.;
            const auto u=glm::dot(v,axis),w=v.x*axis.y-v.y*axis.x;
            const double turn=w+.072*std::sin(u*5.)+.04*std::sin(7.*u+3.*w);
            const double distance=std::sqrt(u*u+1.65*turn*turn);
            return (1.-glm::smoothstep(.48,.97,distance))*(1.-glm::smoothstep(.84,1.,glm::dot(v,v)));
        }
    };
    static constexpr int limit=5,cityLimit=2;
    std::span<const Plain> all() const { return {chosen_.data(),count_}; }
    explicit Plains(const terrain::Island& land);

private:
    std::array<Plain,limit> chosen_{};
    std::size_t count_=0;
};

inline Plains::Plains(const terrain::Island& land) {
    Rng pick(rng::hash(land.seed(),0x41B97));
    const auto urbanTarget=pick.range(1,cityLimit);
    int urban=0,rural=0;
    for (int attempt=0;(attempt<360 || (!urban && attempt<800)) && count_<limit;++attempt) {
        const Key key{pick.range(-29,29),pick.range(-29,29)};
        const auto middle=centre(key);
        if (land.shore(middle)<105000.) continue;
        // Prefer cropland basins without consuming another regional slot.
        const auto suitability=terrain::geography::at(land.seed(),middle).plains;
        if (urban && attempt<180 && Rng(rng::hash(land.seed(),0x41B98,key.x,key.y)).uniform()>suitability*.64) continue;
        if (std::any_of(all().begin(),all().end(),[&](const auto& other) {
            return glm::distance(middle,other.at)<900000.;
        })) continue;

        const auto site=survey(land,key,false);
        const auto large=std::find_if(site.settlements.begin(),site.settlements.end(),
                                      [](const auto& s){return s.population>=60000;});
        const bool city=large!=site.settlements.end() && urban<urbanTarget;
        if (!city && rural>=limit-urbanTarget) continue;
        Rng r(rng::hash(site.id,0xF1A7));
        const auto at=city ? large->centre : middle+Point{r.uniform(-48000.f,48000.f),r.uniform(-48000.f,48000.f)};
        const auto delta=glm::abs(at-middle);
        const auto reach=std::min(double(r.uniform(27000.f,43000.f)),span*.5-std::max(delta.x,delta.y)-7200.);
        if (reach<22000. || land.shore(at)<reach+9000.) continue;
        if (std::any_of(site.settlements.begin(),site.settlements.end(),[&](const auto& s) {
            if (city && s.id==large->id) return false;
            return s.population>=12500 && glm::distance(at,s.centre)<reach+s.bypass.radius;
        })) continue;

        // Avoid a level clearing in a mountain range. Leave the long
        // folds in the terrain where a broad basin would need a cliff.
        const double h=land.ground(at);
        if (h<15. || h>400.) continue;
        bool suitable=true;
        for (int j=-3;j<=3 && suitable;++j) for (int i=-3;i<=3;++i) {
            if (i*i+j*j>10) continue;
            const auto p=at+Point(i,j)*(reach/3.);
            if (std::abs(land.ground(p)-h)>200. || land.shore(p)<4000.) { suitable=false; break; }
        }
        if (!suitable) continue;
        const double angle=r.uniform(-3.14f,3.14f);
        Plain plain{key,at,{std::sin(angle),std::cos(angle)},reach,h,{}};
        if (city) { plain.city=large->id; ++urban; }
        else ++rural;
        chosen_[count_++]=plain;
    }
}

}
