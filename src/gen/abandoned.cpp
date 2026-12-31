#include "gen/derelict.hpp"
#include "gen/derelict_hangar.hpp"
#include "gen/airfield.hpp"
#include "gen/terrain_drape.hpp"

namespace gen::derelict {
namespace {

using Point=glm::dvec2;
constexpr double edge=Field::length*.5,half=Field::width*.5,rear=Field::bay-depth;
constexpr Surface apron{Material::Concrete,{.423f,.393f,.356f}};
constexpr Surface runway{Material::Concrete,{.338f,.332f,.308f}};
constexpr Surface faded{Material::TrimPaint,{.63f,.597f,.474f}};

struct Strip {
    const Field& a;
    Point origin;
    std::vector<Vertex>& out;

    Point at(double u,double v) const { return a.at(u,v)-origin; }
    Vertex vertex(Point p,double y,glm::vec3 normal,Surface s) const {
        const auto uv=a.local(p+origin);
        return {{float(p.x),float(y),float(p.y)},normal,glm::vec2(uv),
                s.tint,std::uint32_t(s.material),s.material==Material::Concrete ? kAirfieldPavement : 0u};
    }
    void slab(double u0,double u1,double v0,double v1,Surface s,double lift=0.,
              const TerrainSurface* ground=nullptr) const {
        const auto mid=at(.5*(u0+u1),.5*(v0+v1));
        const auto h=.5*(glm::abs(a.along)*(u1-u0)+glm::abs(a.side)*(v1-v0));
        constexpr double size=grid::kCellSize;
        if (!ground && (mid.x< -h.x || mid.y< -h.y || mid.x>size+h.x || mid.y>size+h.y)) return;
        std::vector<Point> poly{at(u0,v0),at(u1,v0),at(u1,v1),at(u0,v1)};
        if (ground) {
            drape::polygon(out,*ground,poly,.118,[&](Point p,double y,glm::vec3 n) { return vertex(p,y,n,s); });
            return;
        }
        const Point corners[]={{0,0},{size,0},{size,size},{0,size}};
        for (int i=0;i<4 && poly.size()>=3;++i)
            poly=drape::clip(poly,corners[i],corners[(i+1)%4],1.);
        if (poly.size()<3) return;
        const auto point=[&](Point p) { return vertex(p,a.height+Field::floorLift+lift,{0,1,0},s); };
        const auto first=point(poly.front());
        for (std::size_t i=1;i+1<poly.size();++i) {
            const auto b=point(poly[i+1]),c=point(poly[i]);
            if (glm::cross(b.pos-first.pos,c.pos-first.pos).y>1e-6f)
                out.insert(out.end(),{first,b,c});
        }
    }

    void base(const TerrainSurface* ground) const {
        slab(-edge,edge,-half,half,runway,0.,ground);
        slab(rear,-edge,-width,width,apron,0.,ground);
    }

    void details(Rng& rng,int lod) const {
        // Old expansion joints, repairs, and disconnected fragments of paint.
        for (int i=-39;i<=39;++i) {
            const double u=i*6.;
            const float hue=rng.uniform(.194f,.279f);
            slab(u-.043,u+.043,-half,half,{Material::TrimPaint,{hue,hue,hue*.87f}},.007);
            if (rng.chance(.38f)) {
                const double v=rng.uniform(-8.f,8.f);
                const Surface patch{Material::Concrete,runway.tint*rng.uniform(.77f,1.15f)};
                slab(u+.06,u+rng.uniform(.73f,5.93f),v-1.11,v+1.11,patch,.012);
            }
        }
        for (int i=-10;i<=10;++i) {
            const double u=i*20.;
            if (rng.chance(.88f)) slab(u-3.57,u+2.2,-.18,.18,faded,.028);
            if (rng.chance(.57f)) slab(u+2.46,u+3.46,-.13,.14,faded,.028);
        }
        constexpr Surface yellow{Material::TrimPaint,{.613f,.431f,.109f}};
        for (int i=1;i<7;++i) {
            const double u=rear+i*5.5;
            slab(u-.034,u+.034,-width,width,dark,.005);
        }
        for (double s:{-1.,1.}) {
            for (int i=0;i<10;++i) {
                if (rng.chance(.18f)) continue;
                const auto u=rear+3.+i*3.2;
                slab(u,u+rng.uniform(1.46f,3.17f),s*13.8-.088,s*13.8+.088,yellow,.017);
            }
            for (double v:{-8.1,-5.75,-3.4,3.4,5.75,8.1}) {
                const double u=s*226.;
                const auto tint=faded.tint*rng.uniform(.71f,.94f);
                const auto begin=u-rng.uniform(3.55f,7.f),end=u+rng.uniform(2.72f,6.f);
                // Tyres have worn patches of paint off the old thresholds.
                const int parts=lod ? 1 : 7;
                for (int k=0;k<parts;++k) {
                    const auto lo=glm::mix(begin,end,double(k)/parts);
                    const auto hi=glm::mix(begin,end,double(k+1)/parts);
                    if (k!=0 && rng.chance(.09f)) continue;
                    const double l=v-.66+rng.uniform(0.f,.123f),r=v+.66-rng.uniform(0.f,.12f);
                    slab(lo,hi,l,r,
                        {Material::TrimPaint,tint*rng.uniform(.73f,1.05f)},.029);
                }
            }
            if (lod) continue;
            for (int i=-17;i<=17;++i) {
                if (rng.chance(.42f)) continue;
                const double u=i*12.5,v=s*10.4;
                const auto tint=faded.tint*rng.uniform(.67f,.94f);
                slab(u-6.1,u+rng.uniform(.44f,6.f),v-.127,v+.127,{Material::TrimPaint,tint},.026);
            }
        }
    }
};

bool nearCell(const Field& a,Point origin) {
    return a.covers(origin+grid::kCellSize*.5,grid::kCellSize*.71+12.);
}

// Local axes are (along, up, side). A positive determinant keeps the
// winding and the timber door numerals consistent for every heading.
void building(std::vector<Vertex>& out,const Field& a,Point origin,int lod,std::uint64_t seed) {
    const auto first=out.size();
    MeshBuilder m(out);
    hangar(m,lod,seed);
    const auto turn=[&](glm::vec3 v) { return a.along*double(v.x)+a.side*double(v.z); };
    const auto base=a.hangar()-origin;
    for (std::size_t i=first;i<out.size();++i) {
        auto& v=out[i];
        const auto p=base+turn(v.pos),n=turn(v.normal);
        v.pos={float(p.x),float(a.height+Field::floorLift+v.pos.y),float(p.y)};
        v.normal={float(n.x),v.normal.y,float(n.y)};
    }
}
} // namespace

void mesh(std::vector<Vertex>& out,const town::Plan& plan,grid::CellCoord cell,int lod,const TerrainSurface* ground) {
    const auto origin=grid::cellOrigin(cell);
    for (const Field& a:town::abandoned::sites(plan)) {
        if (!nearCell(a,origin)) continue;
        const Strip strip{a,origin,out};
        strip.base(lod>=2 ? ground : nullptr);
        const auto seed=rng::hash(plan.seed(),0x07AF,int(a.centre.x),int(a.centre.y));
        if (lod<2) {
            Rng rng(seed);
            strip.details(rng,lod);
        }
        const auto h=a.hangar();
        if (grid::cellAt(h.x,h.y)==cell) building(out,a,origin,lod,seed);
    }
}

void far(std::vector<Vertex>& out,const town::Plan& plan,Point origin,double size,const TerrainSurface& ground) {
    for (const Field& a:town::abandoned::sites(plan)) {
        if (glm::distance(a.centre,glm::clamp(a.centre,origin,origin+size))>290.) continue;
        Strip{a,origin,out}.base(&ground);
    }
}

void boxes(std::vector<ColliderBox>& out,const town::Plan& plan,grid::CellCoord cell) {
    const auto origin=grid::cellOrigin(cell);
    for (const Field& a:town::abandoned::sites(plan)) {
        if (!nearCell(a,origin)) continue;
        const auto add=[&](double u0,double u1,double v0,double v1,double y0,double y1) {
            const auto p=a.at(.5*(u0+u1),.5*(v0+v1))-origin;
            out.push_back({{float(p.x),float(a.stand().y+.5*(y0+y1)),float(p.y)},
                           {.5f*float(u1-u0),.5f*float(y1-y0),.5f*float(v1-v0)},glm::vec2(a.side)});
        };
        // One owner per slab. The slight overlap covers the convex edge
        // radius so aircraft tyre rays see one continuous level pavement.
        for (int i=0;i<6;++i) {
            const double u0=-edge+i*80.,u1=u0+80.;
            const auto p=a.at(u0+40.,0.);
            if (grid::cellAt(p.x,p.y)==cell)
                add(u0-.08,u1+(i==5 ? 0. : .08),-half,half,-.26,0.);
        }
        const auto h=a.hangar();
        if (grid::cellAt(h.x,h.y)!=cell) continue;
        constexpr double front=Field::bay+depth;
        add(rear,-edge,-width,width,-.26,0.);
        add(rear,rear+.29,-width,hatch-hatchHalf,0,eave);
        add(rear,rear+.29,hatch+hatchHalf,width,0,eave);
        add(rear,rear+.29,hatch-hatchHalf,hatch+hatchHalf,hatchTop,eave);
        for (double s:{-1.,1.}) {
            const auto panel=[&](double x0,double x1,double v0,double v1,double y0,double y1) {
                add(x0,x1,s>0 ? v0 : -v1,s>0 ? v1 : -v0,y0,y1);
            };
            panel(rear,front,width-.45,width+.10,0,eave);
            panel(front-.36,front+1.24,door,23.28,0,lintel);
        }
        add(front-.32,front+1.16,-24.,24.,lintel,eave);
        add(rear-.75,front+.75,-18.92,18.92,eave-.27,eave+.09);
        for (int i=1;i<=9;++i) {
            const double w=width*(1.-(i-.5)/9.);
            add(rear-.75,front+.75,-w,w,eave+rise*(i-1)/9.,eave+rise*i/9.+.16);
        }
    }
}

} // namespace gen::derelict
