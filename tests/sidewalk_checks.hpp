#pragma once

TEST_CASE("clipped sidewalk bands continue right to skew carriageways at a cell edge") {
    using namespace roadparts;
    for (double degrees : {7., 19., 43., 90., 128., 163., 177.}) {
        CAPTURE(degrees);
        const double a = degrees * kPi / 180.;
        const glm::dvec2 d(std::cos(a),std::sin(a)), j(255,60);
        town::RoadNet net;
        net.roads.resize(2);
        for (auto& r : net.roads) r.width=8, r.sidewalk=2;
        net.roads[0].pts={j-glm::dvec2(80,0),j+glm::dvec2(80,0)};
        net.roads[1].pts={j-d*180.,j+d*180.};
        Near near;
        near.net=&net;
        near.roads={&net.roads[0],&net.roads[1]};
        double area=0.;
        for (int x : {0,1}) {
            std::vector<Vertex> v;
            Ctx c{plan42().island(),{x,0},grid::cellOrigin({x,0}),0,MeshBuilder(v)};
            for (int k=-80;k<80;k+=8) fillWalk(c,near,net.roads[0],j+glm::dvec2(k,0),{1,0},1,8);
            for (std::size_t i=0;i<v.size();i+=3) if (v[i].material==unsigned(Material::Paving))
                area+=.5*glm::cross(v[i+1].pos-v[i].pos,v[i+2].pos-v[i].pos).y;
        }
        double expected=0.;
        for (double z=4.0005;z<6.;z+=.001)
            expected+=.001*(160.-std::clamp((z*d.x+4.)/d.y,-80.,80.)+std::clamp((z*d.x-4.)/d.y,-80.,80.));
        CHECK(area==doctest::Approx(expected).epsilon(.0001));
    }
}

TEST_CASE("outside pavement follows both street ends even at shallow bends and sharp mitres") {
    using namespace roadparts;
    for (double degrees : {5., 43., 83., 101., 167., 179., 179.9, 179.99}) {
        for (bool bend : {false,true}) {
            if (bend && degrees >= 90.) continue; // the straight mitres already meet
            CAPTURE(degrees);
            CAPTURE(bend);
            const double a = degrees * kPi / 180.;
            const glm::dvec2 j(128,128), east(1,0), other(std::cos(a),std::sin(a));
            town::RoadNet net;
            net.roads.resize(bend ? 1 : 2);
            for (auto& r : net.roads) r.width=8, r.sidewalk=2;
            if (bend) net.roads[0].pts = {j+east*80.,j,j+other*80.};
            else {
                net.roads[0].pts = {j,j+east*80.};
                net.roads[1].pts = {j,j+other*80.};
            }
            Near near;
            near.net = &net;
            for (auto& r : net.roads) near.roads.push_back(&r);
            for (int lod : {0,1}) {
                std::vector<Vertex> v;
                Ctx c{plan42().island(),{0,0},{0,0},lod,MeshBuilder(v)};
                addCorners(c,near);
                const auto radius = bend ? std::sqrt(2.) : 1.;
                for (double f : {.02,.25,.5,.75,.98}) {
                    const double begin = a + kPi*.5 + (bend ? kPi*.25 : 0.);
                    const double t = glm::mix(begin, kPi*1.5 - (bend ? kPi*.25 : 0.), f);
                    for (double d : {2.,4.1,5.,5.72}) {
                        const auto p = j + d*radius*glm::dvec2(std::cos(t),std::sin(t));
                        const auto material = d < 4. ? Material::Asphalt : Material::Paving;
                        bool hit = false;
                        for (std::size_t i=0; i<v.size(); i+=3) {
                            if (v[i].material != unsigned(material)) continue;
                            const auto side = [&](int k) {
                                const auto x = v[i+k].pos, y = v[i+(k+1)%3].pos;
                                return (y.x-x.x)*(p.y-x.z) - (y.z-x.z)*(p.x-x.x);
                            };
                            hit |= side(0)<=1e-6 && side(1)<=1e-6 && side(2)<=1e-6;
                        }
                        CHECK_MESSAGE(hit, "missing at fraction ", f, " radius ", d, " detail ", lod);
                    }
                }
            }
        }
    }
}

TEST_CASE("the screenshot junction keeps the road clear of kerbs and verges") {
    const auto& plan=plan42();
    const glm::dvec2 at(-816.8,802.7);
    const auto view=plan.roadsNear(at-40.,at+40.);
    const auto cell = grid::cellAt(at.x,at.y);
    const auto origin = grid::cellOrigin(cell);
    std::vector<Vertex> v;
    addRoads(v,plan,cell,0);
    int bad=0;
    for(std::size_t i=0;i<v.size();i+=3) {
        const auto mid=(v[i].pos+v[i+1].pos+v[i+2].pos)/3.f;
        const auto p=origin+glm::dvec2(mid.x,mid.z);
        if(glm::distance(p,at)>19. || (v[i].material!=unsigned(Material::Paving) && v[i].material!=unsigned(Material::Kerb))) continue;
        for (const auto& ref:view.roads) {
            const auto& r=*ref.road;
            bool blocked=false;
            for(std::size_t j=1;j<r.pts.size();++j)
                blocked |= town::segmentDistance(p,r.pts[j-1],r.pts[j])<r.width*.5-.12;
            if(blocked) {
                if(++bad<=8) MESSAGE("in road ",ref.seedId," at ",p.x,",",p.y," mat ",v[i].material);
                break;
            }
        }
    }
    CHECK(bad==0);
}
