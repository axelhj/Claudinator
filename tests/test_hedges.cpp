#include "gen/hedge.hpp"

#include <doctest.h>
#include <set>

namespace {
using namespace gen;

TEST_CASE("hedges: one species along a farm boundary and no replacement of dry stone") {
    int planted=0;
    for (unsigned field=0;field<256;++field) {
        FenceSpec a{FenceStyle::PostRail},b{FenceStyle::PostRail},wall{FenceStyle::DryStone};
        a.seed=field+3;
        b.seed=field+71;
        for (auto* s:{&a,&b,&wall}) hedges::fieldBoundary(*s,field);
        CHECK(wall.style==FenceStyle::DryStone);
        CHECK(a.style==b.style);
        if (a.style!=FenceStyle::Hedge) continue;
        ++planted;
        CHECK(a.seed==b.seed);
        CHECK(a.height==b.height);
        CHECK(a.height>.6f);
        CHECK(a.height<2.8f);
    }
    CHECK(planted>35);
    CHECK(planted<100);
}

TEST_CASE("hedges: a garden keeps its pruning and species across lods, slopes and corners") {
    std::set<hedges::Kind> kinds;
    std::set<unsigned> patterns;
    float shortest=10.f,tallest=0.f,narrowest=10.f,widest=0.f;
    for (unsigned seed=0;seed<64;++seed) {
        const auto form=hedges::form(seed);
        kinds.insert(form.kind);
        for (bool front:{true,false}) {
            FenceSpec spec;
            spec.seed=seed;
            spec.style=FenceStyle::Hedge;
            spec.height=front ? 1.1f : 1.85f;
            hedges::sizeForGarden(spec,front);
            std::vector<FencePanel> panels[2];
            std::vector<Vertex> mesh[2];
            for (int lod:{0,1}) {
                MeshBuilder builder(mesh[lod]);
                fenceRun(builder,{{0,0},{9,0},{9,4}},spec,
                         [](glm::vec2 p){return 1.f+.08f*p.x-.12f*p.y;},lod,&panels[lod]);
                REQUIRE(panels[lod].size()==6);
                bool valid=true;
                for (const auto& v:mesh[lod]) {
                    valid &= std::isfinite(glm::length(v.pos)) && std::isfinite(glm::length(v.normal));
                    if (v.material==unsigned(Material::Leaves)) patterns.insert(v.windowId&255u);
                }
                CHECK(valid);
            }
            CHECK(mesh[0].size()>mesh[1].size());
            for (std::size_t k=0;k<panels[0].size();++k) {
                const auto& a=panels[0][k];
                const auto& b=panels[1][k];
                CHECK(a.width==form.width);
                CHECK(a.width==b.width);
                CHECK(a.height==b.height);
                CHECK(a.midpoint()==b.midpoint());
                CHECK(a.solid);
                CHECK(flammable(a.style));
                shortest=std::min(shortest,a.height);
                tallest=std::max(tallest,a.height);
                narrowest=std::min(narrowest,a.width);
                widest=std::max(widest,a.width);
            }
        }
    }
    CHECK(kinds.size()==6);
    CHECK(patterns.contains(plant::kSmallLeaves));
    CHECK(patterns.contains(plant::kBroadleaf));
    CHECK(patterns.contains(plant::kNeedles));
    CHECK(patterns.contains(plant::kFlowers));
    CHECK(shortest<.7f);
    CHECK(tallest>2.5f);
    CHECK(narrowest<.5f);
    CHECK(widest>1.f);
}

TEST_CASE("hedges: the collision width encloses the same solid leaf wall rendered at both levels") {
    for (unsigned seed=0;seed<32;++seed) for(int lod:{0,1}) {
        FenceSpec spec;
        spec.seed=seed;
        spec.height=1.6f;
        spec.style=FenceStyle::Hedge;
        std::vector<FencePanel> panels;
        std::vector<Vertex> vertices;
        MeshBuilder m(vertices);
        fenceRun(m,{{0,0},{2.32f,0}},spec,[](glm::vec2){return 0.f;},lod,&panels);
        REQUIRE(panels.size()==1);
        float radius=0.f;
        for (const auto& v:vertices)
            if (v.material==unsigned(Material::Hedge)) radius=std::max(radius,std::abs(v.pos.z));
        CHECK(2.f*radius==doctest::Approx(panels.front().width));
    }
}

}
