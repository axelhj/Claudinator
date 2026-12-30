#pragma once

#include "gen/interior.hpp"
#include "gen/historic_end.hpp"
#include "gen/historic_stock.hpp"
#include "gen/stone_house.hpp"
#include "mesh_checks.hpp"
#include "shared_plan.hpp"
#include "historic_quarter.hpp"

#include <doctest.h>
#include <set>

TEST_CASE("historic: arched trades use the original apertures and domestic stairs to the flats above") {
    using namespace gen;
    int shops=0,arched=0;
    std::set<stone::historic::Emblem> emblems;
    std::size_t peak=0;
    for (unsigned i=0;i<1200;++i) {
        Placement site;
        site.seed=rng::hash(i,0x5102);
        site.type=BuildingType::Loft;
        site.lot={{-6.1f,-7.f},{6.1f,7.f}};
        site.centre={127.f,127.f};
        site.stone=i%2 ? StoneHouse::Limestone : StoneHouse::Brownstone;
        site.partyWalls=i%4==0 ? 10 : i%4==1 ? 2 : i%4==2 ? 8 : 0;
        const auto model=site.model();
        const auto& p=model.office;
        arched+=p.facade.ground.arch;
        if (!p.shops) continue;
        ++shops;
        CAPTURE(i);
        REQUIRE(p.historic);
        CHECK(p.partyWalls!=10);
        CHECK(p.facade.ground.arch);
        CHECK(p.facade.ground.glass==Glass::Shop);
        const auto& s=p.facade;
        const auto front=footprintWalls(p.box.min,p.box.max,0)[0];
        const auto bays=repeatAlong(front.width-2.f*s.corner,s.bay);
        REQUIRE(bays.count>=3);
        auto plan=interiorPlan(site,{});
        REQUIRE(plan);
        REQUIRE(plan->use==InteriorUse::Shop);
        REQUIRE(plan->stairs);
        auto home=*plan;
        home.use=InteriorUse::House;
        home.stairs.reset();
        planInteriorCore(home);
        REQUIRE(home.stairs);
        CHECK(home.stairs->min==plan->stairs->min);
        CHECK(home.stairs->max==plan->stairs->max);
        CHECK(home.switchback==plan->switchback);
        CHECK(home.reverse==plan->reverse);
        const auto sales=interiorLayout(*plan,0),flat=interiorLayout(*plan,1);
        const auto count=[](const InteriorLayout& rooms,RoomUse use) {
            return std::count_if(rooms.rooms.begin(),rooms.rooms.end(),[&](const auto& a){return a.use==use;});
        };
        CHECK(count(sales,RoomUse::Sales)==1);
        CHECK(count(sales,RoomUse::Stock)==1);
        CHECK(count(flat,RoomUse::Sales)==0);
        CHECK(count(flat,RoomUse::Bedroom)>0);
        const auto item=stone::historic::trade(p.seed);
        emblems.insert(item.emblem);
        std::vector<Vertex> v;
        MeshBuilder m(v);
        std::size_t last=~std::size_t{};
        for (const int lod:{0,1}) {
            v.clear();
            stone::historic::shop(m,p,front,lod);
            mesh_checks::checkValid(v);
            REQUIRE(v.size()<last);
            peak=std::max(peak,v.size());
            last=v.size();
            int bad=0;
            for (const auto& a:v) {
                bad+=a.material==unsigned(Material::Glass) || a.windowId!=0;
                bad+=std::abs(a.pos.x-plan->door.x)<.72f && a.pos.y<2.43f;
                bad+=a.pos.z>p.box.max.y+1.18f || a.pos.z<p.box.max.y-.001f;
            }
            CHECK(bad==0);
        }
        // Seeded collision at a full pane and the matching open pane.
        if (shops>12) continue;
        const auto pane=front.frame.at(s.corner+bays.centre(0),1.44f,-.1f);
        const auto occupied=[&](glm::vec3 local) {
            const auto body=interiorShell(*plan,1).collision;
            const auto q=plan->world(local);
            const auto pos=glm::vec3(q.x-grid::cellOrigin(body.cell).x,q.y,q.z-grid::cellOrigin(body.cell).y);
            return std::any_of(body.boxes.begin(),body.boxes.end(),[&](const auto& box) {
                return glm::all(glm::lessThan(glm::abs(pos-box.centre),box.half));
            });
        };
        CHECK_FALSE(occupied(plan->door+glm::vec3(0,1.31f,-.1f)));
        CHECK(occupied(pane));
        REQUIRE(plan->breakWindow(plan->world(pane)));
        CHECK_FALSE(occupied(pane));
        CHECK_FALSE(plan->breakWindow(plan->world(pane)));
    }
    MESSAGE("Arched shops "<<shops<<" / 1200 sample sites. Largest sign and woodwork "<<peak<<" vertices");
    CHECK(shops>30);
    CHECK(shops<150);
    CHECK(shops*4<arched);
    CHECK(emblems.size()==4);
    CHECK(peak<1820);
}

TEST_CASE("historic: paired enamel corner plaques have a single road name on both sides and around bends") {
    using namespace gen;
    using namespace gen::stone::historic;
    using P=glm::dvec2;
    const P origin(-24918.,17811.);
    const P east(1.,0.),north(0.,1.);
    const P second=glm::normalize(P(.91,-.32));
    const P normal(-second.y,second.x);
    town::RoadNet net;
    net.roads.push_back({town::RoadKind::Street,5.08,1.45,3,false,
                         {origin-east*120.,origin,origin+second*120.}});
    const auto cross=origin-east*54.;
    net.roads.push_back({town::RoadKind::Street,5.08,1.45,3,false,{cross-north*42.,cross+north*42.}});
    town::RoadView streets;
    streets.roads={{&net.roads[1],16},{&net.roads[0],13}};
    const double gap=net.roads.front().halfCorridor();
    const auto a=cornerName(42,streets,origin-east*110.-north*gap,north,6.,2);
    const auto b=cornerName(42,streets,origin-east*110.+north*gap,-north,6.,8);
    const auto c=cornerName(42,streets,origin+second*111.-normal*gap,normal,6.,8);
    const auto d=cornerName(42,streets,origin-east*67.-north*gap,north,6.,8);
    REQUIRE(a);
    REQUIRE(b);
    REQUIRE(c);
    REQUIRE(d);
    CHECK_FALSE(a->right);
    CHECK(b->right);
    CHECK(c->right);
    CHECK(d->right);
    CHECK(a->text==b->text);
    CHECK(a->text==c->text);
    CHECK(a->text==d->text);
    CHECK(a->paint.tint==c->paint.tint);
    CHECK_FALSE(cornerName(42,streets,origin-east*92.-north*gap,north,6.,0));
    CHECK_FALSE(cornerName(42,streets,origin-east*67.-north*gap,north,6.,2));
    CHECK_FALSE(cornerName(42,streets,origin-east*67.-north*.5,north,6.,0));
    std::set<std::string_view> names;
    for (unsigned i=0;i<512;++i) {
        const auto name=streetName(291,i,false);
        names.insert(name.text);
    }
    CHECK(names.size()>=30);
    int missing=0;
    for (const auto word:names) for (char c:word)
        missing+=c!=' ' && lettering::glyph(c)==std::array<unsigned,7>{};
    CHECK(missing==0);
}

TEST_CASE("historic: party-wall treatment stops at occupied rooms across the cell edge") {
    using namespace gen;
    using namespace gen::stone::historic;
    Placement site;
    site.seed=638;
    site.type=BuildingType::Loft;
    site.stone=StoneHouse::Limestone;
    site.lot={{-6.1f,-7.f},{6.1f,7.f}};
    site.footprint=site.model().office.box;
    site.centre={249.9f,124.f};
    EndSpace end{{256.46f,124.f+site.footprint.centre().y},site.forward,site.footprint.size().y*.5f,site.seed};
    CHECK(end.clear({site},{}));
    auto next=site;
    ++next.seed;
    next.centre.x=6.1f;
    CHECK(end.clear({next},{}));
    CHECK_FALSE(end.clear({next},{256.f,0}));
    next.centre.x+=1.36f;
    CHECK(end.clear({next},{256.f,0}));
    next.forward={.7071068f,.7071068f};
    CHECK_FALSE(end.clear({next},{256.f,0}));
    std::size_t blankPeak=0,platePeak=0;
    for (unsigned i=0;i<32;++i) {
        site.seed=rng::hash(i,22);
        const auto model=site.model();
        const auto& p=model.office;
        const auto walls=footprintWalls(p.box.min,p.box.max,0);
        std::vector<Vertex> v;
        MeshBuilder m(v);
        for (int face:{1,3}) {
            v.clear();
            exposed(m,walls[face],p,face);
            mesh_checks::checkValid(v);
            int bad=0;
            for (const auto& a:v) {
                const auto& f=walls[face].frame;
                const auto delta=a.pos-f.origin;
                const auto x=glm::dot(delta,f.right),out=glm::dot(delta,f.out);
                bad+=x<0 || x>walls[face].width || out<0 || out>1.f;
                bad+=a.material==unsigned(Material::Glass);
            }
            CHECK(bad==0);
            blankPeak=std::max(blankPeak,v.size());
            v.clear();
            plaque(m,p,walls[0],streetName(731,site.seed,face==1));
            mesh_checks::checkValid(v);
            const auto trim=p.facade.groundHeight;
            for (const auto& a:v)
                bad+=a.pos.y<trim-.504f || a.pos.y>trim-.198f || a.pos.z>p.box.max.y+.151f;
            CHECK(bad==0);
            platePeak=std::max(platePeak,v.size());
        }
    }
    MESSAGE("Largest historic plaque "<<platePeak<<" vertices, exposed gable "<<blankPeak);
    CHECK(platePeak<690);
    CHECK(blankPeak<1950);
}

TEST_CASE("historic: the planetary mainland retains ordinary houses and flats over its arched shops") {
    const auto& plan=planOf(town::planet(42).front());
    int homes=0,shops=0;
    for (const auto& city:plan.metro().metros()) {
        const auto tile=plan.layout(town::layoutAt(city.centre));
        if (!tile) continue;
        std::vector<grid::CellCoord> cells;
        for (const auto& plot:tile->plots) {
            if (plot.hood<=0 || !town::stoneCoverage(tile->hoods[plot.hood],plot.centre)) continue;
            const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
            if (std::find(cells.begin(),cells.end(),cell)!=cells.end()) continue;
            cells.push_back(cell);
            for (const auto& site:gen::planCell(plan,cell)) {
                if (site.stone==gen::StoneHouse::None || site.rowFloors) continue;
                const auto room=gen::interiorPlan(site,grid::cellOrigin(cell));
                REQUIRE(room);
                CHECK(room->door.z==doctest::Approx(site.footprint.max.y));
                if (!site.model().office.shops) {
                    ++homes;
                    REQUIRE(room->use==gen::InteriorUse::House);
                    continue;
                }
                ++shops;
                REQUIRE(room->use==gen::InteriorUse::Shop);
                REQUIRE(room->floors.size()>1);
                const auto domestic=gen::interiorLayout(*room,1);
                CHECK(std::any_of(domestic.rooms.begin(),domestic.rooms.end(),[](const auto& r) {
                    return r.use==gen::RoomUse::Bedroom;
                }));
            }
        }
        if (shops && homes>=30) break;
    }
    MESSAGE("Planetary historical streets: "<<homes<<" ordinary houses and "<<shops<<" shop-houses");
    CHECK(shops>0);
    CHECK(homes>shops*3);
}

TEST_CASE("historic: the sign, stock behind the glass and tabletop goods describe one business") {
    using namespace gen;
    namespace trade=stone::historic;
    const auto decode=[](std::uint32_t id) {
        // window_display.glsl reads this byte after removing the presence bit.
        const auto room=(id>>1)&255u;
        return room>=252u ? 32u+room-252u : room&31u;
    };
    FacadeSpec ordinary;
    ordinary.ground=defaultWindow(WindowKind::Storefront);
    ordinary.groundOwn=true;
    for (unsigned room=0;room<256;++room) {
        const auto id=0x2ad1c001u|(room<<1);
        const auto safe=trade::stockId(id,ordinary,0);
        CHECK(decode(safe)==(room&31u));
        CHECK((safe&~0x100u)==(id&~0x100u));
    }
    std::array<int,4> found{};
    int largest=0;
    for (unsigned i=0;i<1200;++i) {
        Placement site;
        site.seed=rng::hash(i,0x5102);
        site.type=BuildingType::Loft;
        site.lot={{-6.1f,-7.f},{6.1f,7.f}};
        site.centre={127.f,127.f};
        site.stone=StoneHouse::Limestone;
        const auto p=site.model().office;
        if (!p.shops) continue;
        const auto merchant=trade::trade(p.seed);
        const unsigned n=unsigned(merchant.emblem);
        REQUIRE(n<found.size());
        if (found[n]++>=3) continue;
        CAPTURE(i);
        CAPTURE(merchant.title);
        const auto walls=footprintWalls(p.box.min,p.box.max,0);
        for (int lod:{0,1}) for (int face:{0,2}) {
            std::vector<Vertex> vertices;
            MeshBuilder m(vertices);
            buildFacade(m,walls[face],p.facade,face,lod);
            int glass=0,mismatches=0;
            for (const auto& v:vertices) {
                if (Material(v.material)!=Material::Glass || (v.windowId>>28)!=unsigned(Glass::Shop)) continue;
                ++glass;
                mismatches+=decode(v.windowId)!=32u+n || !(v.windowId&1u);
            }
            CHECK(glass>0);
            CHECK(mismatches==0);
        }
        Rng random(p.seed);
        int pieces=0;
        const auto stock=[&](float u,float v,float w,float d,float low,float high,Surface s) {
            ++pieces;
            CHECK(std::abs(u)+w<=.86f);
            CHECK(std::abs(v)+d<=.45f);
            CHECK(low>=.79f);
            CHECK(high-low>.012f);
            CHECK(high<=1.5f);
            CHECK(s.material!=Material::Glass);
        };
        trade::displayStock(merchant,stock,0.f,0.f,random);
        largest=std::max(largest,pieces);
        CHECK(pieces>=10);
        CHECK(pieces<48);
    }
    for (const int count:found) CHECK(count>=3);
    MESSAGE("Historic counters have at most "<<largest<<" loose goods and detail pieces");
}
