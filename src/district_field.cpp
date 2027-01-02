#include "district_field.hpp"
#include "rng.hpp"
#include "layout.hpp"

#include <algorithm>
#include <cmath>

namespace town {

grid::Zone districtZone(District district) {
    switch (district) {
        case District::Downtown: return grid::Zone::Downtown;
        case District::Midtown: case District::Commercial: return grid::Zone::Office;
        case District::Industrial: case District::Docks: return grid::Zone::Industrial;
        case District::InnerResidential: case District::Upscale: case District::Suburb: return grid::Zone::Residential;
        default: return grid::Zone::Rural;
    }
}

DistrictField::DistrictField(const MetroLayout& layout,const DistrictTile& tile)
    :centre_(layoutCentre(tile.cell)) {
    const auto& city=layout.metros()[tile.metro];
    const auto root=layoutAt(city.centre);
    // Derive shape from geography, never from a city's index in the
    // currently loaded window. Match the same anchor from either side.
    for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
        const auto cell=tile.cell+glm::ivec2(x,z);
        const auto* t=(x||z) ? layout.tile(cell) : &tile;
        if (!t || t->metro!=tile.metro) continue;
        Rng r(rng::hash(0xDB107,root.x,root.y,cell.x,cell.y));
        const glm::dvec2 jitter{r.uniform(-.255f,.255f),r.uniform(-.255f,.255f)};
        auto offset=glm::dvec2(x,z)+jitter;
        const bool core=t->use==District::Downtown;
        if (core) {
            for (const auto p:city.centres) if (layoutAt(p)==cell)
                offset=glm::dvec2(x,z)+glm::clamp((p-layoutCentre(cell))/kLayoutSize,-.255,.255);
        }
        const bool compact=rng::hash(0xD357,root.x,root.y,cell.x,cell.y)%2==0;
        anchors_[count_++]={offset,t->use,compact,core ? 1.48f : r.uniform(.71f,1.26f)};
    }
}

DistrictMix DistrictField::sample(glm::dvec2 p) const {
    // Smooth, compact weights. Even at maximum displacement, the support
    // ends before any anchor outside this 3x3 neighbourhood could contribute.
    constexpr double radius=1.16;
    const auto local=(p-centre_)/kLayoutSize;
    const auto at=p/965.;
    const glm::dvec2 warp{noise::gradient(0x41C7,at),noise::gradient(0x8531,at)};
    const auto q=local+.059*glm::clamp(warp,-1.,1.);
    DistrictMix mix{};
    float sum=0.f,compact=0.f;
    for (int i=0;i<count_;++i) {
        const auto& anchor=anchors_[i];
        const auto d=q-anchor.offset;
        const float u=float(1.-glm::dot(d,d)/(radius*radius));
        if (u<=0.f) continue;
        const float w=u*u*u*anchor.gain;
        mix.weights[std::size_t(anchor.use)]+=w;
        sum+=w;
        if (anchor.compact) compact+=w;
    }
    const auto best=std::max_element(mix.weights.begin(),mix.weights.end());
    mix.dominant=District(best-mix.weights.begin());
    mix.compact=2.f*compact>sum;
    // Downtown, midtown, shopping streets, flats and greener suburbs all
    // feed the same continuous mask. No extra per-pixel shader work.
    constexpr std::array<float,std::size_t(District::Count)> density{
        0.f,.67f,.54f,.50f,.42f,.13f,.106f,.31f,.29f,.19f,.05f};
    for (std::size_t k=0;k<mix.weights.size();++k) {
        mix.weights[k]/=sum;
        mix.intensity+=density[k]*mix.weights[k];
    }
    mix.intensity*=.82f+.18f*glm::smoothstep(.12f,1.1f,sum);
    return mix;
}

District MetroLayout::district(glm::dvec2 p) const {
    const auto* t=tile(layoutAt(p));
    if (!t || builtCoverage(p)<=.05f) return District::Rural;
    return DistrictField(*this,*t).sample(p).dominant;
}

}
