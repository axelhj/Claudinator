#pragma once

#include "city_mix.hpp"
#include "gen/cell.hpp"
#include "gen/tower_style.hpp"
#include "gen/brownfield.hpp"
#include "province_survey.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <cstdlib>
#include <iostream>

TEST_CASE("districts: report actual starter city composition") {
    if (!std::getenv("TOWN_CITY_REPORT")) return;
    const town::Plan plan(town::province::startingArea(town::planet(42).front()));
    const auto& layout=plan.metro();
    const auto home=plan.startCentre();
    auto nearest=std::size_t{};
    double best=1.e12;
    for (std::size_t i=0;i<layout.metros().size();++i) {
        const auto d=glm::distance(layout.metros()[i].centre,home);
        if (d>=best) continue;
        nearest=i;
        best=d;
    }
    REQUIRE(nearest<layout.metros().size());
    const auto& m=layout.metros()[nearest];
    std::cerr << "city #" << nearest << ", population " << m.population << ", centres " << m.centres.size()
              << ", radius " << m.radius << ", centre " << m.centre.x << ' ' << m.centre.y
              << ", start " << home.x << ' ' << home.y << '\n';
    struct Mix {
        int tiles=0,parcels=0,buildings=0,towers=0,offices=0,lofts=0,apartments=0,homes=0,works=0,idle=0;
        void add(const gen::Placement& p) {
            using B=gen::BuildingType;
            ++buildings;
            towers+=p.type==B::HighRise;
            offices+=p.type==B::Office;
            lofts+=p.type==B::Loft;
            apartments+=p.apartments>0;
            homes+=p.type==B::Villa || p.type==B::Victorian || p.type==B::RowHouse;
            works+=p.type==B::Warehouse || p.type==B::Flex;
        }
        void print(int use) const {
            std::cerr << use << " tiles " << tiles << " plots " << parcels << " built " << buildings
                      << " towers " << towers << " offices " << offices << " lofts " << lofts << " apartments "
                      << apartments << " homes " << homes << " warehouses " << works << " idle " << idle << '\n';
        }
    };
    constexpr int n=town::kCellsPerLayoutSide;
    std::array<Mix,int(town::District::Count)> mix{};
    Mix total;
    std::array<int,8> styles{},tall{};
    for (const auto& [key,d]:layout.districts()) if (d.metro==nearest) {
        auto& sample=mix[int(d.use)];
        ++sample.tiles;
        ++total.tiles;
        const auto t=plan.layout(d.cell);
        if (!t) continue;
        sample.parcels+=int(t->plots.size());
        total.parcels+=int(t->plots.size());
        for (int z=0;z<n;++z) for (int x=0;x<n;++x) {
            const grid::CellCoord cell{d.cell.x*n+x,d.cell.y*n+z};
            const auto sites=gen::planCell(plan,cell);
            if (d.use==town::District::Industrial) {
                const auto plots=plan.plotsAt(cell);
                for (const auto& ref:plots.plots)
                    if (gen::brownfield::vacant(ref,sites)) ++sample.idle,++total.idle;
            }
            for (const auto& p:sites) {
                if (p.plot>=-1) continue;
                sample.add(p);
                total.add(p);
                if (p.type==gen::BuildingType::HighRise) {
                    const auto model=p.model().highRise;
                    const auto index=std::size_t(gen::towers::style(model));
                    ++styles[index];
                    tall[index]+=model.floors>=16;
                }
            }
        }
        if (total.tiles%10==0) std::cerr << "surveyed " << total.tiles << " districts\n";
    }
    for (int i=0;i<int(mix.size());++i) if (mix[i].tiles) mix[i].print(i);
    total.print(-1);
    constexpr const char* names[]{"Classic","Deco","Sail","Arcade","Truss","Pagoda","Lantern","Twins"};
    for (std::size_t i=0;i<styles.size();++i)
        std::cerr << names[i] << " offices " << styles[i] << " including " << tall[i] << " tall\n";
}

TEST_CASE("districts: entire cities can specialise or omit individual business and industrial quarters") {
    using namespace town;
    using D=District;
    int noShops=0,noMidtown=0,noIndustry=0,homesOnly=0,all=0;
    double smallest=1.e6,largest=0.;
    for (std::uint64_t id=1;id<=128;++id) {
        const CityMix c(id,285000);
        smallest=std::min(smallest,c.scale);
        largest=std::max(largest,c.scale);
        bool works=false,shops=false,offices=false,flats=false,homes=false;
        for (int i=0;i<48;++i) for (int j=1;j<=20;++j) {
            const auto key=rng::hash(id,i,j);
            const auto type=c.use(.05*j,i*.1309,key,.04);
            works|=type==D::Industrial;
            shops|=type==D::Commercial;
            offices|=type==D::Midtown;
            flats|=type==D::InnerResidential;
            homes|=type==D::Suburb;
        }
        noShops+=!shops;
        noMidtown+=!offices;
        noIndustry+=!works;
        homesOnly+=!shops && !offices;
        all+=works && shops && offices;
        CHECK(works==c.industry);
        CHECK(shops==c.shops);
        CHECK(offices==c.midtown);
        CHECK(flats);
        CHECK(homes);
    }
    CHECK(largest>smallest*1.17);
    CHECK(noShops>0);
    CHECK(noMidtown>0);
    CHECK(noIndustry>0);
    CHECK(homesOnly>0);
    CHECK(all>0);
}

TEST_CASE("districts: starter city reserves its core for towers, housing belts and working outskirts") {
    using namespace town;
    using D=District;
    const Plan plan(province::startingArea(planet(42).front()));
    const auto& layout=plan.metro();
    const auto* core=layout.tile(layoutAt(plan.startCentre()));
    REQUIRE(core);
    const auto& metro=layout.metros()[core->metro];
    CHECK(metro.radius<12600.);
    CHECK(metro.centres.size()<=2);
    int works=0,business=0,flats=0,homes=0;
    for (const auto& [key,tile]:layout.districts()) {
        if (tile.metro!=core->metro) continue;
        const auto use=tile.use;
        business+=use==D::Commercial || use==D::Downtown || use==D::Midtown;
        flats+=use==D::InnerResidential;
        homes+=use==D::Suburb || use==D::Upscale;
        works+=use==D::Industrial;
        if (use==D::Industrial)
            CHECK(glm::distance(layoutCentre(tile.cell),metro.centre)>metro.radius*.42);
    }
    CHECK(business>0);
    CHECK(works>business);
    CHECK(flats>business);
    CHECK(homes>flats);
}

TEST_CASE("districts: disused factory slabs stay in their own empty lots") {
    town::Neighbourhood hood;
    hood.density=.43f;
    town::Plot p;
    p.centre={128.4,103.3};
    p.front={.6,.8};
    p.zone=grid::Zone::Industrial;
    p.size={15.3,96.};
    const town::PlotRef ref{&p,&hood,-4};
    gen::Placement used;
    used.plot=ref.index;
    CHECK(gen::brownfield::vacant(ref,{}));
    CHECK_FALSE(gen::brownfield::vacant(ref,std::array{used}));
    p.park=true;
    CHECK_FALSE(gen::brownfield::vacant(ref,{}));
    p.park=false;
    const auto at=[](float x,float z) {
        Vertex a{};
        a.normal={0,1,0};
        a.pos={x,.013f*z,z};
        return a;
    };
    const std::vector v{at(0,0),at(0,256),at(256,0),at(256,0),at(0,256),at(256,256)};
    gen::TerrainSurface ground(v,1,256.);
    ground.quadOffsets={0,v.size()};
    for (int i=0;i<8;++i) {
        p.seed=i;
        p.size={15.3+i*8.,96.-i*10.};
        for (int lod:{0,1}) {
            std::vector<Vertex> mesh;
            gen::brownfield::draw(mesh,ground,{},p,lod);
            REQUIRE(!mesh.empty());
            CHECK(mesh.size()<240);
            for (const auto& a:mesh) {
                const auto d=glm::dvec2(a.pos.x,a.pos.z)-p.centre;
                CHECK(std::abs(glm::dot(d,p.front))<p.size.y*.5);
                CHECK(std::abs(glm::dot(d,p.right()))<p.size.x*.5);
                CHECK(a.pos.y>.013f*a.pos.z);
                CHECK(a.pos.y<.013f*a.pos.z+.102f);
            }
        }
    }
}
