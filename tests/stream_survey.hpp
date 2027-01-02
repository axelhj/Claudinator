#pragma once

#include "gen/river_surface.hpp"
#include "map_image.hpp"
#include "swimming.hpp"

#include <doctest.h>
#include <unordered_set>

namespace stream_survey {
TEST_CASE("distant rivers simplify interior reaches and keep the fine shore at tile edges") {
    const auto mesh=[](double x,double size) {
        const terrain::Watershed channel({{12,{{x,520.},18.,7.},{{x+288.,520.},17.,9.}}});
        std::vector<Vertex> out;
        gen::addRiverSurface(out,channel,{0.,0.},size);
        return out;
    };
    const auto far=mesh(580.,8192.);
    REQUIRE_FALSE(far.empty());
    CHECK(far.size()*2<mesh(580.,2048.).size());
    for (const auto& v:far)
        CHECK(v.pos.y==doctest::Approx(18.f-std::max(0.f,v.pos.x-580.f)/288.f));
    const auto edge=mesh(-100.,8192.),near=mesh(-100.,2048.);
    REQUIRE_FALSE(edge.empty());
    REQUIRE(edge.size()==near.size());
    for (std::size_t k=0;k<edge.size();++k) {
        CHECK(edge[k].pos==near[k].pos);
        CHECK(edge[k].uv==near[k].uv);
    }
}

inline void check(const town::Plan& plan) {
    const auto& land=plan.island();
    const auto& water=land.watershed();
    std::unordered_set<std::uint64_t> ids;
    glm::dvec2 last(1e9), example{};
    int streams=0,pools=0,low=0,high=0,near=0;
    double length=0., narrow=100.,wide=0.;
    const auto reaches=water.reaches();
    for (std::size_t i=0;i<reaches.size();++i) {
        const auto& r=reaches[i];
        if (r.kind!=terrain::Watercourse::Stream) continue;
        const auto mid=glm::mix(r.from.position,r.to.position,.5);
        const auto hit=water.sample(mid);
        CAPTURE(mid.x);
        CAPTURE(mid.y);
        REQUIRE(hit);
        CHECK(hit->kind==terrain::Watercourse::Stream);
        CHECK(ids.insert(r.id).second);
        CHECK(hit->signedBankDistance<-3.);
        CHECK(plan.waterReserved(mid));
        CHECK(r.from.surface>r.to.surface);
        CHECK(glm::length(mid)<500000.);
        CHECK(land.ground(mid)==doctest::Approx(hit->surface-hit->depth).epsilon(.0001));
        CHECK_FALSE(land.ponds().at(mid,16.));
        if (last!=r.from.position) {
            ++streams;
            low+=r.from.surface<100.;
            high+=r.from.surface>100.;
            near+=glm::length(mid)<100000.;
            example=mid;
        } else {
            CHECK(water.bankOffset(i-1,1.)==water.bankOffset(i,0.));
        }
        narrow=std::min(narrow,r.from.halfWidth);
        wide=std::max(wide,r.to.halfWidth);
        length+=glm::distance(r.from.position,r.to.position);
        last=r.to.position;
        if (i+1==reaches.size() || reaches[i+1].from.position!=last) {
            pools+=phys::swimSurface(land,last,0).has_value();
            CHECK(r.to.halfWidth>=7.);
        }
    }
    MESSAGE("woodland streams ",streams,", ",length*.001," km, ",near," within 100 km, ",
            low," lower, ",high," upland, ",pools," swimmable pools, widths ",2.*narrow," to ",2.*wide);
    REQUIRE(streams>20);
    CHECK(near>0);
    CHECK(low>0);
    CHECK(high>0);
    CHECK(pools==streams);
    CHECK(length/streams>580.);
    const auto image=town::mapImage(plan,64,96.,example);
    constexpr int pixel=(32*64+32)*4;
    CHECK(image[pixel+2]>image[pixel+1]);
    CHECK(image[pixel+1]>image[pixel]);

    const terrain::Watershed shortRun({{81,{{23,35},19.,4.5},{{65,35},18.,8.},terrain::Watercourse::Stream}});
    std::vector<Vertex> mesh;
    gen::addRiverSurface(mesh,shortRun,{0,0},256.,true);
    CHECK(std::any_of(mesh.begin(),mesh.end(),[](auto v){return v.pos.x<20.f && v.pos.y==19.f;}));
    CHECK(std::any_of(mesh.begin(),mesh.end(),[](auto v){return v.pos.x>71.f && v.pos.y==18.f;}));
}
}
