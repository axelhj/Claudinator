#include "gen/terrain_mesh.hpp"

#include "gen/cell.hpp"
#include "gen/city_ground.hpp"

#include <algorithm>
#include <cmath>

namespace gen {
namespace {

using Point = glm::vec2;
Point flat(glm::vec3 p) { return {p.x,p.z}; }

// Work in world coordinates when choosing the footprint. A strike is copied
// to neighbouring cells, even when a building belongs to just one of them.
float soilRadius(const town::Plan& plan,glm::dvec2 at,float maxRadius) {
    const double margin=maxRadius+1.;
    if (plan.onAirfield(at,margin) || plan.onHarbour(at,margin) || plan.nearRail(at,margin) ||
        plan.waterReserved(at,margin) || plan.island().shore(at)<margin ||
        town::trackDistance(plan.tracks(),at,margin+town::kTrackHalf)<margin+town::kTrackHalf) return 0.f;
    float radius=maxRadius;
    const auto roads=plan.roadsNear(at-margin-24.,at+margin+24.);
    for (const auto& ref:roads.roads) {
        const auto& road=*ref.road;
        for (std::size_t k=1;k<road.pts.size();++k) {
            const double clear=town::segmentDistance(at,road.pts[k-1],road.pts[k])-road.halfCorridor();
            radius=std::min(radius,float(clear)-1.5f);
        }
    }
    if (radius<1.6f) return 0.f;
    const auto owner=grid::cellAt(at.x,at.y);
    for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i) {
        const grid::CellCoord cell{owner.x+i,owner.z+j};
        if (!plan.bounds().contains(cell)) continue;
        const Point local(at-grid::cellOrigin(cell));
        if (glm::distance(local,glm::clamp(local,Point(0),Point(grid::kCellSize)))>96.f) continue;
        for (const auto& p:planCell(plan,cell)) {
            const auto v=local-p.centre;
            const Point uv(glm::dot(v,Point(p.forward.y,-p.forward.x)),glm::dot(v,p.forward));
            const auto& b=p.footprint;
            radius=std::min(radius,glm::distance(uv,glm::clamp(uv,b.min,b.max))-1.5f);
            if (radius<1.6f || p.drive.covers(v,radius+1.f)) return 0.f;
            if (p.patio.present()) radius=std::min(radius,p.patio.distance(uv)-1.f);
        }
    }
    return radius;
}

struct Bowl {
    Point centre;
    float radius;
    bool overlaps(Point lo,Point hi) const {
        const auto delta=centre-glm::clamp(centre,lo,hi);
        return glm::dot(delta,delta)<radius*radius;
    }

    // A fractured lip of ejected soil surrounds the compacted bowl. The
    // displacement and its derivative both vanish at the outside edge.
    float height(Point p) const {
        const auto d=p-centre;
        const float u=glm::dot(d,d)/(radius*radius);
        if (u>=1.f) return 0.f;
        const float grain=std::sin(d.x*2.7f+d.y*.8f)*std::cos(d.y*3.1f-d.x*.6f);
        const float r=std::sqrt(u);
        const float bowl=1.f-glm::smoothstep(.06f,.75f,r+.026f*grain);
        const float ridge=glm::smoothstep(.55f,.76f,r)*(1.f-glm::smoothstep(.76f,1.f,r));
        return radius*(-.225f*bowl+(.042f+.018f*grain)*ridge);
    }
};

struct Dig {
    std::vector<Bowl> holes;

    float height(Point at) const {
        float low=0.f, high=0.f;
        for (const auto& hole:holes) {
            const float h=hole.height(at);
            low=std::min(low,h);
            high=std::max(high,h);
        }
        // Overlapping hits share a floor. A second mark never raises it.
        return low<0.f ? low : high;
    }

    Vertex displaced(Vertex v) const {
        const auto p=flat(v.pos);
        const float h=height(p);
        if (h==0.f) return v;
        v.pos.y+=h;
        v.windowId=0;
        constexpr Point dx(.25f,0), dz(0,.25f);
        const Point gradient(height(p+dx)-height(p-dx),height(p+dz)-height(p-dz));
        v.normal=glm::normalize(v.normal-glm::vec3(gradient.x,0.f,gradient.y)*(2.f*v.normal.y));
        v.uv.x=1.f-v.normal.y;
        v.color*=glm::mix(glm::vec3(1),glm::vec3(.52f,.28f,.16f),glm::smoothstep(0.f,.14f,std::abs(h)));
        return v;
    }

    // Refine only triangles touching a hole, including the vertical seam
    // skirts. Interpolating the old triangle keeps untouched edges fixed.
    void refine(std::vector<Vertex>& out,const Vertex& a,const Vertex& b,const Vertex& c) const {
        const auto lo=glm::min(flat(a.pos),glm::min(flat(b.pos),flat(c.pos)));
        const auto hi=glm::max(flat(a.pos),glm::max(flat(b.pos),flat(c.pos)));
        if (std::none_of(holes.begin(),holes.end(),[&](const auto& h){return h.overlaps(lo,hi);})) {
            out.insert(out.end(),{a,b,c});
            return;
        }
        if (std::max(hi.x-lo.x,hi.y-lo.y)<=.5f) {
            out.insert(out.end(),{displaced(a),displaced(b),displaced(c)});
            return;
        }
        const auto mid=[](const Vertex& x,const Vertex& y) {
            Vertex v=x;
            v.pos=(x.pos+y.pos)*.5f;
            v.normal=glm::normalize(x.normal+y.normal);
            v.uv=(x.uv+y.uv)*.5f;
            v.windowId=0;
            return v;
        };
        const auto ab=mid(a,b), bc=mid(b,c), ca=mid(c,a);
        refine(out,a,ab,ca);
        refine(out,ab,b,bc);
        refine(out,ca,bc,c);
        refine(out,ab,bc,ca);
    }
};

}

void addCellTerrain(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod,
                    const CityGround* city, TerrainSurface& surface, const fire::Cell* damage) {
    Dig dig;
    if (damage) for (const auto& mark:damage->marks) {
        if (!mark.dropped) continue;
        const float radius=std::min(5.8f,mark.radius*.29f);
        Bowl hole{glm::round(flat(mark.centre)*1024.f)/1024.f,radius};
        if (!hole.overlaps(Point(0),Point(grid::kCellSize))) continue;
        const auto at=grid::cellOrigin(cell)+glm::dvec2(hole.centre);
        hole.radius=soilRadius(plan,at,radius);
        if (hole.radius>=1.6f && hole.overlaps(Point(0),Point(grid::kCellSize))) dig.holes.push_back(hole);
    }
    addTerrain(out,plan.island(),cell,dig.holes.empty() ? lod : 0,city,&surface);
    if (dig.holes.empty() || surface.quadOffsets.empty()) return;
    std::vector<Vertex> source;
    source.swap(out);
    out.reserve(source.size()+dig.holes.size()*3500);
    // Keep the draped field, track and foundation queries indexed into
    // the same triangles that are sent to the renderer and to Jolt.
    std::size_t i=0;
    for (auto& start:surface.quadOffsets) {
        const auto old=start;
        for (;i<old;i+=3) dig.refine(out,source[i],source[i+1],source[i+2]);
        start=out.size();
    }
    for (;i<source.size();i+=3) dig.refine(out,source[i],source[i+1],source[i+2]);
}

}
