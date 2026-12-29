#include "cars.hpp"
#include "gen/front_walk.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

namespace {

// Intersect the actual draw triangles independently of the placement sampler.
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

} // namespace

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
        // Six metres along the right plus two three-metre ends. The left
        // side continues into the neighbour, with no barrier at x = 0.
        CHECK(length==doctest::Approx(12.));
    }
}
