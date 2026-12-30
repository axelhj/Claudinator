#include "gen/airport_carts.hpp"
#include "gen/airfield.hpp"
#include "gen/airfield_hangar.hpp"
#include "gen/airfield_tower.hpp"
#include "gen/terminal_detail.hpp"
#include "anim/human.hpp"
#include "mesh_checks.hpp"
#include "people.hpp"
#include "play.hpp"
#include "stream_fixture.hpp"
#include "region_cache.hpp"

#include <doctest.h>

#include <chrono>
#include <thread>

namespace {
using gen::Model;
constexpr Model carts[]{Model::GoKart,Model::GolfCart};
}

TEST_CASE("airport carts belong to red widebody gate bays, even across a cell seam") {
    town::Airfield field;
    field.width=60.;
    field.height=28.;
    for (double length:{1200.,3200.,3600.,4400.}) for (bool military:{true,false}) {
        field.length=length;
        field.military=military;
        field.centre={-gen::cart::kBays,7.-field.apronTo()};
        std::vector<gen::Plant> cars;
        for (int x:{-1,0}) gen::cart::park(cars,field,{x,0});
        if (length<4000. || military) {
            CHECK(cars.empty());
            continue;
        }
        REQUIRE(cars.size()==2);
        CHECK(cars[0].model==Model::GolfCart);
        CHECK(cars[1].model==Model::GoKart);
        for (const auto& c:cars) {
            CHECK(c.pos.x>=0);
            CHECK(c.pos.x<grid::kCellSize);
            CHECK(c.pos.y==doctest::Approx(field.height+gen::kApronLift));
            CHECK(std::cos(c.yaw)<-.999f);
            const auto stand=gen::cart::stand(field,c.model);
            CHECK(glm::distance(stand,field.gate())<13.);
            CHECK(field.paved(stand,-1.5));
        }
    }
}

TEST_CASE("airport carts have separate wheels and controls, clear eye positions and lighter far models") {
    for (auto model:carts) {
        CAPTURE(int(model));
        REQUIRE(gen::isCar(model));
        CHECK_FALSE(gen::isBike(model));
        const auto s=gen::carSpec(model);
        CHECK(s.model==model);
        const auto parked=gen::carMesh(model,0), distant=gen::carMesh(model,1);
        const auto moving=gen::carParts(model,true,true);
        mesh_checks::checkValid(parked);
        mesh_checks::checkValid(distant);
        mesh_checks::checkValid(moving.body);
        mesh_checks::checkValid(moving.steering);
        mesh_checks::checkValid(gen::carWheel(model));
        MESSAGE("Cart triangles near / far ",parked.size()/3," / ",distant.size()/3);
        CHECK(distant.size()*2<parked.size());
        CHECK(moving.doors[0].empty());
        CHECK(moving.doors[1].empty());
        glm::vec3 lo(1e6f),hi(-1e6f);
        for (const auto& v:parked) {
            lo=glm::min(lo,v.pos);
            hi=glm::max(hi,v.pos);
        }
        MESSAGE("Cart bounds ",lo.y,"..",hi.y,", width ",hi.x-lo.x,", length ",hi.z-lo.z);
        CHECK(std::abs(lo.y)<.002f);
        CHECK(std::abs(hi.y-2.f*s.half.y)<.035f);
        CHECK(std::abs(hi.x-lo.x-s.width)<.05f);
        CHECK(std::abs(hi.z-lo.z-s.length)<.05f);
        const auto wheel=gen::carSteeringFrame(model,0);
        const auto eye=gen::carEye(model);
        CHECK(eye.y>wheel[3].y+gen::steeringRim(model)+.1f);
        CHECK(eye.z<wheel[3].z);
        CHECK(eye.y<gen::carCabin(model).seat.y+gen::carCabin(model).headroom);
    }
}

TEST_CASE("airport carts pull away, brake, reverse and turn on four tyres") {
    constexpr float dt=phys::World::kStep;
    for (auto model:carts) {
        CAPTURE(int(model));
        phys::World world;
        gen::CellColliders floor;
        floor.boxes.push_back({{0,-1,150},{150,1,210}});
        world.addStatic(floor);
        phys::Vehicle car(world,gen::carSpec(model),{0,.01,0},0.f);
        const auto run=[&](phys::DriveInput input,int frames) {
            for (int i=0;i<frames;++i) {
                car.drive(input,dt);
                world.step();
                car.afterStep();
            }
        };
        run({},60);
        CHECK(car.wheelsOnGround()==4);
        run({.throttle=1.f},900);
        const auto speed=car.forwardSpeed()*3.6f;
        MESSAGE("Cart speed ",speed," km/h at ",car.rpm()," rpm");
        CHECK(speed>(model==Model::GoKart ? 64.f : 29.f));
        CHECK(speed<(model==Model::GoKart ? 74.f : 34.f));
        CHECK(car.gear()==1);
        run({.brake=true},180);
        CHECK(glm::length(car.velocity())<.2f);
        run({.throttle=-1.f},120);
        CHECK(car.forwardSpeed()<-.8f);
        run({.brake=true},120);
        const auto start=car.position();
        const glm::vec3 left(car.body(1.f)[0]);
        run({.throttle=1.f,.steer=.55f,.keys=true},180);
        CHECK(glm::dot(left,car.position()-start)<-1.f);
        CHECK(car.wheelsOnGround()>=3);
        CHECK(car.body(1.f)[1].y>.85f);
    }
}

TEST_CASE("both airport vehicles are visible, boardable and drivable at the real red gate") {
    const auto& plan=plan42();
    const auto airport=std::find_if(plan.airfields().begin(),plan.airfields().end(),[](const auto& a) {
        return a.widebodyAirport();
    });
    REQUIRE(airport!=plan.airfields().end());
    People people(42);
    Play play(plan,&people);
    Camera camera;
    for (auto model:carts) {
        CAPTURE(int(model));
        const auto at=gen::cart::stand(*airport,model);
        const auto side=model==Model::GoKart ? 1.15 : -1.15;
        play.spawn(at+side*airport->along,0.f);
        for (int i=0;i<5000 && !play.settled();++i) {
            play.update({}, {},1.f/60.f,camera);
            std::this_thread::sleep_for(std::chrono::milliseconds(6));
        }
        REQUIRE(play.settled());
        REQUIRE(play.toggleCar());
        REQUIRE(play.driving());
        REQUIRE(play.car()->spec().model==model);
        REQUIRE_FALSE(play.hiddenCars().empty());
        play.setDrive({.throttle=1.f});
        for (int i=0;i<180;++i) play.update({}, {},1.f/60.f,camera);
        CHECK(play.speed()>2.f);
        CHECK(glm::distance(at,glm::dvec2(play.car()->position().x,play.car()->position().z))>4.f);
        std::vector<glm::mat4> joints;
        glm::dvec3 feet;
        REQUIRE(play.body(feet,joints));
        REQUIRE(joints.size()==people.rig(0).joints.size()+1);
        // Compare the actual skinned driver with the moving vehicle frame.
        const auto frame=play.car()->visualBody(play.world().alpha());
        const auto rest=anim::humanJoints(people.look(0).build);
        const auto local=[&](int i) {
            const auto part=glm::vec3(joints[i]*glm::vec4(rest[i],1));
            return glm::transpose(glm::mat3(frame))*(glm::vec3(feet)-glm::vec3(frame[3])+part);
        };
        const auto wheel=gen::carSteeringFrame(model,play.car()->steering());
        for (int i=0;i<2;++i) {
            const auto wrist=local(i ? anim::bone::HandR : anim::bone::HandL);
            const auto target=glm::vec3(wheel*glm::vec4((i ? -1.f : 1.f)*gen::steeringRim(model),0,-.02f,1));
            CHECK(glm::distance(wrist,target)<.07f);
            const float ankle=local(i ? anim::bone::FootR : anim::bone::FootL).y;
            CHECK(std::abs(ankle-gen::carCabin(model).floor-.12f)<.05f);
        }
        play.setDrive({.brake=true});
        for (int i=0;i<120;++i) play.update({}, {},1.f/60.f,camera);
        REQUIRE(play.toggleCar());
        CHECK_FALSE(play.driving());
        CHECK_FALSE(play.boarding());
        REQUIRE(play.toggleCar());
        REQUIRE(play.driving());
        CHECK(play.car()->spec().model==model);
        REQUIRE(play.toggleCar());
    }
}

TEST_CASE("airport exteriors: gate clearance, hangar opening, tower doorway and mesh costs") {
    std::array<std::size_t,3> peak{};
    for (int site=0;site<4;++site) {
        town::Airfield a;
        a.military=site==1;
        a.length=site==0 ? town::kStripLength : site==3 ? town::kHubLength : town::kBaseLength;
        a.width=site==3 ? town::kHubWidth : town::kBaseWidth;
        a.side={0,site%2 ? -1. : 1.};
        const auto h=gen::hangarOf(a);
        for (int lod=0;lod<3;++lod) {
            CAPTURE(site);
            CAPTURE(lod);
            std::vector<Vertex> vertices;
            MeshBuilder m(vertices);
            int gates=0,blocked=0;
            gen::airside::pylons(a,[&](glm::vec3 at,glm::vec3 half) {
                ++gates;
                CHECK(std::abs(at.x-town::kGateU)-half.x>=9.);
                CHECK(at.z-half.z>a.apronTo()+11.);
                gen::airside::gateSign(m,a,at,half,lod);
            });
            CHECK(gates==(site ? 2 : 0));
            for (const auto& v:vertices) blocked+=std::abs(v.pos.x-town::kGateU)<9.;
            CHECK(blocked==0);
            blocked=0;
            const auto start=vertices.size();
            gen::airside::hangar(m,a,h,lod);
            int glazed=0;
            for (auto k=start;k<vertices.size();++k) {
                const auto& v=vertices[k];
                // Stop at the rear wall's inner face. The three exterior
                // ribs on the other side are below the door lintel too.
                blocked+=std::abs(v.pos.x-h.u)<h.doorHalf-.01 && v.pos.y<h.doorHeight-.01 &&
                         v.pos.z<h.back-.301;
                glazed+=v.material==std::uint32_t(Material::CarGlass);
            }
            CHECK(blocked==0);
            CHECK((glazed>0)==(lod<2));
            blocked=0;
            const auto end=vertices.size();
            gen::towerShop(a,lod,[&](Surface s,glm::vec3 at,glm::vec3 half,bool) {
                m.surface=s;
                m.box(at,half);
            });
            gen::airside::towerFinish(m,a,lod);
            const auto tower=gen::towerCentre(a);
            for (auto k=end;k<vertices.size();++k) {
                const auto& p=vertices[k].pos;
                blocked+=std::abs(p.x-tower.x)<1.02 && p.z<tower.y+1.12 && p.y>.1f && p.y<2.1f;
            }
            CHECK(blocked==0);
            mesh_checks::checkValid(vertices);
            peak[lod]=std::max(peak[lod],vertices.size());
        }
    }
    MESSAGE("Gate, hangar and tower vertices near / middle / far "<<peak[0]<<" / "<<peak[1]<<" / "<<peak[2]);
    CHECK(peak[0]<31000);
    CHECK(peak[1]<peak[0]*2/3);
    CHECK(peak[2]<peak[1]*2/3);
}

TEST_CASE("airport hall: signage reads on either runway orientation and furniture simplifies with distance") {
    std::array<std::size_t,3> counts{};
    for (double hand:{1.,-1.}) {
        town::Airfield a;
        a.length=town::kHubLength;
        a.width=town::kHubWidth;
        a.side={0.,hand};
        for (int lod=0;lod<3;++lod) {
            CAPTURE(hand);
            CAPTURE(lod);
            std::vector<Vertex> vertices;
            MeshBuilder m(vertices);
            gen::terminal::hall(a,lod,[&](Surface s,glm::vec3 at,glm::vec3 half,bool) {
                m.surface=s;
                m.box(at,half);
            });
            gen::terminal::finish(m,a,lod);
            mesh_checks::checkValid(vertices);
            int header=0,plants=0,tickets=0;
            const auto machine=town::travel::kiosk(a);
            for (const auto& v:vertices) {
                plants+=v.material==std::uint32_t(Material::Leaves);
                if (v.material!=std::uint32_t(Material::Lamp) || v.normal.z<.99f) continue;
                if (v.pos.z>a.apronTo()-8.1 && v.pos.y>10.f) ++header;
                if (std::abs(v.pos.z-(machine.y-.089))<.002 && v.pos.y>2.48f) ++tickets;
            }
            CHECK(header>100);
            CHECK((plants>0)==(lod<2));
            CHECK((tickets>0)==(lod<2));
            if (hand>0.) counts[lod]=vertices.size();
            else CHECK(counts[lod]==vertices.size());
        }
    }
    MESSAGE("Terminal vertices near / middle / far "<<counts[0]<<" / "<<counts[1]<<" / "<<counts[2]);
    CHECK(counts[0]<34000);
    CHECK(counts[1]<counts[0]*3/4);
    CHECK(counts[2]<counts[1]*3/4);

    // Check an asymmetric letter. Reflecting x back to camera space must
    // restore both the upper crossbar and the off-centre vertical stem.
    std::array<std::vector<Vertex>,2> letters;
    for (int i=0;i<2;++i) {
        MeshBuilder m(letters[i]);
        gen::lettering::text(m,{},0,0,0,"F",1.f,i!=0);
        mesh_checks::checkValid(letters[i]);
    }
    REQUIRE(letters[0].size()==letters[1].size());
    for (std::size_t i=0;i<letters[0].size();i+=6) {
        CHECK(letters[0][i].pos.x==doctest::Approx(-letters[1][i+1].pos.x));
        CHECK(letters[0][i].pos.y==doctest::Approx(letters[1][i+1].pos.y));
    }
}

TEST_CASE("airport hall: open approaches and a reachable indoor machine at each large airport") {
    const auto& plan=plan42();
    const auto hubs=town::travel::gateways(plan);
    REQUIRE(hubs.size()>=2);
    for (const auto* a:hubs) {
        const auto gate=town::travel::gate(*a);
        const auto v=float(a->apronTo()-25.);
        CHECK(town::travel::sheltered(plan,gate.arrival));
        CHECK(town::travel::atAirport(plan,gate.arrival));
        CHECK_FALSE(town::travel::atAirport(plan,gate.arrival+glm::dvec3(0,12,0)));
        CHECK_FALSE(town::travel::atAirport(plan,gate.arrival+glm::dvec3(a->side.x,0,a->side.y)*3.));
        for (int lod=0;lod<3;++lod) {
            int machines=0,ceilings=0;
            gen::terminal::hall(*a,lod,[&](Surface,glm::vec3 at,glm::vec3 half,bool solid) {
                if (!solid) return;
                if (at.y-half.y>11.8 && half.z>=12) ++ceilings;
                if (at.y-half.y>2. || at.y+half.y<.11f) return;
                const auto clear=[&](float x,float z) {
                    return std::abs(x-at.x)>half.x+.33f || std::abs(z-at.z)>half.z+.33f;
                };
                CHECK(clear(-14,v+2.98f));
                if (!clear(-14,v+1.5f)) ++machines;
                for (int i=-37;i<=37;++i) {
                    CHECK(clear(float(i)-18.f,v));
                    if (std::abs(i)<=13) CHECK(clear(-18,v+float(i)));
                }
            });
            CHECK(machines>=1);
            CHECK(ceilings==6);
        }
    }
}

TEST_CASE("airport tickets: arrive on the terminal floor and use another gateway") {
    const auto& plan=plan42();
    Play play(plan,nullptr);
    Camera camera;
    for (int i:{0,1}) {
        REQUIRE(play.spawnAtStation(i,true));
        for (int k=0;k<4000 && !play.settled();++k) {
            play.update({}, {},1.f/60.f,camera);
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
        REQUIRE(play.settled());
        const auto gate=town::travel::arrival(plan,i,true);
        REQUIRE(gate);
        CHECK(glm::distance(glm::dvec3(play.focus()),gate->at)<.2);
        CHECK(play.atAirTicket());
    }
    CHECK_FALSE(play.spawnAtStation(-1,true));
    CHECK_FALSE(play.spawnAtStation(100000,true));
}

TEST_CASE("airport return tickets reuse only the two latest layouts for the correct seed") {
    RegionCache cache;
    const auto load=[](const town::RegionFrame&) -> std::shared_ptr<const WorldContent> {
        return std::make_shared<stream_test::Content>(32);
    };
    const auto world=town::catalogue(42);
    const auto home=cache.get(world.front(),load);
    const std::weak_ptr<const WorldContent> desert=cache.get(world.back(),load);
    CHECK_FALSE(desert.expired());
    CHECK(home==cache.get(world.front(),load));
    CHECK_FALSE(desert.expired());
    CHECK(home!=cache.get(town::catalogue(43).front(),load));
    CHECK(desert.expired());
    CHECK(home==cache.get(world.front(),load));
    auto changed=world.front();
    ++changed.terrainSeed;
    CHECK(home!=cache.get(changed,load));
}
