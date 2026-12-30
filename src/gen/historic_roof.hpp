#pragma once

#include "gen/building.hpp"

#include <algorithm>
#include <cmath>

namespace gen::stone::roof {

inline constexpr Surface lead{Material::StandingSeam,{.29f,.335f,.36f}};
inline constexpr Surface patina{Material::StandingSeam,{.21f,.385f,.347f}};

struct Profile {
    // Measured in from either eave. A straight pitch has its shoulder
    // on the ridge, a mansard has a steeper lower run and a zinc cap.
    float run, rise, shoulder, shoulderHeight;
    Surface tiles, metal;
    bool mansard() const { return shoulder < run; }
    float pitch() const { return shoulderHeight/shoulder; }
};

inline Profile profile(const OfficeParams& p) {
    Rng r(rng::hash(p.seed,0x5107E));
    const bool light=p.stone==StoneHouse::Limestone;
    const auto run=p.box.size().y*.5f;
    const bool mansard=run>3.64f && r.chance(light ? .51f : .26f);
    const auto metal=r.chance(.26f) ? patina : lead;
    const bool clay=!mansard && r.chance(light ? .25f : .47f);
    constexpr glm::vec3 slate[]={{.595f,.751f,.906f},{.43f,.481f,.61f},{.64f,.55f,.52f},{.39f,.528f,.568f}};
    constexpr glm::vec3 terracotta[]={{2.55f,.65f,.29f},{2.15f,.84f,.47f},{2.04f,.421f,.215f}};
    const Surface tiles{Material::Shingles,clay ? r.pick(terracotta) : r.pick(slate)};
    if (!mansard) {
        const float h=std::min(4.05f,std::max(2.4f,run*r.uniform(.49f,.755f)));
        return {run,h,run,h,tiles,metal};
    }
    const float lower=r.uniform(2.28f,2.77f);
    return {run,lower+r.uniform(.68f,1.18f),r.uniform(1.02f,1.49f),lower,tiles,metal};
}

inline void cover(MeshBuilder& m,const OfficeParams& p,const Profile& roof,float h,int lod) {
    const auto& b=p.box;
    m.surface=roof.tiles;
    if (!roof.mansard()) {
        m.gableRoof(b.min,b.max,h,roof.rise,true,0.f,&p.facade.wall);
    } else {
        const auto across=glm::vec3(b.size().x,0,0);
        const auto side=[&](float x,float z,float sign) {
            const glm::vec3 start(x,h,z);
            const auto end=start+across*sign;
            const auto knee=glm::vec3(0,roof.shoulderHeight,-sign*roof.shoulder);
            const auto peak=glm::vec3(0,roof.rise,-sign*roof.run);
            const float length=b.size().x;
            const auto slope=[&](glm::vec3 a,glm::vec3 c) {
                const float d=glm::length(a-c);
                m.quad(start+a,end+a,end+c,start+c,{0,0},{length,0},{length,d},{0,d});
            };
            m.surface=roof.tiles;
            slope({},knee);
            m.surface=roof.metal;
            slope(knee,peak);
            if (!lod) {
                const float y=h+roof.shoulderHeight,z0=z-sign*roof.shoulder;
                m.box({b.centre().x,y,z0},{length*.5f,.063f,.133f},kFront|kBack|kTop|kBottom);
            }
            // Close each end at both pitches, including roofs exposed
            // above the shorter half of an attached pair.
            const auto toMid=glm::vec3(0,0,-sign*roof.run);
            m.surface=p.facade.wall;
            const auto wall=[&](glm::vec3 origin,bool far) {
                const auto at=[&](glm::vec3 pt) {return glm::vec2(pt.z,pt.y);};
                const auto a=far ? toMid : glm::vec3{};
                const auto d=far ? glm::vec3{} : toMid;
                const auto u=far ? peak : knee, v=far ? knee : peak;
                m.quad(origin+a,origin+u,origin+v,origin+d,at(a),at(u),at(v),at(d));
            };
            wall(start,false);
            wall(end,true);
        };
        side(b.min.x,b.max.y,1);
        side(b.max.x,b.min.y,-1);
        m.quad({b.centre().x,h,b.centre().y},{b.size().x*.5f,0,0},{0,0,roof.run});
    }
    if (lod) return;
    m.surface=roof.metal;
    m.box({b.centre().x,h+roof.rise+.012f,b.centre().y},{b.size().x*.5f,.052f,.13f},kNoBottom);
}

// The dormer cheek meets the lower roof slope. End the cap inside
// that slope rather than carrying a horizontal box through the ridge.
inline void dormer(MeshBuilder& m,Frame f,float x,float h,const Profile& roof,
                   const FacadeSpec& facade,int i,int lod) {
    auto pane=defaultWindow(WindowKind::Dormer);
    pane.frameSurface=facade.a.frameSurface;
    pane.trimSurface=facade.a.trimSurface;
    pane.sillTrim=pane.lintel=pane.shutters=false;
    pane.height=roof.mansard() ? 1.17f : .98f;
    pane.width=roof.mansard() ? .88f : .8f;
    pane.depth=.094f;
    pane.sill=.215f;
    pane.rows=1;
    pane.arch=(facade.seed>>3)%4==2;
    const bool peaked=(facade.seed>>3)%3!=0;
    const float setback=roof.mansard() ? .132f : .445f;
    const float base=h+setback*roof.pitch()-.044f;
    const float top=base+pane.sill+pane.height+.18f;
    const float half=.5f*pane.width+.175f;
    const float back=(top-h+.15f)/roof.pitch()-setback;
    const float rise=peaked ? .315f : 0.f;
    f.origin-=setback*f.out;
    const Rect cell{{x-half,base},{x+half,top}};
    const auto stone=pane.trimSurface;
    if (lod) {
        m.surface=stone;
        m.face(f,cell);
    }
    addWindowModule(m,f,cell,pane,stone,windowId(rng::hash(facade.seed,i),Glass::Home),lod);
    m.surface=roof.metal;
    m.block(f,cell,-back,0,kLeft|kRight);
    const float edge=half+.082f;
    if (peaked) {
        const float rear=std::min(roof.run-.03f-setback,back+rise/roof.pitch());
        const auto lo=f.at(x-edge,top,-rear),hi=f.at(x+edge,top,.09f);
        const auto a=glm::min(lo,hi),b=glm::max(lo,hi);
        m.gableRoof({a.x,a.z},{b.x,b.z},top,rise,false,0,&stone);
    } else {
        m.block(f,{{x-edge,top},{x+edge,top+.087f}},-back,.09f,kTop|kFront|kLeft|kRight);
    }
    if (lod) return;
    m.surface=stone;
    m.block(f,{{x-half,base+pane.sill-.077f},{x+half,base+pane.sill}},-.13f,.106f);
    m.block(f,{{x-edge,top-.073f},{x+edge,top}},0,.074f);
    if (!peaked) return;
    // A small raised stone finial in the tympanum of the pediment.
    m.surface=facade.doorSpec.frameSurface;
    m.quad(f.at(x,top+.117f,.109f),f.right*.079f+f.up*.06f,f.up*.06f-f.right*.079f);
}

inline void flue(MeshBuilder& m,glm::vec3 at,float height) {
    const glm::vec3 up(0,height,0);
    constexpr int n=7;
    const auto ray=[](int i) {
        const float angle=6.283185307f*float(i%n)/float(n);
        return glm::vec3(std::cos(angle),0,-std::sin(angle));
    };
    for (int i=0;i<n;++i) {
        const auto a=ray(i),b=ray(i+1);
        const auto ring=[&](glm::vec3 start,glm::vec3 end,float r0,float r1) {
            m.quad(start+a*r0,start+b*r0,end+b*r1,end+a*r1,{0,0},{.12f,0},{.12f,.4f},{0,.4f});
        };
        m.surface={Material::TrimPaint,{.479f,.144f,.059f}};
        const auto cap=at+up,lip=cap-glm::vec3(0,.082f,0);
        ring(at,lip,.149f,.107f);
        ring(lip,cap,.107f,.152f);
        ring(cap,cap,.152f,.095f);
        m.surface={Material::TrimPaint,{.025f,.02f,.017f}};
        m.tri(cap,cap+a*.095f,cap+b*.095f,{0,0},{.12f,0},{0,.12f});
    }
}

inline void stacks(MeshBuilder& m,const OfficeParams& p,const Profile& roof,float h,int lod) {
    const auto& b=p.box;
    Rng r(rng::hash(p.seed,0xFE12F));
    const bool left=r.chance(.5f);
    const int count=b.size().x>10.f && r.chance(.44f) ? 2 : 1;
    for (int i=0;i<count;++i) {
        const float x=left!=bool(i) ? b.min.x+.52f : b.max.x-.52f;
        const int pots=r.range(2,3);
        const float halfZ=.198f*pots;
        const float top=h+roof.rise+(i ? .51f : r.uniform(.68f,1.1f));
        const auto c=glm::vec3(x,top,b.centre().y);
        m.surface=p.stone==StoneHouse::Limestone && (p.seed&4) ? p.facade.groundWall :
            Surface{Material::Brick,{.812f,.796f,.751f}};
        m.box(c-glm::vec3(0,1.02f,0),{.322f,1.02f,halfZ},kNoBottom);
        if (lod>=2) continue;
        m.surface=p.facade.a.trimSurface;
        m.box(c,{.375f,.083f,halfZ+.076f});
        if (!lod) {
            m.surface=roof.metal;
            m.box(c-glm::vec3(0,top-h-roof.rise+.077f,0),{.354f,.181f,halfZ+.037f},kNoBottom);
            m.surface=p.facade.groundWall;
            m.box(c-glm::vec3(0,.241f,0),{.344f,.052f,halfZ+.03f});
        }
        for (int j=0;j<pots;++j) {
            const auto base=c+glm::vec3(0,.083f,.396f*(j-.5f*(pots-1)));
            const float pot=.426f-j*.046f;
            if (!lod) flue(m,base,pot);
            else {
                m.surface={Material::TrimPaint,{.425f,.139f,.055f}};
                m.box(base+glm::vec3(0,pot*.5f,0),{.125f,pot*.5f,.125f},kNoBottom);
            }
        }
    }
}

// A masonry verge follows each rake and the break in the mansard. An
// attached pair shares one raised divider inset from the ownership seam.
inline void coping(MeshBuilder& m,const OfficeParams& p,const Profile& roof,float h) {
    const auto& b=p.box;
    for (const int end:{1,3}) {
        const bool shared=p.partyWalls&(1u<<end);
        if (shared && (end==3 || (p.seed&8))) continue;
        const float side=end==1 ? 1.f : -1.f;
        const float x=end==1 ? b.max.x : b.min.x;
        const float lip=shared ? -.016f : .054f;
        const float height=shared ? .211f : .122f;
        const auto cap=[&](glm::vec3 a,glm::vec3 z) {
            const glm::vec3 course((lip-.032f)*side,-.053f,0),ledge(side*lip,height,0);
            m.surface=p.facade.a.trimSurface;
            m.beam(a+course,z+course,{-side*.157f,0,0},{0,height+.053f,0});
            m.surface=shared ? roof.metal : p.facade.a.trimSurface;
            m.surface.tint*=.841f;
            m.beam(a+ledge,z+ledge,{-side*.221f,0,0},{0,.064f,0});
        };
        for (const float dir:{-1.f,1.f}) {
            const float edge=dir<0 ? b.min.y : b.max.y;
            const glm::vec3 low(x,h,edge),peak(x,h+roof.rise,b.centre().y);
            if (roof.mansard()) {
                const auto bend=low+glm::vec3(0,roof.shoulderHeight,-dir*roof.shoulder);
                cap(low,bend);
                cap(bend,peak);
            } else cap(low,peak);
        }
    }
}

// Cast-iron rooflights over the courtyard. The sash lies on the upper
// pitch only, clear of the ridge, lead flashing and chimney pots.
inline void atticLights(MeshBuilder& m,const OfficeParams& p,const Profile& roof,float h) {
    Rng r(rng::hash(p.seed,0xCE17));
    if (r.chance(.207f)) return;
    const auto& b=p.box;
    const glm::vec3 slope(0,roof.mansard() ? roof.shoulderHeight-roof.rise : -roof.rise,
                           roof.mansard() ? roof.shoulder-roof.run : -roof.run);
    const auto right=glm::vec3(1,0,0),down=glm::normalize(slope);
    const float half=r.chance(.52f) ? .448f : .624f;
    const float length=glm::length(slope);
    const float mid=length*r.uniform(.407f,.566f);
    const float depth=std::min(length*.25f,.734f);
    const auto bays=repeatAlong(b.size().x-1.83f,r.uniform(3.683f,5.267f));
    for (int i=0;i<bays.count;++i) {
        const float x=b.min.x+.915f+bays.centre(i);
        const Frame f{{x,h+roof.rise,b.centre().y},right,down,glm::cross(right,down)};
        const Rect outer{{-half,mid-depth},{half,mid+depth}};
        const auto inset=outer.inset(.068f);
        m.surface=roof.metal;
        m.block(f,outer,-.023f,.109f,kNoBack);
        m.surface={Material::Glass,{.714f,.782f,.805f}};
        m.windowId=windowId(rng::hash(p.seed,0x5117,i),Glass::Home);
        m.face(f,inset,.123f);
        m.windowId=0;
        m.surface=roof.metal;
        m.block(f,{{-.023f,inset.min.y},{.023f,inset.max.y}},.095f,.145f,kNoBack);
        m.face(f,{{inset.min.x,mid-.022f},{inset.max.x,mid+.022f}},.139f);
    }
}

inline void roundVent(MeshBuilder& m,const Frame& f,const FacadeSpec& s,float x,float y,int lod) {
    const int count=lod ? 8 : 12;
    const auto radial=[&](int i) {
        const float t=6.283185307f*float(i%count)/float(count);
        return f.right*std::cos(t)+f.up*std::sin(t);
    };
    const auto centre=f.at(x,y,.035f),face=f.at(x,y,.148f);
    constexpr Surface iron{Material::Aluminum,{.075f,.079f,.081f}};
    for (int i=0;i<count;++i) {
        const auto u=radial(i),v=radial(i+1);
        m.surface=iron;
        m.tri(centre,centre+u*.518f,centre+v*.518f,{0,0},{.52f,0},{.52f,.193f});
        m.surface=s.a.trimSurface;
        m.surface.tint*=i%2 ? .931f : 1.f;
        const auto a=face+u*.435f,b=face+v*.435f,c=face+v*.589f,d=face+u*.589f;
        m.quad(a,d,c,b,{0,0},{.15f,0},{.15f,.308f},{0,.235f});
        if (!lod) {
            const auto back=f.out*.148f;
            m.quad(d,d-back,c-back,c,{0,0},{.148f,0},{.148f,.308f},{0,.308f});
            m.quad(a,b,b-back,a-back,{0,0},{.235f,0},{.235f,.148f},{0,.148f});
        }
    }
    if (lod) return;
    m.surface=s.doorSpec.frameSurface;
    for (int i=-3;i<=3;++i) {
        const float v=i*.101f;
        const float width=std::sqrt(.442f*.442f-v*v);
        m.face(f,{{x-width,y+v-.025f},{x+width,y+v+.025f}},.091f);
    }
}

inline float draw(MeshBuilder& m,const OfficeParams& p,const Wall& front,int lod) {
    const auto& f=p.facade;
    const auto roof=profile(p);
    const float h=facadeHeight(f);
    cover(m,p,roof,h,lod);
    if (!lod) {
        coping(m,p,roof,h);
        atticLights(m,p,roof,h);
    }
    if (lod<2) {
        const auto bays=repeatAlong(front.width-2.f*f.corner,f.bay);
        const int step=roof.mansard() && bays.count<=5 ? 1 : 2;
        const int start=step>1 && bays.count%2==0 ? int(p.seed&1u) : 0;
        for (int i=start;i<bays.count;i+=step)
            dormer(m,front.frame,f.corner+bays.centre(i),h,roof,f,i,lod);
    }
    stacks(m,p,roof,h,lod);
    return roof.rise;
}

} // namespace gen::stone::roof
