#include "gen/props.hpp"

#include "gen/car.hpp"
#include "gen/cell.hpp"
#include "gen/plant_parts.hpp"
#include "gen/rural.hpp"

#include <algorithm>
#include <cmath>

namespace gen {

std::vector<Vertex> propMesh(Model model, int lod) {
    std::vector<Vertex> out;
    MeshBuilder m(out);
    constexpr Surface red{Material::TrimPaint,{.78f,.045f,.017f}};
    constexpr Surface green{Material::TrimPaint,{.054f,.19f,.12f}};
    constexpr Surface metal{Material::Aluminum,{.38f,.42f,.45f}};
    constexpr Surface black{Material::Rubber,{.12f,.135f,.16f}};
    constexpr Surface oak{Material::TrimPaint,{.5f,.28f,.13f}};
    constexpr Surface straw{Material::Cloth,{.86f,.58f,.21f}};
    const auto box = [&](Surface finish, glm::vec3 centre, glm::vec3 half) {
        m.surface = finish;
        m.box(centre,half);
    };
    const auto drum = [&](Surface finish, float x, float y, float radius, float height) {
        m.surface = finish;
        m.cylinder({x,y,0},radius,height,lod ? 6 : 12,true);
    };
    switch (model) {
        case Model::Mailbox:
            box(oak,{0,.5f,-.09f},{.054f,.57f,.055f});
            box(oak,{0,.92f,0},{.072f,.051f,.29f});
            box(green,{0,1.08f,0},{.14f,.13f,.26f});
            if (!lod) {
                box(metal,{0,1.08f,.262f},{.13f,.12f,.014f});
                box(black,{0,1.14f,.28f},{.05f,.015f,.02f});
                box(red,{.15f,1.2f,.09f},{.012f,.14f,.016f});
                box(red,{.15f,1.32f,.14f},{.014f,.04f,.05f});
            }
            break;
        case Model::Hydrant:
            drum(red,0,-.08f,.145f,.86f);
            drum(red,0,.7f,.18f,.065f);
            m.cone({0,.765f,0},.17f,.13f,lod ? 6 : 12);
            box(red,{0,.5f,0},{.261f,.083f,.09f});
            if (!lod) {
                drum(metal,0,.85f,.06f,.09f);
                drum(red,0,.05f,.183f,.07f);
                for (float x : {-.26f,.26f}) box(metal,{x,.5f,0},{.033f,.067f,.065f});
                box(black,{0,.37f,.15f},{.09f,.09f,.04f});
            }
            break;
        case Model::Bin:
            box(green,{0,.51f,0},{.29f,.43f,.31f});
            box(black,{0,.963f,0},{.32f,.04f,.34f});
            for (float x : {-.24f,.24f}) box(black,{x,.1f,-.24f},{.055f,.1f,.1f});
            if (!lod) box(metal,{0,.69f,.31f},{.105f,.06f,.012f});
            break;
        case Model::Cabinet:
            box(metal,{0,.6f,0},{.48f,.64f,.28f});
            box(green,{0,1.26f,0},{.51f,.043f,.31f});
            if (!lod) {
                box(black,{0,.62f,.282f},{.008f,.59f,.006f});
                for (int i = 0; i < 5; ++i) box(black,{-.235f,.21f+i*.054f,.285f},{.16f,.011f,.01f});
                box(red,{.23f,.97f,.285f},{.06f,.08f,.01f});
            }
            break;
        case Model::Pallet:
            if (lod) box(oak,{0,.23f,0},{.6f,.24f,.5f});
            else for (int j = 0; j < 3; ++j) {
                for (float x : {-.48f,0.f,.48f}) box(oak,{x,.052f+j*.14f,0},{.055f,.052f,.5f});
                for (int k = 0; k < 6; ++k)
                    box(oak,{0,.122f+j*.14f,-.43f+k*.172f},{.6f,.019f,.068f});
            }
            break;
        case Model::Barrels:
            for (float x : {-.32f,.32f}) {
                drum(x > 0 ? red : green,x,-.04f,.28f,.94f);
                if (!lod) for (float h : {.18f,.68f,.89f}) drum(metal,x,h,.295f,.028f);
            }
            break;
        case Model::Bales:
            for (int i = 0; i < 3; ++i) {
                const float y = i == 2 ? .99f : .31f, x = i == 2 ? 0.f : (i ? .88f : -.88f);
                box(straw,{x,y,0},{.855f,.34f,.51f});
                if (!lod) for (float dx : {-.5f,.5f}) box(oak,{x+dx,y,0},{.017f,.347f,.516f});
            }
            break;
        case Model::Trough:
            for (float x : {-.65f,.65f}) box(oak,{x,.17f,0},{.1f,.2f,.42f});
            box(metal,{0,.47f,0},{1.05f,.24f,.41f});
            box({Material::TrimPaint,{.11f,.26f,.32f}},{0,.71f,0},{.99f,.01f,.36f});
            break;
        case Model::Timber:
            for (int row = 0; row < 3; ++row)
                for (int i = 0; i < 4-row; ++i) {
                    const glm::vec3 c(0,.15f+.31f*row,(i-1.5f+row*.5f)*.38f);
                    plant::tube(out,c-glm::vec3(1.35f,0,0),c+glm::vec3(1.35f,0,0),.19f,.18f,lod ? 5 : 9,
                                {Material::Bark,{.55f,.4f,.3f},0});
                    for (float x : {-1.35f,1.35f}) box(oak,c+glm::vec3(x,0,0),{.012f,.129f,.129f});
                }
            break;
        case Model::Planter: {
            drum(oak,0,-.02f,.27f,.43f);
            drum(red,0,.38f,.3f,.065f);
            Rng r(0xB100);
            const glm::vec3 at(0,.57f,0);
            plant::blob(out,at,{.35f,.25f,.35f},0,.19f,r,at,{Material::Hedge,{1.f,.9f,.8f}});
            if (!lod) for (int i = 0; i < 9; ++i) {
                const float a = i*2.4f, radius = .09f+.018f*i;
                const auto tip = at+glm::vec3(std::cos(a)*radius,.25f-.4f*radius,std::sin(a)*radius);
                plant::blob(out,tip,{.066f,.052f,.066f},0,.09f,r,at,{Material::TrimPaint,{1,.24f,.38f}});
            }
            break;
        }
        default: break;
    }
    return out;
}

void placeProps(std::vector<Plant>& plants, const town::Plan& plan, grid::CellCoord cell,
                const std::vector<Placement>& buildings, const std::vector<const town::Road*>& roads) {
    const auto origin = grid::cellOrigin(cell);
    const auto put = [&](Model m, glm::dvec2 p, glm::dvec2 face, float radius) {
        if (grid::cellAt(p.x,p.y) != cell || plan.waterReserved(p,radius)) return;
        const glm::vec2 at(p-origin);
        for (const auto& b : buildings) {
            const auto d = at-b.centre;
            const glm::vec2 local(glm::dot(d,glm::vec2(b.forward.y,-b.forward.x)),glm::dot(d,b.forward));
            if (glm::distance(local,glm::clamp(local,b.footprint.min,b.footprint.max)) < radius+.2f) return;
        }
        for (const auto* road : roads)
            for (std::size_t k = 1; k < road->pts.size(); ++k)
                if (town::segmentDistance(p,road->pts[k-1],road->pts[k]) < road->halfCorridor()+radius) return;
        for (const auto& t : plants) {
            const float size = isCar(t.model) ? 2.6f : t.model == Model::Bench ? 1.f : .53f;
            if (glm::distance(at,glm::vec2(t.pos.x,t.pos.z)) < radius+size) return;
        }
        const float h = float(plan.island().ground(p));
        if (h < kMinPadGround) return;
        plants.push_back({m,{at.x,h,at.y},float(std::atan2(face.x,face.y)),1.f,glm::vec3(1.f)});
    };
    const auto plots = plan.plotsAt(cell);
    for (const auto& ref : plots.plots) {
        const auto& plot = *ref.plot;
        if (plot.square || plot.parking != town::ParkingUse::None || plot.size.x < 6) continue;
        Rng r(rng::hash(plot.seed,0xF017));
        const auto f = plot.front, right = plot.right()*(r.chance(.5f) ? 1. : -1.);
        const auto front = plot.centre+f*(plot.size.y*.5);
        if (plot.zone == grid::Zone::Residential) {
            if (r.chance(.74f)) put(Model::Mailbox,front+right*1.22-f*.18,f,.22f);
            if (r.chance(.29f)) put(Model::Bin,front-right*1.95-f*1.12,f,.48f);
            if (r.chance(.34f)) put(Model::Planter,front+right*2.35-f*1.48,f,.38f);
        } else if (plot.zone == grid::Zone::Industrial && r.chance(.7f))
            put(r.chance(.5f) ? Model::Pallet : Model::Barrels,front+right*(plot.size.x*.31)-f*1.6,f,.85f);
        if (r.chance(.28f)) put(r.chance(.65f) ? Model::Hydrant : Model::Cabinet,
                              front-right*(plot.size.x*.38)-f*.43,f,.52f);
    }
    for (const auto& farm : farmsteadsIn(plan,cell)) {
        Rng r(rng::hash(farm.seed,0xBA1E));
        constexpr Model goods[]{Model::Bales,Model::Timber,Model::Trough,Model::Barrels,Model::Pallet};
        for (int i = 0; i < 8; ++i) {
            const auto p = farm.site+farm.front*double(r.uniform(-24,24))+
                           farm.side*double(r.uniform(14,32))*(i%2 ? -1. : 1.);
            if (town::trackDistance(plan.tracks(),p) > 4.) put(r.pick(goods),p,farm.front,1.9f);
        }
    }
}

}
