#include "district_field.hpp"
#include "gen/cell.hpp"
#include "gen/public_space.hpp"
#include "shared_plan.hpp"
#include "urban_area.hpp"
#include "start_region.hpp"
#include "city_mix.hpp"
#include <doctest.h>
TEST_CASE("urban circles overlap, vary by seed and cross cell borders continuously") {
    const auto areas = town::urbanAreas(42, {3000, 4000}, 5300);
    const auto repeat = town::urbanAreas(42, {3000, 4000}, 5300);
    REQUIRE(areas.size() == 17);
    for (std::size_t i = 0; i < areas.size(); ++i) {
        CHECK(areas[i].radius >= .3 * 2048);
        CHECK(areas[i].radius <= 1.5 * 2048);
        CHECK(areas[i].centre == repeat[i].centre);
        CHECK(glm::distance(areas[i].centre, areas[0].centre) < areas[i].radius + areas[0].radius);
    }
    CHECK(areas[1].centre != town::urbanAreas(43, {3000, 4000}, 5300)[1].centre);
    for (int z = -2000; z < 10000; z += 37) {
        const glm::dvec2 p(4096, z);
        CHECK(std::abs(town::urbanCoverage(42, areas, p - glm::dvec2(.001, 0)) -
                       town::urbanCoverage(42, areas, p + glm::dvec2(.001, 0))) < .001f);
    }
    CHECK(town::urbanCoverage(42, areas, {3000, 4000}) == 1);
    CHECK(town::urbanCoverage(42, areas, {30000, 40000}) == 0);
}


TEST_CASE("downtown mixes mid-rise blocks with fewer, wider towers") {
    const auto& plan=plan42();
    int towers=0, mid=0;
    for (int z=-4; z<4; ++z) for (int x=-4; x<4; ++x)
        for (const auto& b : gen::planCell(plan,{x,z})) {
            if (b.type!=gen::BuildingType::HighRise) continue;
            const auto p=gen::randomBuilding(b.type,b.seed,b.lot,0).highRise;
            const int levels=p.floors+(p.podium ? p.podiumFacade.floors : 0);
            if (levels>=16) {
                ++towers;
                for (const auto& section : gen::highRiseSections(p))
                    CHECK(glm::all(glm::greaterThanEqual(section.box.size(),glm::vec2(19.99f))));
            } else {
                ++mid;
                CHECK(levels>=6);
                CHECK(levels<=12);
            }
        }
    MESSAGE(towers, " tall, ", mid, " mid-rise");
    CHECK(towers > 0);
    CHECK(towers * 4 < mid);
    CHECK(towers * 10 > mid);
}

TEST_CASE("the home town has a covered shopping arcade with an open entrance") {
    const auto& plan=plan42();
    const auto& plots=plan.plots();
    const auto mall=std::find_if(plots.begin(),plots.end(),[](const auto& p){return p.site==town::PublicSite::Mall;});
    REQUIRE(mall!=plots.end());
    auto p=*mall;
    p.front={0.,1.};
    std::vector<Vertex> vertices;
    MeshBuilder m(vertices);
    gen::addPublicSpace(m,plan.island(),p,p.centre,0);
    int signs=0, roof=0;
    float floor=-1e9f;
    for (const auto& v : vertices) {
        if (v.material==unsigned(Material::Sign)) ++signs;
        if (v.material==unsigned(Material::FloorTile)) floor=std::max(floor,v.pos.y);
    }
    REQUIRE(floor>-1e8f);
    const float entry=float(p.size.y*.5)-6.f;
    for (std::size_t i=0;i<vertices.size();i+=3) {
        const auto a=vertices[i].pos, b=vertices[i+1].pos, c=vertices[i+2].pos;
        const auto lo=glm::min(a,glm::min(b,c)), hi=glm::max(a,glm::max(b,c));
        if (lo.x>0 || hi.x<0) continue;
        roof+=lo.y>floor+6 && lo.z<0 && hi.z>0;
        if (lo.z>entry+1 || hi.z<entry-1) continue;
        CHECK((hi.y<=floor+.03f || lo.y>=floor+2.2f));
    }
    CHECK(roof>0);
    CHECK(signs>=36);
}

TEST_CASE("a broad inland plaza can carry a stone hall independently of a quay") {
    terrain::Island flat(42);
    flat.setGroundProfile([](std::uint64_t,glm::dvec2) { return 50.; });
    town::Plot p;
    p.site=town::PublicSite::Plaza;
    p.seed=47;
    p.size={62,48};
    p.front={.6,.8};
    REQUIRE(gen::plazaFloor(flat,p));
    for (int lod=0;lod<3;++lod) {
        std::vector<Vertex> v;
        MeshBuilder m(v);
        gen::addPublicSpace(m,flat,p,p.centre,lod);
        int blocks=0,pavers=0;
        for (const auto& vert:v) {
            blocks+=vert.windowId==0x53480000u && vert.pos.y>56.f;
            pavers+=vert.windowId==0x53510002u;
        }
        CHECK(blocks>100);
        CHECK(pavers>100);
    }
    flat.setGroundProfile([](std::uint64_t,glm::dvec2 at) { return 50.+.2*at.x; });
    CHECK_FALSE(gen::plazaFloor(flat,p));
}

TEST_CASE("continuous city grids share alignments over twenty kilometres and across tile borders") {
    auto frame=town::startRegion(42,0,town::province::Key(-37,-28));
    frame.neighbours=0;
    const auto& plan=planOf(frame);
    const auto& metro=plan.metro();
    const auto& cities=metro.metros();
    const auto city=std::find_if(cities.begin(),cities.end(),[](auto& c){
        return c.population>1000000 && c.areas.empty();
    });
    REQUIRE(city!=cities.end());
    const auto centre=town::layoutAt(city->centre);
    for (int tile:{-5,0,5}) {
        const auto cell=centre+glm::ivec2(tile,0);
        CAPTURE(tile);
        const auto* district=metro.tile(cell);
        REQUIRE(district);
        CHECK(cities[district->metro].town==city->town);
        CHECK(metro.builtCoverage(town::layoutCentre(cell))==1.f);
        const auto layout=plan.layout(cell);
        REQUIRE(layout);
        int streets=0,aligned=0;
        for (const auto& road:layout->streets.roads) if (road.hood>0) {
            for (std::size_t i=1;i<road.pts.size();++i) {
                ++streets;
                const auto p=road.pts[i];
                const auto d=glm::abs(p-road.pts[i-1]);
                const int axis=d.x<d.y ? 0 : 1;
                const double row=p[axis]/(town::kLayoutSize/20.)-.5;
                if (d[axis]<.01 && std::abs(row-std::round(row))<1.e-5) ++aligned;
            }
        }
        CHECK(streets>100);
        CHECK(aligned>.93*streets);
        const auto across=town::metroSeams(plan,cell+glm::ivec2(1,0));
        int matches=0;
        for (const auto& road:town::metroSeams(plan,cell)) {
            for (const auto& other:across) if (road.pts.front()==other.pts.front()) {
                ++matches;
                CHECK(std::abs(road.pts.back().y-other.pts.back().y)<.01);
                CHECK(glm::distance(road.pts.back(),other.pts.back())==doctest::Approx(town::kLayoutSize/20.));
            }
        }
        CHECK(matches>=12);
    }
}

TEST_CASE("continuous city surveys favour older centres while most cities keep their areas") {
    int historic=0,modern=0;
    for (int id=0;id<3000;++id) if (town::continuousGrid(id,1200000))
        ++(id%3==1 ? historic : modern);
    CHECK(historic>modern);
    CHECK(historic+modern>300);
    CHECK(historic+modern<750);
}

TEST_CASE("neighbourhood influence is continuous across district edges and changes local zoning") {
    const auto& plan=planOf(town::startRegion(42,0,{},false,"valley-woods"));
    const auto& metro=plan.metro();
    int edges=0,mixed=0,shifted=0;
    for (const auto& [id,t]:metro.districts()) {
        const auto pos=town::layoutCentre(t.cell);
        if (glm::distance(pos,plan.startCentre())>18000.) continue;
        const town::DistrictField field(metro,t);
        for (auto dir:{glm::ivec2(0,1),glm::ivec2(1,0)}) {
            const auto* other=metro.tile(t.cell+dir);
            if (!other || other->metro!=t.metro) continue;
            const town::DistrictField adjacent(metro,*other);
            const auto normal=glm::dvec2(dir);
            for (double offset:{-.47,-.22,.09,.36}) {
                const auto p=pos+town::kLayoutSize*(.5*normal+offset*glm::dvec2(dir.y,dir.x));
                const auto a=field.sample(p-.001*normal),b=adjacent.sample(p+.001*normal);
                CHECK(std::abs(a.intensity-b.intensity)<.0001f);
                float sum=0.f;
                for (std::size_t k=0;k<a.weights.size();++k) {
                    CHECK(std::abs(a.weights[k]-b.weights[k])<.0001f);
                    sum+=a.weights[k];
                }
                CHECK(sum==doctest::Approx(1.f));
                if (a.weights[std::size_t(a.dominant)]<.88f) ++mixed;
                const auto in=p-90.*normal;
                if (metro.builtCoverage(in)>.5f && field.sample(in).dominant!=t.use) {
                    CHECK(metro.district(in)==field.sample(in).dominant);
                    ++shifted;
                }
                ++edges;
            }
        }
    }
    CAPTURE(edges);
    CAPTURE(mixed);
    CAPTURE(shifted);
    CHECK(edges>100);
    CHECK(mixed>edges/8);
    CHECK(shifted>10);
}
