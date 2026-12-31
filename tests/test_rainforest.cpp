#include "gen/distant_forest.hpp"
#include "gen/forest.hpp"
#include "gen/rainforest.hpp"
#include "shared_plan.hpp"
#include "weather.hpp"

#include <doctest.h>
#include <algorithm>
#include <optional>

namespace {
using namespace gen;

TEST_CASE("rainforest: humid fronts last longer, manual weather remains selectable") {
    using weather::Mode;
    constexpr auto summer=TreeSeason::Summer;
    int tropical=0,temperate=0;
    for (int t=0;t<840;t+=3) {
        const auto humid=weather::forecast(summer,Mode::Auto,42,t,false,true);
        const auto usual=weather::forecast(summer,Mode::Auto,42,t);
        tropical+=humid.y>.35f;
        temperate+=usual.y>.35f;
        CHECK(humid.x==0.f);
        CHECK(humid.w==0.f);
        for (auto mode:{Mode::Sunshine,Mode::Scattered,Mode::Overcast,Mode::Rain,Mode::Snow})
            CHECK(weather::forecast(summer,mode,42,t,false,true)==weather::forecast(summer,mode,42,t));
    }
    CHECK(tropical>1.45*temperate);
    CHECK(tropical<155);
}

TEST_CASE("rainforest: the elevated canopy continues across distant mountain forest tiles") {
    std::vector<Vertex> far;
    const auto floor=[](glm::vec2 p){return std::optional<float>(918.f+.033f*p.x);};
    const auto canopy=[](int,int,glm::vec2){return treeline::Cover{.92f,0.f};};
    treeline::Clearings gaps(2048.f);
    treeline::add(far,42,{-1018,317},2048.f,gaps,canopy,floor);
    // The alpine belt now has shorter, scattered trees above 900 m.
    REQUIRE_FALSE(far.empty());
    CHECK(std::all_of(far.begin(),far.end(),[](const auto& v){
        return std::abs(v.uv.y)<=20.5f*upland::stature(918.f);
    }));
    far.clear();
    treeline::add(far,42,{-1018,317},2048.f,gaps,canopy,floor,true);
    REQUIRE(far.size()>6*10000);
    CHECK(far.size()<=6*treeline::kCandidates*treeline::kCandidates);
    int conifers=0,shortCrowns=0;
    int high=0;
    double widths=0.;
    for (std::size_t i=0;i<far.size();i+=6) {
        const auto h=std::abs(far[i].uv.y);
        const auto width=glm::length(far[i].pos-far[i+1].pos);
        widths+=width;
        if (h>42.f) {
            ++high;
            REQUIRE(width>32.f);
        }
        REQUIRE(h<=54.601f);
    }
    // The alpha border in the atlas leaves a fraction of each card empty.
    // Cover a 16 m patch on average without extra cards or new roots.
    const double mean=widths/double(far.size()/6);
    CHECK(mean>24.);
    CHECK(mean<31.);
    CHECK(high>int(far.size()/6)*.10);
    CHECK(high<int(far.size()/6)*.21);
    for (const auto& v:far) {
        conifers+=v.color.x>.01f;
        shortCrowns+=std::abs(v.uv.y)<14.99f;
    }
    CHECK(conifers==0);
    CHECK(shortCrowns==0);
}

TEST_CASE("rainforest: lowland glades, overlapping hardwoods, palms and an upper canopy at stable roots") {
    const auto& plan=planOf(town::planet(42)[town::kJungleRegion]);
    const auto& land=plan.island();
    REQUIRE(land.jungle());
    CHECK_FALSE(land.desert());
    const auto p=land.mainCentre()-land.beachDir()*215000.;
    int landPoints=0,forest=0,open=0;
    for (int j=-42;j<42;++j) for (int i=-42;i<42;++i) {
        const auto at=p+glm::dvec2(i,j)*1169.;
        if (land.ground(at)<5. || plan.waterReserved(at) || plan.land(at).cultivation>.5) continue;
        ++landPoints;
        const auto c=canopyAt(plan,at);
        if (c.density>.70f) ++forest;
        if (c.density<.20f) ++open;
    }
    REQUIRE(landPoints>1000);
    CHECK(forest>landPoints*.52);
    CHECK(open>landPoints*.012);
    const auto base=grid::cellAt(p.x,p.y);
    int trees=0,figs=0,palms=0,pines=0,emergent=0,moved=0,shrubs=0;
    float tallest=0.f;
    std::vector<float> peaks;
    for (int j=-2;j<3;++j) for (int i=-2;i<3;++i) {
        const grid::CellCoord cell{base.x+i*3,base.z+j*3};
        std::vector<Plant> a,b;
        addForest(a,plan,cell,0);
        addForest(b,plan,cell,2);
        // Each nearby distant strip stands in for one 16 m square.
        std::array<float,256> tops{};
        for (const auto& t:b) if (hasImpostor(t.model)) {
            const int x=int(std::floor(t.pos.x/16.f)),z=int(std::floor(t.pos.z/16.f));
            if (x<0 || x>=16 || z<0 || z>=16) continue;
            auto& top=tops[z*16+x];
            top=std::max(top,t.scale/matureScale(t.model,1.f));
        }
        for (auto h:tops) if (h>0.f) peaks.push_back(h);
        auto it=b.begin();
        for (const auto& t:a) {
            if (!hasImpostor(t.model)) {shrubs+=shrub(t.model); continue;}
            ++trees;
            figs+=t.model==Model::Ficus;
            if (t.model==Model::GrandHardwood)
                tallest=std::max(tallest,t.scale/matureScale(t.model,1.f));
            palms+=isPalmModel(t.model);
            pines+=isPineModel(t.model);
            emergent+=t.scale>matureScale(t.model,22.f);
            while (it!=b.end() && !hasImpostor(it->model)) ++it;
            if (it==b.end() || t.model!=it->model || t.pos!=it->pos || t.scale!=it->scale) ++moved;
            if (it!=b.end()) ++it;
        }
        CHECK(std::none_of(it,b.end(),[](auto& t){return hasImpostor(t.model);}));
    }
    MESSAGE("Dense cover ",forest," of ",landPoints,", trees ",trees,", palms ",palms,", tall ",emergent,", shrubs ",shrubs);
    REQUIRE(trees>8500);
    CHECK(tallest>53.f);
    CHECK(tallest<=54.601f);
    MESSAGE(figs," rubber trees among ",trees," trees");
    CHECK(figs>trees*.20);
    CHECK(pines==0);
    CHECK(palms>trees*.08);
    CHECK(emergent>trees*.05);
    CHECK(shrubs>trees*.25);
    REQUIRE(peaks.size()>500);
    std::sort(peaks.begin(),peaks.end());
    for (int percentile:{10,25,50,60,70,75,80,85,90,95,99}) {
        const auto actual=peaks[peaks.size()*percentile/100];
        const float predicted=treeline::jungleHeight(percentile*.01f);
        CAPTURE(percentile);
        CAPTURE(actual);
        CAPTURE(predicted);
        CHECK(std::abs(predicted-actual)<2.f);
    }
    CHECK(moved==0);
}
}
