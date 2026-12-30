#pragma once

#include "gen/plant_parts.hpp"
#include "gen/roof_plan.hpp"
#include "gen/roof_rim.hpp"

namespace gen::rooftop {

constexpr Surface zinc{Material::Aluminum,{.646f,.682f,.697f}};
constexpr Surface steel{Material::Aluminum,{.178f,.203f,.221f}};
constexpr Surface grille{Material::TrimPaint,{.079f,.087f,.093f}};

inline void deck(MeshBuilder& m,const OfficeParams& p,Footprint stairs,float h,
                 const Surface& wall,int lod) {
    if (lod>=2 || !accessibleRoof(p))
        return flatRoof(m,p.box,h,p.parapet,wall,lod);
    constexpr Surface covers[]{
        {Material::Concrete,{.402f,.432f,.448f}}, {Material::Concrete,{.691f,.654f,.594f}},
        {Material::Concrete,{.554f,.529f,.492f}}, {Material::Concrete,{.856f,.849f,.833f}},
        {Material::Concrete,{.579f,.573f,.563f}}, {Material::Concrete,{.447f,.469f,.493f}}};
    const auto style=rng::hash(p.seed,0x71CD);
    const auto finish=p.facade.frenchBalconies ? Surface{Material::FloorTile,{.854f,.633f,.471f}}
                                                : covers[style%6];
    const auto path=style%2 ? Surface{Material::Paving,{.932f,.909f,.853f}}
                            : Surface{Material::Concrete,{.385f,.367f,.355f}};
    // A single, continuous surface split at the service path and dark
    // perimeter. World-scale UVs and shared edges avoid overlay flicker.
    const auto fill=[&](float x,float z,float X,float Z,Surface s) {
        if (X<=x || Z<=z) return;
        m.surface=s;
        m.quad({x,h,Z},{X,h,Z},{X,h,z},{x,h,z},{x,-Z},{X,-Z},{X,-z},{x,-z});
    };
    const auto lo=p.box.min,hi=p.box.max;
    const auto a=lo+.542f,b=hi-.542f;
    const Surface felt{Material::Concrete,finish.tint*.536f};
    fill(lo.x,lo.y,hi.x,a.y,felt);
    fill(lo.x,b.y,hi.x,hi.y,felt);
    fill(lo.x,a.y,a.x,b.y,felt);
    fill(b.x,a.y,hi.x,b.y,felt);
    const auto unit=roofUnit(p.box,stairs,h);
    const float x=stairs.centre().x, centre=(unit.min.x+unit.max.x)*.5f;
    const float left=std::max(a.x,std::min(x,centre)-.567f);
    const float right=std::min(b.x,std::max(x,centre)+.567f);
    const float z0=stairs.max.y+.161f,z1=std::min(b.y,z0+1.034f);
    const float to=std::clamp(unit.max.z+.292f,z1,b.y);
    fill(a.x,a.y,b.x,z0,finish);
    fill(a.x,z0,left,z1,finish);
    fill(left,z0,right,z1,path);
    fill(right,z0,b.x,z1,finish);
    fill(a.x,z1,centre-.567f,to,finish);
    fill(centre-.567f,z1,centre+.567f,to,path);
    fill(centre+.567f,z1,b.x,to,finish);
    fill(a.x,to,b.x,b.y,finish);
    roofRim(m,p.box,h,p.parapet,wall,lod);
}

inline void stairHouse(MeshBuilder& m,const OfficeParams& p,Footprint stairs,float h,int lod) {
    const auto style=rng::hash(p.seed,0xED54);
    const Surface finish=p.style==OfficeStyle::Loft && style%3 ? p.facade.wall :
        style%2 ? Surface{Material::Aluminum,{.472f,.515f,.529f}} :
                  Surface{Material::Concrete,{.949f,.906f,.808f}};
    drawEntry(m,stairs,h,false,lod,&finish);
    const auto a=stairs.min,b=stairs.max,c=stairs.centre();
    if (style%5!=0 && stairs.size().y>3.f) {
        const float span=stairs.size().y-.716f;
        const float rise=h+2.882f;
        m.surface=zinc;
        m.box({c.x,h+2.784f,c.y},{.684f,.098f,span*.5f},kNoBottom);
        m.surface={Material::Aluminum,{.142f,.249f,.297f}};
        const int count=lod ? 1 : std::clamp(int(span/1.26f),2,7);
        const float step=span/count;
        for (int i=0;i<count;++i) {
            const float z=c.y-.5f*span+(i+.5f)*step;
            m.quad({c.x,rise+.016f,z},{.595f,0,0},{0,0,-step*.5f+.056f});
        }
    }
    if (lod) return;
    const Frame f{{c.x,h,b.y+.15f}};
    m.surface=steel;
    for (float x:{a.x-.17f,b.x+.17f})
        m.box({x,h+2.389f,c.y},{.037f,.041f,.5f*stairs.size().y+.141f});
    // A small escape-route placard under the existing hood. No extra
    // door or railing crosses the player's exit.
    m.surface={Material::TrimPaint,{.059f,.253f,.201f}};
    m.block(f,{{-.416f,2.32f},{.416f,2.517f}},0,.073f,kNoBack);
    m.surface={Material::Lamp,{.755f,.969f,.718f}};
    for (int i=0;i<4;++i)
        m.face(f,{{-.247f+.073f*i,2.361f},{-.177f+.073f*i,2.397f+.027f*i}},.085f);
    m.face(f,{{.083f,2.403f},{.213f,2.433f}},.085f);
    m.tri(f.at(.211f,2.36f,.085f),f.at(.279f,2.418f,.085f),f.at(.211f,2.481f,.085f),
          {0,0},{.068f,.058f},{0,.121f});
}

inline void fan(MeshBuilder& m,glm::vec3 at,float radius,int lod) {
    m.surface=grille;
    if (lod) {
        // At street-block distance only the dark top of the grille is
        // visible. Keep its octagonal outline and omit the 45 mm rim and
        // the underside buried in the metal lid.
        const auto top=at+glm::vec3(0,.045f,0);
        const auto rim=[&](int i) {
            const float a=(i%8)*.7853981634f;
            return glm::vec2(std::cos(a),-std::sin(a))*radius;
        };
        for (int i=0;i<8;++i) {
            const auto a=rim(i),b=rim(i+1);
            m.tri(top,top+glm::vec3(a.x,0,a.y),top+glm::vec3(b.x,0,b.y),{0,0},a,b);
        }
        return;
    }
    m.cylinder(at,radius,.045f,14);
    m.surface=steel;
    m.cylinder(at+glm::vec3(0,.039f,0),radius*.247f,.067f,8);
    m.surface=zinc;
    for (int i=0;i<5;++i) {
        const float t=3.14159265f*i/5;
        const glm::vec3 axis(std::cos(t),0,std::sin(t));
        const auto across=glm::cross(glm::vec3(0,1,0),axis);
        for (float sign:{-1.f,1.f})
            m.quad(at+axis*(radius*.594f*sign)+glm::vec3(0,.067f,0),axis*(.373f*radius),across*.016f);
    }
}

inline void airHandler(MeshBuilder& m,LocalBox b,std::uint64_t seed,int lod) {
    const auto c=(b.max+b.min)*.5f,r=(b.max-b.min)*.5f;
    m.surface=steel;
    m.box(c-glm::vec3(0,r.y-.109f,0),{r.x-.084f,.109f,r.z-.083f},kRight|kLeft|kFront|kBack);
    m.surface=seed%2 ? zinc : Surface{Material::Aluminum,{.45f,.491f,.48f}};
    m.box(c+glm::vec3(0,.057f,0),{r.x,r.y-.145f,r.z},kRight|kLeft|kFront|kBack|kBottom);
    m.surface=steel;
    m.box(c+glm::vec3(0,r.y-.112f,0),{r.x+.035f,.043f,r.z+.035f});
    const int count=r.x>2.f ? 3 : seed%2 ? 2 : 1;
    const float step=2*r.x/count;
    for (int i=0;i<count;++i)
        fan(m,{b.min.x+(i+.5f)*step,b.max.y-.07f,c.z},std::min(r.z*.804f,step*.413f),lod);
    const auto walls=footprintWalls({b.min.x,b.min.z},{b.max.x,b.max.z},b.min.y);
    for (int i=0;i<4;++i) {
        const auto& [f,w]=walls[i];
        const float end=i%2 ? w-.127f : w-.576f;
        const float top=2*r.y-.282f;
        m.surface=grille;
        m.face(f,{{.131f,.321f},{end,top}},.012f);
        if (lod) continue;
        m.surface=zinc;
        for (int j=0;j<6;++j) {
            const float y=glm::mix(.344f,top,(j+.36f)/6);
            m.block(f,{{.127f,y},{end,y+.048f}},.007f,.074f,kFront|kTop);
        }
        if (i%2) continue;
        m.surface=steel;
        m.block(f,{{end+.077f,.36f},{w-.11f,top}},0,.067f,kNoBack);
        m.surface={Material::TrimPaint,{.947f,.691f,.235f}};
        m.face(f,{{end+.139f,top-.226f},{w-.165f,top-.073f}},.081f);
    }
}

inline void tank(MeshBuilder& m,glm::vec3 base,int lod) {
    const int n=lod ? 10 : 16;
    m.surface=steel;
    for (float x:{-1.f,1.f}) for (float z:{-1.f,1.f}) {
        m.cylinder(base+glm::vec3(x,0,z),.12f,3.f,lod ? 4 : 6,false);
        if (!lod) m.box(base+glm::vec3(x,.119f,z),{.221f,.119f,.221f},kNoBottom);
    }
    if (!lod) {
        const auto walls=footprintWalls({base.x-1,base.z-1},{base.x+1,base.z+1},base.y);
        for (const auto& w:walls) {
            const auto& f=w.frame;
            m.beam(f.at(0,.31f,-.044f),f.at(2,2.786f,-.044f),f.up*.109f,f.out*.059f);
            m.beam(f.at(2,.31f,.031f),f.at(0,2.786f,.031f),f.up*.109f,f.out*.059f);
        }
    }
    m.box(base+glm::vec3(0,2.912f,0),{1.346f,.085f,1.346f});
    m.surface={Material::Clapboard,{.43f,.311f,.219f}};
    m.cylinder(base+glm::vec3(0,3.f,0),1.6f,3.2f,n,true);
    m.surface=steel;
    for (float h:{3.136f,4.59f,6.011f})
        m.cylinder(base+glm::vec3(0,h,0),1.63f,.104f,n,false);
    m.surface={Material::StandingSeam,{.324f,.339f,.351f}};
    m.cone(base+glm::vec3(0,6.202f,0),1.75f,1.198f,n);
    if (lod) return;
    m.surface=zinc;
    m.cylinder(base,.119f,3.f,8,false);
    m.cylinder(base+glm::vec3(0,7.293f,0),.143f,.212f,8);
    const Frame f{base};
    for (float x:{-.246f,.246f})
        m.block(f,{{x-.029f,.263f},{x+.029f,6.124f}},1.727f,1.788f);
    for (float h:{1.215f,3.496f,5.667f})
        m.block(f,{{-.264f,h},{.264f,h+.065f}},1.508f,1.752f);
    for (int i=0;i<17;++i) {
        const float h=.396f+i*.331f;
        m.block(f,{{-.224f,h},{.224f,h+.038f}},1.748f,1.778f);
    }
}

inline void collectors(MeshBuilder& m,LocalBox b,int lod) {
    const auto a=b.min,d=b.max-b.min;
    const glm::vec3 v(0,.324f,-d.z);
    const auto up=glm::normalize(v);
    const Frame f{{a.x,a.y+.357f,b.max.z},{1,0,0},up,{0,-up.z,up.y}};
    const float w=d.x,h=glm::length(v);
    m.surface=steel;
    for (float x:{a.x+.332f,b.max.x-.332f})
        m.box({x,a.y+.278f,a.z+.27f},{.069f,.278f,.067f},kNoBottom);
    if (!lod) for (float x:{a.x+.332f,b.max.x-.332f})
        m.box({x,a.y+.153f,b.max.z-.228f},{.069f,.153f,.067f},kNoBottom);
    m.surface=zinc;
    m.block(f,{{0,0},{w,h}},-.097f,0);
    const int count=std::clamp(int(w/.94f),3,9);
    const float step=w/count;
    for (int i=0;i<count;++i) {
        const float x=step*i;
        m.surface={Material::Aluminum,{.061f,.126f,.247f}};
        m.face(f,{{x+.032f,.037f},{x+step-.032f,h-.037f}},.012f);
        if (lod) continue;
        m.surface={Material::TrimPaint,{.205f,.282f,.339f}};
        for (int k=1;k<5;++k) {
            const float y=h*k/5;
            m.face(f,{{x+.043f,y-.011f},{x+step-.043f,y+.011f}},.024f);
        }
        m.face(f,{{x+.5f*step-.013f,.04f},{x+.5f*step+.013f,h-.04f}},.036f);
    }
}

inline void garden(MeshBuilder& m,LocalBox b,std::uint64_t seed,int lod) {
    const auto c=(b.max+b.min)*.5f,r=(b.max-b.min)*.5f;
    m.surface={Material::Concrete,{.708f,.663f,.579f}};
    m.box(c-glm::vec3(0,.046f,0),{r.x,r.y-.046f,r.z},kNoBottom);
    m.surface={Material::TrimPaint,{.387f,.246f,.151f}};
    m.box(c+glm::vec3(0,r.y-.057f,0),{r.x+.032f,.056f,r.z+.032f},kNoBottom);
    m.surface={Material::TrimPaint,{.212f,.159f,.094f}};
    m.quad({c.x,b.max.y+.014f,c.z},{r.x-.099f,0,0},{0,0,-r.z+.084f});
    Rng r0(rng::hash(seed,0xF57));
    const auto saved=m.windowId;
    const auto rep=repeatAlong(2*r.x-.419f,lod ? .641f : .398f);
    for (int i=0;i<rep.count;++i) {
        const float size=r0.uniform(.27f,.456f);
        const glm::vec3 at(b.min.x+.21f+rep.centre(i),b.max.y+.73f*size,c.z+r0.uniform(-.041f,.041f));
        const auto leaves=[&](glm::vec3 a,glm::vec3 u,glm::vec3 v) {
            m.quad(a-u-v,a+u-v,a+u+v,a-u+v,{0,0},{1,0},{1,1},{0,1});
        };
        m.windowId=plant::kSmallLeaves|(r0.below(16)<<8);
        m.surface={Material::Leaves,{.71f,1.044f,.571f}};
        leaves(at,{size,0,.079f},{0,size,-.121f});
        leaves(at,{0,0,-size},{.091f,size,0});
        if (!lod && i%3) {
            m.windowId=plant::kFlowers|(r0.below(16)<<8);
            m.surface.tint=seed%2 ? glm::vec3(1.014f,.335f,.161f) : glm::vec3(.887f,.716f,.915f);
            leaves(at+glm::vec3(0,.435f*size,.127f),{.64f*size,0,0},{0,.54f*size,-.114f});
        }
    }
    m.windowId=saved;
}

} // namespace gen::rooftop
