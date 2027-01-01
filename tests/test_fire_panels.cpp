#include "fire.hpp"
#include "gen/interior.hpp"
#include "gen/blast_facade.hpp"
#include "gen/ruins.hpp"
#include "play.hpp"
#include "stream_fixture.hpp"
#include "feature_plan.hpp"
#include "save_data.hpp"
#include "mesh_checks.hpp"

#include <doctest.h>

namespace {
gen::Placement tower35() {
    gen::Placement p;
    p.type=gen::BuildingType::HighRise;
    p.lot={{-16,-15},{16,15}};
    p.centre={112,120};
    p.forward={.6f,.8f};
    p.base=30;
    p.footing=29;
    p.seed=43;
    p.footprint=gen::footprintOf(p.model());
    return p;
}

double coverage(const fire::Structure& s,const gen::InteriorFloor& f) {
    double length=0.,gap=0.;
    for (const auto& [wall,width]:footprintWalls(f.bounds.min,f.bounds.max,(f.base+f.top)*.5f)) {
        length+=width;
        for (int i=0;i<200;++i) {
            const auto at=wall.at(width*((i+.5f)/200.f),0);
            if (std::any_of(s.breaches.begin(),s.breaches.end(),[&](const auto& b){return b.covers(at);}))
                gap+=width/200.;
        }
    }
    return gap/length;
}
}

TEST_CASE("storey 25 of 35 loses wall sections independently before sustained heat vents half the glazing") {
    const auto p=tower35();
    const grid::CellCoord cell{-37,49};
    auto plan=*gen::interiorPlan(p,grid::cellOrigin(cell));
    REQUIRE(plan.floors.size()==35);
    const auto& f=plan.floors[24];
    const auto at=plan.world({f.bounds.centre().x,f.base+1.6f,f.bounds.max.y});
    for (auto payload:{fire::Payload::Missile,fire::Payload::Napalm}) {
        fire::Scene scene;
        fx::Particles fx;
        std::vector<fx::Source> out;
        const auto strike=[&] { scene.impact(p,cell,{at.x,at.z},5.5f,true,5.5f,at.y,payload); };
        strike();
        REQUIRE(scene.state(cell,p.seed));
        const auto& s=*scene.state(cell,p.seed);
        REQUIRE(s.breaches.size()==1);
        CHECK(s.breaches.front().covers(plan.local(at)));
        CHECK(coverage(s,f)<.10);
        CHECK(s.extra.empty());
        scene.update(.72,at,fx,out);
        strike();
        REQUIRE(s.breaches.size()==2);
        CHECK(s.breaches[0].hit!=s.breaches[1].hit);
        CHECK(coverage(s,f)<.18);
        for (int i:{23,25}) {
            CHECK(std::any_of(s.extra.begin(),s.extra.end(),[&](const auto& area) {
                return area.bottom==plan.floors[i].base && area.stage==fire::Stage::Ignition && area.radius==0.f;
            }));
            CHECK(coverage(s,plan.floors[i])==0.);
        }
        scene.update(14.,at,fx,out);
        CHECK(s.radius==0.f);
        scene.update(.4,at,fx,out);
        CHECK(s.radius>0.f);
        CHECK(s.radius<3.f);
        CHECK(s.extra.front().radius==0.f);
        scene.update(59.8,at,fx,out);
        CHECK(s.breaches.size()==2);
        fx.takeGlassBreaks();
        scene.update(.2,at,fx,out);
        CHECK(fx.takeGlassBreaks().size()==1);
        CHECK(coverage(s,f)>.43);
        CHECK(coverage(s,plan.floors[23])==0.);
        const auto firstLoss=s.breaches.size();
        scene.update(8.,at,fx,out);
        CHECK(s.breaches.size()==firstLoss);
        CHECK(fx.takeGlassBreaks().empty());
        scene.update(1.,at,fx,out);
        CHECK_FALSE(s.ruined());
        CHECK(s.burning());
        for (int level=0;level<35;++level) {
            const double fraction=coverage(s,plan.floors[level]);
            CAPTURE(level); CAPTURE(fraction);
            if (level>=23 && level<=25) {
                MESSAGE("storey ",level+1," lost ",100.*fraction,"% of walls");
                CHECK(fraction>=.43);
                CHECK(fraction<=.56);
            } else CHECK(fraction==0.);
        }
        const auto count=s.breaches.size();
        scene.update(125.,at,fx,out);
        CHECK_FALSE(s.burning());
        CHECK(s.breaches.size()==count);
    }
}

TEST_CASE("repeated napalm and flame jets burn outside until the original ignition time") {
    for (bool napalm:{true,false}) {
        gen::Placement p;
        p.type=gen::BuildingType::Victorian;
        p.seed=42;
        p.lot={{-10,-9},{10,9}};
        p.footprint=gen::footprintOf(p.model());
        const auto plan=*gen::interiorPlan(p,{});
        const auto& face=plan.floors.front().bounds;
        const auto at=plan.world({face.centre().x,1.6f,face.max.y});
        fire::Scene scene;
        fx::Particles fx;
        std::vector<fx::Source> out;
        const auto hit=[&] {
            scene.impact(p,{},{at.x,at.z},6.f,napalm,6.f,at.y,napalm ? fire::Payload::Napalm : fire::Payload::Standard);
        };
        hit();
        REQUIRE(scene.state({},p.seed));
        const auto& s=*scene.state({},p.seed);
        const auto room=plan.local(at)-glm::vec3(0,0,1.3f);
        for (int i=0;i<14;++i) {
            out.clear();
            scene.update(1.,at,fx,out);
            hit();
        }
        REQUIRE(scene.active().size()==1);
        scene.update(.9,at,fx,out);
        CHECK_FALSE(s.affected(s.hit));
        CHECK_FALSE(s.affected(room));
        REQUIRE_FALSE(out.empty());
        for (const auto& source:out) CHECK(plan.local(source.at).z>=face.max.y-.15f);
        scene.update(.2,at,fx,out);
        CHECK(s.affected(room));
        CHECK_FALSE(s.ruined());
        CHECK(s.breaches.empty());
    }
}

TEST_CASE("a single missile on a tower setback never burns through to adjacent storeys") {
    gen::Placement p=tower35();
    p.lot={{-25,-24},{25,24}};
    for (p.seed=1;p.seed<300;++p.seed) {
        p.footprint=gen::footprintOf(p.model());
        if (gen::buildingBoxes(p).size()>1) break;
    }
    const auto plan=*gen::interiorPlan(p,{});
    const auto& floors=plan.floors;
    std::size_t index=1;
    while (index<floors.size() && floors[index].bounds.max==floors.front().bounds.max) ++index;
    REQUIRE(index+1<floors.size());
    const auto& first=floors[index];
    const auto& f=floors[index+1];
    const auto local=glm::vec3(f.bounds.centre().x,f.base+.85f,f.bounds.max.y);
    REQUIRE(local.y-first.base<5.5f);
    const auto hit=plan.world(local);
    fire::Scene scene;
    scene.impact(p,{},{hit.x,hit.z},5.5f,true,5.5f,hit.y,fire::Payload::Missile);
    const auto* s=scene.state({},p.seed);
    REQUIRE(s);
    REQUIRE(s->breaches.size()==1);
    CHECK(s->breaches.front().covers(local));
    fx::Particles fx;
    std::vector<fx::Source> out;
    scene.update(130.,hit,fx,out);
    CHECK(s->extra.empty());
    CHECK(coverage(*s,f)>.40);
    for (const auto& cut:s->breaches) {
        CHECK(cut.bottom==f.base);
        CHECK(cut.top==f.top);
    }
}

namespace {
gen::CellColliders streetDebris(const gen::Placement& p,const fire::Structure& s,const gen::InteriorPlan& plan) {
    gen::CellColliders pile;
    pile.cell={};
    gen::rubbleWall(nullptr,&pile,p,s,plan,2);
    return pile;
}
float crest(const gen::CellColliders& debris) {
    float peak=0.f;
    for (auto v:debris.triangles) peak=std::max(peak,v.y);
    return peak;
}
}

TEST_CASE("four direct hits open the deck through the ceiling below and add a permanent street pile") {
    const auto p=tower35();
    auto plan=*gen::interiorPlan(p,{});
    const auto& f=plan.floors[24];
    const auto at=plan.world({f.bounds.centre().x,f.base+1.6f,f.bounds.max.y});
    const auto below=f.bounds.min+glm::vec2(2.1f,2.4f);
    fire::Scene scene;
    phys::World world;
    const auto deck=[&](int level,int detail) {
        const auto room=gen::interiorShell(plan,detail);
        auto ids=world.addStatic(room.collision);
        world.step();
        const auto origin=plan.world({below.x,plan.floors[level].base+.48f,below.y});
        JPH::BodyID id;
        glm::vec3 hit;
        const bool solid=world.castRay(glm::vec3(origin),{0,-1,0},.80f,id,hit);
        world.remove(ids);
        return solid;
    };
    fx::Particles effects;
    std::vector<fx::Source> sources;
    float peak=0;
    for (int i=1;i<=4;++i) {
        CAPTURE(i);
        scene.impact(p,{}, {at.x,at.z},6.f,true,6.f,at.y,fire::Payload::Missile);
        REQUIRE(scene.shatter(plan,{}));
        const auto& damage=*scene.state({},p.seed);
        REQUIRE_FALSE(damage.ruined());
        CHECK(fire::deckHits(damage.breaches,f.base)==i);
        CHECK(deck(24,24)==(i<4));
        CHECK(deck(24,-1)==(i<4));
        CHECK(deck(23,24));
        CHECK(deck(25,24));
        if (i==1) CHECK(streetDebris(p,damage,plan).triangles.empty());
        const auto fall=std::sqrt(2.*(f.base+1.6f)/9.81);
        sources.clear();
        scene.update(fall+.25,at,effects,sources);
        const auto pile=streetDebris(p,damage,plan);
        REQUIRE_FALSE(pile.triangles.empty());
        const float h=crest(pile)-p.base;
        if (i==4) CHECK(h>peak+.29f);
        peak=h;
    }
    const auto& s=*scene.state({},p.seed);
    const auto pile=streetDebris(p,s,plan);
    const auto edge=plan.floors.front().bounds;
    auto ids=world.addStatic(pile);
    REQUIRE(ids.size()==1);
    world.step();
    for (auto [wall,width]:footprintWalls(edge.min,edge.max,0)) {
        const auto origin=plan.world(wall.at(width*.5f,6.f,.65f));
        JPH::BodyID body;
        glm::vec3 hit;
        REQUIRE(world.castRay(glm::vec3(origin),{0,-1,0},6.f,body,hit));
        CHECK(hit.y>p.base+.50f);
    }
    world.remove(ids);
    saves::Cell c,restored;
    c.damage=*scene.changes({});
    REQUIRE(saves::decode(saves::encode(c),restored));
    auto* saved=restored.damage.find(p.seed);
    REQUIRE(saved);
    CHECK(fire::slabGone(saved->breaches,f.base));
    CHECK(streetDebris(p,*saved,plan).triangles==pile.triangles);
    const auto old=s.breaches.size();
    scene.impact(p,{}, {at.x,at.z},6.f,true,6.f,at.y,fire::Payload::Missile);
    CHECK(fire::deckHits(scene.state({},p.seed)->breaches,f.base)==4);
    CHECK(scene.state({},p.seed)->breaches.size()<=old+1);
}

TEST_CASE("rubble follows actual wall damage at every detail, including setbacks and overlapping cuts") {
    const auto p=tower35();
    const auto plan=*gen::interiorPlan(p,{});
    const auto& f=plan.floors[24];
    const auto& base=plan.floors.front().bounds;
    fire::Structure damage;
    damage.steel=true;
    damage.seed=p.seed;
    damage.floors=int(plan.floors.size());
    const auto panel=[&](const gen::InteriorFloor& level) {
        damage.breaches.push_back({{level.bounds.centre().x,level.base+1.6f,level.bounds.max.y},level.base,level.top,2.45f});
    };
    panel(f);
    const auto one=streetDebris(p,damage,plan);
    REQUIRE_FALSE(one.triangles.empty());
    for (auto v:one.triangles) CHECK(plan.local(v).z>=base.max.y-.001f);
    panel(f);
    CHECK(streetDebris(p,damage,plan).triangles==one.triangles);
    for (int i=20;i<24;++i) panel(plan.floors[i]);
    const auto many=streetDebris(p,damage,plan);
    CHECK(crest(many)>crest(one)+.48f);
    CHECK_FALSE(fire::slabGone(damage.breaches,f.base));
    for (int lod=0;lod<3;++lod) {
        std::vector<Vertex> vertices;
        MeshBuilder m(vertices);
        gen::rubbleWall(&m,nullptr,p,damage,plan,lod);
        mesh_checks::checkValid(vertices);
        if (lod==2) {
            REQUIRE(vertices.size()==many.triangles.size());
            for (std::size_t j=0;j<vertices.size();++j)
                CHECK(glm::distance(plan.local(many.triangles[j]),vertices[j].pos)<.0001f);
        }
    }
}

TEST_CASE("ordinary fire vents glass without removing concrete, dropping a floor or leaving a rubble wall") {
    const auto p=tower35();
    auto plan=*gen::interiorPlan(p,{});
    const auto& f=plan.floors[24];
    const auto at=plan.world({f.bounds.centre().x,f.base+1.6f,f.bounds.max.y});
    fire::Scene scene;
    scene.light(p,{},at);
    fx::Particles effects;
    std::vector<fx::Source> sources;
    scene.update(181.,at,effects,sources);
    const auto& s=*scene.state({},p.seed);
    REQUIRE(s.breaches.size()>4);
    CHECK_FALSE(fire::slabGone(s.breaches,f.base));
    for (auto& b:s.breaches) CHECK(b.glassOnly);
    CHECK(s.settled()==0);
    saves::Cell record,copy;
    record.damage.buildings.push_back(s);
    REQUIRE(saves::decode(saves::encode(record),copy));
    const auto& saved=copy.damage.buildings.at(0);
    REQUIRE(saved.breaches.size()==s.breaches.size());
    CHECK(saved.settled()==0);
    for (const auto& b:saved.breaches) CHECK(b.glassOnly);
    CHECK(streetDebris(p,s,plan).triangles.empty());
    // Outside the active room range, only the streamed mesh is visible.
    // A fire opening must expose an inward back wall and both slab faces
    // even if the fire never tore out a structural panel.
    for (int lod:{0,1,2}) {
        std::vector<Vertex> shell;
        MeshBuilder m(shell);
        gen::blastFacade(m,0,p,saved,lod);
        const auto id=0x56000000u|unsigned(p.seed);
        bool floor=false,ceiling=false,back=false;
        for (const auto& v:shell) if (v.windowId==id) {
            floor|=v.normal.y>.99f && std::abs(v.pos.y-f.base)<.001f;
            ceiling|=v.normal.y<-.99f && std::abs(v.pos.y-f.top+gen::blast::slabDepth)<.001f;
            back|=v.normal.z>.99f && std::abs(v.pos.z-f.bounds.min.y)<.05f &&
                  v.pos.y>=f.base && v.pos.y<f.top;
        }
        CHECK(floor);
        CHECK(ceiling);
        CHECK(back);
    }
    for (int n=0;n<6;++n) scene.light(p,{},at,true,2.45f,fire::Payload::Missile);
    CHECK(fire::slabGone(s.breaches,f.base));
}

TEST_CASE("fallen tower sections add street collision after landing and after streaming back" * doctest::test_suite("full")) {
    const auto& town=featurePlan42();
    for (const auto cell:{grid::CellCoord{0,-2},grid::CellCoord{-1,-2}}) {
        const auto origin=grid::cellOrigin(cell);
        for (const auto& p:gen::planCell(town,cell)) {
            if (p.type!=gen::BuildingType::HighRise) continue;
            const auto rooms=gen::interiorPlan(p,origin);
            if (!rooms || rooms->floors.size()!=35) continue;
            const auto& base=rooms->floors.front().bounds;
            const auto eye=rooms->world({base.centre().x,1.f,base.max.y+9.f});
            const auto& f=rooms->floors[24];
            const auto hit=rooms->world({f.bounds.centre().x,f.base+1.6f,f.bounds.max.y});
            Play play(town,nullptr);
            Camera camera;
            const auto advance=[&] { play.update({},{},1.f/60.f,camera); };
            const auto move=[&](glm::dvec2 at) {
                play.spawn(at,0);
                advance();
                stream_test::until([&] { advance(); return play.settled(); });
            };
            const auto sample=[&] {
                std::vector<float> heights;
                for (int i=-6;i<=6;++i) {
                    const auto q=rooms->world({base.centre().x+i,0,base.max.y+.8f});
                    heights.push_back(play.world().groundBelow(q.x,q.z,p.base+5.f,p.base-2.f));
                }
                return heights;
            };
            move({eye.x,eye.z});
            const auto before=sample();
            for (int n=0;n<4;++n) play.fires().impact(p,cell,{hit.x,hit.z},6.f,true,6.f,hit.y,fire::Payload::Missile);
            advance();
            CHECK(sample()==before);
            play.stageFire(7.,eye);
            advance();
            const auto after=sample();
            int raised=0;
            for (std::size_t i=0;i<before.size();++i) if (after[i]>before[i]+.65f) ++raised;
            CHECK(raised>=7);
            move({eye.x+1800.,eye.z});
            move({eye.x,eye.z});
            const auto reloaded=sample();
            for (std::size_t i=0;i<after.size();++i)
                CHECK(reloaded[i]==doctest::Approx(after[i]).epsilon(.0001));
            return;
        }
    }
    FAIL("No reference tower on seed 42");
}
