#include "gen/armoury.hpp"

#include "gen/armoury_room.hpp"
#include "gen/colliders.hpp"
#include "gen/dugout_cut.hpp"
#include "gen/foundation.hpp"
#include "gen/terrain_mesh.hpp"

#include <algorithm>
#include <cmath>

namespace gen::armoury {

Site survey(const Placement& p,grid::CellCoord cell,const terrain::Island& land) {
    // Use the near ground triangles, just like the player's collision
    // shell. The top step is level across the lip, even on a sloping lot.
    auto s=locate(p);
    const auto origin=grid::cellOrigin(cell);
    TerrainProbe terrain(land);
    const auto height=[&](float x,float z) {
        const auto q=s.point({x,0,z});
        return float(terrain.height(origin+glm::dvec2(q.x,q.z)))-s.floor;
    };
    float lip=0.f;
    for (float z:{-.18f,-width*.5f,-width+.18f})
        lip=std::max(lip,height(-halfRun,z));
    s.lip=lip+.055f;
    s.rim=s.lip;
    for (int i=0;i<5;++i) {
        const float x=-halfRun+.5f*halfRun*i;
        s.rim=std::max(s.rim,std::max(height(x,-width),height(x,0.f))+.03f);
    }
    s.steps=std::clamp(int(std::ceil(s.lip/.19f)),16,26);
    return s;
}

void cut(std::vector<Vertex>& ground,const Placement& p) {
    if (!fits(p)) return;
    cutPaving(ground,rear(p)-.5f*width*p.forward,p.forward,{halfRun,.5f*width},p.base);
}

void collide(std::vector<ColliderBox>& out,const Site& shop) {
    const auto box=[&](Surface,glm::vec3 a,glm::vec3 b) {
        out.push_back({shop.point((a+b)*.5f),(b-a)*.5f,shop.front});
    };
    envelope(shop,box);
    guard(shop,box);
}

void draw(std::vector<Vertex>& out,const Site& shop,int lod) {
    const auto first=out.size();
    MeshBuilder m(out);
    envelope(shop,[&](Surface s,glm::vec3 a,glm::vec3 b) {
        m.surface=s;
        m.box((a+b)*.5f,(b-a)*.5f);
    });
    furnishings(m,shop,lod);
    for (auto k=first;k<out.size();++k) {
        auto& v=out[k];
        v.pos=shop.point(v.pos);
        const auto n=shop.side()*v.normal.x+shop.front*v.normal.z;
        v.normal={n.x,v.normal.y,n.y};
    }
}

std::vector<float> install(std::vector<Vertex>& ground,const std::vector<Placement>& sites,
                           grid::CellCoord cell,const terrain::Island& land,const TerrainSurface* surface,int lod,
                           std::vector<Site>* counters) {
    std::vector<float> bottoms;
    if (lod>=2 || !surface || std::none_of(sites.begin(),sites.end(),fits)) return bottoms;
    bottoms.reserve(sites.size());
    for (const auto& p:sites) bottoms.push_back(foundationBottom(p,surface));
    for (const auto& p:sites) if (fits(p)) cut(ground,p);
    for (const auto& p:sites) if (fits(p)) {
        const auto room=survey(p,cell,land);
        draw(ground,room,lod);
        if (counters) counters->push_back(room);
    }
    return bottoms;
}

} // namespace gen::armoury
