#include "gen/ruins.hpp"
#include "gen/car.hpp"

#include "mesh.hpp"

namespace gen {
namespace {

constexpr Surface ash{Material::Concrete,{.17f,.15f,.14f}};
constexpr Surface soot{Material::Brick,{.21f,.16f,.14f}};

void timber(MeshBuilder& m,glm::vec3 a,glm::vec3 b,float r) {
    const auto d=glm::normalize(b-a);
    const auto side=std::abs(d.y)<.9f ? glm::vec3(0,1,0) : glm::vec3(1,0,0);
    const auto u=glm::normalize(glm::cross(side,d))*r,v=glm::cross(d,u);
    m.beam(a-u-v,b-u-v,u*2.f,v*2.f);
}

// Use one recipe for the solid fragments in the rendered ruin and Jolt.
template<class Emit>
void remnants(const Placement& p,const fire::Structure& ruin,Emit emit) {
    Rng rng(rng::hash(p.seed,0xBED));
    const auto f=p.footprint;
    const auto c=f.centre(),half=f.size()*.5f;
    const bool shell=ruin.stage==fire::Stage::Collapsed;
    const float h=.06f+std::max(.23f,(p.base-p.footing)*.5f);
    emit(glm::vec3(c.x,.09f-h,c.y),glm::vec3(half.x,h,half.y),ash);
    for (int face=0;face<4;++face) {
        const bool along=face%2==0;
        const float span=along ? half.x : half.y;
        const int n=std::max(3,int(span*.84f));
        const float w=span/float(n);
        for (int i=0;i<n;++i) {
            if ((!face && i==n/2) || (!shell && rng.chance(.42f))) continue;
            const float edge=(face<2 ? 1.f : -1.f)*((along ? half.y : half.x)-.16f);
            const float pos=w*float(i*2+1)-span;
            const float top=shell ? rng.uniform(1.35f,3.8f) : rng.uniform(.14f,.66f);
            const auto base=along ? glm::vec3(pos,top*.5f,edge) : glm::vec3(edge,top*.5f,pos);
            const auto r=along ? glm::vec3(w,top*.5f,.16f) : glm::vec3(.16f,top*.5f,w);
            emit(glm::vec3(c.x,0,c.y)+base,r,soot);
        }
    }
}

}

void drawRuin(MeshBuilder& m,const Placement& p,const fire::Structure& ruin,int lod) {
    m.windowId=0;
    remnants(p,ruin,[&](auto c,auto h,Surface surface){ m.surface=surface; m.box(c,h); });
    Rng rng(rng::hash(p.seed,0xF411));
    const auto f=p.footprint;
    const auto size=f.size(),c=f.centre();
    const float area=size.x*size.y;
    if (ruin.stage==fire::Stage::Collapsed) {
        m.surface=ash;
        for (int i=0;i<8;++i) {
            const float z=f.min.y+size.y*(float(i)+.5f)/8.f;
            const float x=i%2 ? f.min.x : f.max.x;
            timber(m,{x,1.52f,z},{c.x,.16f,z+rng.uniform(-.64f,.64f)},.11f);
        }
    }
    const int count=std::clamp(int(area*(.52f+.44f*ruin.floors)),22,540);
    for (int i=0;i<count/(lod==0 ? 1 : lod==1 ? 3 : 8);++i) {
        const auto d=glm::vec2(rng.uniform(-.47f,.47f),rng.uniform(-.47f,.47f));
        const auto at=c+size*d;
        const float w=rng.uniform(.072f,.25f),angle=rng.uniform(0.f,6.283f);
        const float len=rng.uniform(.24f,1.62f);
        const float height=rng.uniform(.04f,.6f)*(1.f-glm::length(d));
        m.surface=rng.chance(.55f) ? ash : soot;
        m.surface.tint*=rng.uniform(.5f,2.4f);
        const glm::vec3 a(at.x,w+.07f,at.y);
        timber(m,a,a+glm::vec3(len*std::cos(angle),height,len*std::sin(angle)),w);
    }
}

void ruinBoxes(CellColliders& out,const Placement& p,const fire::Structure& ruin) {
    remnants(p,ruin,[&](auto c,auto h,Surface) {
        const auto xz=p.centre+c.x*glm::vec2(p.forward.y,-p.forward.x)+c.z*p.forward;
        out.boxes.push_back({{xz.x,p.base+c.y,xz.y},h,p.forward});
    });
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
        const auto* window=glass ? s.area(mid) : nullptr;
        for (std::size_t j=i;j<i+3;++j) {
            auto& x=v[j];
            const auto* area=window ? window : s.area(x.pos);
            if (!area) continue;
            const bool black=area->stage==fire::Stage::Scorched;
            const bool broken=area->stage>=fire::Stage::Vented;
            if (window) {
                if (broken) x.pos-=.08f*x.normal;
                x.material=unsigned(black ? Material::Concrete : Material::Lamp);
                x.color=black ? glm::vec3(.045f) : broken ? glm::vec3(.49f,.065f,.008f) : glm::vec3(1,.31f,.043f);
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
