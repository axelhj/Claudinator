#include "gen/patio.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gen {

void planPatio(Placement& p, const terrain::Island& land, const town::Plot& plot, glm::dvec2 origin) {
    if (p.type!=BuildingType::Villa && p.type!=BuildingType::Victorian) return;
    Rng r(rng::hash(p.seed,0xCABA));
    const bool estate=p.lot.size().x>=34.f;
    if (!r.chance(estate ? .95f : p.mediterranean ? .83f : .63f)) return;
    const auto front=p.forward, right=glm::vec2(front.y,-front.x);
    const auto world=[&](glm::vec2 q) { return origin+glm::dvec2(p.centre+q.x*right+q.y*front); };
    const bool pool=r.chance(estate ? .82f : p.mediterranean ? .64f : .37f);
    const float back=p.footprint.min.y-.12f;
    // Leave room for the rear steps, hedges and fences even on a skewed lot.
    for (int attempt=pool ? 0 : 2; attempt<4; ++attempt) {
        const float width=attempt==0 ? (estate ? 18.f : 13.f) : attempt==1 ? 10.4f : attempt==2 ? 8.6f : 5.3f;
        const float depth=attempt==0 ? (estate ? 10.6f : 8.f) : attempt==1 ? 6.4f : attempt==2 ? 5.4f : 3.8f;
        const float x=p.footprint.centre().x;
        const Footprint bounds{{x-width*.5f,back-depth},{x+width*.5f,back}};
        bool clear=true;
        for (float a : {bounds.min.x,bounds.max.x}) for (float z : {bounds.min.y-1.15f,back}) {
            const auto offset=world({a,z})-plot.centre;
            if (std::abs(glm::dot(offset,plot.right()))>plot.size.x*.5-1.45 ||
                std::abs(glm::dot(offset,plot.front))>plot.size.y*.5-1.45) clear=false;
        }
        if (!clear) continue;
        float low=1e9f,high=-1e9f;
        for (int j=0;j<=3;++j) for (int i=0;i<=4;++i) {
            const auto at=world(glm::mix(bounds.min,bounds.max,glm::vec2(i/4.f,j/3.f)));
            const float ground=float(land.ground(at));
            low=std::min(low,ground);
            high=std::max(high,ground);
        }
        if (low<1.8f || high-low>(attempt<2 ? .54f : .96f)) continue;
        const float top=high+(attempt<2 ? .51f : .14f);
        for (int steps=0;steps<=4;++steps) {
            const float edge=bounds.min.y-.28f*steps;
            const float ground=float(land.ground(world({x,edge})));
            const float rise=(top-ground)/(steps+1);
            if (rise>.215f) continue;
            p.patio={bounds,top-p.base,std::min(low,ground)-p.base-.32f,attempt<2,steps,rise};
            return;
        }
    }
}

namespace {
constexpr Surface stone{Material::Concrete,{1.f,.92f,.77f}};
constexpr Surface timber{Material::TrimPaint,{.42f,.23f,.115f}};
constexpr Surface white{Material::TrimPaint,{.96f,.96f,.9f}};
constexpr Surface metal{Material::Aluminum,{.18f,.21f,.22f}};
constexpr Surface aqua{Material::FloorTile,{.14f,.58f,.67f}};

// Build the visible deck and its walkable surfaces from the same rectangles.
template<class Box>
void solids(const Placement& p, Box box) {
    const Patio& patio=p.patio;
    const auto a=patio.bounds.min,b=patio.bounds.max;
    const float y=patio.top;
    const Surface paving = p.mediterranean || p.seed%3==0 ?
        Surface{Material::FloorTile,{.91f,.65f,.43f}} : Surface{Material::Paving,{.92f,.88f,.76f}};
    const auto slab=[&](float x,float z,float X,float Z,float h,Surface surface) {
        box(surface,glm::vec3(x,patio.bottom,z),glm::vec3(X,h,Z));
    };
    if (patio.pool) {
        const float l=a.x+1.15f,r=b.x-4.f,back=a.y+1.2f,front=b.y-1.42f;
        slab(a.x,a.y,b.x,back,y,paving);
        slab(a.x,front,b.x,b.y,y,paving);
        slab(a.x,back,l,front,y,paving);
        slab(r,back,b.x,front,y,paving);
        slab(l,back,r-.64f,front,y-.43f,aqua);
        slab(r-.64f,back,r-.32f,front,y-.29f,aqua);
        slab(r-.32f,back,r,front,y-.15f,aqua);
    } else slab(a.x,a.y,b.x,b.y,y,paving);
    const float x=patio.bounds.centre().x;
    for (int i=1;i<=patio.steps;++i)
        slab(x-1.16f,a.y-i*.28f,x+1.16f,a.y-(i-1)*.28f,y-patio.rise*i,stone);
    const float seat=b.x-2.f,z=patio.bounds.centre().y;
    if (patio.pool) {
        for (float u : {seat-.63f,seat+.63f})
            box(white,{u-.38f,y+.24f,z-1.33f},{u+.38f,y+.39f,z+.74f});
    } else {
        const float mid=patio.bounds.centre().x;
        if (patio.bounds.size().x>7.f && p.seed%3==0)
            for (float dx : {-3.45f,3.45f}) for (float dz : {-1.85f,1.85f})
                box(timber,{mid+dx-.09f,y,z+dz-.09f},{mid+dx+.09f,y+2.66f,z+dz+.09f});
        box(timber,{mid-.98f,y+.71f,z-.48f},{mid+.98f,y+.8f,z+.48f});
        for (float sign : {-1.f,1.f}) for (float side : {-1.f,1.f}) {
            const float u=mid+sign*.57f, v=z+side*.88f;
            box(white,{u-.235f,y+.38f,v-.23f},{u+.235f,y+.47f,v+.23f});
        }
    }
}

void parasol(MeshBuilder& m,glm::vec3 c,Surface fabric,int lod) {
    m.surface=metal;
    m.cylinder(c,.042f,2.52f,6);
    c.y+=2.55f;
    const auto rib=[](int i) {
        const float angle=i*std::numbers::pi_v<float>/6.f;
        return glm::vec3(std::cos(angle),0,std::sin(angle));
    };
    for (int i=0;i<12;++i) {
        auto a=c+1.59f*rib(i), b=c+1.59f*rib(i+1);
        a.y-=.53f;
        b.y-=.53f;
        m.surface=i%2 ? white : fabric;
        m.tri(c,b,a,{.5f,0},{1,1},{0,1});
        m.tri(c,a,b,{.5f,0},{0,1},{1,1});
        if (!lod) {
            const glm::vec3 hem(0,.14f,0);
            m.quad(a,b,b-hem,a-hem,{0,0},{1,0},{1,1},{0,1});
        }
    }
}

void pool(MeshBuilder& m,const Patio& patio,int lod) {
    const auto a=patio.bounds.min,b=patio.bounds.max;
    const float l=a.x+1.15f,r=b.x-4.f,back=a.y+1.2f,front=b.y-1.42f,y=patio.top;
    const float w=.5f*(r-l),d=.5f*(front-back),x=(l+r)*.5f,z=(front+back)*.5f;
    m.surface={Material::LakeWater};
    m.windowId=2; // Private basin, with pool-local UVs even on distant islands.
    m.quad({l,y-.105f,back},{l,y-.105f,front},{r,y-.105f,front},{r,y-.105f,back},
           {0,0},{0,2*d},{2*w,2*d},{2*w,0});
    m.windowId=0;
    m.surface=stone;
    for (float sign : {-1.f,1.f}) {
        m.box({x,y+.025f,z+sign*(d+.135f)},{w+.27f,.025f,.135f},kNoBottom);
        m.box({x+sign*(w+.135f),y+.025f,z},{.135f,.025f,d},kNoBottom);
    }
    if (lod!=0) return;
    m.surface={Material::Aluminum,{.78f,.81f,.81f}};
    for (float k : {-.31f,.31f}) {
        const float u=l+.96f+k;
        for (float v : {front-.20f,front+.44f}) m.cylinder({u,y-.3f,v},.03f,1.02f,7);
        m.box({u,y+.73f,front+.12f},{.031f,.031f,.35f});
    }
    m.box({l+.96f,y-.012f,front-.20f},{.31f,.021f,.06f});
}

} // namespace

std::vector<LocalBox> patioBoxes(const Placement& p) {
    std::vector<LocalBox> out;
    if (p.patio.present())
        solids(p,[&](Surface,glm::vec3 a,glm::vec3 b){out.push_back({a,b});});
    return out;
}

void drawPatio(MeshBuilder& m,const Placement& p,int lod) {
    const auto& patio=p.patio;
    const auto first=m.size();
    solids(p,[&](Surface s,glm::vec3 a,glm::vec3 b) {
        if (lod==2 && a.y>patio.top) return;
        m.surface=s;
        m.box((a+b)*.5f,(b-a)*.5f,kNoBottom);
    });
    const auto c=patio.bounds.centre(),b=patio.bounds.max;
    const float y=patio.top;
    const Surface fabric{Material::Cloth,p.seed%2 ? glm::vec3(.04f,.46f,.54f) : glm::vec3(.88f,.23f,.09f)};
    if (patio.pool) pool(m,patio,lod);
    if (lod<2) {
        if (patio.pool) {
            const float seat=b.x-2.f;
            parasol(m,{seat,y,c.y+.98f},fabric,lod);
            for (float x : {seat-.63f,seat+.63f}) {
                m.surface=fabric;
                m.box({x,y+.435f,c.y-.29f},{.35f,.045f,1.f});
                m.beam({x-.35f,y+.47f,c.y+.06f},{x-.35f,y+.88f,c.y+.69f},{.7f,0,0},{0,.072f,-.046f});
                m.surface=metal;
                for (float v : {-.99f,.56f}) m.box({x,y+.12f,c.y+v},{.32f,.12f,.039f});
            }
        } else {
            if (p.seed%3) parasol(m,{c.x,y+.8f,c.y},fabric,lod);
            m.surface=timber;
            for (float sign : {-1.f,1.f}) for (float side : {-1.f,1.f}) {
                const float x=c.x+sign*.57f,z=c.y+side*.88f;
                m.box({c.x+sign*.87f,y+.355f,c.y+side*.37f},{.055f,.355f,.055f});
                for (float dx : {-.19f,.19f}) {
                    for (float dz : {-.18f,.18f}) m.box({x+dx,y+.19f,z+dz},{.026f,.19f,.026f});
                    m.box({x+dx,y+.69f,z+side*.19f},{.026f,.22f,.026f});
                }
                for (float h : {.64f,.76f,.88f})
                    m.box({x,y+h,z+side*.19f},{.215f,.039f,.026f});
                if (!lod) {
                    m.surface=white;
                    m.cylinder({x,y+.8f,c.y+side*.27f},.135f,.021f,10);
                    m.surface=timber;
                }
            }
        }
        if (!lod && !patio.pool) {
            for (float dx : {-1.f,1.f}) {
                const glm::vec3 base(c.x+dx*(patio.bounds.size().x*.5f-.55f),y,b.y-.65f);
                m.surface={Material::TrimPaint,{.7f,.28f,.12f}};
                m.cylinder(base,.24f,.42f,9);
                m.cylinder(base+glm::vec3(0,.39f,0),.28f,.08f,9);
                for (int i=-2;i<=2;++i) {
                    m.surface={Material::TrimPaint,{.18f,.43f,.12f}};
                    const auto stem=base+glm::vec3(i*.077f,.46f,.11f*(i%2));
                    const float h=.22f+.064f*(i%2);
                    m.cylinder(stem,.115f,h,6);
                    m.surface=fabric;
                    m.cylinder(stem+glm::vec3(0,h,0),.075f,.083f,6);
                }
            }
        }
        if (patio.bounds.size().x>7.f && !patio.pool && p.seed%3==0) {
            m.surface=timber;
            for (float x : {-3.45f,3.45f}) {
                m.box({c.x+x,y+2.75f,c.y},{.10f,.09f,2.13f});
            }
            for (int i=-5;i<=5;++i) m.box({c.x,y+2.9f,c.y+.4f*i},{3.74f,.06f,.084f});
        }
    }
    for (auto k=first;k<m.size();++k) m.vertices()[k].pos.y+=p.base;
}

} // namespace gen
