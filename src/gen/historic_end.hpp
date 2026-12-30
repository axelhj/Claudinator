#pragma once

#include "gen/cell.hpp"
#include "gen/historic_edge.hpp"
#include "gen/historic_gardens.hpp"
#include "gen/historic_trade.hpp"
#include "gen/street_identity.hpp"

#include <optional>
#include <string_view>

namespace gen::stone::historic {

struct Plate {
    std::string_view text;
    Surface paint;
    bool right;
};

// Both sides of a street and all its segments share one name.
inline Plate streetName(std::uint64_t seed,std::uint64_t road,bool right) {
    constexpr std::string_view names[]={
        "RUE DES LYS","RUE HAUTE","RUE DU FOUR","RUE VERTE","RUE DU MIDI","RUE DES ARTS",
        "RUE DU ROI","RUE NEUVE","RUE DU CHAI","RUE DES PINS","RUE DU PUITS","RUE DU SEL",
        "RUE DU PARC","RUE DU COQ","RUE DES ROSES","RUE DU FORT","RUE DU PONT","RUE DU LOUP",
        "RUE BASSE","RUE DU SOLEIL","RUE DU FOIN","RUE DU TEMPLE","RUE ROYALE","RUE DU MOULIN",
        "RUE DU PORT","RUE DE LILLE","RUE DE ROME","RUE DE LYON","RUE DE METZ","RUE DE NICE",
        "RUE PASTEUR","RUE VOLTAIRE","RUE CURIE","RUE MONET","RUE DU CEP","RUE DES LILAS"};
    constexpr glm::vec3 colours[]={{.043f,.114f,.237f},{.034f,.133f,.167f},{.039f,.187f,.127f}};
    const auto id=rng::hash(seed,0x781E,road);
    return {names[id%std::size(names)],{Material::TrimPaint,colours[(id>>12)%std::size(colours)]},right};
}

inline std::optional<Plate> cornerName(std::uint64_t seed,const town::RoadView& streets,glm::dvec2 kerb,
                                      glm::dvec2 front,double half,std::uint8_t shared,bool streamed=false) {
    const glm::dvec2 right(front.y,-front.x);
    for (const auto& ref:streets.roads) {
        const auto match=matchStreet(*ref.road,kerb,front);
        if (!match) continue;
        double nearest=11.;
        std::optional<Plate> plate;
        for (const double sign:{-1.,1.}) {
            if (shared&(sign>0 ? 2 : 8)) continue;
            const auto corner=kerb+sign*half*right;
            const auto outward=sign*right;
            const bool ahead=glm::dot(match->axis,outward)>0.;
            double gap=(ahead ? match->len-match->along : match->along)-half;
            for (const auto& crossing:streets.roads) {
                const auto& road=*crossing.road;
                if (&road==ref.road || road.layer || road.grade || road.sidewalk<=0.) continue;
                for (std::size_t i=1;i<road.pts.size();++i) {
                    const auto a=road.pts[i-1],b=road.pts[i];
                    const double u=glm::dot(a-corner,front),v=glm::dot(b-corner,front);
                    if (u*v>0 || std::abs(u-v)<.1) continue;
                    const auto intercept=glm::mix(a,b,u/(u-v));
                    const double d=glm::dot(intercept-corner,outward);
                    if (d>=0) gap=std::min(gap,d-road.halfCorridor());
                }
            }
            if (gap>=nearest) continue;
            nearest=gap;
            plate=streetName(seed,streetIdentity(ref,streamed),sign>0.);
        }
        return plate;
    }
    return {};
}

inline void plaque(MeshBuilder& m,const OfficeParams& p,const Wall& wall,const Plate& name) {
    const auto& s=p.facade;
    const auto bays=repeatAlong(wall.width-2.f*s.corner,s.bay);
    const int bay=name.right ? bays.count-1 : 0;
    const float x=s.corner+bays.centre(bay),width=std::min(bays.step-.484f,1.93f);
    signboard(m,wall.frame,x,s.groundHeight-.352f,width,name.text,name.paint,cream,0);
}

inline void anchor(MeshBuilder& m,const Frame& f,float x,float y) {
    const auto c=f.at(x,y,.111f);
    m.surface=castIron;
    for (const float dir:{-1.f,1.f}) {
        const auto a=(f.up+f.right*dir)*.142f,b=(f.up*dir-f.right)*.027f;
        m.quad(c,a,b);
    }
    m.block(f,{{x-.048f,y-.048f},{x+.048f,y+.048f}},.088f,.148f,kNoBack);
}

// A once-shared wall stays solid and windowless. Exposed brick, a faded
// hand-painted advertisement or a trained climber breaks up its large face.
inline void exposed(MeshBuilder& m,const Wall& wall,const OfficeParams& p,int face) {
    const auto& [f,w]=wall;
    const auto& s=p.facade;
    const auto h=facadeHeight(s);
    Rng r(rng::hash(p.seed,0xE0D,face));
    m.surface=s.a.trimSurface;
    m.block(f,{{.019f,h-.18f},{w-.019f,h+.043f}},0,.165f,kNoBack);
    m.block(f,{{.013f,s.groundHeight-.176f},{w-.013f,s.groundHeight}},0,.137f,kNoBack);
    for (float x:{.402f,w-.402f}) {
        for (int i=0;i<s.floors-1;++i) anchor(m,f,x,s.groundHeight+.241f+i*s.floorHeight);
    }
    if (r.chance(.57f)) {
        const float mid=w*.5f,half=std::min(w*.37f,3.719f),y=s.groundHeight+s.floorHeight*.58f;
        const auto paint=glm::mix(s.wall.tint,glm::vec3(.785f,.692f,.505f),.541f);
        m.surface={Material::TrimPaint,paint};
        m.face(f,{{mid-half,y-1.026f},{mid+half,y+1.026f}},.027f);
        m.surface.tint=paint*glm::vec3(.76f,.437f,.362f);
        for (float dy:{-.872f,.872f})
            m.face(f,{{mid-half+.12f,y+dy-.039f},{mid+half-.12f,y+dy+.039f}},.052f);
        constexpr std::string_view ads[]={"SAVON","PAPIER","CAFE","HUILE","VELO","LAIT"};
        lettering::text(m,f,mid,y,.054f,r.pick(ads),std::min(1.11f,half*.428f),false);
    } else {
        const auto bays=repeatAlong(w-1.5f,3.3f);
        for (int i=0;i<bays.count;++i) {
            const float x=.75f+bays.centre(i),y=s.groundHeight+.572f;
            m.surface=s.a.trimSurface;
            m.face(f,{{x-.871f,y-.148f},{x+.871f,y+1.874f}},.024f);
            m.surface={Material::Brick,{.917f,.811f,.757f}};
            m.face(f,{{x-.752f,y},{x+.752f,y+1.712f}},.042f);
            m.surface=s.a.trimSurface;
            m.block(f,{{x-.941f,y-.076f},{x+.941f,y+.008f}},.047f,.164f,kNoBack);
        }
    }
    if (r.chance(.72f)) {
        const float x=r.uniform(1.18f,w-1.18f);
        pot(m,f,x,{Material::TrimPaint,{.461f,.173f,.078f}},s.a.trimSurface,0);
        vine(m,f,s,x,r,r.chance(.43f));
    }
}

// A party-wall bit records an adjoining plot. Construction can reject
// that plot later. Check its actual occupied footprint before dressing a
// blank end so no projecting ornament can show in a neighbour's room.
struct EndSpace {
    glm::vec2 at,forward;
    float half;
    std::uint64_t owner;

    bool clear(const std::vector<Placement>& sites,glm::vec2 shift) const {
        const auto right=glm::vec2(forward.y,-forward.x);
        for (const auto& q:sites) {
            if (owner==q.seed) continue;
            const auto qr=glm::vec2(q.forward.y,-q.forward.x);
            const auto mid=q.footprint.centre(),extent=q.footprint.size()*.5f;
            const auto d=q.centre+shift+qr*mid.x+q.forward*mid.y-at;
            const auto support=[&](glm::vec2 axis) {
                return std::abs(glm::dot(axis,qr))*extent.x+std::abs(glm::dot(axis,q.forward))*extent.y;
            };
            if (std::abs(glm::dot(d,right))<.52f+support(right) &&
                std::abs(glm::dot(d,forward))<half+support(forward)) return false;
        }
        return true;
    }
};

class StreetEnds {
    std::optional<town::RoadView> streets_;
    std::vector<std::pair<grid::CellCoord,std::vector<Placement>>> neighbours_;

    bool free(const town::Plan& plan,grid::CellCoord cell,const std::vector<Placement>& sites,
              const EndSpace& space) {
        if (!space.clear(sites,{})) return false;
        for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
            if (!x && !z) continue;
            const auto offset=glm::vec2(x,z)*float(grid::kCellSize);
            const auto q=space.at-offset;
            if (glm::distance(q,glm::clamp(q,0.f,float(grid::kCellSize)))>29.f) continue;
            const grid::CellCoord other{cell.x+x,cell.z+z};
            auto it=std::find_if(neighbours_.begin(),neighbours_.end(),[&](const auto& item) {
                return item.first==other;
            });
            if (it==neighbours_.end()) {
                neighbours_.emplace_back(other,planCell(plan,other));
                it=std::prev(neighbours_.end());
            }
            if (!space.clear(it->second,offset)) return false;
        }
        return true;
    }
public:
    void draw(MeshBuilder& m,const town::Plan& plan,grid::CellCoord cell,
              const std::vector<Placement>& sites,const Placement& p,const OfficeParams& o) {
        const auto walls=footprintWalls(o.box.min,o.box.max,0);
        const auto& box=o.box;
        if (p.partyWalls!=10 && (p.seed%5!=2 || o.shops) && p.walk.width>0) {
            if (!streets_) streets_.emplace(plan.roadsNear(cell,42.));
            const auto front=glm::normalize(glm::dvec2(p.walk.front));
            const auto kerb=grid::cellOrigin(cell)+glm::dvec2(p.centre)+front*(p.walk.gate.y+p.walk.verge-.08);
            if (auto name=cornerName(plan.seed(),*streets_,kerb,front,box.size().x*.5,p.partyWalls,plan.frame().streaming))
                plaque(m,o,walls[0],*name);
        }
        for (int face:{1,3}) {
            if (!(p.partyWalls&(1<<face))) continue;
            const auto right=glm::vec2(p.forward.y,-p.forward.x);
            const auto x=face==1 ? box.max.x+.46f : box.min.x-.46f;
            const auto centre=p.centre+right*x+p.forward*box.centre().y;
            if (free(plan,cell,sites,{centre,p.forward,box.size().y*.5f,p.seed})) exposed(m,walls[face],o,face);
        }
    }
};

} // namespace gen::stone::historic
