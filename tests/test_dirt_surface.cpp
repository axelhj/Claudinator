#include "gen/colliders.hpp"
#include "gen/dirt_surface.hpp"
#include "gen/placement.hpp"
#include "gen/road_parts.hpp"
#include "mesh_checks.hpp"

#include <doctest.h>
#include <array>
#include <set>

namespace {

using gen::dirt::Profile;

const town::Plan& showcase() {
    static const town::RegionFrame frame{.id=1,.worldSeed=42,.terrainSeed=42,.bounds={glm::ivec2(64)}};
    static const town::Plan plan(frame,town::Showcase::Dirt);
    return plan;
}

bool profiled(const Vertex& a) {
    return (a.windowId&0xffff0000u)==gen::dirt::kStrip;
}

} // namespace

TEST_CASE("dirt profiles raise the crown, leave both edges alone and vary wheel wear gradually") {
    for (double width:{3.9,4.2,5.6,8.}) {
        CAPTURE(width);
        town::Road r{town::RoadKind::Collector,width,0.,-1,false,{{0.,40.},{240.,40.}}};
        r.dirt=true;
        const Profile shape(r,{&r},{},42),other(r,{&r},{},48);
        CHECK((shape.tag()&65535u)==std::lround(50.*width));
        const auto across=shape.offsets();
        const double half=width*.5;
        CHECK(across.size()==(width<4.8 ? 7 : 9));
        CHECK(std::is_sorted(across.begin(),across.end()));
        CHECK(across.front()==-half);
        CHECK(across.back()==half);
        double lo=1.,hi=0.,seedSpread=0.,maxStep=0.,rut=0.;
        int count=0;
        for (double z=18.;z<220.;z+=2.) {
            const auto bed=shape.at({z,40.},z);
            const auto next=shape.at({z+2.,40.},z+2.);
            const double crown=bed.height(0.);
            lo=std::min(lo,crown);
            hi=std::max(hi,crown);
            seedSpread+=std::abs(crown-other.at({z,40.},z).height(0.));
            REQUIRE(bed.height(-half)==0.);
            REQUIRE(bed.height(half)==0.);
            for (double x:across) {
                const double y=bed.height(x);
                REQUIRE(y>=0.);
                REQUIRE(y<.19);
                maxStep=std::max(maxStep,std::abs(y-next.height(x)));
                const double middle=width<4.8 ? 0. : std::copysign(half*.5,x);
                if (std::abs(std::abs(x-middle)-gen::dirt::kWheel)<.001) {
                    rut+=(bed.height(x-.32)+bed.height(x+.32))*.5-y;
                    ++count;
                }
            }
        }
        CHECK(lo>.035);
        CHECK(hi-lo>.045);
        CHECK(seedSpread>.5);
        CHECK(maxStep<.063);
        CHECK(count==(width<4.8 ? 202 : 404));
        CHECK(rut/count>.009);
    }
}

TEST_CASE("dirt grading returns to the original surface at junctions, sharp turns and loose caps") {
    town::Road r{town::RoadKind::Collector,5.6,0.,-1,false,{{0.,40.},{160.,40.},{130.,145.}}};
    r.dirt=true;
    const town::Road side{town::RoadKind::Arterial,7.2,0.,-1,false,{{62.,5.},{99.,77.}}};
    Profile shape(r,{&r,&side},{},42);
    shape.bridge(113.,131.);
    for (auto point:r.pts) CHECK(shape.at(point,0.).height(0.)==0.);
    for (double x=75.;x<=86.;x+=.5) {
        const auto section=shape.at({x,40.},x);
        for (const double offset:shape.offsets()) CHECK(section.height(offset)==0.);
    }
    CHECK(shape.at({39.,40.},39.).height(0.)>.05);
    CHECK(shape.at({100.,40.},100.).height(0.)>.05);
    for (double x:{112.9,113.,120.,131.,131.1}) CHECK(shape.at({x,40.},x).height(0.)==0.);
    CHECK(shape.at({142.,40.},142.).height(0.)>.05);
    double maxStep=0.;
    for (double x=0.;x<160.;x+=2.) {
        const double a=shape.at({x,40.},x).height(0.);
        const double b=shape.at({x+2.,40.},x+2.).height(0.);
        maxStep=std::max(maxStep,std::abs(a-b));
    }
    CHECK(maxStep<.065);
}

TEST_CASE("near dirt surfaces use the actual collision triangles and shed detail with distance") {
    const auto& plan=showcase();
    const grid::CellCoord cell{-1,2};
    const auto solid=gen::collisionSurface(plan,cell,{});
    std::set<std::array<float,3>> positions;
    for (auto p:solid) positions.insert({p.x,p.y,p.z});
    std::array<int,3> counts{};
    for (int lod:{0,1,2}) {
        CAPTURE(lod);
        std::vector<Vertex> v,strip;
        gen::addRoads(v,plan,cell,lod);
        int bulk=0,bad=0,misses=0,centres=0;
        for (const auto& a:v) {
            if (a.material==unsigned(Material::DirtTrack)) ++bulk;
            if (!profiled(a)) continue;
            strip.push_back(a);
            ++counts[lod];
            if (a.material!=unsigned(Material::DirtTrack) || a.normal.y<.85f || std::abs(a.uv.x)>4.f) ++bad;
            if (lod) continue;
            if (!positions.contains({a.pos.x,a.pos.y,a.pos.z})) ++misses;
            if (a.uv.x==0.f) {
                const auto p=grid::cellOrigin(cell)+glm::dvec2(a.pos.x,a.pos.z);
                const double base=gen::roadHeight(plan.island(),p)+gen::roadparts::liftOf(town::RoadKind::Street);
                if (a.pos.y-base>.05) ++centres;
            }
        }
        CHECK(bulk>0);
        CHECK(bad==0);
        CHECK(misses==0);
        if (!lod) CHECK(centres>40);
        if (lod<2) mesh_checks::checkValid(strip);
    }
    CHECK(counts[0]>counts[1]*2);
    CHECK(counts[1]>200);
    CHECK(counts[2]==0);
}

TEST_CASE("a dirt road keeps the same station, elevation and texture phase over a cell seam") {
    using Key=std::array<float,4>;
    std::set<Key> left;
    std::set<float> across;
    for (int x:{-1,0}) {
        std::vector<Vertex> mesh;
        gen::addRoads(mesh,showcase(),{x,0},0);
        for (const auto& a:mesh) if (profiled(a)) {
            const Key key{a.pos.z,a.pos.y,a.uv.x,a.uv.y};
            if (x<0) left.insert(key);
            else if (left.contains(key)) across.insert(a.uv.x);
        }
    }
    CHECK(across.size()==9);
}
