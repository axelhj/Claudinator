#pragma once

#include "continental_villages.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace town {

// A motorway survey naturally favours valley bottoms. A city can stand
// further up the valley side, joined to that road by a graded spur.
// Test sites before adding a city, while the land still has the same
// surface used for the continental road alignment.
struct HillsideSite {
    glm::dvec2 point{};
    double score=0.;

    static HillsideSite survey(const Plan& plan,glm::dvec2 anchor) {
        HillsideSite best;
        const auto& land=plan.island();
        const auto height=land.height(anchor);
        const auto cell=layoutAt(anchor);
        Rng random(rng::hash(land.seed(),0x41BC,cell.x,cell.y));
        constexpr double turn=2.399963229728653;
        const double phase=random.uniform(0.f,6.2831853f);
        for (int j=0;j<=19;++j) {
            const double a=phase+turn*j;
            const double radius=j==0 ? 0. : 1080.+300.*j;
            const auto p=anchor+glm::dvec2(std::cos(a),std::sin(a))*radius;
            const double y=land.height(p);
            if (y<152. || y>765. || std::abs(y-height)>.072*radius ||
                land.shore(p)<2600. || land.massif().reserves(p,kLayoutSize) ||
                !continentalRoadClear(plan,p,210.)) continue;
            const auto slope=slopeAt(land,p);
            if (slope<.008 || slope>.076) continue;
            // Keep a useful belt of gently sloping ground on both sides
            // of the summit. Isolated crags would strand their streets.
            double low=y,high=y;
            for (const auto offset:{glm::dvec2(740.,0.),{-740.,0.},{0.,740.},{0.,-740.}}) {
                const auto h=land.height(p+offset);
                low=std::min(low,h);
                high=std::max(high,h);
            }
            const double rise=high-low;
            if (rise<23. || rise>139.) continue;
            const double score=1.3*glm::smoothstep(165.,390.,y)+
                .75*glm::smoothstep(23.,76.,rise)+.50*glm::smoothstep(.008,.04,slope)-radius*.00003;
            if (score>best.score) best={p,score};
        }
        return best;
    }
};

// Retain the first two cities and most regional centres by the through
// road. Four of the first sixteen alternate sites may gain a hillside spur.
using RegionalHints=std::array<std::optional<glm::dvec2>,16>;

} // namespace town
