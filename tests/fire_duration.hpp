#pragma once

TEST_CASE("fire: a tree continues burning out of sight, with a longer winter burn") {
    const fire::Tree tree{{},{{62.f,2.f,8.f},.4f,11.f,2.f,12.f}};
    double summer=0.;
    for (bool winter:{false,true}) {
        Fixture f;
        f.scene.winter=winter;
        f.scene.summer=!winter;
        f.scene.light(tree);
        REQUIRE(f.scene.embers().size()==1);
        const double seconds=f.scene.embers()[0].lifetime();
        if (winter) CHECK(seconds==1.5*summer);
        else {
            CHECK(seconds>=300.);
            CHECK(seconds<=540.);
            summer=seconds;
        }
        f.update(seconds-60.,{0.,3000.,0.});
        CHECK(f.out.empty());
        f.update(.1,tree.at());
        CHECK(std::any_of(f.out.begin(),f.out.end(),[](auto& s){return s.fire>.5f;}));
        f.update(60.,tree.at());
        CHECK(f.out.empty());
        CHECK(f.scene.embers().empty());
    }
}

TEST_CASE("fire: broken windows expose burning rooms from the street") {
    const auto p=placement(gen::BuildingType::Office);
    const grid::CellCoord cell{-15000,15000};
    const auto plan=gen::interiorPlan(p,grid::cellOrigin(cell));
    REQUIRE(plan);
    const auto& level=plan->floors.at(1);
    const glm::vec3 local(level.bounds.centre().x,level.base+1.6f,level.bounds.max.y);
    Fixture f;
    f.scene.light(p,cell,plan->world(local));
    f.update(74.,plan->world(local+glm::vec3(0,0,45)));
    REQUIRE(f.scene.state(cell,p.seed)->stage==fire::Stage::Vented);
    CHECK(std::any_of(f.out.begin(),f.out.end(),[&](auto& source) {
        const auto room=plan->local(source.at);
        return source.ceiling!=0. && source.fire>.7f && room.z<local.z && room.y>level.base && room.y<level.top;
    }));
    f.update(.05,plan->world(local+glm::vec3(0,0,500)));
    CHECK(f.out.empty());
}
