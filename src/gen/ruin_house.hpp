#pragma once

#include "gen/ruins.hpp"
#include "gen/showroom.hpp"
#include "mesh.hpp"

#include <algorithm>
#include <cmath>

namespace gen::ruins {

constexpr Surface ash{Material::Concrete,{.23f,.21f,.19f}};
constexpr Surface soot{Material::Brick,{.32f,.22f,.17f}};
constexpr Surface charred{Material::FloorBoards,{.075f,.062f,.052f}};
constexpr Surface trim{Material::TrimPaint,{.14f,.12f,.098f}};
constexpr Surface flue{Material::Brick,{.42f,.29f,.22f}};
constexpr float slab=.09f,thickness=.28f;

inline Surface darken(Surface s,float factor) {
    s.tint*=factor;
    return s;
}

// Work in the intact model's front-facing frame. A projecting porch,
// garage or portico is part of the footprint but not its enclosing wall.
struct House {
    Footprint main;
    FacadeSpec facade;
    glm::vec2 chimney{};
    float foundation=0;
    bool stack=false,wideDoor=false,porch=false;
    float height() const { return foundation+facadeHeight(facade); }

    House(const Placement& p,const fire::Structure& damage) : main(p.footprint) {
        facade.floors=std::clamp(damage.floors,1,4);
        facade.door=true;
        if (p.fuel || p.dealership() || glm::any(glm::lessThanEqual(p.lot.size(),glm::vec2(0)))) {
            if (p.fuel || p.dealership()) facade.floors=1;
            if (p.dealership()) facade.groundHeight=kShowHeight;
            return;
        }
        const auto model=p.model();
        switch (model.type) {
        case BuildingType::Victorian: {
            const auto& v=model.victorian;
            main=v.box;
            facade=v.facade;
            foundation=.5f;
            stack=true;
            porch=v.porch;
            chimney=main.centre()+glm::vec2(main.size().x*.30f,0.f);
            break;
        }
        case BuildingType::Villa: {
            const auto& v=model.villa;
            main=v.box;
            facade=v.facade;
            stack=v.chimney;
            chimney=main.centre()+glm::vec2(-v.garageSide*(main.size().x*.5f-.7f),-.15f*main.size().y);
            break;
        }
        case BuildingType::Barn:
            facade.floors=1;
            facade.groundHeight=model.barn.eave;
            facade.wall=model.barn.wall;
            wideDoor=true;
            break;
        case BuildingType::Shed:
            facade.floors=1;
            facade.groundHeight=model.shed.eave;
            facade.wall=model.shed.wall;
            wideDoor=model.shed.garage;
            break;
        case BuildingType::Civic:
            main=model.civic.box;
            facade=model.civic.facade;
            foundation=model.civic.plinth;
            break;
        case BuildingType::Warehouse:
            facade.floors=1;
            facade.groundHeight=model.warehouse.height;
            facade.wall=model.warehouse.cladding;
            wideDoor=true;
            break;
        case BuildingType::Office:
        case BuildingType::Loft:
            facade=model.office.facade;
            break;
        case BuildingType::Flex:
            facade=model.flex.office;
            break;
        default: break;
        }
        facade.floors=std::clamp(facade.floors,1,4);
    }
};

// One description feeds both the mesh and the excavatable Jolt boxes.
// The latter cannot pitch, so approximate major fallen beams with short
// stepped sections. Loose splinters and trim are visual only.
struct Site {
    const Placement& p;
    const fire::Structure& damage;
    MeshBuilder* mesh;
    CellColliders* colliders;
    int lod;
    House house{p,damage};
    bool first() const { return damage.stage==fire::Stage::Collapsed; }
    bool rubble() const { return damage.stage==fire::Stage::Rubble; }

    glm::vec2 rotate(glm::vec2 q) const {
        return glm::vec2(p.forward.y,-p.forward.x)*q.x+p.forward*q.y;
    }
    void solid(glm::vec3 at,glm::vec3 half,glm::vec2 front={0,1}) const {
        if (!colliders) return;
        const auto xz=p.centre+rotate({at.x,at.z});
        colliders->boxes.push_back({{xz.x,p.base+at.y,xz.y},half,rotate(front)});
    }
    void box(Surface s,glm::vec3 at,glm::vec3 half,bool structural=true) const {
        if (structural) solid(at,half);
        if (!mesh) return;
        mesh->surface=s;
        mesh->box(at,half);
    }
    void beam(Surface s,glm::vec3 a,glm::vec3 b,float w,float h,bool structural=false) const {
        const auto d=b-a;
        const auto run=glm::vec2(d.x,d.z);
        const float len=glm::length(run);
        if (len<.001f) return;
        if (structural && colliders) {
            const int n=std::clamp(int(std::ceil(std::abs(d.y)/.58f)),1,9);
            const auto half=glm::vec3(w,h+.5f*std::abs(d.y)/n,.5f*len/n);
            for (int j=0;j<n;++j) solid(a+d*((j+.5f)/n),half,run/len);
        }
        if (!mesh) return;
        const auto u=glm::vec3(d.z,0,-d.x)*(w/len);
        const auto v=glm::normalize(glm::cross(d,u))*h;
        mesh->surface=s;
        mesh->beam(a-u-v,b-u-v,2.f*u,2.f*v);
    }
    // A hit knocks out adjacent faces. The opposite corner remains
    // standing even if damage arrived very close to the centre.
    bool standing(int face) const {
        const auto hit=glm::vec2(damage.hit.x,damage.hit.z)-house.main.centre();
        const float d=face%2 ? hit.x:hit.y;
        const bool positive=std::abs(d)>.1f ? d>0.f : (rng::hash(p.seed,face%2)&1u)!=0;
        return first() || (!rubble() && positive!=(face<2));
    }
};

inline void foundation(const Site& s) {
    const auto f=s.p.footprint;
    const auto c=f.centre(),half=f.size()*.5f;
    const float h=.06f+std::max(.23f,(s.p.base-s.p.footing)*.5f);
    s.box(ash,{c.x,slab-h,c.y},{half.x,h,half.y});
    const auto& house=s.house;
    if (house.stack && !s.rubble()) {
        const float top=s.first() ? house.height()+1.44f : house.height()*.48f;
        const auto q=house.chimney;
        s.box(flue,{q.x,top*.5f,q.y},{.42f,top*.5f,.39f});
        if (s.mesh && s.lod<2) {
            s.box(soot,{q.x,top-.24f,q.y},{.49f,.096f,.455f},false);
            s.box(charred,{q.x,top+.01f,q.y},{.28f,.012f,.26f},false);
            for (float end:{-.33f,.33f}) s.box(soot,{q.x+end,top+.075f,q.y},{.085f,.075f,.37f},false);
        }
    }
    const auto back=house.main.max.y;
    if (house.porch && !s.rubble() && f.max.y-back>.44f) {
        const float wide=house.main.size().x*.39f,z=f.max.y-.15f;
        for (float side:{-1.f,1.f}) {
            const float x=house.main.centre().x+side*wide;
            const float top=s.first() ? (side<0 ? 2.45f:1.55f):.45f;
            s.box(charred,{x,top*.5f,z},{.108f,top*.5f,.108f});
            if (s.first()) s.beam(trim,{x,top,z},{x-side*wide*.65f,.17f,z-.3f},.065f,.08f,true);
        }
    }
}

struct Face {
    const Site& s;
    Wall wall;
    int face;
    void piece(Surface material,float x0,float x1,float y0,float y1,
               float back=-thickness,float front=0.f,bool solid=true) const {
        if (y1-y0<.012f || x1-x0<.012f) return;
        const auto mid=wall.frame.at((x0+x1)*.5f,(y0+y1)*.5f,(back+front)*.5f);
        const auto half=glm::vec3((x1-x0)*.5f,(y1-y0)*.5f,(front-back)*.5f);
        s.box(material,mid,face%2 ? glm::vec3(half.z,half.y,half.x) : half,solid);
    }
    void splitTop(float x0,float x1,float top,Rng& r) const {
        if (!s.mesh || s.lod>=2) return;
        const int n=std::clamp(int((x1-x0)*3.f),2,11);
        const float step=(x1-x0)/float(n);
        for (int k=0;k<n;++k) {
            const float x=x0+k*step;
            if (r.chance(.21f)) continue;
            const float height=r.uniform(.045f,s.rubble()?.15f:.27f);
            piece(darken(soot,r.uniform(.36f,1.22f)),x,x+step*.96f,
                  top,top+height,-.265f,r.uniform(-.045f,.021f),false);
            if (s.lod==0 && !s.rubble() && r.chance(.28f)) {
                const auto a=wall.frame.at(x+.08f,top,-.14f);
                const auto b=a+wall.frame.out*r.uniform(-.3f,.11f)+wall.frame.right*.12f;
                s.beam(charred,a,b+glm::vec3(0,r.uniform(.26f,.58f),0),.026f,.036f);
            }
        }
    }
    void window(float x0,float x1,float low,float high,float top,bool door,Rng& r) const {
        // Empty openings let light through the ruin. Keep an occasional
        // charred transom or loose sash still attached at one corner.
        if (!s.mesh || s.lod>=2 || high-low<.27f) return;
        if (!door) piece(trim,x0-.05f,x1+.07f,low-.088f,low+.02f,-.27f,.094f,false);
        for (float x:{x0,x1})
            piece(charred,x-.051f,x+.051f,low,glm::mix(low,high,r.uniform(.55f,1.f)),-.16f,.034f,false);
        if (high<top) piece(charred,x0-.074f,x1+.074f,high-.04f,high+.075f,-.17f,.042f,false);
        if (s.lod>0 || door) return;
        if (r.chance(.75f)) {
            const float y=glm::mix(low,high,r.uniform(.34f,.78f));
            s.beam(trim,wall.frame.at(x0,y,-.04f),
                   wall.frame.at(glm::mix(x0,x1,r.uniform(.48f,1.f)),y-r.uniform(.06f,.36f),-.15f),.034f,.028f);
        }
        // Soot above the lintel and irregular streaks below the sill.
        for (int j=0;j<5;++j) {
            const float x=glm::mix(x0,x1,(j+.5f)/5.f),w=(x1-x0)*.099f;
            const auto stain=darken(charred,r.uniform(.36f,.81f));
            piece(stain,x-w,x+w,high,std::min(top,high+r.uniform(.07f,.45f)),-.01f,.009f,false);
            piece(stain,x-w,x+w,std::max(slab,low-r.uniform(.10f,.49f)),low,-.01f,.009f,false);
        }
    }
    template<class Attach>
    void build(Attach attach) const {
        const auto& f=s.house.facade;
        const float width=wall.width;
        const float corner=std::min(f.corner,width*.25f);
        const int n=std::clamp(repeatAlong(width-2.f*corner,std::max(2.4f,f.bay)).count,1,9);
        const float step=(width-2.f*corner)/n;
        for (int i=0;i<n;++i) {
            Rng r(rng::hash(s.p.seed,0xBED,face,i));
            Rng fine(rng::hash(s.p.seed,0x71E,face,i));
            const float x0=i ? corner+step*i:0.f,x1=i+1<n ? corner+step*(i+1):width;
            const float mid=corner+step*(i+.5f);
            const bool door=face==0 && i==n/2;
            if (!s.standing(face)) {
                if (door || r.chance(s.rubble()?.63f:.15f)) continue;
                const float end=s.rubble() ? r.uniform(.42f,.93f):1.f;
                const float top=s.rubble() ? r.uniform(.15f,.44f) : r.uniform(.42f,1.48f);
                const float far=glm::mix(x0,x1,end);
                piece(soot,x0,far,slab,top);
                splitTop(x0,far,top,fine);
                continue;
            }
            const float oldRoof=s.house.height()-r.uniform(.015f,.33f);
            const float roof=s.first() ? oldRoof:std::min(oldRoof-.18f,f.groundHeight*r.uniform(.69f,1.11f));
            // Rest large rafters on the surviving piers, never on a missing lintel.
            if (face%2 && i%std::max(1,(n+2)/3)==0)
                attach(wall.frame.at(x0+.12f,roof-.09f,-.21f),wall.frame);
            for (int level=0;level<f.floors;++level) {
                const float y=level==0 ? 0.f:s.house.foundation+f.groundHeight+(level-1)*f.floorHeight;
                const float bottom=std::max(slab,y);
                const float top=std::min(roof,level ? y+f.floorHeight:s.house.foundation+f.groundHeight);
                if (top-bottom<.06f) break;
                if (level && s.first() && top>bottom+.3f) {
                    // A broken edge of the old floor still clings to the
                    // wall. Above the central gap, only joist ends remain.
                    const float depth=.52f+float(rng::hash(s.p.seed,face,i,level)%112)*.01f;
                    piece(charred,x0,x1,bottom-.13f,bottom,-depth,-thickness);
                    if (s.mesh && s.lod<2) for (int k=0;k<4;++k) {
                        const float x=glm::mix(x0,x1,(k+.5f)*.25f);
                        const float end=depth+fine.uniform(.18f,.82f);
                        piece(trim,x-.06f,x+.06f,bottom-.23f,bottom-.09f,-end,-thickness,false);
                        if (!s.lod && fine.chance(.62f))
                            piece(ash,x-.22f,x+.19f,bottom,bottom+.042f,-end+.03f,-thickness,false);
                    }
                }
                auto wallMaterial=level ? f.wall:f.groundWall;
                if (wallMaterial.material==Material::Glass) wallMaterial.material=Material::Concrete;
                wallMaterial.tint=glm::mix(wallMaterial.tint,glm::vec3(.44f,.34f,.26f),.38f)
                                  *r.uniform(.19f,.43f)*(s.first()?1.f:.74f);
                const bool entrance=door && !level;
                const auto& pane=windowAt(f,level,i,n,face==0);
                const float maxWidth=step*.5f-.18f;
                const float hw=std::min(maxWidth,entrance ? (s.house.wideDoor ? 1.7f:.77f):pane.width*.5f);
                const float low=entrance ? bottom:std::max(bottom+.2f,y+pane.sill+(level?0.f:s.house.foundation));
                const float high=std::min(top,low+(entrance ? (s.house.wideDoor?3.5f:2.33f):pane.height));
                if (low>=top-.2f || hw<.26f || (s.p.partyWalls&(1u<<face))) {
                    piece(wallMaterial,x0,x1,bottom,top);
                    if (top==roof) splitTop(x0,x1,top,fine);
                    continue;
                }
                piece(wallMaterial,x0,mid-hw,bottom,top);
                piece(wallMaterial,mid+hw,x1,bottom,top);
                piece(wallMaterial,mid-hw,mid+hw,bottom,low);
                piece(darken(wallMaterial,.67f),mid-hw,mid+hw,high,top);
                window(mid-hw,mid+hw,low,high,top,entrance,fine);
                if (top==roof) {
                    if (high<top-.012f) splitTop(x0,x1,top,fine);
                    else {
                        splitTop(x0,mid-hw,top,fine);
                        splitTop(mid+hw,x1,top,fine);
                    }
                }
            }
        }
    }
};

}
