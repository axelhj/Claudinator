#pragma once

TEST_CASE("paved city ground has road grip on sidewalks, frontage and plazas but grass remains loose") {
    const auto& plan=plan42();
    std::shared_ptr<town::DrivePaving> cache;
    unsigned slabs=0,frontage=0,sidewalk=0,grass=0,misses=0;
    for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
        const grid::CellCoord cell{x,z};
        const auto origin=grid::cellOrigin(cell);
        const gen::CityGround ground(plan,cell);
        std::vector<Vertex> mesh;
        gen::addTerrain(mesh,plan.island(),cell,0,&ground);
        const auto roads=plan.roadsNear(cell,12.);
        for (std::size_t i=0;i+2<mesh.size();i+=27) {
            const auto& a=mesh[i];
            const auto& b=mesh[i+1];
            const auto& c=mesh[i+2];
            if (a.normal.y<.92 || b.normal.y<.92 || c.normal.y<.92) continue;
            const auto q=(a.pos+b.pos+c.pos)/3.f;
            const auto p=origin+glm::dvec2(q.x,q.z);
            const auto weight=(a.uv.y+b.uv.y+c.uv.y)/3.f;
            if (weight>.05f && weight<.71f) continue;
            const auto y=plan.island().ground(p);
            if (std::abs(y-q.y)>1. || y<1.) continue;
            const auto grip=town::pavedForDriving(plan,{p.x,y+.1,p.y},&cache);
            double distance=1.e6;
            for (const auto& ref:roads.roads) {
                const auto& road=*ref.road;
                for (std::size_t k=1;k<road.pts.size();++k)
                    distance=std::min(distance,town::segmentDistance(p,road.pts[k-1],road.pts[k])-.5*road.width);
            }
            if (weight>=.71f) {
                ++slabs;
                frontage+=distance>3.;
                misses+=!grip;
            } else if (distance>8. && (plan.parkCoverage(p)>.7 || ground.parkPlot(p))) {
                ++grass;
                misses+=grip;
            }
        }
        for (const auto& ref:roads.roads) {
            const auto& road=*ref.road;
            if (road.dirt || road.sidewalk<1.6 || road.grade || road.layer!=0) continue;
            for (std::size_t i=1;i<road.pts.size();++i) {
                const auto a=road.pts[i-1],b=road.pts[i];
                if (glm::distance(a,b)<12.) continue;
                const auto n=glm::normalize(b-a);
                const auto p=(a+b)*.5+glm::dvec2(n.y,-n.x)*(.5*(road.width+road.sidewalk));
                if (grid::cellAt(p.x,p.y)!=cell) continue;
                ++sidewalk;
                misses+=!town::pavedForDriving(plan,{p.x,plan.island().ground(p)+.1,p.y},&cache);
            }
        }
    }
    MESSAGE(slabs," stone samples, ",frontage," off the road, ",sidewalk," sidewalks, ",grass," park samples");
    CHECK(slabs>100);
    CHECK(frontage>50);
    CHECK(sidewalk>10);
    CHECK(grass>0);
    CHECK(misses==0);
}
