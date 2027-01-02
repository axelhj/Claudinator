#include "gen/terrain_mesh.hpp"
#include "gen/craters.hpp"

#include "gen/cell.hpp"
#include "gen/city_ground.hpp"
#include "mountain_grade.hpp"

#include <array>
#include <limits>

#include <algorithm>
#include <cmath>

namespace gen {
namespace {

using Point = glm::vec2;
Point flat(glm::vec3 p) { return {p.x,p.z}; }

// Sample the cut and fill along a surveyed pass without paying for a
// metre grid over the entire mountainside. The same strip is used for
// contact triangles. Keep each sub-triangle in its original drape bin.
void refinePass(std::vector<Vertex>& out,TerrainSurface& surface,const terrain::Island& land,
                const town::RoadView& roads,glm::dvec2 origin,int lod) {
    const int n=surface.n, step=int(surface.step);
    if (surface.quadOffsets.empty() || step<2 || step>8) return;
    std::vector<unsigned char> fine;
    int count=0;
    for (const auto& ref:roads.roads) {
        const auto& road=*ref.road;
        if (!town::engineeredPass(road)) continue;
        const double reach=24.+.5*step;
        const auto tile=[&](glm::dvec2 p){return glm::ivec2(glm::clamp(glm::floor(p/double(step)),0.,double(n-1)));};
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto a=road.pts[k-1]-origin,b=road.pts[k]-origin;
            const auto lo=glm::min(a,b)-reach,hi=glm::max(a,b)+reach;
            if (hi.x<0. || hi.y<0. || lo.x>grid::kCellSize || lo.y>grid::kCellSize) continue;
            if (fine.empty()) fine.resize(n*n);
            const auto first=tile(lo),last=tile(hi);
            for (int j=first.y;j<=last.y;++j) for (int i=first.x;i<=last.x;++i) {
                if (fine[j*n+i]) continue;
                const auto p=glm::dvec2(i+.5,j+.5)*double(step);
                if (town::segmentDistance(p,a,b)>reach) continue;
                fine[j*n+i]=1;
                ++count;
            }
        }
    }
    if (!count) return;
    const int pitch=lod>=2 ? 2 : 1, parts=step/pitch;
    const int span=n*parts, width=span+5;
    std::vector<float> heights(width*width,std::numeric_limits<float>::quiet_NaN());
    const auto at=[&](int i,int j) {
        float& h=heights[(j+2)*width+i+2];
        if (std::isnan(h)) h=float(land.ground(origin+glm::dvec2(i,j)*double(pitch)));
        return h;
    };
    const auto marked=[&](int x,int y){return x>=0 && y>=0 && x<n && y<n && fine[y*n+x];};
    std::vector<Vertex> input;
    input.swap(out);
    out.reserve(input.size()+std::size_t(count)*parts*parts*6);
    for (int j=0;j<n;++j) for (int i=0;i<n;++i) {
        const int q=j*n+i;
        const auto base=surface.quadOffsets[q];
        surface.quadOffsets[q]=out.size();
        if (!fine[q]) {
            out.insert(out.end(),input.begin()+base,input.begin()+surface.quadOffsets[q+1]);
            continue;
        }
        // Fixed diagonal in addTerrainPatch. Preserve the existing
        // eight-metre perimeter and the edges touching unrefined quads.
        const auto& a=input[base];
        const auto& b=input[base+2];
        const auto& c=input[base+5];
        const auto& d=input[base+1];
        const auto sample=[&](int u,int v) {
            const int x=i*parts+u,z=j*parts+v;
            const float s=float(u)/parts,t=float(v)/parts;
            const auto blend=[&](auto A,auto B,auto C,auto D) {
                return glm::mix(glm::mix(A,B,s),glm::mix(D,C,s),t);
            };
            Vertex vertex=a;
            vertex.pos=blend(a.pos,b.pos,c.pos,d.pos);
            vertex.uv=blend(a.uv,b.uv,c.uv,d.uv);
            vertex.windowId=0;
            const bool fixed=(!u && !marked(i-1,j)) || (u==parts && !marked(i+1,j)) ||
                             (!v && !marked(i,j-1)) || (v==parts && !marked(i,j+1));
            if (!fixed) vertex.pos.y=at(x,z);
            const int r=2/pitch;
            vertex.normal=glm::normalize(glm::vec3(at(x-r,z)-at(x+r,z),4.f,at(x,z-r)-at(x,z+r)));
            const float slope=1.f-vertex.normal.y;
            const auto old=glm::normalize(blend(a.normal,b.normal,c.normal,d.normal));
            vertex.uv.x=std::max(slope,vertex.uv.x+old.y-1.f);
            return vertex;
        };
        std::array<Vertex,9> row;
        for (int x=0;x<=parts;++x) row[x]=sample(x,0);
        for (int z=1;z<=parts;++z) {
            auto left=sample(0,z);
            for (int x=1;x<=parts;++x) {
                const auto right=sample(x,z);
                out.insert(out.end(),{row[x-1],left,row[x],row[x],left,right});
                row[x-1]=left;
                left=right;
            }
            row[parts]=left;
        }
    }
    const auto end=surface.quadOffsets.back();
    surface.quadOffsets.back()=out.size();
    out.insert(out.end(),input.begin()+end,input.end());
}

float soilRadius(const town::Plan& plan,glm::dvec2 at,float maxRadius,std::vector<float>* roadEdges=nullptr) {
    const double margin=maxRadius+1.;
    if (plan.onAirfield(at,margin) || plan.onHarbour(at,margin) || plan.nearRail(at,margin) ||
        plan.waterReserved(at,margin) || plan.island().shore(at)<margin ||
        plan.trackDistance(at,margin+town::kTrackHalf)<margin+town::kTrackHalf) return 0.f;
    float radius=maxRadius;
    const auto roads=plan.roadsNear(at-margin-24.,at+margin+24.);
    for (const auto& ref:roads.roads) {
        const auto& road=*ref.road;
        double distance=1.e9;
        for (std::size_t k=1;k<road.pts.size();++k)
            distance=std::min(distance,town::segmentDistance(at,road.pts[k-1],road.pts[k]));
        if (!roadEdges) {
            radius=std::min(radius,float(distance-road.halfCorridor())-1.5f);
            continue;
        }
        if (distance-road.halfCorridor()>margin) continue;
        if (road.layer!=0) return 0.f;
        for (const auto& deck:plan.roads().viaducts) {
            if (deck.road!=ref.seedId) continue;
            const auto s=town::arcLength(road,at);
            if (s>=deck.s0-margin && s<=deck.s1+margin) return 0.f;
        }
        if (!road.dirt) roadEdges->push_back(float(distance-.5*road.width));
    }
    if (roadEdges && roadEdges->empty()) return 0.f;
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
    bool pavement=false;

    float height(Point at) const {
        float low=0.f, high=0.f;
        for (const auto& hole:holes) {
            const float h=hole.height(at);
            low=std::min(low,h);
            high=std::max(high,h);
        }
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
        if (!pavement) v.uv.x=1.f-v.normal.y;
        v.color*=glm::mix(glm::vec3(1),glm::vec3(.52f,.28f,.16f),glm::smoothstep(0.f,.14f,std::abs(h)));
        return v;
    }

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
        if (pavement) {
            // Road shoulders have long, thin triangles. Bisect only the
            // longest edge and split matching edges to the same resolution.
            const auto length=[](const Vertex& x,const Vertex& y) {
                const auto d=flat(x.pos)-flat(y.pos);
                return glm::dot(d,d);
            };
            const auto ab=length(a,b),bc=length(b,c),ca=length(c,a);
            const auto split=[&](const Vertex& x,const Vertex& y,const Vertex& z) {
                const auto m=mid(x,y);
                refine(out,x,m,z);
                refine(out,m,y,z);
            };
            if (ab>=bc && ab>=ca) split(a,b,c);
            else if (bc>=ca) split(b,c,a);
            else split(c,a,b);
            return;
        }
        const auto ab=mid(a,b), bc=mid(b,c), ca=mid(c,a);
        refine(out,a,ab,ca);
        refine(out,ab,b,bc);
        refine(out,ca,bc,c);
        refine(out,ab,bc,ca);
    }

    void apply(std::vector<Vertex>& out,TerrainSurface& surface) const {
        std::vector<Vertex> source;
        source.swap(out);
        out.reserve(source.size()+holes.size()*3500);
        std::size_t i=0;
        for (auto& start:surface.quadOffsets) {
            const auto old=start;
            for (;i<old;i+=3) refine(out,source[i],source[i+1],source[i+2]);
            start=out.size();
        }
        for (;i<source.size();i+=3) refine(out,source[i],source[i+1],source[i+2]);
    }
};

}

PavingHit pavingHit(const town::Plan& plan,glm::dvec2 at,float maxRadius) {
    std::vector<float> edges;
    const auto radius=soilRadius(plan,at,maxRadius,&edges);
    if (radius<1.6f) return {};
    const int count=int(std::count_if(edges.begin(),edges.end(),[&](float d){ return d<radius*.7f; }));
    return {radius,count};
}

void craterPaving(std::vector<Vertex>& out,const town::Plan& plan,grid::CellCoord cell,
                  TerrainSurface& surface,const fire::Cell* damage) {
    if (!damage || damage->marks.empty()) return;
    Dig dig;
    dig.pavement=true;
    for (const auto& mark:damage->marks) {
        if (!mark.dropped) continue;
        Bowl hole{glm::round(flat(mark.centre)*1024.f)/1024.f,std::min(5.8f,.29f*mark.radius)};
        if (!hole.overlaps(Point(0),Point(grid::kCellSize))) continue;
        const auto hit=pavingHit(plan,grid::cellOrigin(cell)+glm::dvec2(hole.centre),hole.radius);
        if (!hit.sections) continue;
        hole.radius=hit.radius;
        dig.holes.push_back(hole);
    }
    if (dig.holes.empty()) return;
    // Dent the bed, asphalt and paint together on both the display mesh
    // and the collision mesh. Keep draped lookups on their own triangles.
    dig.apply(out,surface);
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
    const int detail=dig.holes.empty() ? lod : 0;
    addTerrain(out,plan.island(),cell,detail,city,&surface);
    if (city) refinePass(out,surface,plan.island(),city->roads(),grid::cellOrigin(cell),detail);
    else refinePass(out,surface,plan.island(),plan.roadsNear(cell,kPaveReach),grid::cellOrigin(cell),detail);
    if (dig.holes.empty() || surface.quadOffsets.empty()) return;
    dig.apply(out,surface);
}

}
