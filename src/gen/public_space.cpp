#include "gen/public_space.hpp"
#include "gen/shopfront.hpp"
#include "gen/road_mesh.hpp"
#include <algorithm>
#include <cmath>

namespace gen {
namespace {
using Site=town::PublicSite;
constexpr Surface chalk{Material::TrimPaint,{.96f,.93f,.81f}};
constexpr Surface stone{Material::Concrete,{1.f,.9f,.75f}};
constexpr Surface iron{Material::Aluminum,{.12f,.18f,.22f}};
constexpr Surface copper{Material::TrimPaint,{.72f,.24f,.13f}};
constexpr Surface stream{Material::TrimPaint,{.47f,.84f,.92f}};

void fountain(MeshBuilder& m,float y,int lod) {
    const int sides=lod ? 12 : 24;
    m.surface=stone;
    m.cylinder({0,y-.6f,0},3.12f,1.03f,sides);
    m.cylinder({0,y+.43f,0},3.25f,.2f,sides);
    m.surface={Material::LakeWater};
    m.windowId=2;
    m.cylinder({0,y+.638f,0},2.91f,.025f,sides);
    m.windowId=0;
    m.surface=stone;
    m.cylinder({0,y+.65f,0},.41f,1.32f,sides);
    m.cylinder({0,y+1.97f,0},1.42f,.23f,sides);
    m.cylinder({0,y+2.2f,0},.21f,1.03f,sides);
    m.cylinder({0,y+3.23f,0},.68f,.16f,sides);
    if (lod) return;
    m.surface=stream;
    for (int i=0;i<10;++i) {
        const float a=i*.628319f;
        const glm::vec3 dir(std::cos(a),0,std::sin(a)),side(-dir.z,0,dir.x);
        for (int tier : {0,1}) {
            const auto jet=[&](float t) {
                const float rise=tier ? 3.39f-1.19f*t*t : 2.2f-1.55f*t*t;
                return dir*(tier ? .66f+.48f*t : 1.41f+.86f*t)+glm::vec3(0,y+rise+.26f*t*(1-t),0);
            };
            for (int j=0;j<5;++j) m.beam(jet(j*.2f),jet((j+1)*.2f),side*.044f,glm::vec3(0,.032f,0)+dir*.023f);
        }
    }
}

void marketStall(MeshBuilder& m,float x,float y,float z,int index,int lod) {
    m.surface=stone;
    m.box({x,y+.34f,z},{1.71f,.64f,.65f},kNoBottom);
    m.surface=iron;
    for (float dx : {-1.58f,1.58f}) m.box({x+dx,y+1.79f,z},{.06f,.82f,.06f});
    for (int i=-4;i<=4;++i) {
        m.surface=i%2 ? chalk : index%2 ? copper : Surface{Material::Cloth,{.08f,.42f,.38f}};
        const float u=x+i*.46f;
        for (float sign : {-1.f,1.f})
            m.beam({u-.23f,y+2.6f,z},{u-.23f,y+2.14f,z+sign*1.46f},{.46f,0,0},{0,.09f,0});
    }
    if (lod) return;
    for (int i=-2;i<=2;++i) {
        m.surface={Material::TrimPaint,i%2 ? glm::vec3(.85f,.24f,.08f) : glm::vec3(.84f,.68f,.16f)};
        m.box({x+.51f*i,y+1.1f,z},{.22f,.12f,.43f});
    }
}

void outdoorCafe(MeshBuilder& m,float x,float y,float z,int lod) {
    m.surface=iron;
    m.cylinder({x,y-.35f,z},.06f,3.15f,6);
    m.surface=chalk;
    m.cylinder({x,y+.74f,z},.76f,.09f,10);
    for (float dx : {-1.08f,1.08f}) {
        m.surface=copper;
        m.box({x+dx,y+.43f,z},{.25f,.055f,.25f});
        m.box({x+dx*1.19f,y+.72f,z},{.05f,.26f,.25f});
        m.surface=iron;
        m.box({x+dx,y+.12f,z},{.08f,.26f,.08f});
    }
    m.surface={Material::Cloth,x>0 ? glm::vec3(.94f,.7f,.28f) : glm::vec3(.92f,.38f,.19f)};
    m.cone({x,y+2.32f,z},1.95f,.58f,lod ? 6 : 12);
}

// Two tiers of shops enclosing a pedestrian court, open on the street side.
void shoppingCentre(MeshBuilder& m,const town::Plot& p,float h,int lod) {
    const glm::vec2 half(p.size*.5-3.);
    const float x=half.x,z=half.y,depth=.46f*z;
    const auto wing=[&](glm::vec2 lo,glm::vec2 hi,int face,int index) {
        const auto centre=(lo+hi)*.5f,extent=(hi-lo)*.5f;
        const float height=index ? 10.8f : 15.f;
        m.surface=stone;
        m.box({centre.x,h+height*.5f-2.5f,centre.y},{extent.x,height*.5f+2.5f,extent.y},kNoBottom);
        m.surface=copper;
        m.trimBand(lo,hi,h+height-.82f,h+height,.58f);
        m.surface=iron;
        m.trimBand(lo,hi,h+5.f,h+5.34f,1.12f);
        m.surface={Material::Glass,{.19f,.44f,.53f}};
        m.box({centre.x,h+height+.61f,centre.y},{extent.x*.71f,.61f,extent.y*.37f},kNoBottom);
        const auto w=footprintWalls(lo,hi,h)[face];
        const float width=w.width;
        for (int k=0;k<2;++k) {
            const float bottom=k ? 5.38f : -2.f;
            const float top=k ? 9.4f : 4.65f;
            m.surface={Material::Glass,{.22f,.53f,.62f}};
            m.block(w.frame,{{.3f,bottom},{width-.3f,top}},0,.14f);
            if (lod==2) continue;
            m.surface=chalk;
            for (float j=.6f;j<width-.3f;j+=3.8f)
                m.block(w.frame,{{j-.13f,bottom},{j+.13f,top}},.13f,.29f);
        }
        if (lod<2) {
            FacadeSpec f;
            f.frenchBalconies=true;
            f.groundHeight=5.f;
            f.bay=3.8f;
            Wall front=w;
            front.frame.origin+=front.frame.out*.31f;
            shopfront(m,front,f,rng::hash(p.seed,index),lod);
        }
    };
    wing({-x,-z},{x,-z+depth},0,0);
    wing({-x,-z+depth+.9f},{-x+depth,z-4},1,1);
    wing({x-depth,-z+depth+.9f},{x,z-4},3,2);
    fountain(m,h,lod);
    if (lod<2) for (float sign : {-1.f,1.f}) {
        for (float v=-9;v<z-8;v+=6.f)
            outdoorCafe(m,sign*(x-depth)*.43f,h,v,lod);
        for (float u=6;u<x-depth-6;u+=6.f)
            marketStall(m,sign*u,h,-z+depth+7.f,int(u/6),lod);
        for (float v=7;v<z-5;v+=8.f)
            bench(m,{sign*5.4f,h,v},{-sign,0},lod);
    }
    m.surface=iron;
    for (float side : {-1.f,1.f}) for (float v=-z+depth+2.f;v<z-4;v+=8.f)
        m.box({side*(x-depth-3.1f),h+3.f,v},{.18f,8.f,.18f},kNoBottom);
    m.surface=chalk;
    for (float side : {-1.f,1.f})
        m.box({side*(x-depth-1.6f),h+10.98f,depth*.5f-2},{2.f,.18f,z-depth*.5f-2.f});
}

// Open arena. The terraces, gaps at the corners and the field itself
// participate in the same triangle collision pass as the surrounding plaza.
void arena(MeshBuilder& m,glm::vec2 half,float y,int lod) {
    const float x=half.x*.65f,z=half.y*.61f;
    // Mark the playing surface and tiers for the local stadium lights.
    constexpr std::uint32_t floodlit=0x7FFFE131u;
    m.windowId=floodlit;
    const float pitch=(x+1)/7;
    for (int i=0;i<14;++i) {
        m.surface={Material::TrimPaint,i%2 ? glm::vec3(.046f,.235f,.077f) : glm::vec3(.052f,.28f,.095f)};
        m.box({(i-6.5f)*pitch,y-2.5f,0},{pitch*.5f,2.5f,z+1},kNoBottom);
    }
    m.surface=chalk;
    for (float s : {-1.f,1.f}) {
        m.box({0,y+.018f,s*(z-1.5f)},{x-1,.018f,.095f});
        m.box({s*(x-1),y+.018f,0},{.095f,.018f,z-1.5f});
        m.box({s*(x-1-x*.34f),y+.018f,0},{.095f,.018f,z*.57f});
        for (float v : {-z*.57f,z*.57f}) m.box({s*(x-1-x*.17f),y+.018f,v},{x*.17f,.018f,.095f});
        for (float v : {-3.6f,3.6f}) m.box({s*(x-1),y+1.21f,v},{.085f,1.21f,.085f});
        m.box({s*(x-1),y+2.46f,0},{.085f,.06f,3.68f});
    }
    m.box({0,y+.018f,0},{.095f,.018f,z-1.6f});
    const auto ring=[&](int i,float radius) {
        const float a=i*.19634954f;
        return glm::vec3(std::cos(a)*radius,y+.041f,std::sin(a)*radius);
    };
    for (int i=0;i<32;++i) {
        const float r=z*.27f;
        m.quad(ring(i,r),ring(i+1,r),ring(i+1,r+.19f),ring(i,r+.19f),{0,0},{1,0},{1,1},{0,1});
    }
    m.windowId=0;
    for (float u : {-x,x}) for (float v : {-z,z}) {
        m.surface=iron;
        m.cylinder({u*1.11f,y-4.f,v*1.13f},.23f,28.f,7);
        m.box({u*1.11f,y+24,v*1.13f},{2.84f,1.14f,.22f});
        if (lod<2) {
            m.surface={Material::Lamp,{.95f,.92f,.81f}};
            for (int k=-3;k<=3;++k) for (float off : {-.48f,.48f})
                m.box({u*1.11f+.78f*k,y+24+off,v*1.13f-std::copysign(.28f,v)},{.32f,.39f,.075f});
        }
    }
    for (int side=0;side<4;++side) {
        const float sign=side<2 ? 1.f : -1.f;
        const float length=side%2 ? z : x;
        const float reach=side%2 ? x : z;
        const float span=(side%2 ? half.x : half.y)-reach-4.f;
        const auto row=[&](Surface s,float offset,float base,float top,float depth,float width) {
            const auto v=[&](float a,float b,float c){return side%2 ? glm::vec3(c,b,a) : glm::vec3(a,b,c);};
            m.surface=s;
            m.box(v(0,y+(base+top)*.5f,sign*(reach+offset)),v(width,(top-base)*.5f,depth));
        };
        m.windowId=floodlit;
        const int rows=lod==2 ? 5 : 12;
        for (int i=0;i<rows;++i) {
            const float t=float(i+1)/rows;
            row(stone,1+(i+.5f)*span/rows,-5,1+10*t,.5f*span/rows,length);
            row(i%4==0 ? chalk : side%2 ? copper : Surface{Material::TrimPaint,{.08f,.32f,.51f}},
                1+(i+.53f)*span/rows,1+10*t,1.43f+10*t,.26f*span/rows,length-.8f);
        }
        m.windowId=0;
        row(iron,span+1.34f,-5,16.f,.33f,length);
        row(copper,span+1.71f,9.5f,13.8f,.11f,length);
        row(chalk,.67f*span,15.8f,16.33f,.56f*span,length+.38f);
        if (lod<2) for (float a=-length+.3f;a<length;a+=5.f) {
            m.surface=stone;
            const float b=sign*(reach+span+1.95f);
            m.box(side%2 ? glm::vec3(b,y+6,a) : glm::vec3(a,y+6,b),{.24f,10.f,.24f},kNoBottom);
            const float edge=sign*(reach+.67f*span);
            m.surface=iron;
            m.box(side%2 ? glm::vec3(edge,y+16.46f,a) : glm::vec3(a,y+16.46f,edge),
                  side%2 ? glm::vec3(span*.55f,.13f,.073f) : glm::vec3(.073f,.13f,span*.55f));
        }
    }
}

} // namespace

void addPublicSpace(MeshBuilder& m,const terrain::Island& land,const town::Plot& p,glm::dvec2 origin,int lod) {
    const auto first=m.size();
    const glm::vec2 half(p.size*.5);
    const auto height=[&](float x,float z) {
        return float(land.ground(onPlot(p,{x,z})))+.16f;
    };
    const int nx=int(std::ceil(p.size.x/5.)),nz=int(std::ceil(p.size.y/5.));
    float high=-1e9f;
    const auto at=[&](int i,int j) {
        const float x=half.x*(2.f*i/nx-1),z=half.y*(2.f*j/nz-1);
        const float y=height(x,z);
        high=std::max(high,y);
        return glm::vec3(x,y,z);
    };
    for (int j=0;j<nz;++j) for (int i=0;i<nx;++i) {
        const auto a=at(i,j),b=at(i,j+1),c=at(i+1,j+1),d=at(i+1,j);
        const bool border=i==0 || i==nx-1 || j==0 || j==nz-1 ||
            (p.site==Site::Paseo && i%5==2) || (p.site==Site::Mall && (i%7==3 || j%7==3));
        if (p.site==Site::Garden && std::abs(a.x+d.x)>5 && std::abs(a.z+b.z)>5) continue;
        m.surface=border ? Surface{Material::FloorTile,{.91f,.62f,.39f}} :
            Surface{Material::Paving,{.99f,.94f,.81f}};
        const auto uv=[](glm::vec3 q){return glm::vec2(q.x,q.z);};
        m.quad(a,b,c,d,uv(a),uv(b),uv(c),uv(d));
    }
    if (p.site==Site::Arena) arena(m,half,high+.05f,lod);
    else if (p.site==Site::Mall) shoppingCentre(m,p,height(0,0),lod);
    else {
        if (p.site==Site::Plaza) {
            const bool market=half.x<20 && p.seed%2;
            if (!market) fountain(m,height(0,0),lod);
            if (lod<2) for (float sign : {-1.f,1.f}) {
                if (market || half.x>20) {
                    const float x=sign*half.x*.52f;
                    for (int i=-1;i<=1;++i) {
                        const float z=i*std::min(5.f,half.y-6.5f);
                        marketStall(m,x,height(x,z),z,i,lod);
                    }
                } else {
                    const float x=sign*half.x*.56f;
                    outdoorCafe(m,x,height(x,0),0,lod);
                }
            }
        }
        if (p.site==Site::Paseo && lod<2)
            for (float s : {-1.f,1.f}) {
                const float z=s*(half.y-6.1f);
                for (float x=-half.x+12;x<half.x-6;x+=24) {
                    const float y=height(x,z);
                    m.surface=iron;
                    m.cylinder({x,y-.22f,z},.052f,4.7f,7);
                    m.cylinder({x,y-.12f,z},.093f,.4f,7);
                    m.cylinder({x,y+4.42f,z},.16f,.06f,8);
                    m.surface={Material::Lamp,{.99f,.89f,.7f}};
                    m.cylinder({x,y+4.48f,z},.126f,.36f,8);
                    m.surface=iron;
                    m.cone({x,y+4.84f,z},.214f,.16f,8);
                    if (!lod) for (float dx : {-.092f,.092f}) for (float dz : {-.092f,.092f})
                        m.cylinder({x+dx,y+4.48f,z+dz},.009f,.36f,4);
                }
            }
        if (lod<2) for (float s : {-1.f,1.f}) {
            const float z=s*(p.site==Site::Garden ? 2.f : half.y-4.4f);
            for (float x=-half.x+8.f;x<half.x-4.f;x+=9.f) {
                if (std::abs(x)<3) continue;
                bench(m,{x,height(x,z),z},{0,-s},lod);
            }
        }
    }
    const glm::vec2 centre(p.centre-origin),r(p.right()),f(p.front);
    for (std::size_t k=first;k<m.size();++k) {
        auto& v=m.vertices()[k];
        const auto pos=centre+r*v.pos.x+f*v.pos.z,n=r*v.normal.x+f*v.normal.z;
        v.pos={pos.x,v.pos.y,pos.y};
        v.normal={n.x,v.normal.y,n.y};
    }
}

} // namespace gen
