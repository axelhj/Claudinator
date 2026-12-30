#pragma once

#include "district_shapes.hpp"
#include "gen/parcel_alley.hpp"

TEST_CASE("winding: district identity and cellar reservations are independent") {
    using namespace town;
    Neighbourhood hood;
    hood.borough=true;
    int cities=0,straight=0,curved=0,normal=0,small=0,tight=0;
    for (int i=0;i<200;++i) {
        Metro metro{};
        metro.centre=layoutCentre({-5192+i*31,4057+i});
        const bool winding=blocks::windingCity(metro);
        cities+=winding;
        metro.centre+=glm::dvec2(-370.,447.);
        CHECK(blocks::windingCity(metro)==winding);
        for (int j=0;j<96;++j) {
            Plot p;
            p.seed=rng::hash(42,i,j);
            const auto key=rng::hash(p.seed,0xF061);
            const auto original=blocks::courtPlan(hood,p,key,true,winding);
            const auto expected=(key/53)%32;
            CHECK((original.tilt>=16)==(expected>=16));
            if (expected>=16) CHECK(original.tilt==expected);
            const auto extra=blocks::courtPlan(hood,p,key,false,winding);
            CHECK(extra.tilt<16);
            if (!j) {
                auto shifted=hood;
                shifted.borough=false;
                const auto before=blocks::courtPlan(shifted,p,key,false,winding);
                shifted.town=i+1;
                CHECK(int(blocks::courtPlan(shifted,p,key,false,winding).tilt)==int(before.tilt));
            }
            if (!extra.winding()) { ++straight; continue; }
            CHECK(winding);
            ++curved;
            const auto width=gen::parcel::alleyWidth(extra);
            if (width>=2.f) ++normal;
            else if (width>=1.5f) ++small;
            else ++tight;
        }
    }
    CAPTURE(cities);
    CHECK(cities>70);
    CHECK(cities<130);
    CHECK(straight>curved);
    CHECK(normal>.8*curved);
    CHECK(small>.05*curved);
    CHECK(tight>.02*curved);
    CHECK(tight<.07*curved);
}

TEST_CASE("winding: both rear walls sweep through the same five stations with a clear throat") {
    using namespace gen;
    float smallest=1.e6f,widest=0.f;
    for (int tilt=7;tilt<=13;++tilt) for (double width:{22.,28.,35.}) {
        CAPTURE(tilt);
        CAPTURE(width);
        auto lot=service_checks::example(tilt).lot;
        lot.size={width,width>26. ? 38. : 28.8};
        const town::Neighbourhood hood;
        const town::PlotRef parent{&lot,&hood,-2};
        const auto a=parcel::wing(parent,{},true),b=parcel::wing(parent,{},false);
        REQUIRE(a.outline.sides()==7);
        REQUIRE(b.outline.sides()==7);
        const parcel::Bend bend(a,b);
        const auto path=crowd::service::path(lot,1,a,b);
        REQUIRE(path.size()==15);
        const auto widthAtCentre=parcel::alleyWidth(a.outline);
        CHECK(widthAtCentre==doctest::Approx(bend.rows[2].width()));
        const auto swing=bend.rows[0].centre().y-bend.rows[2].centre().y;
        CHECK(std::abs(swing)>1.2f);
        CHECK((swing>0)==bool(tilt&1));
        for (unsigned i=0;i<bend.rows.size();++i) {
            const auto& row=bend.rows[i];
            const auto pt=row.centre();
            CHECK(pt.y==doctest::Approx(bend.middle(pt.x)));
            CHECK(bend.wall(row.north.x,true)==doctest::Approx(row.north.y));
            CHECK(bend.wall(row.south.x,false)==doctest::Approx(row.south.y));
            CHECK(glm::length(path[5+i]-lot.centre-lot.right()*double(pt.x)-lot.front*double(pt.y))<1.e-5);
            CHECK(row.width()==doctest::Approx(bend.rows[4-i].width()));
            if (i<2) CHECK(row.width()>bend.rows[i+1].width());
        }
        smallest=std::min(smallest,widthAtCentre);
        widest=std::max(widest,bend.rows.front().width());
    }
    MESSAGE("Throat ",smallest," m, widest opening ",widest," m");
    CHECK(smallest>=1.f);
    CHECK(smallest<1.10f);
    CHECK(widest>4.7f);
    CHECK(widest<6.45f);
}

TEST_CASE("winding: occupied angled masonry keeps glass breakable along every bay") {
    using namespace gen;
    std::size_t peak[2]{};
    float closest=1000.f;
    for (int tilt=7;tilt<=13;++tilt) {
        CAPTURE(tilt);
        const auto r=service_checks::example(tilt);
        const parcel::Bend bend(r.a,r.b);
        for (const auto* p:{&r.a,&r.b}) {
            const auto building=p->model();
            const auto& office=building.office;
            const auto& f=office.facade;
            auto avenue=*p;
            avenue.mediterranean=avenue.avenue=true;
            const auto french=avenue.model().office.facade;
            CHECK(french.frenchBalconies);
            CHECK(french.a.height>2.2f);
            CHECK(french.a.sill<.3f);
            const auto walls=parcel::walls(p->footprint,p->outline,0);
            auto room=interiorPlan(*p,{1965437.,-1041528.});
            REQUIRE(room);
            std::vector<Vertex> mesh;
            MeshBuilder m(mesh);
            const float hand=p==&r.a ? 1.f : -1.f;
            for (int face=2;face<=5;++face) {
                CAPTURE(face);
                REQUIRE(parcel::service(p->outline,face));
                const auto& wall=walls[face];
                const auto& [frame,width]=wall;
                const auto edge=std::min(f.corner,.25f*width);
                const auto bays=repeatAlong(width-2.f*edge,f.bay);
                const auto pane=parcel::servicePane(p->outline);
                for (int i=0;i<bays.count;++i) {
                    const auto x=edge+bays.centre(i);
                    const auto seed=frame.at(x,pane.sill+pane.height*.5f,-.09f);
                    REQUIRE(room->breakWindow(room->world(seed)));
                    REQUIRE_FALSE(room->broken.empty());
                    CHECK(room->broken.back().face==face);
                }
                for (int lod=0;lod<3;++lod) {
                    mesh.clear();
                    parcel::alley::rear(m,wall,office,lod,face);
                    if (lod==2) { CHECK(mesh.empty());continue; }
                    mesh_checks::checkValid(mesh);
                    peak[lod]=std::max(peak[lod],mesh.size()/3);
                    for (const auto& v:mesh) if (v.pos.y<2.1f) {
                        const float gap=std::abs(v.pos.z*hand-bend.middle(v.pos.x*hand));
                        closest=std::min(closest,gap);
                    }
                }
            }
        }
    }
    MESSAGE("Face fittings ",peak[0],"/",peak[1]," triangles, clearance ",closest," m");
    CHECK(peak[0]<850);
    CHECK(peak[1]<100);
    CHECK(closest>.491f);
}
