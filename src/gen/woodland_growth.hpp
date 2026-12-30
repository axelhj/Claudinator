#pragma once

#include "gen/plants.hpp"
#include "grid.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace gen::woodland {

// Accumulate the trees which survived road, plot and water clearance.
// The first channel measures overlapping drip lines, the second is just
// the conifer contribution. A lone ornamental tree produces no thicket.
class Understory {
    static constexpr int pitch=4, side=int(grid::kCellSize)/pitch+1;
    std::vector<glm::vec2> field_;
    bool jungle_;
public:
    explicit Understory(const std::vector<Plant>& standing,bool jungle) : jungle_(jungle) {
        int count=0;
        for (const auto& t:standing) if (hasImpostor(t.model) && ++count==3) break;
        if (count<3) return;
        field_.resize(side*side,glm::vec2(0));
        for (const auto& t:standing) {
            if (!hasImpostor(t.model)) continue;
            const auto root=glm::vec2(t.pos.x,t.pos.z)/float(pitch);
            const bool grand=t.model==Model::GrandHardwood || t.model==Model::GrandPine;
            const float radius=(grand ? 15.5f : 11.6f)*glm::clamp(.65f+.35f*t.scale,.68f,1.3f)/pitch;
            const float inv=1.f/(radius*radius);
            const auto lo=glm::max(glm::ivec2(root-radius),glm::ivec2(0));
            const auto hi=glm::min(glm::ivec2(root+radius),glm::ivec2(side-1));
            const glm::vec2 mask(1.f,pine(t.model) ? 1.f : 0.f);
            for (int j=lo.y;j<=hi.y;++j) for (int i=lo.x;i<=hi.x;++i) {
                const auto d=root-glm::vec2(i,j);
                field_[j*side+i]+=mask*std::max(0.f,1.f-inv*glm::dot(d,d));
            }
        }
    }

    glm::vec2 shade(glm::vec2 p) const {
        if (field_.empty()) return {};
        const auto q=p/float(pitch);
        const auto k=glm::clamp(glm::ivec2(q),glm::ivec2(0),glm::ivec2(side-2));
        const auto t=glm::clamp(q-glm::vec2(k),0.f,1.f);
        const auto* row=field_.data()+k.y*side+k.x;
        const auto cover=glm::mix(glm::mix(row[0],row[1],t.x),glm::mix(row[side],row[side+1],t.x),t.y);
        return {glm::smoothstep(.97f,2.83f,cover.x),cover.y/std::max(.01f,cover.x)};
    }

    enum class Layer { Grass, Soil, Plant, Glade };
    // Small leaf-coloured tufts among taller drifts. Expose scattered
    // patches of the forest floor without reducing open meadow coverage.
    static void glade(Plant& grass,Rng r,float patch,float clumps) {
        const float growth=glm::smoothstep(-.34f,.36f,clumps+.52f*patch);
        const float h=r.uniform(.48f,1.28f)*(.62f+.79f*growth);
        grass.scale=std::min(3.35f,h*grass.scale);
        const auto straw=glm::vec3(1.37f,1.12f,.89f);
        const auto leaf=glm::vec3(.76f,1.19f,1.26f);
        grass.tint*=glm::mix(straw,leaf,.67f*growth+.33f*r.uniform());
    }

    Layer scatter(std::vector<Plant>& out,Rng r,glm::vec3 at,glm::vec2 slope,
               float patch,float clumps,float damp) const {
        const auto cover=shade({at.x,at.z});
        if (cover.x<=0.f) return Layer::Grass;
        const float wet=glm::smoothstep(-.4f,.56f,patch+.54f*damp+.22f*clumps);
        const float drift=glm::smoothstep(-.21f,.31f,clumps+.37f*patch);
        const float wood=cover.x*(.021f+.044f*cover.y);
        const float leaf=cover.x*(.045f+.27f*drift+.063f*wet)*(jungle_ ? 1.38f : 1.f);
        const float u=r.uniform();
        if (u>=wood+leaf) {
            // Between the tall drifts on the darkest patches, expose the
            // moss and fallen needles instead of another wall of cut grass.
            const float bare=cover.x*(.21f+.51f*cover.y)*(1.f-.91f*drift);
            if (r.chance(bare)) return Layer::Soil;
            return r.chance(cover.x) ? Layer::Glade : Layer::Grass;
        }
        const auto p=[&](Model m,float scale,glm::vec3 color,float yaw) {
            out.push_back({m,at,yaw,scale,color*r.uniform(.81f,1.12f)});
        };
        const float yaw=r.uniform(0.f,6.2831853f);
        if (u<wood) {
            const bool cone=r.chance(.79f*cover.y);
            // Along a contour, with some freedom on gentler slopes.
            float angle=yaw;
            const auto grade=glm::length(slope);
            if (grade>.033f)
                angle=std::atan2(slope.x,slope.y)+r.uniform(-.031f,.031f)/grade+(r.chance(.5f) ? 3.14159265f : 0.f);
            p(cone ? Model::PineLitter : Model::Brushwood,r.uniform(.62f,1.26f),glm::vec3(1.f),angle);
        } else {
            const auto green=glm::mix(glm::vec3(1.34f,1.04f,.71f),glm::vec3(.69f,1.03f,1.18f),wet);
            const float size=r.uniform(.60f,1.14f)*(.81f+.25f*drift);
            const float type=r.uniform();
            if (jungle_ && type<.41f+.16f*wet)
                p(r.chance(.089f) ? Model::Heliconia : Model::ElephantEar,size*1.36f,green,yaw);
            else if (!jungle_ && type<.019f+.085f*glm::smoothstep(.20f,.51f,patch-clumps))
                p(Model::Wildflower,size,glm::vec3(1.f),yaw);
            else if (type<(jungle_ ? .69f : .19f)+.23f*wet)
                p(Model::Bracken,size*(jungle_ ? 1.46f : 1.f),green,yaw);
            else
                p(Model::WoodGrass,size,green,yaw);
        }
        return Layer::Plant;
    }
};

} // namespace gen::woodland
