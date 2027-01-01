#include "gen/boardwalk.hpp"
#include "seafront.hpp"
#include "gen/beach_front.hpp"
#include "gen/terrain_drape.hpp"
#include "gen/public_space.hpp"
#include "gen/service_letters.hpp"
#include "gen/road_mesh.hpp"

namespace gen {
namespace {
using Walk=town::Waterfront;
using Use=Walk::Use;
using Point=glm::dvec2;
using V=glm::vec3;
constexpr V up(0,1,0);
constexpr Surface oak{Material::FloorBoards,{.91f,1.02f,1.19f}};
constexpr Surface timber{Material::TrimPaint,{.31f,.18f,.095f}};
constexpr Surface stone{Material::Concrete,{1.14f,1.09f,.94f}};
constexpr Surface iron{Material::Aluminum,{.12f,.18f,.2f}};
constexpr Surface cream{Material::TrimPaint,{.98f,.95f,.8f}};
constexpr Surface light{Material::Lamp,{1.2f,.86f,.46f}};
constexpr Surface sea{Material::TrimPaint,{.05f,.4f,.42f}};

V at(Point p,float y) { return {float(p.x),y,float(p.y)}; }

void kiosk(MeshBuilder& m,int lod,bool collision,bool broad) {
    m.surface=cream;
    m.box({0,.91f,0},{2.96f,1.48f,1.92f},kNoBottom);
    if (collision) return;
    m.surface=sea;
    m.box({0,2.38f,0},{3.11f,.19f,2.07f});
    m.surface={Material::StandingSeam,{.29f,.49f,.52f}};
    m.hipRoof({-3.18f,-2.14f},{3.18f,2.14f},2.55f,1.42f,.18f);
    if (lod>=2) return;
    if (broad) {
        m.surface=sea;
        m.box({0,2.65f,2.21f},{1.07f,.26f,.11f});
        m.surface=cream;
        m.box({0,2.91f,2.21f},{1.10f,.027f,.137f});
        if (!lod) lettering::text(m,{},0,2.66f,2.327f,"KIOSK",.35f,false);
    }
    m.surface={Material::Glass,{.16f,.29f,.32f}};
    m.box({0,1.59f,1.93f},{2.51f,.64f,.026f});
    for (float s:{-1.f,1.f}) m.box({s*2.97f,1.59f,0},{.02f,.62f,1.31f});
    m.surface=timber;
    m.box({0,.96f,2.14f},{2.62f,.063f,.38f});
    m.surface=sea;
    for (int j=-3;j<=3;++j) m.box({j*.83f,1.59f,1.97f},{.036f,.65f,.061f});
    for (int i=0;i<13;++i) {
        m.surface=i%2 ? cream : sea;
        const float u=-2.925f+i*.45f;
        m.beam({u,2.47f,2.02f},{u,2.18f,3.44f},{.45f,0,0},{0,.09f,0});
        m.box({u+.225f,2.12f,3.44f},{.225f,.114f,.04f});
    }
    if (lod) return;
    for (float s:{-1.f,1.f}) {
        m.surface=iron;
        m.box({s*2.75f,1.99f,1.98f},{.078f,.25f,.084f});
        m.surface=light;
        m.box({s*2.75f,1.97f,2.06f},{.09f,.157f,.07f});
    }
    m.surface=cream;
    for (int j=0;j<5;++j) m.cylinder({1.18f+.143f*j,1.023f,2.23f},.057f,.17f,8);
    m.surface=iron;
    m.box({-1.42f,1.21f,2.17f},{.34f,.19f,.24f});
}

void produceStand(MeshBuilder& m,int lod) {
    marketStall(m,0,.13f,.67f,0,lod);
    m.surface=sea;
    m.box({0,.69f,.67f},{1.73f,.39f,.68f});
    m.surface=oak;
    m.box({0,1.115f,.67f},{1.84f,.043f,.75f});
    if (lod) return;
    for (int j=-4;j<=4;++j) {
        m.surface=j%2 ? cream : sea;
        m.box({.46f*j,2.218f,2.112f},{.23f,.096f,.041f});
        m.surface=timber;
        m.box({.386f*j,.7f,1.36f},{.024f,.389f,.022f});
    }
    const V colours[]={{.97f,.15f,.052f},{.86f,.62f,.078f},{.39f,.58f,.085f}};
    for (int j=-2;j<=2;++j) {
        const float x=.51f*j;
        m.surface=timber;
        m.box({x,1.28f,1.11f},{.246f,.107f,.037f});
        m.surface={Material::TrimPaint,colours[(j+3)%3]};
        for (int i=0;i<3;++i) for (int k=-1;k<=1;++k)
            m.cylinder({x+k*.147f,1.34f,.93f-i*.154f},.069f,.084f+.027f*i,6);
    }
    m.surface=iron;
    m.box({1.53f,1.375f,.73f},{.18f,.21f,.206f});
    m.surface=cream;
    m.box({1.53f,1.57f,.73f},{.22f,.025f,.24f});
}

void bay(MeshBuilder& m,Use use,int lod,bool collision,bool broad,bool alternate) {
    const bool pier=use==Use::Lookout;
    const float h=use==Use::Pavilion ? 4.05f : 2.85f;
    m.surface=stone;
    m.box({0,-.87f,0},{h,.94f,2.53f},kNoBottom);
    m.surface=oak;
    m.box({0,.09f,0},{h+.08f,.041f,2.6f},kNoBottom);
    if (pier) {
        if (collision) return;
        for (float s:{-1.f,1.f}) {
            m.surface=timber;
            m.cylinder({s*2.76f,-1.85f,2.53f},.14f,2.54f,8);
            m.surface=cream;
            m.cylinder({s*2.76f,.61f,2.53f},.145f,.12f,8);
        }
        if (lod<2) bench(m,{0,.13f,-.5f},{0,1},lod);
    } else if (use==Use::Pavilion) kiosk(m,lod,collision,broad);
    else if (use==Use::Counter) {
        if (collision) m.box({0,.79f,.67f},{1.72f,.68f,.65f});
        else if (alternate) marketStall(m,0,.13f,.67f,1,lod);
        else produceStand(m,lod);
    } else if (collision) m.box({0,.54f,0},{1.29f,.41f,.68f});
    else outdoorCafe(m,0,.13f,0,lod);
}

void lamp(MeshBuilder& m,V p) {
    m.surface=iron;
    m.cylinder(p,.097f,.42f,7);
    m.cylinder(p,.05f,2.8f,7);
    m.cylinder(p+up*2.75f,.19f,.09f,8);
    m.cone(p+up*3.23f,.27f,.15f,8);
    m.surface=light;
    m.cylinder(p+up*2.84f,.15f,.4f,8);
}

void path(std::vector<Vertex>& out,const TerrainSurface& surface,const Walk& w,
          const Walk::Entrance& gate,Point origin,const terrain::Island& land) {
    const Point start=w.ring[gate.station].at-origin,b=gate.end-origin;
    const Point axis=glm::normalize(b-start),n=Point(-axis.y,axis.x)*1.58;
    const Point a=start+axis*(w.width-.66),apron=start+axis*(w.width+.54);
    const double height=town::roadHeight(land,gate.end)+(gate.sidewalk ? kKerbHeight : 0.);
    const auto vertex=[&](Point q,double y,V normal) {
        const double deck=w.height+.015-.13*std::max(0.,glm::dot(q-apron,axis));
        const double street=height-.13*std::max(0.,glm::dot(b-q,axis));
        return Vertex{at(q,float(std::max({y,deck,street}))),normal,glm::vec2(q+origin),
                  {1.08f,1.f,.84f},std::uint32_t(Material::Paving),0};
    };
    drape::polygon(out,surface,{a-n,apron-n,apron+n,a+n},.055,vertex);
    drape::polygon(out,surface,{apron-n,b-n,b+n,apron+n},.055,vertex);
}

void waterside(MeshBuilder& m,const Walk& w,const Walk::Station& a,const Walk::Station& b,
               V p,V q,V u,V v,int lod,bool collision,bool wall,bool broad) {
    double first=0.,last=1.;
    for (const auto& bay:w.bays) if (bay.use==Use::Lookout) {
        const auto centre=w.ring[bay.station].at;
        const double left=glm::distance(a.at,centre),right=glm::distance(b.at,centre);
        constexpr double door=2.53;
        if (left<=door && right<=door) return;
        if (left<door) first=(door-left)/(right-left);
        if (right<door) last=(left-door)/(left-right);
    }
    if (last-first<.016) return;
    const V one=glm::mix(p,u,.047f),two=glm::mix(q,v,.047f);
    const V start=glm::mix(one,two,float(first)),end=glm::mix(one,two,float(last));
    const V side=.055f*glm::normalize(u-p);
    if (collision) {
        m.beam(start,end,side,up*1.03f);
        return;
    }
    if (lod>1) return;
    if (!wall) m.cylinder(start-up*2.44f,.13f,2.22f,7);
    if (broad) {
        m.surface=stone;
        m.beam(start-side*2.f,end-side*2.f,side*4.f,up*.19f);
    }
    m.surface=iron;
    m.cylinder(start,.055f,1.02f,6);
    if (last<1.) m.cylinder(end,.055f,1.02f,6);
    if (!lod) {
        if (broad && glm::length(end-start)>3.f) m.cylinder((start+end)*.5f,.037f,1.02f,6);
        for (float y:{.34f,.64f}) m.beam(start+y*up,end+y*up,side*.4f,up*.031f);
    }
    m.surface=timber;
    m.beam(start+up*.98f-side,end+up*.98f-side,side*2.f,up*.072f);
}

void oceanDeck(MeshBuilder& m,const Walk& w,const terrain::Island& land,grid::CellCoord cell,int lod,bool collision) {
    const auto origin=grid::cellOrigin(cell);
    for (unsigned j=1;j<w.ring.size();++j) {
        const auto& a=w.ring[j-1];
        const auto& b=w.ring[j];
        const Point mid=.5*(a.at+b.at);
        if (grid::cellAt(mid.x,mid.y)!=cell) continue;
        const float h=town::seafrontHeight(land,w,j-1),k=town::seafrontHeight(land,w,j);
        const V p=at(a.edge(-w.width)-origin,h),q=at(b.edge(-w.width)-origin,k);
        const V u=at(a.edge(w.width)-origin,h),v=at(b.edge(w.width)-origin,k);
        const float t=float(j)*9.f,s=t-9.f,d=float(2.*w.width);
        m.surface=w.width<2. ? oak : Surface{Material::Paving,{1.14f,1.08f,1.f}};
        m.quad(p,q,v,u,{0,s},{0,t},{d,t},{d,s});
        m.surface=stone;
        const auto drop=up*std::max(h+1.f,k+1.f);
        m.quad(p-drop,q-drop,q,p,{s,0},{t,0},{t,4},{s,4});
        m.quad(v-drop,u-drop,u,v,{t,0},{s,0},{s,4},{t,4});
        if (!w.boulevard()) {
            waterside(m,w,a,b,p,q,u,v,lod,collision,true,true);
            if (j!=w.ring.size()/2) waterside(m,w,a,b,u,v,p,q,lod,collision,true,false);
            else {
                const auto edge=a.edge(town::kBeachRoadOffset-5.4);
                const V left=at(edge-origin,float(land.ground(edge)+.19));
                const V right=at(b.edge(town::kBeachRoadOffset-5.4)-origin,left.y);
                m.surface=oak;
                m.quad(u,v,right,left,{0,0},{9,0},{9,14},{0,14});
            }
        } else {
            if (j==1) m.quad(u-drop,p-drop,p,u,{0,0},{d,0},{d,h},{0,h});
            if (j+1==w.ring.size()) m.quad(q-drop,v-drop,v,q,{0,0},{d,0},{d,k},{0,k});
            seawall::front(m,p,q,u,v,j,unsigned(w.ring.size()),lod,collision);
            const int pos=int(j)-int(w.ring.size()/2);
            if (std::abs(pos)<=1) {
                const auto centre=a.edge(4.25);
                const auto first=m.size();
                if (pos==0) kiosk(m,lod,collision,true);
                else if (collision) m.box({0,.42f,0},{1.31f,.42f,.7f});
                else outdoorCafe(m,0,0,0,lod);
                const auto front=-glm::vec2(a.outward);
                const Frame frame{at(centre-origin,h),{front.y,0,-front.x},up,{front.x,0,front.y}};
                for (auto k=first;k<m.size();++k) {
                    auto& t=m.vertices()[k];
                    t.pos=frame.at(t.pos);
                    t.normal=frame.right*t.normal.x+up*t.normal.y+frame.out*t.normal.z;
                }
                continue;
            }
        }
        if (collision || lod>1 || (!w.boulevard() && (j<6 || j+5>=w.ring.size()))) continue;
        if (j%4==2) lamp(m,at(a.edge(w.width-.32)-origin,h));
        if (w.width>2. && j%6==1) bench(m,at(a.edge(w.width-.68)-origin,h),-glm::vec2(a.outward),lod);
    }
}

void deck(MeshBuilder& m,const Walk& w,const terrain::Pond& lake,grid::CellCoord cell,int lod,bool collision) {
    const auto origin=grid::cellOrigin(cell);
    const auto owns=[&](Point p){return grid::cellAt(p.x,p.y)==cell;};
    const bool broad=lake.urban && lake.half.x>=180.;
    const bool canal=lake.rim==terrain::Pond::Rim::Canal;
    const bool dam=lake.rim==terrain::Pond::Rim::Dam;
    const double width=w.width;
    const float h=w.height;
    const auto count=w.ring.size();
    double length=0.;
    for (unsigned j=0;j<count;++j) {
        const auto& a=w.ring[j];
        const auto& b=w.ring[(j+1)%count];
        const float start=float(length);
        length+=glm::length(a.at-b.at);
        if (!owns(.5*(a.at+b.at))) continue;
        const V p=at(a.edge(-width)-origin,h),q=at(b.edge(-width)-origin,h);
        const V u=at(a.edge(width)-origin,h),v=at(b.edge(width)-origin,h);
        const bool wall=broad || canal || (dam && glm::dot(lake.axis,a.outward)>.98);
        if (broad) {
            m.surface={Material::Paving,{1,1,1}};
            m.windowId=0x53510000u | (w.pond%3u);
            const float s=start+12.f,t=float(length)+12.f;
            m.quad(p,q,v,u,{-5.88f,s},{-5.88f,t},{5.88f,t},{5.88f,s});
            m.windowId=0;
        } else {
            m.surface=wall ? stone : oak;
            m.quad(p,q,v,u,{0,start},{0,float(length)},{4,float(length)},{4,start});
        }
        if (!collision) {
            const V drop=up*(wall ? 2.3f : .32f);
            m.surface=wall ? stone : timber;
            m.quad(q,p,p-drop,q-drop,{0,0},{2,0},{2,1},{0,1});
            m.quad(u,v,v-drop,u-drop,{0,0},{2,0},{2,1},{0,1});
        }
        waterside(m,w,a,b,p,q,u,v,lod,collision,wall,broad);
        if (collision || lod>1) continue;
        if (!w.clearOfGates(a.at,4.)) continue;
        bool free=true;
        for (const auto& bay:w.bays) if (glm::length(a.at-w.ring[bay.station].at)<6.) free=false;
        if (!free) continue;
        if (j%9==0 && lake.urban) lamp(m,at(a.edge(width-.22)-origin,h));
        if (j%12==4) bench(m,at(a.edge(width-.42)-origin,h),-glm::vec2(a.outward),lod);
    }
    unsigned stalls=0;
    for (const auto& b:w.bays) {
        if (b.use==Use::Counter) ++stalls;
        const auto& q=w.ring[b.station];
        const auto centre=q.edge((b.use==Use::Lookout ? -1. : 1.)*(width+1.84));
        if (!owns(centre)) continue;
        const auto first=m.size();
        bay(m,b.use,lod,collision,broad,broad && stalls==2);
        const auto front=-glm::vec2(q.outward);
        const Frame frame{at(centre-origin,h),{front.y,0,-front.x},up,{front.x,0,front.y}};
        for (auto k=first;k<m.size();++k) {
            auto& t=m.vertices()[k];
            t.pos=frame.at(t.pos);
            t.normal=frame.right*t.normal.x+up*t.normal.y+frame.out*t.normal.z;
        }
    }
}
}

void addBoardwalks(std::vector<Vertex>& out,const town::Plan& plan,grid::CellCoord cell,int lod,
                   const TerrainSurface& surface,bool collision) {
    const auto& paths=plan.waterfronts();
    MeshBuilder m(out);
    for (const unsigned id:paths.in(cell)) {
        if (const auto* coast=paths.ocean(id)) {
            oceanDeck(m,*coast,plan.island(),cell,lod,collision);
            continue;
        }
        const auto* walk=paths.find(plan,id);
        if (!walk) continue;
        const auto& site=*walk;
        const auto& lake=plan.island().ponds().all()[site.pond];
        for (const auto& gate:site.entrances) path(out,surface,site,gate,grid::cellOrigin(cell),plan.island());
        deck(m,site,lake,cell,lod,collision);
    }
}

void clearBoardwalks(std::vector<Plant>& plants,const town::Plan& plan,grid::CellCoord cell) {
    const auto& paths=plan.waterfronts();
    for (const unsigned id:paths.in(cell)) {
        if (const auto* coast=paths.ocean(id)) {
            std::erase_if(plants,[&](const Plant& t){
                const auto p=grid::cellOrigin(cell)+Point(t.pos.x,t.pos.z);
                for (unsigned j=1;j<coast->ring.size();++j)
                    if (town::segmentDistance(p,coast->ring[j-1].at,coast->ring[j].at)<coast->width+4.) return true;
                return false;
            });
            if (coast->boulevard()) seawall::trees(plants,*coast,cell);
            continue;
        }
        const auto* walk=paths.find(plan,id);
        if (!walk) continue;
        const auto& site=*walk;
        const auto& lake=plan.island().ponds().all()[site.pond];
        std::erase_if(plants,[&](const Plant& t){
            const auto p=grid::cellOrigin(cell)+Point(t.pos.x,t.pos.z);
            if (glm::length(p-lake.centre)<lake.reach() && lake.bank(p)<4.2) return true;
            if (!site.clearOfGates(p,2.6)) return true;
            for (const auto& bay:site.bays)
                if (glm::distance(p,site.ring[bay.station].edge(4.))<6.) return true;
            return false;
        });
    }
}
}
