#pragma once

void checkDistrictBlocks() {
    using namespace town;
    const Plan plan(planet(42).front(),Showcase::Industry);
    const StreetSetback setback(plan.roads(),{},kLayoutSize);
    auto hoods=dryDistrict(11);
    for (auto& h:hoods) {
        h.districtGroup=1;
        h.oldTown=false;
        h.reach=460.;
        h.density=1.;
    }
    const blocks::Survey survey{plan,setback,nullptr,{},hoods};
    int neighbours=0,local=0;
    int polygons=0,faces=0,merged=0,placed=0,bends=0,diagonals=0,free=0;
    for (unsigned seed:{11,29,75,127}) {
        const blocks::Group group{.slots=0xffff,.centre={1024.,1024.},.angle=.14,.seed=seed};
        const auto style=blocks::section(District::Downtown,group);
        const blocks::Lattice grid(group,survey,style,1),again(group,survey,style,1);
        RoadNet net;
        net.roads=grid.streets(style,0);
        const auto replay=again.streets(style,0);
        REQUIRE(net.roads.size()==replay.size());
        REQUIRE_FALSE(net.roads.empty());
        RoadComponents network(net);
        double shortest=1e6,longest=0.;
        int edges=0,vertices=0;
        for (std::size_t k=0;k<net.roads.size();++k) {
            const auto& road=net.roads[k];
            CHECK(network.root(k)==network.root(0));
            CHECK(road.pts==replay[k].pts);
            edges+=int(road.pts.size())-1;
        }
        for (std::size_t k=0;k<grid.nodes.size();++k) {
            const auto& a=grid.nodes[k];
            if (a.down || a.across || (k%grid.width && grid.nodes[k-1].across) ||
                (k>=std::size_t(grid.width) && grid.nodes[k-grid.width].down)) ++vertices;
            if (a.across) {
                const double width=glm::distance(a.p,grid.nodes[k+1].p);
                if (k%grid.width && grid.nodes[k-1].across) {
                    const auto prev=glm::distance(a.p,grid.nodes[k-1].p);
                    const double ratio=std::max(prev,width)/std::min(prev,width);
                    ++neighbours;
                    if (ratio>=1.33 && ratio<=1.41) ++local;
                }
                shortest=std::min(shortest,width);
                longest=std::max(longest,width);
            }
        }
        CHECK(longest>1.5*shortest);
        for (const auto& link:grid.links) {
            if (link.scattered) ++free;
            if (link.turn) {
                ++vertices;
                ++bends;
                const auto a=grid.nodes[link.start].p,b=grid.nodes[link.end].p;
                CHECK(glm::distance(a,*link.turn)>=42.);
                CHECK(glm::distance(b,*link.turn)>=42.);
                if (link.scattered) CHECK(segmentDistance(*link.turn,a,b)>1.);
                else CHECK(segmentDistance(*link.turn,a,b)>10.);
            } else ++diagonals;
            polygons+=2;
        }
        // Euler's formula for the bounded faces of one connected grid.
        faces+=edges-vertices+1;
        merged+=int(grid.mergedLots.size());
        const auto plots=buildPlots(plan.island(),hoods,net,true,grid.mergedLots);
        for (const auto& lot:grid.mergedLots) {
            for (const auto& p:plots) if (p.seed==lot.seed) {
                ++placed;
                CHECK(p.size.x>48.);
                CHECK(p.centre==lot.centre);
            }
        }
    }
    const double share=double(polygons)/faces;
    MESSAGE(polygons," polygon blocks of ",faces,", ",merged," merged, ",placed," broad lots");
    CHECK(local>.025*neighbours);
    MESSAGE(free," scattered dividers of ",polygons/2);
    CHECK(free>0);
    CHECK(share>.18);
    CHECK(share<.22);
    CHECK(merged>20);
    CHECK(placed>merged/2);
    CHECK(bends>0);
    CHECK(diagonals>0);

    int samples=0,irregular=0;
    for (unsigned seed=300;seed<492;++seed) {
        const blocks::Group group{.slots=0xffff,.centre={1024.,1024.},.angle=.14,.seed=seed};
        const auto style=blocks::section(District::Downtown,group);
        const blocks::Lattice grid(group,survey,style,1);
        for (const auto& link:grid.links) {
            ++samples;
            irregular+=link.scattered;
            if (!link.scattered) continue;
            REQUIRE(link.turn);
            const auto a=grid.nodes[link.start].p,b=grid.nodes[link.end].p;
            CHECK(segmentDistance(*link.turn,a,b)>1.);
            CHECK(std::min(glm::distance(*link.turn,a),glm::distance(*link.turn,b))>=42.);
        }
    }
    MESSAGE(irregular," scattered dividers of ",samples," across 192 city grids");
    CHECK(samples>6400);
    CHECK(irregular>.37*samples);
    CHECK(irregular<.43*samples);
}
