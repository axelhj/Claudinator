#include "gen/ruins.hpp"
#include "gen/car.hpp"
#include "gen/ruin_house.hpp"
#include "gen/desert_architecture.hpp"

#include "mesh.hpp"

namespace gen {
namespace {

void timber(MeshBuilder& m,glm::vec3 a,glm::vec3 b,float r) {
    const auto d=glm::normalize(b-a);
    const auto side=std::abs(d.y)<.9f ? glm::vec3(0,1,0) : glm::vec3(1,0,0);
    const auto u=glm::normalize(glm::cross(side,d))*r,v=glm::cross(d,u);
    m.beam(a-u-v,b-u-v,u*2.f,v*2.f);
}

// A low pile of broken roof tiles gives way to fallen floors, then a
// complete heap. The backing mesh, solid core and visible loose fragments
// all sample the same piecewise planar height field.
struct Heap {
    const ruins::Site& site;
    Footprint area;
    int nx,nz;
    glm::vec2 step;
    float heights[9][9]{};

    explicit Heap(const ruins::Site& s) : site(s) {
        area=(s.rubble() ? s.p.footprint:s.house.main).inset(s.rubble()?.17f:.42f);
        const auto size=area.size();
        const int n=s.first()?4:s.rubble()?8:6;
        nx=std::clamp(int(size.x*.5f),2,n/2)*2;
        nz=std::clamp(int(size.y*.5f),2,n/2)*2;
        step=size/glm::vec2(nx,nz);
        // A roof alone contributes little. Each fallen storey adds joists,
        // partitions and masonry, with a broader crown as material builds up.
        const float floors=float(std::clamp(s.damage.floors,1,12));
        const float roof=.35f+.013f*std::min(size.x,size.y);
        const float peak=s.first() ? roof : s.rubble() ? roof+.54f+.59f*floors : roof+.15f+.23f*floors;
        const float spread=s.first() ? 1.f : 1.f+.09f*std::min(floors-1.f,5.f);
        Rng r(rng::hash(s.p.seed,0xF411));
        for (int z=0;z<=nz;++z) for (int x=0;x<=nx;++x) {
            const auto unit=glm::vec2(x*2.f/nx-1.f,z*2.f/nz-1.f);
            const float taper=std::min(1.f,spread*std::max(0.f,1.f-glm::dot(unit,unit)));
            const float uneven=r.uniform(.71f,1.06f);
            heights[z][x]=ruins::slab+peak*taper*(x==nx/2 && z==nz/2 ? 1.f:uneven);
        }
    }
    glm::vec3 corner(int x,int z) const {
        const auto p=area.min+step*glm::vec2(x,z);
        return {p.x,heights[z][x],p.y};
    }
    glm::vec3 at(glm::vec2 q) const {
        const auto d=(glm::clamp(q,area.min,area.max)-area.min)/step;
        const int i=std::min(int(d.x),nx-1),j=std::min(int(d.y),nz-1);
        const auto p=d-glm::vec2(i,j);
        const float a=heights[j][i],b=heights[j][i+1],c=heights[j+1][i+1],e=heights[j+1][i];
        const float h=p.x+p.y<=1.f ? a+(b-a)*p.x+(e-a)*p.y : c+(e-c)*(1.f-p.x)+(b-c)*(1.f-p.y);
        return {q.x,h,q.y};
    }
    void core() const {
        const auto tri=[&](glm::vec3 a,glm::vec3 b,glm::vec3 c,Surface material) {
            if (!site.mesh || std::max({a.y,b.y,c.y})<=ruins::slab) return;
            site.mesh->surface=material;
            site.mesh->tri(a,b,c,{a.x,a.z},{b.x,b.z},{c.x,c.z});
        };
        Rng r(rng::hash(site.p.seed,0x3E21));
        for (int z=0;z<nz;++z) for (int x=0;x<nx;++x) {
            const auto a=corner(x,z),b=corner(x+1,z),c=corner(x+1,z+1),d=corner(x,z+1);
            const auto mid=(a+b+c+d)*.25f;
            if (mid.y>ruins::slab+.08f) site.solid({mid.x,.5f*mid.y,mid.z},{step.x*.5f,.5f*mid.y,step.y*.5f});
            tri(a,d,b,ruins::darken(ruins::ash,r.uniform(.59f,.99f)));
            tri(b,d,c,ruins::darken(ruins::ash,r.uniform(.63f,1.09f)));
        }
    }
    void rafter(glm::vec3 a,const Frame& frame,Rng& r) const {
        const auto side=frame.right;
        const auto size=area.size();
        const float reach=std::min(size.x*.67f,6.8f)*r.uniform(.69f,1.f);
        const auto q=a-frame.out*reach+side*r.uniform(.2f,.94f);
        const auto b=at({q.x,q.z});
        site.beam(ruins::charred,a,b,.115f,.135f,true);
        if (!site.mesh || site.lod>=2) return;
        // Short runs of cladding cling to a few adjacent broken battens.
        const auto edge=glm::normalize(glm::cross(side,b-a));
        const auto up=edge.y<0.f ? -edge:edge;
        const auto start=glm::mix(a,b,.12f),end=glm::mix(a,b,.54f);
        site.beam(ruins::trim,start+side*.66f,end+side*.66f,.058f,.082f);
        for (int i=0;i<5;++i) {
            const auto from=glm::mix(start,end,float(i)*.24f)+up*.14f;
            const auto finish=from+side*(i==2 ? .77f:1.04f);
            site.beam(i==1 ? ruins::trim:ruins::charred,from-side*.16f,finish,.034f,.064f);
        }
        if (!site.lod) {
            const auto broken=glm::mix(a,b,.13f);
            site.beam(ruins::trim,broken,broken+up*.7f+side*.25f,.047f,.039f);
        }
    }
    void fragments() const {
        if (!site.mesh) return;
        const auto size=area.size();
        const float scale=site.first()?.78f:site.rubble()?1.28f:1.f;
        const int floors=std::clamp(site.damage.floors,1,7);
        const int count=std::clamp(int(size.x*size.y*scale*1.52f),44,460)+34*floors;
        Rng r(rng::hash(site.p.seed,0x9ADE));
        for (int i=0;i<count/(site.lod==0?1:site.lod==1?3:12);++i) {
            const auto uv=glm::vec2{r.uniform(.045f,.955f),r.uniform(.045f,.955f)};
            const auto q=area.min+size*uv;
            const float angle=r.uniform(0.f,6.283f);
            const auto direction=glm::vec2(std::cos(angle),std::sin(angle));
            const bool slab=i%9==0, wood=!slab && i%4==0;
            const float len=slab ? r.uniform(.48f,1.48f):wood ? r.uniform(.64f,1.95f):r.uniform(.18f,.67f);
            const auto half=direction*len*.5f;
            auto a=at(glm::clamp(q-half,area.min,area.max));
            auto b=at(glm::clamp(q+half,area.min,area.max));
            const float w=slab?r.uniform(.21f,.52f):r.uniform(.051f,.178f);
            const float h=wood?.053f:r.uniform(.055f,.138f);
            a.y+=h*.57f;
            b.y+=h*r.uniform(.22f,1.68f);
            constexpr Surface tile{Material::Shingles,{.39f,.18f,.096f}};
            const auto finish=wood?ruins::charred:slab?ruins::ash:r.chance(.44f)?ruins::soot:tile;
            site.beam(ruins::darken(finish,r.uniform(.48f,1.52f)),a,b,w,h);
            if (!site.lod && slab) {
                // A broken slab with exposed rods at its torn edge.
                const auto rod=glm::vec3(direction.x,.14f,direction.y)*.37f;
                const auto across=glm::vec3(-direction.y,0,direction.x)*w;
                for (float j:{-.53f,0.f,.53f})
                    site.beam(ruins::trim,b+across*j-rod*.16f,b+across*j+rod,.012f,.012f);
            }
        }
    }
};

void remnants(const ruins::Site& s) {
    if (glm::any(glm::lessThan(s.house.main.size(),glm::vec2(1.f)))) return;
    ruins::foundation(s);
    // The curtain wall and watchtowers stand on their own foundations.
    // Losing the house roof removes the windcatcher but leaves the gate open.
    if (s.p.desert && s.first()) {
        const auto v=s.p.model().villa;
        if (v.fortified()) {
            if (s.mesh) desert::courtyard(*s.mesh,v,s.lod,true);
            if (s.colliders) desert::pieces(v,[&](desert::Part part,LocalBox b) {
                if (part==desert::Part::Vent || part==desert::Part::Parapet) return;
                s.solid((b.max+b.min)*.5f,(b.max-b.min)*.5f);
            });
        }
    }
    Heap debris(s);
    debris.core();
    const auto walls=footprintWalls(s.house.main.min,s.house.main.max,0);
    Rng r(rng::hash(s.p.seed,0x24CE));
    for (int face=0;face<4;++face)
        ruins::Face{s,walls[face],face}.build([&](auto a,const auto& frame){debris.rafter(a,frame,r);});
    debris.fragments();
}

}

void drawRuin(MeshBuilder& m,const Placement& p,const fire::Structure& ruin,int lod) {
    m.windowId=0;
    remnants({p,ruin,&m,nullptr,lod});
}

void ruinBoxes(CellColliders& out,const Placement& p,const fire::Structure& ruin) {
    remnants({p,ruin,nullptr,&out,2});
}

void placeBuilding(std::vector<Vertex>& v,std::size_t first,const Placement& p) {
    const glm::vec2 f = p.forward, r(f.y, -f.x);
    for (std::size_t i = first; i < v.size(); ++i) {
        const glm::vec3 q = v[i].pos, n = v[i].normal;
        const glm::vec2 xz = p.centre + r * q.x + f * q.z;
        v[i].pos = {xz.x, q.y, xz.y};
        v[i].normal = {r.x * n.x + f.x * n.z, n.y, r.y * n.x + f.y * n.z};
    }
}

void burnFacade(std::vector<Vertex>& v,std::size_t first,const fire::Structure& s) {
    for (std::size_t i=first;i+2<v.size();i+=3) {
        const bool glass=v[i].material==unsigned(Material::Glass) || v[i].material==unsigned(Material::CarGlass);
        const auto mid=(glm::min(v[i].pos,glm::min(v[i+1].pos,v[i+2].pos))+
                        glm::max(v[i].pos,glm::max(v[i+1].pos,v[i+2].pos)))*.5f;
        // The breach pass removes the intersecting part of the glass.
        // Leave the rest of a long window ribbon at its original depth
        // and material, even if its triangle centre lies inside the blast.
        if (glass && std::any_of(s.breaches.begin(),s.breaches.end(),[&](const auto& b) {
            return b.covers(mid) || b.covers(v[i].pos) || b.covers(v[i+1].pos) || b.covers(v[i+2].pos);
        })) continue;
        const auto* window=glass ? s.area(mid) : nullptr;
        for (std::size_t j=i;j<i+3;++j) {
            auto& x=v[j];
            const auto* area=window ? window : s.area(x.pos);
            if (!area) continue;
            const bool black=area->stage==fire::Stage::Scorched;
            const bool broken=area->stage>=fire::Stage::Vented;
            if (window) {
                if (broken && !s.steel) x.pos-=.08f*x.normal;
                x.material=unsigned(black ? Material::Concrete : Material::Lamp);
                // The shader reads the live room clock, including while a
                // replacement cell is queued or a replay is running.
                x.color=black ? glm::vec3(.045f) : glm::vec3(.13f,.12f,.115f);
                x.windowId=black ? 0u : 0x46495245u;
            } else {
                const float patch=.5f+.5f*std::sin(1.12f*x.pos.x+.93f*x.pos.z+1.31f*x.pos.y);
                x.color*=black ? .08f+.16f*patch : broken ? .23f+.29f*patch : .67f;
                if (black && x.material==unsigned(Material::Lamp)) x.material=unsigned(Material::Concrete);
            }
        }
    }
}

void burntTrees(std::vector<Vertex>& mesh,Instances& plants,const fire::Cell& cell,int lod) {
    if (cell.trees.empty() && cell.uprooted.empty() && cell.marks.empty() && cell.excavations.empty()) return;
    // Solid hedges share their collider with the remaining burnt stems.
    // Char the hedge and its leaf clumps together across plot boundaries.
    if (std::any_of(cell.marks.begin(),cell.marks.end(),[](auto& mark){return mark.dropped;}))
        for (auto& v:mesh)
            if ((v.material==unsigned(Material::Hedge) || v.material==unsigned(Material::Leaves)) &&
                cell.bombed(v.pos)) v.color*=glm::vec3(.16f,.072f,.055f);
    std::uint32_t dst=0;
    for (auto& g:plants.groups) {
        const auto begin=g.first,end=begin+g.count;
        g.first=dst;
        for (auto i=begin;i<end;++i) {
            const auto& instance=plants.data[i];
            if (cell.cut(instance.pos,1.45f)) continue;
            if (hasImpostor(g.model) && (cell.missing(instance.pos) ||
                std::any_of(cell.trees.begin(),cell.trees.end(),[&](auto& t){return t.base==instance.pos;}))) continue;
            if ((isCar(g.model) || shrub(g.model) || isGrass(g.model)) && cell.bombed(instance.pos)) continue;
            if (isGrass(g.model) && std::any_of(cell.marks.begin(),cell.marks.end(),[&](auto& mark) {
                const auto d=instance.pos-mark.centre;
                return d.x*d.x+d.z*d.z<.49f*mark.radius*mark.radius;
            })) continue;
            plants.data[dst++]=instance;
        }
        g.count=dst-g.first;
    }
    plants.data.resize(dst);
    std::erase_if(plants.groups,[](auto& g){ return !g.count; });
    // A single projector covers both sides of a cell seam. Only the
    // clipped grass and tree list need to be updated in neighbouring cells.
    plants.scorches=0;
    for (const auto& mark:cell.marks) if (mark.ownsDecal) {
        plants.data.push_back({mark.centre,0.f,glm::vec3(mark.slope,0.f),mark.radius});
        ++plants.scorches;
    }
    MeshBuilder m(mesh);
    m.surface={Material::Concrete,{.083f,.071f,.062f}};
    for (auto& t:cell.trees) {
        const auto a=t.base;
        const float h=t.height,r=t.radius;
        m.cylinder(a-glm::vec3(0,.27f,0),r*.92f,h+.24f,lod ? 5 : 8);
        for (int j=0;j<(lod ? 2 : 5);++j) {
            const float angle=a.x+2.42f*j;
            const auto b=a+glm::vec3(0,h*(.45f+j*.115f),0);
            timber(m,b,b+glm::vec3(.22f*std::cos(angle),.34f,.22f*std::sin(angle))*h,r*.31f);
        }
    }
}
}
