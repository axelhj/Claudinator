#include "gen/dugout_cut.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gen {
namespace {

glm::vec3 position(const Vertex& v) { return v.pos; }
glm::vec3 position(glm::vec3 p) { return p; }
bool terrain(const Vertex& v) { return v.material==unsigned(Material::Ground); }
bool terrain(glm::vec3) { return false; }

// Use barycentric weights until the last split, so that both sides of
// an edge round to the same point and texture attributes stay continuous.
struct Point {
    glm::dvec2 local;
    glm::dvec3 weight;
};

Point mix(const Point& a, const Point& b, double t) {
    return {glm::mix(a.local,b.local,t),glm::mix(a.weight,b.weight,t)};
}

struct Polygon {
    // Intersecting a triangle with an axis-aligned box yields at most 7 corners.
    std::array<Point,8> p;
    int count=0;
    void add(Point v) { p[count++]=v; }
};

glm::vec3 vertex(const glm::vec3*, glm::vec3 pos, glm::vec3, float) { return pos; }

Vertex vertex(const Vertex* v, glm::vec3 pos, glm::vec3 w, float grade) {
    const auto& a=v[0]; const auto& b=v[1]; const auto& c=v[2];
    auto result=v[w.x>=w.y && w.x>=w.z ? 0 : w.y>=w.z ? 1 : 2];
    result.pos=pos;
    result.color=a.color*w.x+b.color*w.y+c.color*w.z;
    result.uv=a.uv*w.x+b.uv*w.y+c.uv*w.z;
    const auto n=a.normal*w.x+b.normal*w.y+c.normal*w.z;
    if (glm::dot(n,n)>1.e-10f) result.normal=glm::normalize(n);
    // Mountain meshes also move in the vertex shader. Pin that second
    // height at the rim and interpolate the parent target on new edges.
    if (result.material==unsigned(Material::Ground) && (result.windowId>>28)==6u) {
        const auto delta=[](const Vertex& t) { return float((t.windowId>>16)&4095u)-2048.f; };
        const auto dy=grade*(delta(a)*w.x+delta(b)*w.y+delta(c)*w.z);
        const auto encoded=std::uint32_t(std::clamp(std::lround(dy)+2048L,0L,4095L));
        result.windowId=(result.windowId&0xf000ffffu)|(encoded<<16);
    }
    return result;
}

struct Rim {
    glm::dvec2 centre,front,half;
    double height,band;
    bool shelter;
    glm::dvec2 right() const { return {front.y,-front.x}; }
    double offset(glm::dvec2 p) const {
        return std::max(std::abs(p.x)-half.x,std::abs(p.y)-half.y);
    }
};

template<class V>
struct Cut {
    const V* v;
    std::vector<V>& patch;
    const Rim& rim;
    bool skirt;

    V sample(Point p) const {
        auto q=glm::dvec3(position(v[0]))*p.weight.x+glm::dvec3(position(v[1]))*p.weight.y+
               glm::dvec3(position(v[2]))*p.weight.z;
        const double grade=rim.band>0. ? glm::smoothstep(0.,rim.band,rim.offset(p.local)) : 1.;
        q.y=glm::mix(rim.height,q.y,grade);
        return vertex(v,glm::vec3(q),glm::vec3(p.weight),float(grade));
    }

    void emit(const Polygon& poly) const {
        glm::dvec2 centre(0);
        for (int i=0;i<poly.count;++i) centre+=poly.p[i].local;
        centre/=double(poly.count);
        if (rim.offset(centre)<0.) return;
        // A cell seam can cross the room, whose ceiling otherwise stays buried.
        if (skirt && std::abs(centre.x)<3.7 && centre.y> -6.1 && centre.y<1.4) return;
        const auto a=sample(poly.p[0]);
        auto b=sample(poly.p[1]);
        for (int i=2;i<poly.count;++i) {
            const auto c=sample(poly.p[i]);
            const auto n=glm::cross(position(b)-position(a),position(c)-position(a));
            if (glm::dot(n,n)>1.e-14f) patch.insert(patch.end(),{a,b,c});
            b=c;
        }
    }

    // Subdivide both axes through the entire grading band. Simply removing
    // the inner rectangle leaves unsplit edges beside its four corners.
    void partition(const Polygon& poly, int first=0) const {
        const auto h=rim.half, r=h+rim.band;
        const double planes[]={-r.x,-h.x,h.x,r.x,-r.y,-h.y,h.y,r.y,-3.7,3.7,-6.1,1.4};
        for (int i=first;i<(skirt ? 12 : 8);++i) {
            const int axis=(i>=4 && i<8) || i>=10;
            bool left=false,right=false;
            for (int j=0;j<poly.count;++j) {
                left |= poly.p[j].local[axis]<planes[i];
                right |= poly.p[j].local[axis]>planes[i];
            }
            if (!left || !right) continue;
            Polygon low,high;
            auto a=poly.p[poly.count-1];
            for (int j=0;j<poly.count;++j) {
                const auto b=poly.p[j];
                const double x=a.local[axis]-planes[i], y=b.local[axis]-planes[i];
                if ((x<0. && y>0.) || (x>0. && y<0.)) {
                    auto p=mix(a,b,x/(x-y));
                    p.local[axis]=planes[i];
                    low.add(p);
                    high.add(p);
                }
                if (y<=0.) low.add(b);
                if (y>=0.) high.add(b);
                a=b;
            }
            partition(low,i+1);
            partition(high,i+1);
            return;
        }
        emit(poly);
    }

    void triangle(const Polygon& tri) const {
        if (!rim.band) return partition(tri);
        // Cell borders share 8 m samples, but a neighbouring high-detail
        // patch also has linearly interpolated midpoints. Insert these
        // before the nonlinear grading step, while the seam is still flat.
        bool split[3]={};
        for (int i=0;i<3 && !skirt;++i) {
            const auto a=position(v[i]),b=position(v[(i+1)%3]);
            for (int axis : {0,2}) {
                if (a[axis]!=b[axis] || (a[axis]!=0.f && a[axis]!=grid::kCellSize)) continue;
                if (std::abs(a[2-axis]-b[2-axis])==8.f) split[i]=true;
            }
        }
        if (!split[0] && !split[1] && !split[2]) return partition(tri);
        // The triangle at a cell corner can touch two different borders.
        const auto centre=mix(mix(tri.p[0],tri.p[1],.5),tri.p[2],1./3.);
        for (int i=0;i<3;++i) {
            const auto a=tri.p[i],b=tri.p[(i+1)%3];
            if (split[i]) {
                const auto mid=mix(a,b,.5);
                partition({{a,mid,centre},3});
                partition({{mid,b,centre},3});
            } else partition({{a,b,centre},3});
        }
    }
};

template<class V>
void cut(std::vector<V>& mesh,const Rim& d) {
    const auto origin=d.centre;
    const auto r=d.half+d.band;
    auto size=glm::abs(d.right())*r.x+glm::abs(d.front)*r.y;
    if (d.shelter) size=glm::max(size,glm::abs(d.right())*3.7+glm::abs(d.front)*6.1);
    const glm::vec2 lo(origin-size),hi(origin+size);
    std::vector<V> patch;
    std::size_t keep=0;
    const auto replace=[&](const V* v) {
        const auto a=position(v[0]),b=position(v[1]),c=position(v[2]);
        const auto low=glm::min(a,glm::min(b,c)),high=glm::max(a,glm::max(b,c));
        if (low.x>=hi.x || low.z>=hi.y || high.x<=lo.x || high.z<=lo.y) return false;
        // A 32 m terrain triangle may span a dip that the near mesh follows.
        // Leave elevated structures alone, but still open that coarse terrain.
        if (low.y>d.height+(d.band>0. ? 2.5 : .25) && !terrain(v[0])) return false;
        const auto border=[&](int axis) {
            return low[axis]==high[axis] && (low[axis]==0.f || low[axis]==grid::kCellSize);
        };
        const bool skirt=d.shelter && (border(0) || border(2));
        Polygon tri;
        for (int j=0;j<3;++j) {
            const auto p=position(v[j]);
            const auto q=glm::dvec2(p.x,p.z)-origin;
            const glm::dvec2 local(glm::dot(q,d.right()),glm::dot(q,d.front));
            glm::dvec3 w(0);
            w[j]=1.;
            tri.add({local,w});
        }
        const auto min=glm::min(tri.p[0].local,glm::min(tri.p[1].local,tri.p[2].local));
        const auto max=glm::max(tri.p[0].local,glm::max(tri.p[1].local,tri.p[2].local));
        // Paving can already terminate on the stair edge. Allow for
        // float roundoff at 256 m when reprojecting those clipped edges.
        const auto limit=r-(d.band>0. ? 0. : .00005);
        if (min.x>=limit.x || max.x<=-limit.x || min.y>=limit.y ||
            max.y<=(skirt ? -6.1 : -limit.y)) return false;
        Cut<V>{v,patch,d,skirt}.triangle(tri);
        return true;
    };
    // Only the triangles touched by the cut need temporary storage.
    for (std::size_t i=0;i+2<mesh.size();i+=3) {
        if (replace(mesh.data()+i)) continue;
        if (keep!=i) std::copy_n(mesh.data()+i,3,mesh.data()+keep);
        keep+=3;
    }
    mesh.resize(keep);
    mesh.insert(mesh.end(),patch.begin(),patch.end());
}

Rim trench(grid::CellCoord cell,const battle::Dugout& d) {
    const auto centre=glm::dvec2(d.centre.x,d.centre.z)-grid::cellOrigin(cell);
    return {centre,d.front,{10.,1.},d.centre.y,2.,d.shelter};
}

}

// Courtyard stairs meet paving without a grading band. Keep the adjacent
// building pads, texture coordinates and kerb heights exactly as surveyed.
void cutPaving(std::vector<Vertex>& mesh,glm::vec2 centre,glm::vec2 front,glm::vec2 half,float height) {
    cut(mesh,{centre,glm::normalize(glm::dvec2(front)),half,height,0.,false});
}

void cutDugout(std::vector<Vertex>& mesh, grid::CellCoord cell, const battle::Dugout& d) { cut(mesh,trench(cell,d)); }
void cutDugout(std::vector<glm::vec3>& mesh, grid::CellCoord cell, const battle::Dugout& d) { cut(mesh,trench(cell,d)); }

}
