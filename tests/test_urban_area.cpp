#include "gen/cell.hpp"
#include "gen/public_space.hpp"
#include "shared_plan.hpp"
#include "urban_area.hpp"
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
