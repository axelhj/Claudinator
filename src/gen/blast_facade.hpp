#pragma once

#include "damage.hpp"
#include "gen/blast_openings.hpp"
#include "gen/ruins.hpp"
#include "gen/roof_damage.hpp"

#include <algorithm>
#include <cmath>

namespace gen::blast {

// A storey often has only two backing triangles at middle detail. Subtract
// the volume from the triangles themselves, including projecting trim. Keep
// each piece outside a clipping plane and pass only the remainder onward.
class Cutter {
    using Polygon=std::vector<Vertex>;
    Polygon inside_,outside_,next_,pieces_;

    void emit(const Polygon& p) {
        for (std::size_t i=2;i<p.size();++i) {
            const auto edge=glm::cross(p[i-1].pos-p[0].pos,p[i].pos-p[0].pos);
            if (glm::dot(edge,p[0].normal)<1.e-6f) continue;
            const auto n=glm::normalize(edge);
            for (auto v:{p[0],p[i-1],p[i]}) {
                v.normal=n;
                pieces_.push_back(v);
            }
        }
    }

    void split(glm::vec3 normal,float limit) {
        if (inside_.empty()) return;
        next_.clear();
        outside_.clear();
        Vertex a=inside_.back();
        float da=glm::dot(a.pos,normal)-limit;
        for (const auto& b:inside_) {
            const float db=glm::dot(b.pos,normal)-limit;
            if ((da<0 && db>0) || (da>0 && db<0)) {
                const float t=da/(da-db);
                Vertex v=a;
                v.pos=glm::mix(a.pos,b.pos,t);
                v.uv=glm::mix(a.uv,b.uv,t);
                v.color=glm::mix(a.color,b.color,t);
                next_.push_back(v);
                outside_.push_back(v);
            }
            if (db<=0) next_.push_back(b);
            if (db>=0) outside_.push_back(b);
            a=b;
            da=db;
        }
        emit(outside_);
        inside_.swap(next_);
    }

public:
    void cut(Polygon& mesh,std::size_t first,const fire::Breach& b,bool ceiling=false) {
        pieces_.clear();
        auto dst=first;
        const float r2=b.radius*b.radius;
        for (auto i=first;i+2<mesh.size();i+=3) {
            const auto a=mesh[i].pos,c=mesh[i+1].pos,d=mesh[i+2].pos;
            const auto lo=glm::min(a,glm::min(c,d)),hi=glm::max(a,glm::max(c,d));
            const auto gap=glm::clamp(b.hit,lo,hi)-b.hit;
            // The deck has its own collapse cut. A wall strike must not
            // eat through the raised ground finish or the ceiling below.
            const bool deck=mesh[i].material==unsigned(Material::Concrete) &&
                            (mesh[i].windowId>>24u)==0x56u && std::abs(mesh[i].normal.y)>.99f;
            const bool solid=b.glassOnly && mesh[i].material!=unsigned(Material::Glass);
            const bool away=ceiling ? std::max(std::abs(gap.x),std::abs(gap.z))>=b.radius :
                                      gap.x*gap.x+gap.z*gap.z>=r2;
            if (solid || (!ceiling && deck) || hi.y<=b.bottom || lo.y>=b.top || away) {
                if (dst!=i) std::copy_n(mesh.begin()+i,3,mesh.begin()+dst);
                dst+=3;
                continue;
            }
            if (b.covers(a) && b.covers(c) && b.covers(d)) continue;
            inside_.assign(mesh.begin()+i,mesh.begin()+i+3);
            split({0,-1,0},-b.bottom);
            split({0,1,0},b.top);
            if (ceiling) {
                const auto hole=roof::opening(b);
                split({1,0,0},hole.max.x);
                split({-1,0,0},-hole.min.x);
                split({0,0,1},hole.max.y);
                split({0,0,-1},-hole.min.y);
            } else if (lo.z==hi.z) {
                const float half=std::sqrt(std::max(0.f,r2-gap.z*gap.z));
                split({1,0,0},b.hit.x+half);
                split({-1,0,0},half-b.hit.x);
            } else if (lo.x==hi.x) {
                const float half=std::sqrt(std::max(0.f,r2-gap.x*gap.x));
                split({0,0,1},b.hit.z+half);
                split({0,0,-1},half-b.hit.z);
            } else {
                for (int j=0;j<16 && !inside_.empty();++j) {
                    const float angle=6.2831853f*j/16.f;
                    const glm::vec3 n(std::cos(angle),0,std::sin(angle));
                    split(n,b.radius+glm::dot(n,b.hit));
                }
            }
        }
        mesh.resize(dst);
        mesh.insert(mesh.end(),pieces_.begin(),pieces_.end());
    }
};

inline constexpr Surface steel{Material::Aluminum,{.18f,.155f,.137f}};
inline constexpr Surface raw{Material::Aluminum,{.48f,.42f,.34f}};

inline void lining(MeshBuilder& m,Footprint box,float base,float top,const fire::Structure& s,
                   const InteriorPlan* plan=nullptr) {
    const bool floorGone=fire::slabGone(s.breaches,base);
    const bool ceilingGone=fire::slabGone(s.breaches,top);
    // A missing pane exposes the room even if no structure was lost.
    // These inward faces and decks stand in for the detailed interior
    // while it is unloaded. The cutter still removes only glass for vents.
    if (!ceilingGone && std::none_of(s.breaches.begin(),s.breaches.end(),[&](const auto& b) {
        return b.top>base && b.bottom<top && b.radius>0.f;
    })) return;
    m.windowId=0x56000000u | std::uint32_t(s.seed&0xffffffu);
    m.surface=charred;
    const auto outline=plan ? plan->outline : town::Outline{};
    for (const auto& [f,w]:parcel::walls(box,outline,base))
        m.block(f,{{0,0},{w,top-base}},-.027f,0,kBack);
    const auto first=m.size();
    const auto face=[&](Footprint bounds,float y,float sign) {
        const auto at=bounds.centre(),half=bounds.size()*.5f;
        if (half.x>.005f && half.y>.005f)
            m.quad({at.x,y,at.y},{half.x,0,0},{0,0,sign*half.y});
    };
    const auto deck=[&](bool gone,float y,float sign) {
        if (outline.angular()) {
            const auto r=outline.ring(box.min,box.max);
            if (!gone) return parcel::cap(m,r,r.count,y,sign<0);
            const auto inner=parcel::inset(r,rim);
            for (int i=0;i<r.count;++i) {
                const auto a=r[i],b=r.next(i),c=inner.next(i),d=inner[i];
                using parcel::at;
                if (sign<0) m.quad(at(a,y),at(b,y),at(c,y),at(d,y),a,b,c,d);
                else m.quad(at(a,y),at(d,y),at(c,y),at(b,y),a,d,c,b);
            }
            return;
        }
        if (!gone || !plan) return face(box,y,sign);
        const auto gap=plan->floors[plan->floorAt(sign>0.f ? top : base)].bounds.inset(rim);
        const auto a=glm::clamp(gap.min,box.min,box.max),b=glm::clamp(gap.max,box.min,box.max);
        face({box.min,{a.x,box.max.y}},y,sign);
        face({{b.x,box.min.y},box.max},y,sign);
        face({{a.x,box.min.y},{b.x,a.y}},y,sign);
        face({{a.x,b.y},{b.x,box.max.y}},y,sign);
    };
    deck(ceilingGone,top-slabDepth,1);
    const float ground=plan ? std::max(capLift,plan->door.y) : capLift;
    deck(floorGone,base==0.f ? ground : base,-1);
    for (auto k=first;k<m.size();++k) finishDeck(m.vertices()[k]);
    m.windowId=0;
}

inline void bar(MeshBuilder& m,glm::vec3 a,glm::vec3 b,float width,float height) {
    const auto along=glm::normalize(b-a);
    const auto side=std::abs(along.y)>.9f ? glm::vec3(1,0,0) : glm::vec3(0,1,0);
    const auto u=glm::normalize(glm::cross(side,along))*width;
    const auto v=glm::cross(along,u)*(height/width);
    m.beam(a-u-v,b-u-v,u*2.f,v*2.f);
}

// Expose the depth of the broken deck. Keep the torn ends away from
// overhanging corners and let a later bomb cut through earlier edges.
inline void roofEdge(MeshBuilder& m,const fire::Breach& b,Footprint bounds,town::Outline outline,int lod) {
    const auto hole=roof::opening(b);
    Rng random(rng::hash(int(b.top*100.f),int(b.hit.x*100.f),0x6C25));
    m.windowId=0;
    for (const auto& [frame,width]:footprintWalls(hole.min,hole.max,b.top)) {
        const int n=std::max(3,int(std::ceil(width/.73f)));
        for (int i=0;i<n;++i) {
            const auto x=width*(i+.5f)/n;
            const auto p=frame.at(x,0);
            if (!parcel::inside(bounds,outline,{p.x,p.z},.6f)) continue;
            const float length=.5f*width/n;
            m.surface=charred;
            m.block(frame,{{x-length,-.23f},{x+length,random.uniform(.045f,.17f)}},-.06f,.18f,kAllFaces);
            if (lod>=2) continue;
            const auto edge=frame.at(x,-.073f);
            m.surface=steel;
            bar(m,edge,edge-frame.out*random.uniform(.16f,.74f)+glm::vec3(0,random.uniform(-.22f,.13f),0),.018f,.018f);
        }
    }
}

inline void tornMetal(MeshBuilder& m,const Frame& f,float edge,float sign,float height,int lod,Rng& rng) {
    const int n=std::max(3,int(height/(lod ? .95f : .45f)));
    for (int i=0;i<n;++i) {
        const float y0=height*i/n,y1=height*(i+1)/n;
        const float flap=rng.uniform(.09f,.64f)*sign;
        const float curl=rng.uniform(.14f,.57f);
        const auto a=f.at(edge-sign*.44f,y0,.036f),b=f.at(edge-sign*.44f,y1,.036f);
        const auto c=f.at(edge-sign*.14f,y0,curl*.6f),d=f.at(edge-sign*.11f,y1,curl*.34f);
        const auto e=f.at(edge+flap,y0,curl),g=f.at(edge+flap*.67f,y1-.07f,curl*.85f);
        const auto fold=[&](glm::vec3 l,glm::vec3 r,glm::vec3 t,glm::vec3 u) {
            m.quad(l,r,t,u,{0,0},{.52f,0},{.52f,.67f},{0,.67f});
            m.quad(l,u,t,r,{0,0},{0,.67f},{.52f,.67f},{.52f,0});
        };
        m.surface={Material::CorrugatedSteel,rng.uniform(.13f,.29f)*glm::vec3(1.f,.82f,.7f)};
        fold(a,c,d,b);
        m.surface.tint*=rng.uniform(1.1f,2.1f);
        fold(c,e,g,d);
        if (!lod) {
            m.surface=raw;
            bar(m,e,g,.015f,.009f);
        }
    }
}

inline void wreckage(MeshBuilder& m,const Opening& o,int lod,Rng& rng,bool lostFloor) {
    const auto& f=o.frame;
    const float w=o.hi-o.lo;
    const int n=std::clamp(int(2.4f*w),5,46)/(lod ? 3 : 1);
    const auto floor=o.clear(1.89f);
    for (int i=0;i<n && !lostFloor && floor.y-floor.x>.34f;++i) {
        const float x=rng.uniform(floor.x+.17f,floor.y-.17f);
        const float z=rng.uniform(-1.45f,-.21f);
        const float r=rng.uniform(.05f,.17f);
        const auto a=f.at(x,r+.01f,z);
        const float end=std::clamp(x+rng.uniform(-.72f,.72f),floor.x,floor.y);
        const float rise=rng.uniform(.05f,.36f);
        const auto b=f.at(end,r+rise,z-rng.uniform(.11f,.44f));
        m.surface=i%3 ? charred : steel;
        m.surface.tint*=rng.uniform(.74f,2.2f);
        bar(m,a,b,r,r*.79f);
    }
    const int tails=std::max(1,int(w/2.5f));
    for (int j=0;j<tails;++j) {
        const float x=o.lo+w*(j+.5f)/tails;
        if (x<o.mitre.x*.35f || x>o.wallWidth-o.mitre.y*.35f) continue;
        const float y=o.height-.21f,drop=std::min(o.height*.27f,rng.uniform(.39f,1.28f));
        const auto kink=f.at(x+.12f,y-drop*.43f,.04f);
        m.surface=j%3 ? steel : raw;
        bar(m,f.at(x,y,-.35f),kink,.026f,.035f);
        bar(m,kink,f.at(x+rng.uniform(-.37f,.37f),y-drop,-.12f),.026f,.035f);
    }
}

inline void frameOpening(MeshBuilder& m,const Opening& o,bool industrial,int lod,std::uint64_t seed,
                         bool floorGone=false,bool ceilingGone=false) {
    const auto& f=o.frame;
    Rng rng(rng::hash(seed,0xC172,int(f.origin.y*100),int(f.out.x),int(f.out.z),int(o.lo*100)));
    const float h=o.height,w=o.hi-o.lo;
    const float behind=std::min(o.depth*.42f,2.1f);
    const auto band=[&](float bottom,float top,float depth,float front) {
        if (o.mitre==glm::vec2(0)) {
            m.block(f,{{o.lo,bottom},{o.hi,top}},-depth,front,kAllFaces);
            return;
        }
        // Stop at the corner bisector even if only one of the two faces
        // was hit. Otherwise a wide strip protrudes from the unhit wall.
        const auto safe=[](float w,float run) { return (w-.02f)/std::max(.0001f,run); };
        depth=std::min({depth,safe(o.hi,o.mitre.x),safe(o.wallWidth-o.lo,o.mitre.y),
                         safe(o.wallWidth,o.mitre.x+o.mitre.y)});
        if (depth+front<.01f) return;
        const auto near=o.clear(std::max(-front,0.f)),far=o.clear(depth);
        const auto q=[&](float x,float z) {
            const auto v=f.at(x,0,z);
            return glm::vec2(v.x,v.z);
        };
        const std::array<glm::vec2,4> section{{q(near.x,front),q(near.y,front),
                                              q(far.y,-depth),q(far.x,-depth)}};
        parcel::prism(m,section,4,f.origin.y+bottom,f.origin.y+top);
    };
    m.surface=charred;
    band(-.12f,.015f,floorGone ? rim : behind,.065f);
    band(h-.185f,h-.018f,ceilingGone ? rim : behind,.054f);
    m.surface=steel;
    band(h-.29f,h-.186f,.42f,-.044f);
    columns(o,[&](float x) {
        m.surface=steel;
        if (lod) {
            m.block(f,{{x-.12f,.01f},{x+.12f,h-.18f}},-.46f,-.12f,kAllFaces);
            return;
        }
        m.block(f,{{x-.034f,.01f},{x+.034f,h-.18f}},-.47f,-.12f,kAllFaces);
        for (auto z:{-.48f,-.15f})
            m.block(f,{{x-.138f,.01f},{x+.138f,h-.18f}},z,z+.038f,kAllFaces);
        m.surface=charred;
        m.block(f,{{x-.169f,0},{x+.169f,.23f}},-.53f,-.07f,kAllFaces);
    });
    for (float sign:{1.f,-1.f}) {
        const float x=sign>0 ? o.lo : o.hi;
        if (x<std::max(.42f,o.mitre.x*.25f+.18f) ||
            x>o.wallWidth-std::max(.42f,o.mitre.y*.25f+.18f)) continue;
        m.surface=charred;
        m.block(f,{{x-.107f,.01f},{x+.107f,h-.185f}},-.245f,.026f,kAllFaces);
        if (lod>=2) continue;
        if (industrial) tornMetal(m,f,x,sign,h,lod,rng);
        else {
            for (float y=.07f;y<h-.38f;) {
                const float end=std::min(y+rng.uniform(.19f,.56f),h-.23f);
                const float depth=rng.uniform(.04f,.18f);
                m.surface=charred;
                m.surface.tint*=rng.uniform(.52f,2.1f);
                m.block(f,{{x-depth,y},{x+depth,end}},-.22f,depth,kAllFaces);
                if (!lod && rng.chance(.42f)) {
                    m.surface=raw;
                    bar(m,f.at(x,y,0),f.at(x+sign*rng.uniform(.2f,.47f),y+.08f,-.12f),.018f,.024f);
                }
                y=end+.027f;
            }
        }
    }
    if (lod>=2) return;
    if (w>1.5f) wreckage(m,o,lod,rng,floorGone);
    if (floorGone && !lod) {
        const auto range=o.clear(rim+.69f);
        for (float x=range.x+.18f;x<range.y;x+=rng.uniform(.24f,.52f)) {
            const float length=rng.uniform(.16f,.69f);
            m.surface=charred;
            bar(m,f.at(x,-.06f,-rim+.09f),f.at(x,-.13f,-rim-length*.51f),.085f,.066f);
            m.surface=raw;
            bar(m,f.at(x,-.1f,-rim),f.at(x+.12f,-length,-rim-length),.018f,.018f);
        }
    }
    if (!lod) {
        for (float x=o.lo;x<o.hi-.15f;) {
            const float end=std::min(x+rng.uniform(.24f,.75f),o.hi);
            m.surface=charred;
            m.surface.tint*=rng.uniform(.63f,2.3f);
            const float bottom=h-rng.uniform(.17f,.26f);
            m.block(f,{{x,bottom},{end,h-.031f}},-.07f,rng.uniform(.076f,.19f),kAllFaces);
            x=end+.026f;
        }
    }
}

}

namespace gen {

inline void blastFacade(MeshBuilder& m,std::size_t first,const Placement& p,const fire::Structure& s,int lod,
                        const terrain::Island* land=nullptr,glm::dvec2 origin={}) {
    if (!s.steel || s.breaches.empty() || s.ruined()) return;
    const auto plan=interiorPlan(p,{});
    if (!plan && !p.dealership()) return;
    if (plan) {
        for (const auto& floor:plan->floors) blast::lining(m,floor.bounds,floor.base,floor.top,s,&*plan);
        if (plan->hall && plan->hall->officeFace>=0)
            blast::lining(m,plan->hall->bounds,0,plan->hall->height,s);
    }
    blast::Cutter cutter;
    std::vector<blast::Opening> edges;
    for (const auto& b:s.breaches) {
        if (b.radius<=0 || b.top<=b.bottom) continue;
        cutter.cut(m.vertices(),first,b);
        if (b.roof) {
            auto cut=b;
            cut.bottom=b.top-.45f;
            cut.top=roof::limit(b.top,plan ? &*plan : nullptr);
            cutter.cut(m.vertices(),first,cut,true);
            auto bounds=plan ? plan->floors[plan->floorAt(b.top-.1f)].bounds : p.footprint;
            if (plan && plan->hall && b.top==plan->hall->height) bounds=plan->hall->bounds;
            blast::roofEdge(m,b,bounds,p.outline,lod);
        }
        if (b.glassOnly) continue;
        if (!plan) {
            blast::exposures(edges,p.footprint,b.bottom,b.top,b);
            continue;
        }
        for (const auto& floor:plan->floors)
            blast::exposures(edges,floor.bounds,floor.base,floor.top,b,p.outline);
        if (plan->hall && plan->hall->officeFace>=0)
            blast::exposures(edges,plan->hall->bounds,0,plan->hall->height,b);
    }
    m.windowId=0;
    for (const auto& edge:edges) {
        if (p.dealership() && edge.frame.out.z>0.f) continue;
        const float base=edge.frame.origin.y;
        blast::frameOpening(m,edge,s.industrial,lod,p.seed,fire::slabGone(s.breaches,base),
                            fire::slabGone(s.breaches,base+edge.height));
    }
    if (plan) rubbleWall(&m,nullptr,p,s,*plan,lod,land,origin);
}

}
