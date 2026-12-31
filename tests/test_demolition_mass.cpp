#include "demolition_mass.hpp"
#include "fx/rubble_dust.hpp"

#include <doctest.h>

namespace {

float massOf(const fx::Particles& p,bool cloudsOnly=false) {
    float mass=0;
    for (const auto& q:p.all())
        if (q.kind==fx::Kind::Dust && (!cloudsOnly || fx::rubble::broad(q))) mass+=q.tonnes;
    return mass;
}

TEST_CASE("demolition load counts only new masonry and the slab inside the support rim") {
    fire::Building::Level floor{{{-16,-11},{16,11}},72,75};
    const fire::Breach panel{{0,73.4f,11},72,75,2.5f,true};
    std::vector<fire::Breach> cuts(4,panel);
    CHECK(fire::debris::newWall(floor,cuts,0)==doctest::Approx(5*3*.18*2.4));
    CHECK(fire::debris::newWall(floor,cuts,1)==0);
    cuts[1].hit.x=1.5f;
    CHECK(fire::debris::newWall(floor,cuts,1)==doctest::Approx(1.5*3*.18*2.4));
    cuts[2].radius=0.f;
    CHECK(fire::debris::newWall(floor,cuts,2)==0);
    for (int i=0;i<3;++i) CHECK(fire::debris::deck(floor,cuts,i)==0);
    CHECK(fire::debris::deck(floor,cuts,3)==doctest::Approx((32-1.64)*(22-1.64)*.16*2.4));
    cuts.push_back(panel);
    CHECK(fire::debris::deck(floor,cuts,4)==0.f);
    cuts[0].glassOnly=true;
    CHECK(fire::debris::deck(floor,cuts,3)==0.f);
    CHECK(fire::debris::newWall(floor,cuts,0)==0.f);
}

TEST_CASE("demolition of a house charges each roof, wall and upper storey once") {
    fire::Building house{};
    house.front={0,1};
    house.origin={125.,27.,60.};
    house.view.floors=3;
    for (int i=0;i<3;++i) house.levels.push_back({{{-7,-6},{7,6}},i*3.f,(i+1)*3.f});
    using S=fire::Stage;
    S previous=S::Ignition;
    float sum=0;
    for (S stage:{S::Collapsed,S::Collapsed,S::Shell,S::Rubble,S::Rubble}) {
        fx::Particles particles;
        house.view.stage=stage;
        house.collapseDust(particles,previous);
        const float delta=massOf(particles);
        if (previous==stage) CHECK(delta==0.f);
        else CHECK(delta>0.f);
        sum+=delta;
        CHECK(sum==doctest::Approx(fire::debris::fallen(house,stage)));
        previous=stage;
    }
    const float roof=fire::debris::fallen(house,S::Collapsed);
    CHECK(roof==doctest::Approx(14.*12.*.048));
    CHECK(sum>roof*10.f);
}

TEST_CASE("demolition dust tracks landed tonnes with fixed fill cost and grows on later impacts") {
    const glm::dvec3 centre(823711.5,127.5,-297883.5);
    fx::Particles cloud(56);
    cloud.deckDust(centre,72.f,9.f);
    cloud.update({},{},.01f);
    CHECK(massOf(cloud,true)==doctest::Approx(72.f));
    for (int i=0;i<44;++i) cloud.update({},{},.05f);
    const auto first=cloud;
    cloud.deckDust(centre,216.f,14.f);
    cloud.update({},{},.01f);
    CHECK(massOf(cloud,true)==doctest::Approx(288.f));
    CHECK(massOf(cloud)==doctest::Approx(288.f));
    std::size_t common=0;
    for (std::size_t i=0;i<first.all().size();++i) if (fx::rubble::broad(first.all()[i])) {
        const auto& a=first.all()[i];
        const auto& b=cloud.all()[i];
        CHECK(b.grow/a.grow==doctest::Approx(std::cbrt(4.f)));
        CHECK(b.life>a.life);
        CHECK(b.shade>a.shade);
        CHECK(glm::distance(a.pos,b.pos)<.5);
        CHECK(std::abs(a.size-b.size)<.3f);
        ++common;
    }
    CHECK(common==fx::rubble::kLobes);
    for (int i=0;i<60;++i) {
        cloud.deckDust(centre,120.f,9.f);
        cloud.update({},{},.025f);
    }
    CHECK(massOf(cloud,true)==doctest::Approx(7488.f));
    CHECK(std::count_if(cloud.all().begin(),cloud.all().end(),fx::rubble::broad)==fx::rubble::kLobes);
    CHECK(cloud.all().size()<=fx::Particles::kMax);
    cloud.update({},{},90.f);
    CHECK(cloud.all().empty());
}

TEST_CASE("a roof and a surviving ground floor do not count as lost storeys") {
    fire::Building block{};
    block.front={0,1};
    block.levels.push_back({{{-7,-6},{7,6}},0.f,3.f});
    using S=fire::Stage;
    const auto major=[&](int floors,S before,S after) {
        block.view.floors=floors;
        block.view.stage=after;
        fx::Particles particles;
        block.collapseDust(particles,before);
        particles.update({},{},.05f);
        CHECK(massOf(particles)>0.f);
        return std::any_of(particles.all().begin(),particles.all().end(),
                           [](const auto& q) { return fx::rubble::broad(q) && q.majorCollapse; });
    };
    CHECK_FALSE(major(12,S::Ignition,S::Collapsed));
    CHECK_FALSE(major(7,S::Collapsed,S::Shell));
    CHECK(major(8,S::Collapsed,S::Shell));
    CHECK(major(7,S::Ignition,S::Rubble));
    CHECK_FALSE(major(12,S::Shell,S::Rubble));
}

TEST_CASE("a shower of loose wall fragments stays near the building") {
    fx::Particles p(391);
    const glm::dvec3 centre(18721.,38.,-6951.);
    for (const auto side : {glm::vec3(1,0,0),{-1,0,0},{0,0,1},{0,0,-1}})
        p.wallDebris(centre+glm::dvec3(side*9.f)+glm::dvec3(0,43,0),side,18.f,2.4f,centre.y);
    for (int i=0;i<140;++i) p.update({},{},.05f);
    CHECK(massOf(p,true)>65.f);
    for (const auto& q:p.all()) if (fx::rubble::broad(q)) {
        CHECK_FALSE(q.majorCollapse);
        CHECK(glm::distance(centre,q.pos)+.5*q.size<25.);
    }
    p.update({},{},7.f);
    CHECK(p.all().empty());
}

gen::Placement towerPlacement() {
    gen::Placement tower;
    tower.type=gen::BuildingType::HighRise;
    tower.lot={{-16,-15},{16,15}};
    tower.centre={112,120};
    tower.forward={.6f,.8f};
    tower.base=30.f;
    tower.footing=29.f;
    tower.seed=43;
    tower.footprint=gen::footprintOf(tower.model());
    return tower;
}

TEST_CASE("a block-wide dust cloud requires at least seven floors failing in one building on one tick") {
    const auto tower=towerPlacement();
    const grid::CellCoord cell{-37,49};
    const auto plan=*gen::interiorPlan(tower,grid::cellOrigin(cell));
    REQUIRE(plan.floors.size()==35);
    const auto ground=plan.world({0,0,0});
    for (const auto& [floors,split]:{std::pair{6,false},{7,true},{7,false},{8,false}}) {
        CAPTURE(floors);
        CAPTURE(split);
        fire::Scene scene;
        fx::Particles particles;
        std::vector<fx::Source> out;
        for (int j=0;j<floors;++j) {
            const auto& f=plan.floors[18+j];
            const auto at=plan.world({f.bounds.centre().x,f.base+1.6f,f.bounds.max.y});
            for (int i=0;i<fire::kSlabFailureHits;++i)
                scene.impact(tower,cell,{at.x,at.z},5.5f,true,5.5f,at.y,fire::Payload::Missile);
            if (split) scene.update(.01,ground,particles,out);
            const auto* damage=scene.state(cell,tower.seed);
            REQUIRE(damage);
            REQUIRE(fire::slabGone(damage->breaches,f.base));
        }
        scene.update(.05,ground,particles,out);
        particles.clear();
        const bool major=floors>=7 && !split;
        for (int i=0;i<150;++i) {
            scene.update(.05,ground,particles,out);
            particles.update({},{},.05f);
        }
        CHECK(massOf(particles,true)>500.f);
        double extent=0.;
        for (const auto& q:particles.all()) if (fx::rubble::broad(q)) {
            CHECK(q.majorCollapse==major);
            extent=std::max(extent,glm::distance(q.pos,ground)+.5*q.size);
        }
        if (major) CHECK(extent>85.);
        else CHECK(extent<35.);
        particles.update({},{},10.f);
        CHECK((massOf(particles,true)>0.f)==major);
    }
}

TEST_CASE("demolition dust waits for the falling floor and survives visual shard eviction") {
    const auto tower=towerPlacement();
    const grid::CellCoord cell{-37,49};
    auto plan=*gen::interiorPlan(tower,grid::cellOrigin(cell));
    REQUIRE(plan.floors.size()==35);
    const auto& f=plan.floors[24];
    const auto at=plan.world({f.bounds.centre().x,f.base+1.6f,f.bounds.max.y});
    const auto height=double(f.base+1.6f);
    const auto ground=at-glm::dvec3(0,height,0);
    for (int hits:{1,4}) {
        fire::Scene scene;
        fx::Particles particles;
        std::vector<fx::Source> out;
        for (int i=0;i<hits;++i)
            scene.impact(tower,cell,{at.x,at.z},5.5f,true,5.5f,at.y,fire::Payload::Missile);
        const auto* damage=scene.state(cell,tower.seed);
        REQUIRE(damage);
        CHECK(fire::slabGone(damage->breaches,f.base)==(hits==4));
        scene.update(.05,ground,particles,out);
        particles.clear();
        for (int i=0;i<90;++i) scene.update(1./30.,ground,particles,out);
        CHECK(massOf(particles)==0);
        for (int i=0;i<69;++i) {
            scene.update(1./30.,ground,particles,out);
            particles.update({},{},1.f/30.f);
        }
        const float reached=massOf(particles);
        if (hits==1) {
            CHECK(reached>1.f);
            CHECK(reached<15.f);
            CHECK(massOf(particles,true)==0.f);
        } else {
            const auto hole=f.bounds.inset(gen::blast::rim).size();
            const auto deck=hole.x*hole.y*.16f*2.4f;
            CHECK(reached>deck);
            CHECK(reached<deck+60.f);
            CHECK(massOf(particles,true)==doctest::Approx(reached));
        }
    }
}

TEST_CASE("timber sheds and clapboard houses never generate block-sized masonry clouds") {
    gen::Placement p;
    p.type=gen::BuildingType::Shed;
    p.lot={{-7,-6},{7,6}};
    p.seed=42;
    p.base=11.f;
    p.footprint=gen::footprintOf(p.model());
    auto b=fire::ignite(p,{},{0.,12.,0.},0.);
    REQUIRE(b.timber);
    b.view.stage=fire::Stage::Rubble;
    fx::Particles fx;
    for (int i=0;i<6;++i) b.collapseDust(fx);
    REQUIRE(!fx.all().empty());
    for (int i=0;i<50;++i) fx.update({},{3.f,0.f},.03f);
    CHECK(massOf(fx,true)==0.f);
    for (auto& q:fx.all()) {
        CHECK(q.kind==fx::Kind::Sawdust);
        CHECK(q.size<5.f);
        CHECK(glm::distance(q.pos,b.origin)<25.);
    }
    fx.update({},{},3.f);
    CHECK(fx.all().empty());
    p.type=gen::BuildingType::Victorian;
    int wood=0;
    for (;p.seed<110;++p.seed) {
        const auto model=p.model();
        const bool clapboard=model.victorian.facade.wall.material==Material::Clapboard;
        CHECK(fire::debris::timberShell(p)==clapboard);
        wood+=clapboard;
    }
    CHECK(wood>0);
    CHECK(wood<68);
}

TEST_CASE("airborne powder leaves the damaged floor with the wind and fades before the landing") {
    fx::Particles p(456),still(456);
    const auto release=[](fx::Particles& parts) {
        parts.wallDebris({24.,91.,-22.},{0,0,1},18.f,3.2f,9.);
    };
    release(p);
    release(still);
    REQUIRE(std::count_if(p.all().begin(),p.all().end(),[](const auto& q) {
        return q.kind==fx::Kind::Powder && std::abs(q.pos.y-91.)<1.;
    })>=10);
    for (int i=0;i<60;++i) {
        p.update({},{9.f,0},1.f/60.f);
        still.update({},{},1.f/60.f);
    }
    REQUIRE(p.all().size()==still.all().size());
    for (std::size_t i=0;i<p.all().size();++i) if(p.all()[i].kind==fx::Kind::Powder) {
        CHECK(p.all()[i].pos.x-still.all()[i].pos.x>3.);
        CHECK(p.all()[i].pos.y>86.);
        CHECK(p.all()[i].size>2.f);
    }
    for (int i=0;i<126;++i) p.update({},{9.f,0},1.f/60.f);
    CHECK(std::none_of(p.all().begin(),p.all().end(),[](const auto& q) { return q.kind==fx::Kind::Powder; }));
    CHECK(massOf(p)==0.f);
}
}
