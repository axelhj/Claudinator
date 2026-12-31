#include "cars.hpp"
#include "gen/front_walk.hpp"
#include "gen/carport.hpp"
#include "gen/grass.hpp"
#include "mesh_checks.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

namespace {

double surfaceAt(const std::vector<Vertex>& mesh,glm::dvec2 p) {
    double h = -1.e6;
    for (std::size_t k=0; k+2<mesh.size(); k+=3) {
        const auto a=mesh[k].pos, b=mesh[k+1].pos, c=mesh[k+2].pos;
        const glm::dvec2 x(b.x-a.x,b.z-a.z), z(c.x-a.x,c.z-a.z), d(p.x-a.x,p.y-a.z);
        const double det=gen::drape::cross(x,z);
        if (std::abs(det)<1.e-9) continue;
        const double i=gen::drape::cross(d,z)/det, j=gen::drape::cross(x,d)/det;
        if (std::min({i,j,1.-i-j})>=-1.e-5) h=std::max(h,a.y+(b.y-a.y)*i+(c.y-a.y)*j);
    }
    return h;
}

void checkDrive(glm::dvec2 pos,bool garage) {
    const auto& plan=plan42();
    const auto cell=grid::cellAt(pos.x,pos.y);
    const auto origin=grid::cellOrigin(cell);
    const auto fixtures=gen::cellColliders(plan,cell);
    const auto parked=std::find_if(fixtures.cars.begin(),fixtures.cars.end(),[&](const auto& car) {
        return glm::distance(origin+glm::dvec2(car.pos.x,car.pos.z),pos)<.1;
    });
    REQUIRE(parked!=fixtures.cars.end());
    const glm::vec2 at(parked->pos.x,parked->pos.z);
    const auto house=std::find_if(fixtures.buildings.begin(),fixtures.buildings.end(),[&](const auto& h) {
        return h.garage==garage && h.drive.covers(at-h.centre,0.f);
    });
    REQUIRE(house!=fixtures.buildings.end());
    std::vector<Vertex> ground, drive;
    gen::TerrainSurface terrain(ground,gen::terrainQuads(0),grid::kCellSize);
    gen::addTerrain(ground,plan.island(),cell,0,nullptr,&terrain);
    gen::addFrontWalks(drive,plan,cell,0,terrain);
    phys::World world;
    world.addStatic(fixtures);
    world.step();
    const auto spec=gen::carSpec(parked->model);
    const glm::dvec2 f(std::sin(parked->yaw),std::cos(parked->yaw));
    for (double x : {spec.track,-spec.track}) for (double z : {.5*spec.wheelbase,-.5*spec.wheelbase}) {
        const auto p=glm::dvec2(at)+z*f+x*glm::dvec2(f.y,-f.x);
        const double top=surfaceAt(drive,p);
        const double wheel=parked->pos.y-z*std::tan(parked->pitch)+x*std::tan(parked->roll)/std::cos(parked->pitch);
        const auto q=origin+p;
        const double support=world.groundBelow(q.x,q.y,float(top)+.3f,float(top)-3.f);
        CAPTURE(x);
        CAPTURE(z);
        CAPTURE(top);
        CAPTURE(wheel);
        CAPTURE(support);
        CHECK(std::abs(wheel-top)<.04);
        CHECK(std::abs(support-top)<(garage ? .005 : .04));
    }
    if (!garage) return;
    CHECK(parked->pos.y-surfaceAt(ground,at)>1.);
    Cars cars(world);
    cars.addCell(fixtures);
    REQUIRE(cars.enter({float(pos.x),parked->pos.y,float(pos.y)},.5f));
    REQUIRE(cars.drivenModel()==parked->model);
    for (int tick=0; tick<120; ++tick) {
        cars.drive({.brake=true},phys::World::kStep);
        world.step();
        cars.afterStep();
    }
    CHECK(std::abs(cars.driven()->position().y-parked->pos.y)<.2f);
    double distance=0;
    for (int tick=0; tick<300 && distance<6.; ++tick) {
        cars.drive({.throttle=-.5f},phys::World::kStep);
        world.step();
        cars.afterStep();
        const auto q=cars.driven()->position();
        const glm::dvec2 current(q.x,q.z);
        distance=glm::dot(pos-current,f);
        if (tick%12==0) CHECK(std::abs(q.y-surfaceAt(drive,current-origin))<.25);
    }
    CHECK(distance>=6.);
}

}

TEST_CASE("a raised garage drive supports the parked pickup and the live vehicle") {
    checkDrive({-66.61247,2717.83289},true);
}

TEST_CASE("a dirt driveway on a slope follows the terrain triangles under all four wheels") {
    checkDrive({-4746.54717,-443.31407},false);
}

TEST_CASE("the downhill end of a neighbour's garage drive supports the wheels across a cell boundary") {
    const auto& plan=plan42();
    const glm::dvec2 tyre(-18813.64838,16892.86375);
    const auto cell=grid::cellAt(tyre.x,tyre.y);
    const auto p=tyre-grid::cellOrigin(cell);
    const auto local=gen::planCell(plan,cell);
    for (const auto& b : local) CHECK_FALSE(b.drive.covers(glm::vec2(p)-b.centre,0.f));
    std::vector<Vertex> ground, drive;
    gen::TerrainSurface terrain(ground,gen::terrainQuads(0),grid::kCellSize);
    gen::addTerrain(ground,plan.island(),cell,0,nullptr,&terrain);
    gen::addFrontWalks(drive,plan,cell,0,terrain);
    const double top=surfaceAt(drive,p);
    REQUIRE(top-surfaceAt(ground,p)>.5);
    gen::CellColliders physics{};
    physics.cell=cell;
    physics.triangles=gen::collisionSurface(plan,cell,local);
    phys::World world;
    world.addStatic(physics);
    world.step();
    CHECK(std::abs(world.groundBelow(tyre.x,tyre.y,float(top)+.3f,float(top)-1.f)-top)<.005);
}

TEST_CASE("sparse ground samples agree with fine terrain and its shared boundary") {
    terrain::Island island(42);
    island.placeMassif();
    const auto summit=island.massif().summit;
    const auto cell=grid::cellAt(summit.x,summit.y);
    gen::TerrainProbe probe(island);
    for (auto part : {cell,grid::CellCoord{0,0},cell}) {
        const auto origin=grid::cellOrigin(part);
        std::vector<Vertex> ground;
        gen::addTerrain(ground,island,part,0);
        for (double x : {.2,5.3,103.7,252.5,255.9}) for (double z : {.5,4.1,129.1,251.2,255.8}) {
            const glm::dvec2 p(x,z);
            CHECK(std::abs(probe.height(p+origin)-surfaceAt(ground,p))<.0001);
        }
    }
}

TEST_CASE("garage retaining walls close only the outside of a clipped ramp") {
    const auto& land=plan42().island();
    const auto v=[](float x,float z) { return Vertex{{x,10,z},{0,1,0},{},{},0,0}; };
    const std::vector<Vertex> ground{v(0,0),v(0,8),v(8,0),v(8,0),v(0,8),v(8,8)};
    gen::TerrainSurface terrain(ground,1,8.);
    terrain.quadOffsets={0,6};
    gen::FrontWalk w;
    w.truck=true;
    w.width=w.mouth=2.f;
    w.gate.y=6.f;
    for (int lod : {0,1}) {
        std::vector<Vertex> drive;
        gen::drawWalk(drive,terrain,{1,1},w,0,lod,land,{},12.f,Material::Paving);
        double length=0.;
        for (std::size_t i=0; i<drive.size(); i+=3) {
            const auto& a=drive[i];
            if (a.material!=std::uint32_t(Material::Concrete)) continue;
            const auto b=drive[i+1].pos, c=drive[i+2].pos;
            CHECK(glm::dot(glm::cross(b-a.pos,c-a.pos),a.normal)>0);
            CHECK(std::min({a.pos.y,b.y,c.y})<10.f);
            if (b.y>=10.f) continue;
            CHECK(a.normal.x>=0);
            length+=glm::length(glm::vec2(c.x-b.x,c.z-b.z));
        }
        CHECK(length==doctest::Approx(12.));
    }
}

TEST_CASE("a sedan can drive up the covered ramp from the precinct basement") {
    const auto& plan=plan42();
    const auto site=std::find_if(plan.precincts().begin(),plan.precincts().end(),[](const auto& s) {
        return s.underground;
    });
    REQUIRE(site!=plan.precincts().end());
    const auto origin=grid::cellOrigin(site->cell());
    const auto cell=gen::cellColliders(plan,site->cell());
    const auto building=std::find_if(cell.buildings.begin(),cell.buildings.end(),[&](const auto& b){
        return b.seed==site->seed;
    });
    REQUIRE(building!=cell.buildings.end());
    const gen::carport::Lane lane(*building);
    REQUIRE(lane.underground);
    std::vector<Vertex> vertices;
    MeshBuilder m(vertices);
    lane.draw(m,0);
    mesh_checks::checkValid(vertices,.51f);
    phys::World world;
    world.addStatic(cell);
    world.step();
    lane.grade([&](float a,float b,float low,float high) {
        REQUIRE(std::abs((high-low)/(b-a))<.23f);
        for (auto across:{-1.17f,0.f,1.17f}) for (auto t:{.125f,.5f,.875f}) {
            const auto v=lane.at(across,glm::mix(low,high,t),glm::mix(a,b,t));
            const auto p=origin+glm::dvec2(v.x,v.z);
            const auto support=world.groundBelow(p.x,p.y,v.y+2.38f,v.y-.12f);
            CAPTURE(a); CAPTURE(across); CAPTURE(t); CAPTURE(v.y); CAPTURE(support);
            CHECK(std::abs(support-v.y)<.01f);
        }
    });
    const auto local=lane.at(0,lane.parkingFloor(),lane.parkingCentre());
    const auto start=glm::dvec3(origin.x,0,origin.y)+glm::dvec3(local);
    phys::Vehicle car(world,gen::carSpec(gen::Model::Sedan),
                      start+glm::dvec3(0,.15,0),float(std::atan2(site->front.x,site->front.y)));
    double distance=0;
    for (int tick=0;tick<1200 && distance<lane.parkingCentre()+1.;++tick) {
        car.drive({.throttle=car.forwardSpeed()<4.f ? .63f : 0.f},phys::World::kStep);
        world.step();
        car.afterStep();
        const auto d=car.precisePosition()-start;
        distance=glm::dot(site->front,glm::dvec2(d.x,d.z));
    }
    CHECK(distance>lane.parkingCentre());
    CHECK(car.precisePosition().y>site->base-.33);
    CHECK(car.body(1.f)[1].y>.85f);
}

TEST_CASE("commercial and apartment carports fit the parcel with independent pedestrian access") {
    const auto& plan=plan42();
    int flats=0,offices=0,towers=0,ramps=0;
    for (const auto& city:plan.metro().metros()) {
        const auto at=grid::cellAt(city.centre.x,city.centre.y);
        for (int dx=-1;dx<=1;++dx) for (int dz=-1;dz<=1;++dz) {
            const auto cell=grid::CellCoord{at.x+dx,at.z+dz};
            const auto plots=plan.plotsAt(cell);
            for (const auto& b:gen::planCell(plan,cell)) {
                if (b.carport==gen::Carport::None || gen::policeFacility(b.facility)) continue;
                CAPTURE(b.seed);
                const auto ref=std::find_if(plots.plots.begin(),plots.plots.end(),[&](const auto& s){
                    return b.plot==s.index;
                });
                REQUIRE(ref!=plots.plots.end());
                const auto& plot=*ref->plot;
                CHECK(b.drive.width>2.f);
                CHECK(b.drive.start.x-b.drive.width>b.walk.start.x+b.walk.width);
                CHECK(b.drive.gate.x-b.drive.mouth>b.walk.gate.x+b.walk.mouth);
                const auto lane=gen::carport::Lane(b);
                for (float end:{0.f,lane.length}) for (float side:{-gen::carport::half,gen::carport::half}) {
                    const auto v=lane.at(side,0,end);
                    const auto d=grid::cellOrigin(cell)+glm::dvec2(v.x,v.z)-plot.centre;
                    CHECK(std::abs(glm::dot(d,plot.right()))<plot.size.x*.5);
                    CHECK(std::abs(glm::dot(d,plot.front))<plot.size.y*.5);
                }
                ramps+=lane.underground;
                if (b.apartments) ++flats;
                else if (b.type==gen::BuildingType::HighRise) ++towers;
                else ++offices;
            }
        }
        if (flats>=8 && offices>=16 && towers && ramps) break;
    }
    MESSAGE("carport sites "<<flats<<" residential, "<<offices<<" commercial, "<<towers<<" towers, "<<ramps<<" below grade");
    CHECK(towers>0);
    CHECK(flats>0);
    CHECK(offices>0);
    CHECK(ramps>0);
}

TEST_CASE("grass clears covered stalls and excavated carport lanes") {
    const auto& plan=plan42();
    const auto cell=grid::cellAt(-1610.,-804.);
    std::vector<gen::Plant> field;
    gen::addGrass(field,plan,cell,{},{});
    REQUIRE_FALSE(field.empty());
    const auto start=field[field.size()/2].pos;
    gen::Placement building;
    building.centre={start.x-9.f,start.z};
    building.lot={{-12,-15},{12,15}};
    building.footprint={{-6.6f,-14},{6.6f,14}};
    for (auto style:{gen::Carport::Street,gen::Carport::Underground}) {
        building.carport=style;
        std::vector<gen::Plant> grass;
        gen::addGrass(grass,plan,cell,{},{building});
        const auto bounds=building.grounds();
        int intrusions=0;
        for (const auto& p:grass) {
            const auto local=glm::vec2(p.pos.x,p.pos.z)-building.centre;
            if (glm::all(glm::greaterThan(local,bounds.min)) && glm::all(glm::lessThan(local,bounds.max)))
                ++intrusions;
        }
        CHECK(intrusions==0);
        CHECK(grass.size()<field.size());
    }
}

TEST_CASE("commercial tower lanes preserve the podium height and setbacks") {
    using namespace gen;
    for (int seed=0;seed<64;++seed) {
        CAPTURE(seed);
        for (const bool deep:{true,false}) {
            town::Plot plot{};
            plot.size=deep ? glm::dvec2(21.,38.) : glm::dvec2(38.,22.);
            Placement p;
            p.type=BuildingType::HighRise;
            p.seed=seed;
            p.forward={0,1};
            const auto half=glm::vec2(plot.size)*.48f;
            p.lot={-half,half};
            auto before=p.model().highRise;
            p.footprint=before.box;
            carport::reserve(p,plot);
            CHECK((p.carport!=Carport::None)==!deep);
            const auto after=p.model().highRise;
            CHECK(before.floors==after.floors);
            CHECK(before.towerInset==after.towerInset);
            CHECK(before.podium==after.podium);
            CHECK(before.tiers==after.tiers);
            CHECK(before.box.size().y==after.box.size().y);
            CHECK(p.footprint.min.x+p.centre.x>-.5*plot.size.x);
            CHECK(p.grounds().max.x+p.centre.x<.5*plot.size.x);
        }
    }
}
