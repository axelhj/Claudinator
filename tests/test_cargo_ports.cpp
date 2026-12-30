#include "shared_plan.hpp"
#include "road_components.hpp"
#include "gen/harbour.hpp"
#include "gen/cargo_port.hpp"
#include "gen/marina_yard.hpp"
#include "mesh_checks.hpp"

#include <doctest.h>

TEST_CASE("cargo ports reclaim non-beach coast and join the existing road network") {
    const auto& plan=plan42();
    const auto& land=plan.island();
    int count=0;
    for (const auto& h : plan.harbours()) {
        if (!h.cargo()) continue;
        ++count;
        MESSAGE("cargo port ",h.shore.x,", ",h.shore.y," along ",h.sea.x,", ",h.sea.y,
                " original gate elevation ",land.height(h.gate()));
        REQUIRE(h.terminal());
        CHECK(h.roadAccess);
        CHECK(h.halfWidth>=400.);
        CHECK(h.yardDepth>=250.);
        CHECK(land.ground(h.gate())==doctest::Approx(h.deck-.12));
        bool joined=false;
        for (std::size_t i=0;i<plan.roads().roads.size();++i) {
            const auto& road=plan.roads().roads[i];
            if (road.pts.empty() || (road.pts.front()!=h.gate() && road.pts.back()!=h.gate())) continue;
            joined=true;
            CHECK(plan.roadHasAccess(i));
            CHECK(road.width>=town::kCountryWidth);
            CHECK(road.kind==town::RoadKind::Arterial);
        }
        CHECK(joined);
        for (const auto& hood : plan.hoods())
            if (hood.seaside) CHECK(glm::distance(hood.centre,h.shore)>hood.reach+2300.);
        for (int i=-6;i<=6;++i) {
            const double x=i*72.;
            double lo=-h.yardDepth,hi=0.;
            for (int j=0;j<12;++j) {
                const double mid=.5*(lo+hi);
                (land.shore(h.at(x,mid))>0. ? lo : hi)=mid;
            }
            CHECK(land.height(h.at(x,lo-55.))>2.3);
            CHECK(land.ground(h.at(x,68.))< -8.);
            for (double z : {-240.,-120.,0.}) {
                const auto p=h.at(x,z);
                CHECK_FALSE(plan.onAirfield(p,75.));
                CHECK_FALSE(plan.nearRail(p,40.));
                CHECK_FALSE(plan.waterReserved(p,30.));
                CHECK(land.ground(p)==doctest::Approx(h.deck-.12));
            }
        }
    }
    MESSAGE(count," new shipping harbours");
    CHECK(count>=2);
}

TEST_CASE("cargo yards have continuous pavement, freight berths, open truck lanes and solid stacks") {
    const auto& plan=plan42();
    const auto it=std::find_if(plan.harbours().begin(),plan.harbours().end(),[](const auto& h){return h.cargo();});
    REQUIRE(it!=plan.harbours().end());
    const auto& h=*it;
    const auto centre=grid::cellAt(h.shore.x,h.shore.y);
    int stacks=0,ships=0,tanks=0,slabs=0,trailers=0;
    std::array<std::size_t,3> total{},peak{};
    float highest=0.f;
    bool blocked=false;
    for (int j=-3;j<=3;++j) for (int i=-3;i<=3;++i) {
        const grid::CellCoord cell{centre.x+i,centre.z+j};
        gen::CellColliders physics;
        physics.cell=cell;
        gen::harbourColliders(physics,plan);
        for (const auto& box : physics.boxes) {
            const auto at=grid::cellOrigin(cell)+glm::dvec2(box.centre.x,box.centre.z);
            const auto local=h.local(at);
            CHECK(grid::cellAt(at.x,at.y)==cell);
            if (box.half.x==6.05f && box.half.z==1.22f) ++stacks;
            if (box.half.z>60.f && box.half.x>9.f) ++ships;
            if (box.half.x==1.237f && box.half.z==6.148f) {
                ++trailers;
                CHECK(local.y+box.half.z< -199.);
                CHECK(local.y-box.half.z> -212.);
            }
            if (box.half.x==36.f && box.half.z==32.f) {
                ++slabs;
                CHECK(box.centre.y+box.half.y==doctest::Approx(h.deck));
                continue;
            }
            if (box.centre.y-box.half.y>=h.deck+4.5) continue;
            if (std::abs(local.x)-box.half.x<5. && local.y<0.) blocked=true;
            for (double z:{-193.,-114.,-32.})
                if (std::abs(local.y-z)<box.half.z+5.99 && std::abs(local.x)<420.+box.half.x)
                    blocked=true;
        }
        tanks+=int(physics.posts.size());
        std::vector<Vertex> mesh;
        for (int lod=0;lod<3;++lod) {
            mesh.clear();
            gen::addHarbours(mesh,plan,cell,lod);
            total[lod]+=mesh.size();
            peak[lod]=std::max(peak[lod],mesh.size());
            if (lod==2) for (const auto& v:mesh) highest=std::max(highest,v.pos.y);
        }
    }
    MESSAGE("Full cargo port vertices near / middle / far "<<total[0]<<" / "<<total[1]<<" / "<<total[2]);
    MESSAGE("Largest port cell vertices near / middle / far "<<peak[0]<<" / "<<peak[1]<<" / "<<peak[2]);
    CHECK(total[1]<total[0]);
    CHECK(total[2]<total[1]);
    CHECK(trailers>=4);
    CHECK(slabs==60);
    CHECK(ships==4);
    CHECK(tanks==16);
    CHECK(stacks>500);
    CHECK(highest>64.f);
    CHECK_FALSE(blocked);
}

TEST_CASE("cargo port: detailed door hardware is limited to exposed tiers") {
    std::array<std::size_t,3> totals{};
    for (unsigned visible:{0u,unsigned(kFront),unsigned(kBack|kTop),unsigned(kRight|kFront|kTop),
                          unsigned(kFront|kBack|kLeft|kRight|kTop)}) {
        for (int lod=0;lod<3;++lod) {
            std::vector<Vertex> vertices;
            MeshBuilder m(vertices);
            gen::intermodal::container(m,{},1.295f,1.22f,{.4f,.55f,.13f},visible,179,lod);
            mesh_checks::checkValid(vertices);
            totals[lod]+=vertices.size();
            if (!visible) CHECK(vertices.size()==24);
            int hardware=0;
            for (const auto& v:vertices)
                hardware+=std::abs(v.pos.x)>6.051f;
            CHECK((hardware>0)==(!lod && bool(visible&(kLeft|kRight))));
        }
    }
    // Previously every tier used one box and six full boxes for hardware.
    CHECK(totals[0]<5u*(30u+6u*36u));
    CHECK(totals[1]<totals[0]);
    CHECK(totals[2]<totals[1]);
}

TEST_CASE("cargo port: working lights and crane IDs survive across the water") {
    for (int lod=0;lod<3;++lod) {
        std::vector<Vertex> vertices;
        MeshBuilder m(vertices);
        gen::quay::crane(m,0,0,68.f,21.f,10,lod);
        mesh_checks::checkValid(vertices);
        int lights=0,number=0;
        for (const auto& v:vertices) {
            lights+=v.pos.y>64 && v.material==unsigned(Material::Lamp);
            number+=v.pos.z>43.74f && v.pos.z<43.78f && v.pos.y>27.f;
        }
        CHECK(lights>0);
        CHECK(number>0);
        vertices.clear();
        gen::quay::tank(m,{0,0,0},15.5f,11,lod);
        gen::quay::loadingBay(m,{},0,11,gen::quay::rust,lod);
        gen::quay::wheel(m,{},lod);
        mesh_checks::checkValid(vertices,.76f);
    }
}

TEST_CASE("cargo ships: hull dimensions and stacked freight stay fixed as the bridge simplifies") {
    const auto size=gen::boatSize(gen::BoatKind::Freighter);
    std::array<std::size_t,3> peak{};
    for (unsigned seed=11;seed<19;++seed) {
        std::size_t previous=~std::size_t(0);
        int panels=-1;
        for (int lod=0;lod<3;++lod) {
            CAPTURE(seed);
            CAPTURE(lod);
            std::vector<Vertex> vertices;
            MeshBuilder m(vertices);
            gen::addBoat(m,gen::BoatKind::Freighter,seed,lod);
            CHECK(vertices.size()<previous);
            previous=vertices.size();
            peak[lod]=std::max(peak[lod],vertices.size());
            int lamps=0,outside=0,cargo=0;
            for (const auto& v:vertices) {
                outside+=std::abs(v.pos.x)>size.beam*.5f+.061f ||
                         std::abs(v.pos.z)>size.length*.5f+.061f || v.pos.y< -size.draft-.001f;
                lamps+=v.pos.y>27.f && v.material==unsigned(Material::Lamp);
                // The upper face of each stack remains across LODs.
                cargo+=v.pos.y>size.deck && v.normal.y>.999f &&
                       v.material==unsigned(Material::CorrugatedSteel);
            }
            CHECK(outside==0);
            CHECK(lamps>0);
            CHECK(cargo>0);
            if (panels<0) panels=cargo;
            else CHECK(cargo==panels);
        }
    }
    MESSAGE("Freighter vertices near / middle / far "<<peak[0]<<" / "<<peak[1]<<" / "<<peak[2]);
    CHECK(peak[0]<23000);
    CHECK(peak[1]<13000);
    CHECK(peak[2]<5600);
}

TEST_CASE("marina: gangways and boarding routes stay open between the new railings and lights") {
    const auto& plan=plan42();
    int docks=0;
    for (const auto& harbour:plan.harbours()) {
        if (harbour.terminal()) continue;
        ++docks;
        const auto centre=grid::cellAt(harbour.shore.x,harbour.shore.y);
        std::array<std::size_t,3> counts{},lights{};
        int floats=0,fingers=0,hits=0;
        for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i) {
            const grid::CellCoord cell{centre.x+i,centre.z+j};
            gen::CellColliders physics;
            physics.cell=cell;
            gen::harbourColliders(physics,plan);
            for (const auto& b:physics.boxes) {
                const auto p=grid::cellOrigin(cell)+glm::dvec2(b.centre.x,b.centre.z);
                const auto local=harbour.local(p);
                floats+=b.half.x==1.58f && b.half.z==30.f;
                fingers+=b.half.x==3.41f && b.half.z==.76f;
                if (b.centre.y+b.half.y<.85f || local.y+b.half.z<8.51) continue;
                for (float x:town::kMarinaPiers) hits+=std::abs(local.x-x)<b.half.x+1.184;
            }
            for (int lod=0;lod<3;++lod) {
                std::vector<Vertex> mesh;
                gen::addHarbours(mesh,plan,cell,lod);
                counts[lod]+=mesh.size();
                for (const auto& v:mesh) lights[lod]+=v.material==unsigned(Material::Lamp);
            }
        }
        MESSAGE("Marina vertices near / middle / far "<<counts[0]<<" / "<<counts[1]<<" / "<<counts[2]);
        CHECK(floats==4);
        CHECK(fingers==8*town::kMarinaBerthRows);
        CHECK(hits==0);
        CHECK(counts[0]>counts[1]);
        CHECK(counts[1]>counts[2]);
        CHECK(lights[2]>0);
        CHECK(lights[0]>lights[2]);
    }
    CHECK(docks>=1);

    std::vector<Vertex> details;
    MeshBuilder m(details);
    gen::pontoon::ring(m,{},.434f);
    gen::pontoon::pennants(m,{},17.796f,6.244f);
    mesh_checks::checkValid(details);
}
