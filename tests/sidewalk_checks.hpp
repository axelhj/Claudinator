#pragma once
#include "gen/walk_clearance.hpp"
#include "gen/square.hpp"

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
        double area=0., bankArea=0.;
        for (int x : {0,1}) {
            std::vector<Vertex> v;
            Ctx c{plan42().island(),{x,0},grid::cellOrigin({x,0}),0,MeshBuilder(v)};
            for (int k=-80;k<80;k+=8) fillWalk(c,near,net.roads[0],j+glm::dvec2(k,0),{1,0},1,8);
            for (std::size_t i=0;i<v.size();i+=3) {
                const double up=.5*glm::cross(v[i+1].pos-v[i].pos,v[i+2].pos-v[i].pos).y;
                if (v[i].material==unsigned(Material::Paving)) area+=up;
                if (v[i].material!=unsigned(Material::Ground)) continue;
                CHECK(up>0.);
                bankArea+=up;
                for (int k=0;k<3;++k) {
                    const auto p=c.origin+glm::dvec2(v[i+k].pos.x,v[i+k].pos.z);
                    CHECK(town::segmentDistance(p,j-d*180.,j+d*180.)>=5.9999);
                }
            }
        }
        double expected=0.;
        for (double z=4.0005;z<6.;z+=.001)
            expected+=.001*(160.-std::clamp((z*d.x+4.)/d.y,-80.,80.)+std::clamp((z*d.x-4.)/d.y,-80.,80.));
        CHECK(area==doctest::Approx(expected).epsilon(.0001));
        double slope=0.;
        for (double z=6.0005;z<6.+kBank;z+=.001)
            slope+=.001*(160.-std::clamp((z*d.x+6.)/d.y,-80.,80.)+std::clamp((z*d.x-6.)/d.y,-80.,80.));
        CHECK(bankArea==doctest::Approx(slope).epsilon(.0001));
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

TEST_CASE("bank fill shares the same rounded junction boundary across adjacent cells") {
    using namespace roadparts;
    town::RoadNet net;
    net.roads.resize(2);
    for (auto& r:net.roads) r.width=8,r.sidewalk=2;
    const glm::dvec2 j(255,60);
    net.roads[0].pts={{180,60},j,{330,60}};
    net.roads[1].pts={{255,0},j,{255,140}};
    Near near;
    near.net=&net;
    near.roads={&net.roads[0],&net.roads[1]};
    std::vector<Vertex> left,right;
    const auto& land=plan42().island();
    Ctx a{land,{0,0},{0,0},0,MeshBuilder(left)},b{land,{1,0},{256,0},0,MeshBuilder(right)};
    addCorners(a,near);
    addCorners(b,near);
    REQUIRE_FALSE(a.cornerCuts.empty());
    CHECK(a.cornerCuts==b.cornerCuts);
    CHECK_FALSE(left.empty());
    CHECK(right.empty());
}

TEST_CASE("city square paving has skirts along all four sides at every detail level") {
    const auto& plan=plan42();
    const auto it=std::find_if(plan.plots().begin(),plan.plots().end(),[](const auto& p) { return p.square; });
    REQUIRE(it!=plan.plots().end());
    const auto cell=grid::cellAt(it->centre.x,it->centre.y);
    for (int lod : {0,1,2}) {
        std::vector<Vertex> v;
        addSquares(v,plan,cell,lod);
        const auto half=it->size*.5+1.;
        for (const auto side : {it->front,-it->front,it->right(),-it->right()}) {
            const bool front=std::abs(glm::dot(side,it->front))>.5;
            double length=0;
            for (std::size_t i=0;i<v.size();i+=3) {
                if (v[i].material!=unsigned(Material::Concrete)) continue;
                const auto n=v[i].normal;
                if (glm::dot(glm::dvec2(n.x,n.z),side)<.999) continue;
                const auto a=v[i].pos,b=v[i+1].pos;
                const auto q=grid::cellOrigin(cell)+glm::dvec2(a.x,a.z)-it->centre;
                if (std::abs(glm::dot(q,side)-(front ? half.y : half.x))>.001) continue;
                length+=glm::length(glm::vec2(a.x-b.x,a.z-b.z));
            }
            CHECK(length>=2.*(front ? half.x : half.y)-.002);
        }
    }
}

TEST_CASE("a clipped sidewalk edge receives a kerb along the asphalt but no internal walls") {
    using namespace roadparts;
    WalkClearance trim;
    trim.add({0,0,0},{10,0,0},{10,0,4},{0,0,4});
    std::vector<Vertex> v;
    MeshBuilder m(v);
    m.surface=kWalk;
    m.quad({5,.15f,4},{0,0,1},{3,0,0});
    trim.apply(v,0);
    float sealed=0;
    for (std::size_t i=0;i<v.size();i+=3) {
        if (v[i].material!=unsigned(Material::Kerb)) continue;
        auto a=v[i].pos, b=v[i+1].pos, c=v[i+2].pos;
        CHECK(a.z==doctest::Approx(4));
        CHECK(b.z==doctest::Approx(4));
        CHECK(c.z==doctest::Approx(4));
        CHECK(v[i].normal.z<-.999f);
        sealed+=.5f*glm::length(glm::cross(b-a,c-a));
    }
    CHECK(sealed==doctest::Approx(6*kSkirtDepth));
}
