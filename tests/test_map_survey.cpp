#include "atlas_network_checks.hpp"
#include "map_patrol.hpp"
#include "map_index.hpp"
#include "map_footprints.hpp"
#include "map_lod.hpp"
#include "shared_plan.hpp"
#include "map_survey.hpp"
#include "map_symbol_limits.hpp"
#include "province_atlas.hpp"

#include <set>

#include <doctest.h>

TEST_CASE("map keeps spotted police on the rotating compass rim and flashes while paused") {
    using Patrol=town::MapPatrol;
    const glm::dvec2 player(8491201.,-7424381.);
    const auto near=player+glm::dvec2(4.,-38.);
    CHECK(Patrol::bearing(player,near,172.)==near);
    CHECK(Patrol::bearing(player,player,172.)==player);
    const auto far=player+glm::dvec2(400.,-300.);
    const auto rim=Patrol::bearing(player,far,172.);
    CHECK(glm::distance(player,rim)==doctest::Approx(172.));
    CHECK(glm::dot(glm::normalize(rim-player),glm::normalize(far-player))==doctest::Approx(1.));
    CHECK(Patrol::bright(1.59));
    CHECK_FALSE(Patrol::bright(1.99));
    CHECK(Patrol::bright(2.37));
}

TEST_CASE("map zoom retains relief until a continent fills the window") {
    using namespace town;
    using namespace town::atlas;
    for (const glm::dvec2 size: {glm::dvec2(1280,720),glm::dvec2(1024,1800),glm::dvec2(3840,2160)}) {
        const double whole=kChartSpan/std::max(size.x,size.y);
        Camera view{{79450.,-6429100.},whole};
        CHECK_FALSE(SurveyGrid(view,size).enabled);
        view.mpp=whole*.91;
        const SurveyGrid fading(view,size);
        CHECK(fading.enabled);
        CHECK(fading.opacity>0.);
        CHECK(fading.opacity<1.);
        int last=SurveyCell::last;
        for (double mpp=whole*.79;mpp>.30;mpp*=.8) {
            view.mpp=mpp;
            const SurveyGrid grid(view,size);
            REQUIRE(grid.enabled);
            CHECK(grid.opacity==1.);
            const int level=grid.first.level;
            // Small pans may change the budget by one boundary row.
            CHECK(level<=last+1);
            last=level;
            CHECK((grid.last.x-grid.first.x+1)*(grid.last.y-grid.first.y+1)<=SurveyGrid::budget);
            const auto corner=grid.first.corner(),end=grid.last.corner()+grid.last.size();
            CHECK(glm::all(glm::lessThanEqual(corner,view.centre-size*(.5*mpp))));
            CHECK(glm::all(glm::greaterThanEqual(end,view.centre+size*(.5*mpp))));
        }
    }
}

TEST_CASE("map asynchronously fills each survey level without discarding the parent preview") {
    using namespace town::atlas;
    const Camera view{{958234.,-75201.},630.};
    const glm::dvec2 screen(1280,720);
    SurveyGrid grid(view,screen);
    std::set<SurveyCell> pages;
    const auto loaded=[&](auto key){return pages.contains(key);};
    for (int level=grid.first.level+2;level>=grid.first.level;--level) {
        grid.prepare(loaded);
        CHECK_FALSE(grid.ready);
        REQUIRE_FALSE(grid.missing.empty());
        CHECK(grid.missing.front().level==level);
        double previous=-1.;
        for (auto key:grid.missing) {
            if (key.level!=level) break;
            const auto distance=glm::distance(key.centre(),view.centre);
            CHECK(distance>=previous);
            previous=distance;
            CHECK(pages.insert(key).second);
        }
        if (level==grid.first.level+2) CHECK(grid.visible.empty());
        for (const auto& patch:grid.visible) {
            CHECK(patch.image.level==level+1);
            CHECK(glm::all(glm::greaterThan(patch.image.uv(patch.cell.corner()),glm::dvec2(0))));
            const auto edge=patch.cell.corner()+patch.cell.size();
            CHECK(glm::all(glm::lessThan(patch.image.uv(edge),glm::dvec2(1))));
        }
    }
    grid.prepare(loaded);
    CHECK(grid.ready);
    CHECK(grid.missing.empty());
    CHECK(int(grid.visible.size())==(grid.last.x-grid.first.x+1)*(grid.last.y-grid.first.y+1));
    SurveyGrid panned({view.centre+glm::dvec2(grid.first.size(),0.),view.mpp},screen);
    panned.prepare(loaded);
    CHECK_FALSE(panned.ready);
    CHECK(panned.visible.size()>=grid.visible.size()/2);
    CHECK(panned.missing.size()<grid.visible.size());
}

TEST_CASE("map survey overlaps exactly over a mountain tile edge and wraps at chart boundaries") {
    using namespace town;
    using namespace town::atlas;
    auto frame=planet(42)[0];
    frame.streaming=true;
    const auto land=surveyLand(frame);
    glm::dvec2 peak{};
    double height=0.;
    for (int z=-60;z<=60;++z) for (int x=-60;x<=60;++x) {
        const auto p=glm::dvec2(x,z)*50000.;
        const auto y=land.ground(p);
        if (y>height) {height=y;peak=p;}
    }
    REQUIRE(height>500.);
    const auto west=SurveyCell::at(peak,10);
    const SurveyCell east{west.level,west.x+1,west.y};
    auto a=west.sample(frame),b=east.sample(frame);
    constexpr int n=SurveyCell::width;
    REQUIRE(a.size()==4*n*n);
    REQUIRE(a.size()==b.size());
    std::set<std::uint8_t> red;
    bool identical=true;
    for (int y=1;y<n-1;++y) for (int x=1;x<n-1;++x) {
        const int i=4*(y*n+x);
        red.insert(a[i]);
        if (x>=SurveyCell::side+1)
            for (int k=0;k<4;++k) identical=identical && a[i+k]==b[i+k-4*SurveyCell::side];
    }
    CHECK(identical);
    CHECK(red.size()>32);
    const auto wrapped=SurveyCell::at(west.centre()+glm::dvec2(kChartSide*kChartSpan,0.),west.level);
    CHECK(a==wrapped.sample(frame));
}

TEST_CASE("map regional relief follows the real slope, with brighter northwest exposures") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2 p){return 940.+p.x*.22;});
    const auto bright=town::mapRelief(land,9,900.,{});
    land.setGroundProfile([](std::uint64_t,glm::dvec2 p){return 940.-p.x*.22;});
    const auto dark=town::mapRelief(land,9,900.,{});
    for (int k=0;k<3;++k) CHECK(bright[160+k]>dark[160+k]+16);
    CHECK(bright[163]==255);
    CHECK(dark[163]==255);
    CHECK(town::reliefContour(500.,2.)>town::reliefContour(550.,2.));
    CHECK(town::reliefContour(500.,2.)>town::reliefContour(501.,2.));
    CHECK(town::reliefContour(500.,2.)>town::reliefContour(500.,16.));
    CHECK(town::reliefContour(500.,21.)==0.);
    CHECK(town::reliefContour(500.,0.)==0.);
    const auto colour=[](double h){ return town::reliefColour(h,false,false); };
    CHECK(colour(1850.).b>colour(1300.).b+70.);
    CHECK(colour(2380.).b<colour(1850.).b-70.);
    CHECK(colour(3100.).r<colour(1300.).r);
    CHECK(colour(4900.).r<colour(3100.).r);
    CHECK(colour(7850.).r<35.);
    CHECK(town::reliefColour(650.,true,false).r>town::reliefColour(650.,false,true).r);
}

TEST_CASE("map settlements and airfields gain room for smaller markers on each closer pass") {
    using town::atlas::SymbolLayout;
    SymbolLayout far({1280,720},8500.);
    CHECK(far.reserve({180.,70.},5.));
    CHECK_FALSE(far.reserve({201.,70.},4.));
    CHECK_FALSE(far.reserve({1285.,70.},4.));
    CHECK_FALSE(far.reserve({221.,70.},4.));
    CHECK(far.reserve({247.,70.},4.));
    SymbolLayout near({1280,720},530.);
    CHECK(near.reserve({180.,70.},5.));
    CHECK(near.reserve({201.,70.},4.));
    CHECK_FALSE(near.reserve({202.,71.},4.));
    CHECK(SymbolLayout::radius(150000,1600.)>0.);
    CHECK(SymbolLayout::radius(1200,1600.)==0.);
    CHECK(SymbolLayout::radius(1200,210.)>0.);
    CHECK(SymbolLayout::radius(100,210.)==0.);
    CHECK(SymbolLayout::radius(100,60.)>0.);
}

TEST_CASE("map atlas towns use the same positions and populations as the street plans") {
    namespace province=town::province;
    const auto frame=province::startingWindow(town::planet(42)[0]);
    const auto survey=province::survey(province::terrainBase(frame),frame.province,false);
    const auto view=town::atlas::Camera{province::centre(frame.province),470.};
    const auto sheet=province::AtlasSheet::make(frame,view,{1280.,720.});
    REQUIRE_FALSE(survey.settlements.empty());
    REQUIRE_FALSE(sheet.cities.empty());
    for (const auto& place:survey.settlements)
        CHECK(std::any_of(sheet.cities.begin(),sheet.cities.end(),[&](const auto& mark) {
            return mark.position==place.centre && mark.population==place.population;
        }));
    CHECK(std::is_sorted(sheet.cities.begin(),sheet.cities.end(),
                         [](auto a,auto b){return a.population>b.population;}));
}

TEST_CASE("map street jobs share unique previews, then load the centre first") {
    using namespace town;
    std::vector<MapTileKey> keys{{0,1,1},{0,0,0},{1,0,0},{1,0,0},{1,0,-1},{2,0,0},{0,1,1}};
    prioritizeMapTiles(keys,{0.,0.});
    const std::vector<MapTileKey> expected{{2,0,0},{1,0,-1},{1,0,0},{0,0,0},{0,1,1}};
    CHECK(keys==expected);
    prioritizeMapTiles(keys,{590.,590.});
    CHECK((keys[1]==MapTileKey{1,0,0}));
    CHECK((keys[3]==MapTileKey{0,1,1}));
}

TEST_CASE("map regional index shares all highways and places between full and minimap views") {
    const auto& plan=plan42();
    auto task=std::async(std::launch::async,[&]{return town::MapIndex(plan);});
    const auto highways=town::mapHighways(plan);
    auto index=task.get();
    std::size_t visited=0;
    bool ordered=true;
    index.visit(glm::dvec2(-1.e8),glm::dvec2(1.e8),[&](const auto& road){
        ordered=ordered && visited<highways.size() && road.a==highways[visited].a && road.b==highways[visited].b;
        ++visited;
    });
    CHECK(visited==highways.size());
    CHECK(ordered);
    CHECK(index.places.airports.size()+index.places.bases.size()==plan.airfields().size());
    CHECK(index.places.showrooms==plan.showrooms().size());
    CHECK(index.places.railStops.size()==plan.localRail().stations.size());
    index.visit(glm::dvec2(5.e7),glm::dvec2(6.e7),[&](const auto&){FAIL("faraway roads escaped their bounds");});
}

TEST_CASE("map panning reuses the loaded neighbouring province only while the whole viewport fits") {
    using namespace town;
    const auto frame=province::window(planet(42)[0],{-4,7});
    const auto origin=province::centre(frame.province);
    const auto east=locate(frame,origin+glm::dvec2(.73*province::span,0.));
    CHECK(province::localDestination(frame,east));
    const auto compact=province::around(frame,origin);
    CHECK_FALSE(province::localDestination(compact,east));
    CHECK_FALSE(atlas::coversView(compact,east,glm::dvec2(20.)));
    CHECK(atlas::coversView(frame,east,glm::dvec2(.64*province::span)));
    CHECK_FALSE(atlas::coversView(frame,east,glm::dvec2(.78*province::span)));
    CHECK_FALSE(atlas::coversView(frame,{1,origin},glm::dvec2(20.)));
}

TEST_CASE("map footprints use rotated placed walls and agree at adjoining city tile boundaries") {
    gen::Placement building;
    building.centre={24.f,187.f};
    building.forward={.6f,.8f};
    building.footprint={{-3.f,-4.f},{9.f,12.f}};
    const grid::CellCoord cell{-3441,19231};
    const auto box=town::MapFootprint(building,cell);
    const auto centre=grid::cellOrigin(cell)+glm::dvec2(building.centre);
    CHECK(glm::distance(box.centre,centre+box.right*3.+box.front*4.)<1.e-6);
    CHECK(box.edge(box.centre)==doctest::Approx(-6.));
    CHECK(std::abs(box.edge(box.centre+6.*box.right))<1.e-5);
    CHECK(box.edge(box.centre+9.*box.front)==doctest::Approx(1.));

    const auto& plan=plan42();
    std::optional<town::MapFootprint> centreBox;
    for (const auto& plot:plan.plots()) {
        const auto key=grid::cellAt(plot.centre.x,plot.centre.y);
        for (const auto& p:gen::planCell(plan,key))
            if (!p.fuel && p.footprint.size().x>6.f && p.footprint.size().y>6.f) {
                centreBox.emplace(p,key);
                break;
            }
        if (centreBox) break;
    }
    REQUIRE(centreBox);
    const auto paint=[&](glm::dvec2 at) {
        std::vector<glm::dvec3> colour(96*96,glm::dvec3(0.));
        town::mapFootprints(plan,96,.5,at,[&](int x,int y,glm::dvec3 c,double weight){
            auto& base=colour[y*96+x];
            base=glm::mix(base,c,weight);
        });
        return colour;
    };
    const auto a=paint(centreBox->centre),b=paint(centreBox->centre+glm::dvec2(24.,0.));
    CHECK(glm::distance(a[48*96+48],centreBox->roof)<1.e-6);
    double error=0.;
    for (int y=0;y<96;++y) for (int x=0;x<48;++x)
        error=std::max(error,glm::distance(a[y*96+x+48],b[y*96+x]));
    CHECK(error<1.e-5);
}

TEST_CASE("map requests only the province neighbours visible from a landing") {
    using namespace town;
    const auto frame=province::window(planet(42)[2],{-11,7});
    const auto origin=province::centre(frame.province);
    using Point=glm::dvec2;
    // Touch each edge exactly. Corners need both neighbours, and a
    // centred view of a single road must retain the travel margin.
    const auto offset=[](int pair){return pair==1 ? -.25 : pair==2 ? .25 : 0.;};
    const auto extent=[](int pair){return pair==3 ? .5 : .25;};
    for (int mask=0;mask<=15;++mask) {
        const int x=mask&3,y=mask>>2;
        const auto half=Point(extent(x),extent(y))*province::span;
        const auto p=origin+Point(offset(x),offset(y))*province::span;
        const auto view=atlas::viewportFrame(frame,p,half);
        CAPTURE(mask);
        CHECK(view.neighbours==mask);
        CHECK(atlas::coversView(view,locate(frame,p),half));
        CHECK(atlas::coversView(frame,locate(frame,p),half));
        CHECK(view.province==frame.province);
    }
    for (double x:{-.5,.5}) for (double y:{-.5,.5}) {
        const auto p=origin+Point(x,y)*province::span;
        const auto view=atlas::viewportFrame(frame,p,Point(1.));
        CHECK(atlas::coversView(view,locate(frame,p),Point(1.)));
        CHECK(view.neighbours==province::around(frame,p).neighbours);
        CHECK(province::covers(view,p,31999.));
    }
    const auto seam=origin+Point(province::span*.5-16000.,0.);
    CHECK(atlas::viewportFrame(frame,seam,Point(1.)).neighbours==2);
}

TEST_CASE("map pin follows a landmark between the world sheet, local tiles and the minimap") {
    using namespace town;
    using Point=glm::dvec2;
    const auto frame=province::window(planet(42)[0],{0,0});
    const Point size(1440.,900.);
    atlas::Camera view{{-kChartSpan*.5-20.25,-kChartSpan*.5-80.},.75};
    atlas::Pin pin;
    CHECK_FALSE(pin.at(frame,view.centre));
    const auto coast=view.at({-.25,.5});
    const auto local=locate(frame,coast);
    CHECK(local.region==8);
    pin.toggle(frame,view,size,{-.25,.5});
    CHECK(pin.local(8)==local.local);
    CHECK_FALSE(pin.local(0));
    CHECK(pin.at(frame,Point(0))==coast);
    CHECK(pin.at(planet(42)[8],local.local)==local.local);

    const auto turn=Point(kChartSide*kChartSpan,-kChartSide*kChartSpan);
    const auto pilot=Point(1253489.75,-8360242.25);
    CHECK(atlas::nearest(pilot,pilot+turn,false)==pilot+turn);
    CHECK(atlas::nearest(pilot,pilot+turn,true)==pilot);

    view.fit(frame,size);
    const auto mark=pin.at(frame,view.centre,true);
    REQUIRE(mark);
    CHECK(*mark==coast+Point(kChartSide*kChartSpan));
    pin.toggle(frame,view,size,-size*.5);
    CHECK(pin.at(frame,view.centre,true)==mark);
    pin.toggle(frame,view,size,view.screen(*mark)-Point(4.,1.));
    CHECK_FALSE(pin.at(frame,view.centre));
}

TEST_CASE("map previews stay on a shared grid while panning and follow a change of scale") {
    using namespace town;
    using Point=glm::dvec2;
    const auto here=Point(8451259.125,-7384214.35);
    const auto earth=MapPreview::chart(kChartSpan*.5);
    CHECK(earth.covers(here,Point(10000.)));
    CHECK_FALSE(earth.useful(here,Point(10000.)));
    CHECK_FALSE(MapPreview{}.covers(here,Point(10000.)));
    for (double mpp:{.4,1.,2.,60.,200.}) {
        const auto extent=Point(720.,450.)*mpp;
        const auto view=MapPreview::area(here,extent);
        CHECK(view.useful(here,extent));
        CHECK(view.covers(here+extent*.33,extent));
        CHECK_FALSE(view.covers(here+extent*4.,extent));
        CHECK_FALSE(view.useful(here,extent*.1));
        const auto next=MapPreview::area(here+extent,extent);
        const auto shift=(next.centre-view.centre)*(view.size/(2.*view.half));
        CHECK(shift==glm::round(shift));
        CHECK(view.size==kMapTilePixels);
        CHECK(next.half==view.half);
    }
}

TEST_CASE("map preview keeps district colours and resolves streets without enlarging coarse strokes") {
    const auto& plan=plan42();
    const auto at=plan.roads().roads.front().pts.at(5);
    const auto render=[&](double pitch,town::MapDetail detail) {
        return town::mapImage(plan,96,pitch*48.,at,detail);
    };
    CHECK(render(4.,town::MapDetail::Complete)==render(4.,town::MapDetail::Preview));
    const auto full=render(16.,town::MapDetail::Complete);
    const auto preview=render(16.,town::MapDetail::Preview);
    unsigned changed=0;
    for (std::size_t i=0;i<full.size();i+=4)
        changed+=full[i]!=preview[i] || full[i+1]!=preview[i+1] || full[i+2]!=preview[i+2];
    CHECK(changed>0u);
    CHECK(changed<full.size()/8);
}

#include "map_line_checks.hpp"

#include "map_marker_checks.hpp"
