#pragma once

TEST_CASE("districts: long grids reserve ordinary address slots without taking the historic quarter") {
    using namespace town;
    int members=0;
    for (unsigned salt=0;salt<1200;++salt) {
        auto hoods=dryDistrict(salt);
        const auto use=salt%4 ? District::InnerResidential : District::Downtown;
        if (use!=District::Downtown) for (auto& h:hoods) h.oldTown=false;
        const blocks::Groups district({0,0},hoods,use,true,salt);
        for (const auto& g:district.groups) if (g.borough) {
            CHECK_FALSE(g.historic);
            const auto shape=g.slots>>std::countr_zero(g.slots);
            CHECK((shape==0x77 || shape==0x333 || shape==0xff || shape==0x3333));
            blocks::eachSlot(g.slots,[&](int i) {
                ++members;
                const auto& h=hoods[district.owners[i]];
                CHECK(h.borough);
                CHECK_FALSE(h.oldTown);
                CHECK(h.districtGroup>0);
            });
        }
    }
    const double ratio=members/(1200.*16.);
    MESSAGE("large address grids ",100.*ratio,"%");
    CHECK(ratio>.075);
    CHECK(ratio<.15);
}

TEST_CASE("districts: 17 by 8 broad frontages share through streets and kink at angled lots") {
    using namespace town;
    const Plan plan(planet(42).front(),Showcase::Industry);
    const StreetSetback setback(plan.roads(),{},kLayoutSize);
    for (bool north:{false,true}) {
        auto hoods=dryDistrict(11);
        const unsigned mask=north ? 0x6666u : 0x0ff0u;
        blocks::eachSlot(mask,[&](int i) {
            auto& h=hoods[i+1];
            h.districtGroup=1;
            h.borough=true;
        });
        const blocks::Survey survey{plan,setback,nullptr,{},hoods};
        const blocks::Group g{.slots=mask,.borough=true,.centre={1024.,1024.},
                              .angle=(north ? std::numbers::pi*.5 : 0.)+.014,.seed=77};
        const auto style=blocks::section(District::InnerResidential,g);
        const blocks::Lattice grid(g,survey,style,1);
        CHECK(grid.width==17);
        CHECK(grid.height==8);
        RoadNet net;
        net.roads=grid.streets(style,0);
        REQUIRE(net.roads.size()>=25);
        RoadComponents network(net);
        int edges=0,bends=0;
        for (std::size_t k=0;k<net.roads.size();++k) {
            CHECK(network.root(k)==network.root(0));
            const auto& p=net.roads[k].pts;
            for (std::size_t i=1;i<p.size();++i) {
                CHECK(glm::distance(p[i],p[i-1])>70.);
                ++edges;
                if (i>=2 && glm::dot(glm::normalize(p[i]-p[i-1]),glm::normalize(p[i-1]-p[i-2]))<.996)
                    ++bends;
            }
        }
        CHECK(edges>=225);
        CHECK(bends>=3);
    }
}
