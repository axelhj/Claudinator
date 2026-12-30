#include "gen/junction_layout.hpp"
#include "gen/road_paint.hpp"
#include "gen/junction_wear.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <cmath>

namespace {
using namespace gen::roadparts;
using K=town::RoadKind;
using P=glm::dvec2;

double deck(P p) { return 12.+.072*(p.x-128.)+.036*(p.y-128.); }

struct Fixture {
    town::RoadNet net;
    Near near;
    P origin{};
    JunctionLayout layout;
    WalkClearance clearance;
    std::vector<Vertex> vertices;

    explicit Fixture(P at=P(0.)) : origin(at) {
        net.roads.reserve(12);
        near.net=&net;
    }

    template<typename Height>
    void ribbon(K kind,P a,P b,double width,Height height,bool emit=true,bool split=false) {
        const auto axis=glm::normalize(b-a);
        const P across(-axis.y,axis.x);
        const auto length=glm::length(b-a);
        auto& road=net.roads.emplace_back();
        road.kind=kind;
        road.width=width;
        road.pts={origin+a,origin+b};
        if (split) road.pts.insert(road.pts.begin()+1,origin+.5*(a+b));
        near.roads.push_back(&road);
        MeshBuilder m(vertices);
        m.surface={Material::Asphalt,kind==K::Highway ? glm::vec3(1,0,0) : glm::vec3(0,0,1)};
        const auto first=vertices.size(),start=clearance.strips.size();
        const auto corner=[&](double s,double x){
            const auto p=a+axis*s+across*x;
            return glm::vec3(p.x,height(p),p.y);
        };
        const float h=float(width*.5);
        for (double s=0.;s<length;s+=4.) {
            const double t=std::min(s+4.,length);
            const auto p=corner(s,-h),q=corner(t,-h),r=corner(t,h),u=corner(s,h);
            clearance.add(p,q,r,u);
            if (emit) m.quad(p,u,r,q,{-h,s},{h,s},{h,t},{-h,t});
        }
        layout.ranges.push_back({&road,first,vertices.size(),start,clearance.strips.size()});
    }

    void join() {
        layout.discover(near,origin,{});
        layout.stitch(vertices,clearance);
    }

    double area() const {
        double result=0.;
        for (std::size_t k=0;k<vertices.size();k+=3) {
            const auto a=vertices[k].pos,b=vertices[k+1].pos,c=vertices[k+2].pos;
            result+=.5*glm::cross(b-a,c-a).y;
        }
        return result;
    }
};

#include "edge_runout.hpp"

TEST_CASE("junction layout: a long shallow overlap shares one edge even without a centreline crossing") {
    for (bool reverse:{false,true}) for (bool order:{false,true}) {
        Fixture f({4109216.,-2813952.});
        const auto first=[&] { f.ribbon(K::Arterial,{12,128},{244,128},8.,deck); };
        const auto second=[&] {
            const P left(24,134.5),right(232,134.5);
            f.ribbon(K::Arterial,reverse ? right : left,reverse ? left : right,8.,
                     [](P p){return deck(p)+.23;},true,true);
        };
        if (order) first(),second();
        else second(),first();
        f.join();
        CHECK(std::abs(f.area()-(232.*8.+208.*6.5))<.035);
        int edge=0;
        for (const auto& v:f.vertices) {
            if (v.pos.x<35 || v.pos.x>220 || std::abs(v.pos.z-130.5f)>.001f) continue;
            CHECK(std::abs(v.pos.y-deck({v.pos.x,v.pos.z})-.23)<.0002);
            ++edge;
        }
        CHECK(edge>10);
    }
}

TEST_CASE("junction layout: a neighbouring air gap, separate level or bridge remains intact") {
    for (int kind:{0,1,2}) {
        Fixture f;
        f.ribbon(K::Arterial,{0,128},{256,128},8.,[](P){return 20.;});
        const double z=kind==0 ? 136.1 : 134.;
        f.ribbon(K::Arterial,{4,z},{252,z},8.,[&](P){return kind==1 ? 21. : 20.25;});
        if (kind==2) {
            auto& span=f.net.viaducts.emplace_back();
            span.road=0;
            span.s0=0.; span.s1=256.;
        }
        const auto original=f.vertices;
        f.join();
        REQUIRE(f.vertices.size()==original.size());
        for (std::size_t k=0;k<original.size();++k) CHECK(f.vertices[k].pos==original[k].pos);
    }
}


TEST_CASE("junction layout: clipped sidewalk splinters cannot extrude invisible kerbs in a lane") {
    WalkClearance::Face edge(3);
    edge[0].pos={180.f,63.14f,40.f};
    edge[1].pos={181.f,63.13f,40.5f};
    edge[2].pos={180.000015f,63.14f,40.000015f};
    CHECK(WalkClearance::sliver(edge));
    edge[2].pos.z+=.003f;
    CHECK_FALSE(WalkClearance::sliver(edge));
}

TEST_CASE("junction layout: a skew approach matches highway grade and bank without double asphalt") {
    for (bool reverse : {false,true}) for (bool split : {false,true}) {
        Fixture f({4100096.,-3999744.});
        const auto main=[&] { f.ribbon(K::Highway,{32,128},{224,128},24.,deck,true,split); };
        const auto side=[&] {
            f.ribbon(K::Collector,{88,78},{168,178},7.,[](P p){return 12.35+.042*(p.x-128.)+.04*(p.y-128.);},true,split);
        };
        if (reverse) { side(); main(); }
        else { main(); side(); }
        const auto original=f.area();
        f.join();
        REQUIRE(f.layout.ranges[reverse ? 0 : 1].mouths.size()==1);
        CHECK(f.layout.ranges[reverse ? 1 : 0].mouths.empty());
        const double sine=50./std::hypot(40.,50.);
        CHECK(f.area()==doctest::Approx(original-7.*24./sine).epsilon(2.e-6));
        int cuts=0;
        for (const auto& v:f.vertices) {
            const P p(v.pos.x,v.pos.z);
            if (v.color.x==1.f) {
                CHECK(v.pos.y==doctest::Approx(deck(p)));
                CHECK(v.uv.x==doctest::Approx(p.y-128.));
                continue;
            }
            CHECK(v.normal.y>.90f);
            CHECK(std::abs(v.uv.x)<=3.501f);
            CHECK(std::abs(p.y-128.)>=11.9999);
            if (std::abs(std::abs(p.y-128.)-12.)<.0001) {
                CHECK(std::abs(v.pos.y-deck(p))<.0001);
                ++cuts;
            }
        }
        CHECK(cuts>4);
    }
}

TEST_CASE("junction layout: neighbouring through sections clip both roads of a short staggered join") {
    Fixture f;
    f.ribbon(K::Highway,{24,128},{228,128},24.,deck,false);
    for (const double x : {122.,134.})
        f.ribbon(K::Street,{x,128},{x,192},6.,[&](P p){return deck(p)+.72;});
    f.join();
    // Ghost sections supply the cut but are emitted only by their owner.
    CHECK(f.area()==doctest::Approx(2.*6.*(64.-12.)));
    for (const auto& v:f.vertices) {
        CHECK(v.pos.z>=140.f-.0001f);
        if (std::abs(v.pos.z-140.f)<.0001f)
            CHECK(v.pos.y==doctest::Approx(deck({v.pos.x,v.pos.z})));
    }
}

TEST_CASE("junction layout: different levels and viaducts remain independent") {
    for (bool bridge:{false,true}) {
        Fixture f;
        f.ribbon(K::Highway,{24,128},{232,128},24.,deck);
        f.ribbon(K::Street,{128,32},{128,224},7.,[&](P p){return deck(p)-(bridge ? 1. : 7.);});
        if (bridge) {
            auto& span=f.net.viaducts.emplace_back();
            span.road=0;
            span.s0=30.;
            span.s1=155.;
        }
        const auto raw=f.vertices;
        f.join();
        REQUIRE(f.vertices.size()==raw.size());
        for (std::size_t i=0;i<raw.size();++i) CHECK(f.vertices[i].pos==raw[i].pos);
        if (bridge) CHECK(f.layout.ranges[1].mouths.empty());
    }
}

TEST_CASE("junction layout: far cells keep the coarse join untouched") {
    Fixture f;
    f.ribbon(K::Collector,{58,128},{198,128},9.,deck);
    f.ribbon(K::Street,{128,128},{128,210},6.,deck);
    terrain::Island land(42);
    Ctx c{land,{0,0},{},1,MeshBuilder(f.vertices)};
    c.clearance=&f.clearance;
    const auto area=f.area();
    for (int lod:{1,2}) {
        c.lod=lod;
        f.layout.build(c,f.near,{});
        CHECK(f.area()==area);
    }
    c.lod=0;
    f.layout.build(c,f.near,{});
    CHECK(f.area()==doctest::Approx(area-27.));
}

TEST_CASE("junction layout: nine roads meeting at a mountain town share a single cambered surface") {
    // Relative headings of a real 6-highway junction on the home chart.
    const std::array<double,9> heading={39.9,-140.3,-174.,-15.9,-134.,-56.,-94.9,131.8,141.};
    const P node(128,128);
    Fixture f;
    for (std::size_t k=0;k<heading.size();++k) {
        const double a=glm::radians(heading[k]);
        const P d(std::cos(a),std::sin(a));
        const bool major=k>=1 && k<=6;
        f.ribbon(major ? K::Highway : K::Collector,node,node+d*80.,major ? 24. : 8.,
                 [&](P p){return 194.83+.003*k+glm::dot(p-node,d)*(.012*k-.05);});
    }
    f.join();
    // Independently sample the resulting triangle soup, including the
    // transitions between three overlapping incoming pavements.
    const auto sample=[&](P p) {
        int count=0;
        double height=0.;
        for (std::size_t i=0;i<f.vertices.size();i+=3) {
            const auto& a=f.vertices[i].pos;
            const auto& b=f.vertices[i+1].pos;
            const auto& c=f.vertices[i+2].pos;
            const P u(b.x-a.x,b.z-a.z),v(c.x-a.x,c.z-a.z),r=p-P(a.x,a.z);
            const auto cross=[](P q,P w){return q.x*w.y-q.y*w.x;};
            const double area=cross(u,v);
            if (std::abs(area)<1.e-9) continue;
            const double t=cross(r,v)/area,w=cross(u,r)/area;
            if (t<0. || w<0. || t+w>1.) continue;
            ++count;
            height=a.y+t*(b.y-a.y)+w*(c.y-a.y);
        }
        bool covered=false;
        for (const auto& road:f.net.roads) {
            const auto axis=glm::normalize(road.pts.back()-node);
            const auto v=p-node;
            if (glm::dot(v,axis)>=0. && std::abs(axis.x*v.y-axis.y*v.x)<=road.width*.5) covered=true;
        }
        CHECK(count==int(covered));
        return covered ? std::optional<double>(height) : std::nullopt;
    };
    float minUp=1.f;
    for (const auto& v:f.vertices)
        if (glm::distance(P(v.pos.x,v.pos.z),node)<18.) minUp=std::min(minUp,v.normal.y);
    CHECK(minUp>.94f);
    double maxStep=0.;
    for (int j=-18;j<=18;++j) for (int i=-18;i<=18;++i) {
        const auto p=node+P(.43*i+.017,.43*j+.071);
        const auto h=sample(p);
        for (P d:{P(.21,0.),P(0.,.21)}) {
            const auto b=sample(p+d);
            if (h && b) maxStep=std::max(maxStep,std::abs(*h-*b));
        }
    }
    CHECK(maxStep<.04);
}

TEST_CASE("junction layout: sloping road held at its real edge on either side of a cell border") {
    for (int offset:{0,256}) {
        const P shift(offset,0.);
        Fixture f(P(4.e6,-2.e6)+shift);
        const auto surface=[&](P p){return 10.+.07*(p.x+offset-256.)-.055*(p.y-110.);};
        f.ribbon(K::Highway,P(175,110)-shift,P(337,110)-shift,24.,surface,offset==0);
        f.ribbon(K::Street,P(255,110)-shift,P(277,174)-shift,7.,
                 [&](P p){return surface(p)+.55;});
        f.join();
        int edges=0;
        for (const auto& v:f.vertices) {
            if (v.color.x==1.f || std::abs(v.pos.z-122.f)>.0001f) continue;
            CHECK(std::abs(v.pos.y-surface({v.pos.x,v.pos.z}))<.0002);
            ++edges;
        }
        CHECK(edges>=2);
    }
}

TEST_CASE("junction layout: through highway meets a banked branch across streaming ownership") {
    const auto& plan=planOf(town::planet(42).front());
    // A wide through highway meets another highway and a parallel ramp.
    // The branch is a metre below the through road. Although the actual
    // node is 18 m into one cell, the fitting stencil crosses its border.
    const P node(-6894.081,14746.808);
    struct Section { P a,b,c; float x,y,z; };
    std::vector<Section> surface;
    const auto east=grid::cellAt(node.x,node.y);
    for (int dx:{-1,0}) {
        const grid::CellCoord cell{east.x+dx,east.z};
        std::vector<Vertex> v;
        gen::addRoads(v,plan,cell,0,false);
        const auto local=grid::cellOrigin(cell)-node;
        const auto p=[&](glm::vec3 vertex){return local+P(vertex.x,vertex.z);};
        const auto start=surface.size();
        for (std::size_t k=0;k<v.size();k+=3) {
            if (v[k].material!=unsigned(Material::Asphalt)) continue;
            const auto a=v[k].pos,b=v[k+1].pos,c=v[k+2].pos;
            const auto lo=glm::min(p(a),glm::min(p(b),p(c))),hi=glm::max(p(a),glm::max(p(b),p(c)));
            if (lo.x>16. || lo.y>10. || hi.x<-18. || hi.y<-10.) continue;
            surface.push_back({p(a),p(b),p(c),a.y,b.y,c.y});
        }
        REQUIRE(surface.size()>start);
    }
    const auto cross=[](P u,P v){return u.x*v.y-u.y*v.x;};
    double worst=0.;
    int gaps=0,overlaps=0;
    for (double z=-9.93;z<10.;z+=.343) {
        double previous=0.;
        for (double x=-17.97;x<16.;x+=.207) {
            double h=0.;
            int hits=0;
            for (const auto& t:surface) {
                const auto a=t.b-t.a,b=t.c-t.a,d=P(x,z)-t.a;
                const auto area=cross(a,b);
                if (std::abs(area)<1.e-7) continue;
                const double u=cross(d,b)/area,v=cross(a,d)/area;
                if (u<0. || v<0. || u+v>1.) continue;
                h=t.x+u*(t.y-t.x)+v*(t.z-t.x);
                ++hits;
            }
            if (!hits) ++gaps;
            if (hits>1) ++overlaps;
            if (previous>0. && hits) worst=std::max(worst,std::abs(h-previous));
            previous=h;
        }
    }
    CHECK(gaps==0);
    CHECK(overlaps==0);
    CHECK(worst<.04);
}

TEST_CASE("junction layout: stained shoulders fade out across a common surface without tagging the bridge above") {
    Fixture f;
    f.ribbon(K::Highway,{32,128},{224,128},24.,deck);
    f.ribbon(K::Street,{128,128},{128,200},6.,deck);
    f.ribbon(K::Street,{128,75},{128,184},6.,[](P p){return deck(p)+7.;});
    f.join();
    stitch::wearAtCrossings(f.vertices,f.layout,f.clearance);
    int approaches=0,core=0;
    for (const auto& v:f.vertices) {
        const P p(v.pos.x,v.pos.z);
        const auto d=glm::length(p-P(128,128));
        if (v.pos.y>deck(p)+5. || d>34.) {
            CHECK(v.windowId==0);
        } else if (d<12.5) {
            CHECK(v.windowId==(stitch::kCrossingWear|255u));
            ++core;
        } else if (v.windowId && (v.windowId&255u)<255u) ++approaches;
    }
    CHECK(core>0);
    CHECK(approaches>0);
}

TEST_CASE("junction layout: bank toes stay buried and raised kerbs retain their step") {
    Fixture f;
    f.ribbon(K::Highway,{32,128},{224,128},24.,deck);
    f.ribbon(K::Street,{128,128},{128,200},8.,[](P p){return deck(p)+.54;});
    const auto at=[](float x,float z,float lift){return glm::vec3(x,float(deck({x,z}))+lift,z);};
    MeshBuilder m(f.vertices);
    m.surface=kKerb;
    m.quad(at(132,140,.54f),at(132,144,.54f),at(132,144,.54f+gen::kKerbHeight),
           at(132,140,.54f+gen::kKerbHeight),{0,0},{1,0},{1,1},{0,1});
    m.surface=kBankSurface;
    const auto first=f.vertices.size();
    const auto toe=at(133,140,.06f);
    m.tri(at(132,140,.54f),toe,at(132,144,.54f),{0,0},{0,0},{0,0});
    f.layout.crests={first,first+2};
    f.layout.ranges.back().end=f.vertices.size();
    f.join();
    bool raised=false,buried=false,rim=false;
    for (const auto& v:f.vertices) {
        const auto material=Material(v.material);
        const P p(v.pos.x,v.pos.z);
        if (material==Material::Ground) {
            if (v.pos.x==133.f) {CHECK(v.pos==toe); buried=true;}
            if (v.pos.x==132.f && v.pos.z==140.f) {CHECK(v.pos.y==doctest::Approx(deck(p))); rim=true;}
        }
        if (material!=Material::Kerb || v.pos.z!=140.f) continue;
        CHECK(v.pos.y==doctest::Approx(deck(p)+v.uv.y*gen::kKerbHeight));
        raised|=v.uv.y>.5f;
    }
    CHECK(raised);
    CHECK(buried);
    CHECK(rim);
}

}
