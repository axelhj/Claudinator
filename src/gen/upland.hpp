#pragma once

#include "terrain_massif.hpp"
#include "mountain_belts.hpp"
#include "geography.hpp"

namespace gen::upland {

struct Habitat {
    double treeline,tundra,pine,woods=1.,slopeForest=0.;
    double cover(double density) const { return std::min(.94,woods*density); }

    double canopy(double grade,double grove) const {
        const double cones=glm::smoothstep(.2,.62,pine)*(.62+.23*grove);
        const double flanks=slopeForest*glm::smoothstep(-.61,.12,grove)*(.54+.21*grove);
        return treeline*std::max(cones,flanks)*(1.-glm::smoothstep(.48,.8,grade));
    }
};

inline Habitat habitat(const auto& land,glm::dvec2 p,double h) {
    if (!land.regional())
        return {1.-(land.jungle() ? glm::smoothstep(850.,1150.,h) : glm::smoothstep(540.,810.,h)),0.,0.};
    const auto woods=terrain::geography::at(land.seed(),p).woods;
    if (h<=80.) return {1.,0.,0.,woods};
    const auto fields=terrain::belts::sample(land.seed(),p,land.shore(p),0.,0.);
    // Give sheltered passes a continuous stand beside the road. Keep
    // isolated cones wooded even in the more open highland provinces.
    const double flanks=glm::smoothstep(.58,1.14,woods)*glm::smoothstep(320.,510.,h);
    return {1.-glm::smoothstep(972.,1150.,h),fields.cold*glm::smoothstep(80.,275.,h),fields.pine,woods,flanks};
}

// Keep an open belt of stunted trees above the continuous forest. Reuse
// its groves, rain and clearings at every LOD, including the horizon tint.
inline double stands(double height,double grade,double grove,double rain,double clearing) {
    const double belt=glm::smoothstep(475.,775.,height)*
        (1.-glm::smoothstep(955.,double(terrain::kAlpineGrassLimit),height));
    const double shelter=1.-glm::smoothstep(.38,.76,grade);
    const double patches=glm::smoothstep(-.075,.23,grove+.14*rain);
    const double canopy=glm::mix(.28,.61,glm::smoothstep(-.39,.38,rain));
    return belt*shelter*patches*canopy*(1.-.86*clearing);
}

inline float stature(float height) {
    return 1.f-.38f*glm::smoothstep(615.f,1100.f,height);
}

// Thin tufts gradually through exposed ground. Individual blades carry
// a signed grade in eleven bits, so their steepest face must stay below .5.
inline float tufts(float height,float edge,glm::vec2 grade) {
    const float meadow=edge<=.32f ? 1.f : 0.f;
    if (height<=260.f) return meadow;
    const float incline=std::max(.72f*edge,glm::length(grade));
    const float slope=1.f-glm::smoothstep(.245f,.495f,incline);
    const float soil=1.f-glm::smoothstep(990.f,terrain::kAlpineGrassLimit,height);
    return soil*glm::mix(meadow,slope,glm::smoothstep(260.f,560.f,height));
}

}
