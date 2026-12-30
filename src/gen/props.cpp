#include "gen/props.hpp"
#include "kerb_spacing.hpp"
#include "gen/road_parts.hpp"

#include "gen/car.hpp"
#include "gen/cell.hpp"
#include "gen/city_ground.hpp"
#include "gen/plant_parts.hpp"
#include "gen/rural.hpp"
#include "gen/road_mesh.hpp"

#include <algorithm>
#include <cmath>

namespace gen {



static void streetLight(MeshBuilder& m,int lod) {
    constexpr Surface graphite{Material::TrimPaint,{.14f,.18f,.21f}};
    constexpr Surface rim{Material::Aluminum,{.38f,.43f,.46f}};
    constexpr Surface diffuser{Material::Lamp,{1.f,.87f,.63f}};
    const int sides=lod ? 6 : 10, bends=lod ? 3 : 6;
    const auto ring=[&](glm::vec3 centre,glm::vec3 width,glm::vec3 depth,int i) {
        const float phase=i*6.2831853f/sides;
        return centre+width*std::cos(phase)+depth*std::sin(phase);
    };
    glm::vec3 previous{0,-.22f,0}, wide{.079f,0,0}, deep{0,0,-.079f};
    const auto sweep=[&](glm::vec3 at,float radius,float angle) {
        const glm::vec3 w{radius,0,0}, d{0,radius*std::sin(angle),-radius*std::cos(angle)};
        for (int i=0;i<sides;++i)
            m.quad(ring(previous,wide,deep,i),ring(previous,wide,deep,i+1),
                   ring(at,w,d,i+1),ring(at,w,d,i),{0,0},{.04f,0},{.04f,1},{0,1});
        previous=at; wide=w; deep=d;
    };
    m.surface=graphite;
    m.cylinder({0,-.12f,0},.108f,.34f,sides);
    if (!lod) {
        m.surface=rim;
        m.cylinder({0,.22f,0},.089f,.038f,sides);
        m.surface=graphite;
    }
    sweep({0,4.76f,0},.042f,0);
    for (int j=1;j<=bends;++j) {
        const float a=1.57079633f*j/bends;
        sweep({0,4.76f+.59f*std::sin(a),.59f*(1.f-std::cos(a))},.042f-.008f*j/bends,a);
    }
    sweep({0,5.35f,1.04f},.032f,1.57079633f);
    const auto oval=[&](float y,float size,int i) {
        return ring({0,y,1.32f},{.16f*size,0,0},{0,0,-.39f*size},i);
    };
    for (int i=0;i<sides;++i) {
        const auto a=oval(5.31f,1,i), b=oval(5.31f,1,i+1);
        const auto c=oval(5.278f,.81f,i), d=oval(5.278f,.81f,i+1);
        m.surface=graphite;
        m.tri(a,b,{0,5.43f,1.32f},{0,0},{.1f,0},{0,.2f});
        m.surface=rim;
        m.quad(c,d,b,a,{0,0},{.1f,0},{.1f,.04f},{0,.04f});
        m.surface=diffuser;
        m.tri(d,c,{0,5.252f,1.32f},{0,0},{.1f,0},{0,.2f});
    }
    if (!lod) {
        m.surface=graphite;
        for (int i=-2;i<=2;++i) m.box({.033f*i,5.361f,1.32f},{.005f,.048f,.115f});
    }
}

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
        case Model::Transit:
            drum(black,0,-.17f,.064f,3.54f);
            box({Material::TrimPaint,{.02f,.23f,.69f}},{0,2.88f,0},{.43f,.49f,.08f});
            box(metal,{0,1.64f,.08f},{.26f,.39f,.045f});
            for (float side : {-1.f,1.f}) {
                const Surface ivory{Material::TrimPaint,{1.f,.94f,.7f}};
                box(ivory,{0,2.91f,side*.091f},{.31f,.29f,.015f});
                box(black,{0,2.98f,side*.11f},{.26f,.137f,.012f});
                for (float x : {-.18f,.18f}) box(black,{x,2.63f,side*.111f},{.053f,.09f,.016f});
            }
            if (!lod) for (int i=0;i<6;++i) box(black,{0,1.89f-i*.1f,.13f},{.18f,.017f,.012f});
            break;
        case Model::Lantern:
            streetLight(m,lod);
            break;
        case Model::Chevron:
            drum(metal,0,-.25f,.055f,2.28f);
            box(black,{0,1.66f,0},{.52f,.45f,.069f});
            for (int i=-4; i<=4; ++i)
                box({Material::TrimPaint,{1.f,.64f,.015f}},{.23f-.095f*std::abs(i),1.66f+.093f*i,.078f},{.15f,.046f,.013f});
            break;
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
    roadparts::StreetSurface surface(plan.roads(), origin);
    for (const auto* road : roads) surface.add(*road);
    const auto put = [&](Model m, glm::dvec2 p, glm::dvec2 face, float radius, const town::Road* kerb = nullptr) {
        if (grid::cellAt(p.x,p.y) != cell || plan.waterReserved(p,radius)) return;
        const glm::vec2 at(p-origin);
        for (const auto& b : buildings) {
            const auto d = at-b.centre;
            if (b.walk.covers(d,radius+.18f) || b.drive.covers(d,radius+.18f)) return;
            const glm::vec2 local(glm::dot(d,glm::vec2(b.forward.y,-b.forward.x)),glm::dot(d,b.forward));
            if (glm::distance(local,glm::clamp(local,b.footprint.min,b.footprint.max)) < radius+.2f) return;
        }
        // At this scale a curved lamp projects 1.92 m past its foot.
        // Leave clearance to a skew deck for the whole lantern head.
        if (m==Model::Lantern && plan.nearRail(p,town::kRailHalf+2.6)) return;
        for (const auto* road : roads) {
            const double clear=(road==kerb ? road->width*.5 : road->halfCorridor())+radius;
            for (std::size_t k=1;k<road->pts.size();++k) {
                const double distance=town::segmentDistance(p,road->pts[k-1],road->pts[k]);
                if (distance<clear) return;
                if (road==kerb || m!=Model::Lantern || distance>=clear+2.4) continue;
                for (const auto& deck:plan.roads().viaducts) {
                    if (&plan.roads().roads[deck.road]!=road) continue;
                    const double s=town::arcLength(*road,p);
                    if (s>deck.s0-3. && s<deck.s1+3.) return;
                }
            }
        }
        for (const auto& t : plants) {
            const float size = isCar(t.model) ? 2.6f : t.model == Model::Bench ? 1.f : .53f;
            if (glm::distance(at,glm::vec2(t.pos.x,t.pos.z)) < radius+size) return;
        }
        const float h = kerb && kerb->sidewalk>=1. ? float(surface.height(p, town::roadHeight(plan.island(), p), 0., 0.))+kKerbHeight-.025f
                                                  : float(plan.island().ground(p));
        if (h < kMinPadGround) return;
        plants.push_back({m,{at.x,h,at.y},float(std::atan2(face.x,face.y)),kerb ? 1.12f : 1.f,glm::vec3(1.f)});
    };


    for (const auto* road : roads) {
        const bool urban = road->sidewalk >= 1.;
        const double pitch = urban ? town::kStreetPitch : 74.;
        double arc=0.;
        for (std::size_t k=1; k<road->pts.size(); ++k) {
            const auto a=road->pts[k-1], d=road->pts[k]-a;
            const double length=glm::length(d), start=arc;
            arc += length;
            if (length<.01 || town::segmentDistance(origin+grid::kCellSize*.5,a,a+d)>210.) continue;
            const auto tangent=d/length;
            const glm::dvec2 side(-tangent.y,tangent.x);
            for (int n=int(std::ceil(start/pitch-.5)); (n+.5)*pitch<arc; ++n) {
                const auto mid=a+tangent*((n+.5)*pitch-start);
                const double sign = n%2 ? -1. : 1.;
                const auto p=mid+side*(sign*(.5*road->width+(urban ? .68 : 2.8)));
                if (grid::cellAt(p.x,p.y)!=cell || plan.onAirfield(p,5.) || plan.nearRail(p,5.)) continue;
                if (!urban) {
                    if (road->kind!=town::RoadKind::Highway && !road->grade && n%5==1)
                        put(Model::Chevron,p,tangent*sign,.56f,road);
                    continue;
                }
                constexpr Model street[]{Model::Lantern, Model::Hydrant, Model::Bin, Model::Lantern,
                                         Model::Planter, Model::Transit, Model::Lantern, Model::Cabinet, Model::Planter};
                const auto kind=street[(n+int(rng::hash(plan.seed(),int(a.x),int(a.y))%9))%9];
                put(kind,p,-sign*side,.49f,road);
                if (road->hood>=0 && n%2==0)
                    put(Model::Mailbox,mid-side*(sign*(.5*road->width+std::max(.35,road->sidewalk-.35))),sign*side,.32f,road);
            }
        }
    }
    const auto plots = plan.plotsAt(cell);
    for (const auto& ref : plots.plots) {
        const auto& plot = *ref.plot;
        // Park hedges sit half a metre inside their boundary, exactly
        // where a house normally has room for a service box or hydrant.
        if (plot.square || isPark(plot) || plot.parking != town::ParkingUse::None || plot.size.x < 6) continue;
        Rng r(rng::hash(plot.seed,0xF017));
        const auto f = plot.front, right = plot.right()*(r.chance(.5f) ? 1. : -1.);
        const auto front = plot.centre+f*(plot.size.y*.5);
        if (plot.zone == grid::Zone::Residential) {
            if (r.chance(.74f)) put(Model::Mailbox,front+right*1.68-f*.69,f,.22f);
            if (r.chance(.29f)) put(Model::Bin,front-right*1.95-f*1.12,f,.48f);
            if (r.chance(.34f)) put(Model::Planter,front+right*2.35-f*1.48,f,.38f);
        } else if (plot.zone == grid::Zone::Industrial && r.chance(.7f))
            put(r.chance(.5f) ? Model::Pallet : Model::Barrels,front+right*(plot.size.x*.31)-f*1.6,f,.85f);
        if (r.chance(.28f)) put(r.chance(.65f) ? Model::Hydrant : Model::Cabinet,
                              front-right*(plot.size.x*.38)-f*.98,f,.52f);
    }
    for (const auto& farm : farmsteadsIn(plan,cell)) {
        Rng r(rng::hash(farm.seed,0xBA1E));
        constexpr Model goods[]{Model::Bales,Model::Timber,Model::Trough,Model::Barrels,Model::Pallet};
        for (int i = 0; i < 8; ++i) {
            const auto p = farm.site+farm.front*double(r.uniform(-24,24))+
                           farm.side*double(r.uniform(14,32))*(i%2 ? -1. : 1.);
            if (plan.trackDistance(p) > 4.) put(r.pick(goods),p,farm.front,1.9f);
        }
    }
}

}
