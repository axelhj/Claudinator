#pragma once

#include "gen/river_surface.hpp"
#include "map_image.hpp"
#include "province_survey.hpp"
#include "swimming.hpp"

#include <doctest.h>
#include <unordered_set>

namespace stream_survey {
TEST_CASE("distant rivers simplify interior reaches and keep the fine shore at tile edges") {
    const auto mesh=[](double x,double size) {
        const terrain::Watershed channel({{12,{{x,520.},18.,7.},{{x+288.,520.},17.,9.}}});
        std::vector<Vertex> out;
        gen::addRiverSurface(out,channel,{0.,0.},size);
        return out;
    };
    const auto far=mesh(580.,8192.);
    REQUIRE_FALSE(far.empty());
    CHECK(far.size()*2<mesh(580.,2048.).size());
    for (const auto& v:far)
        CHECK(v.pos.y==doctest::Approx(18.f-std::max(0.f,v.pos.x-580.f)/288.f));
    const auto edge=mesh(-100.,8192.),near=mesh(-100.,2048.);
    REQUIRE_FALSE(edge.empty());
    REQUIRE(edge.size()==near.size());
    for (std::size_t k=0;k<edge.size();++k) {
        CHECK(edge[k].pos==near[k].pos);
        CHECK(edge[k].uv==near[k].uv);
    }
}

TEST_CASE("small streams: distant ribbons cover slopes with fewer triangles than close water") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2 p){return 52.-.06*p.x+.02*p.y;});
    const terrain::RiverPoint turn{{423.,457.},32.,2.2};
    const terrain::Watershed water({{1,{{382.,451.},34.,1.1},turn,terrain::Watercourse::Stream},
                                     {2,turn,{{461.,477.},30.,2.6},terrain::Watercourse::Stream}});
    std::vector<Vertex> ground,close,far;
    gen::TerrainSurface mesh(ground,32,2048.);
    gen::addTerrainPatch(ground,land,{0,0},2048.,32,60.f,0.,nullptr,false,&mesh);
    gen::addRiverSurface(close,water,{0,0},2048.,true);
    gen::addRiverSurface(far,water,{0,0},2048.,false,&mesh);
    REQUIRE_FALSE(far.empty());
    CHECK(far.size()<close.size());
    for (const auto& v:far) {
        const auto h=land.ground({v.pos.x,v.pos.z});
        CHECK(v.pos.y==doctest::Approx(h+.11));
        CHECK(v.material==std::uint32_t(Material::LakeWater));
    }
}

// Read the actual refined triangles inside a drape bin. Checking
// Island::ground alone would miss the coarse mesh crossing the water.
inline double meshHeight(const gen::TerrainSurface& surface,glm::dvec2 p) {
    const auto index=glm::ivec2(glm::clamp(glm::floor(p/surface.step),0.,double(surface.n-1)));
    const int q=index.y*surface.n+index.x;
    const auto at=[&](auto k) {
        const auto v=surface.vertices[k].pos;
        return glm::dvec2(v.x,v.z);
    };
    for (auto k=surface.quadOffsets[q];k<surface.quadOffsets[q+1];k+=3) {
        const auto a=at(k),b=at(k+1),c=at(k+2);
        const auto area=gen::drape::cross(b-a,c-a);
        if (std::abs(area)<1.e-7) continue;
        const double u=gen::drape::cross(p-a,c-a)/area,v=gen::drape::cross(b-a,p-a)/area;
        if (std::min({u,v,1.-u-v})< -1.e-6) continue;
        return (1.-u-v)*surface.vertices[k].pos.y+u*surface.vertices[k+1].pos.y+v*surface.vertices[k+2].pos.y;
    }
    return 1.e9;
}

TEST_CASE("small streams: the seed 42 village brook is open across cells and visible only on local maps") {
    const glm::dvec2 village(-3752565.,3875292.);
    const town::Plan plan(town::province::around(town::planet(42).front(),village));
    const auto reaches=plan.island().watershed().reaches();
    double best=1500.;
    std::size_t nearest=reaches.size();
    for (std::size_t i=0;i<reaches.size();++i) {
        const auto& r=reaches[i];
        if (r.kind!=terrain::Watercourse::Stream || glm::distance(r.from.position,r.to.position)>=100.) continue;
        const auto distance=glm::distance(village,(r.from.position+r.to.position)*.5);
        if (distance<best) best=distance,nearest=i;
    }
    REQUIRE(nearest<reaches.size());
    const auto p=(reaches[nearest].from.position+reaches[nearest].to.position)*.5;
    const auto blue=[&](double texel) {
        constexpr int n=17;
        const auto map=town::mapImage(plan,n,.5*n*texel,p);
        int pixels=0;
        for (int j=7;j<=9;++j) for (int i=7;i<=9;++i) {
            const int k=4*(n*j+i);
            pixels+=map[k]==48 && map[k+1]==135 && map[k+2]==176;
        }
        return pixels;
    };
    CHECK(blue(8.)>=4);
    CHECK(blue(64.)==0);
    auto first=nearest,last=nearest;
    while (first && reaches[first-1].to.position==reaches[first].from.position) --first;
    while (last+1<reaches.size() && reaches[last].to.position==reaches[last+1].from.position) ++last;
    for (int lod:{0,1,2}) {
        std::vector<Vertex> ground;
        gen::TerrainSurface surface(ground,32,grid::kCellSize);
        grid::CellCoord cell{};
        double clearance=1.e9;
        int cells=0;
        for (std::size_t i=first;i<=last;++i) {
            const auto& r=reaches[i];
            for (int j=0;j<=96;++j) {
                const double t=double(j)/96.;
                const auto pt=glm::mix(r.from.position,r.to.position,t);
                const auto next=grid::cellAt(pt.x,pt.y);
                if (ground.empty() || cell!=next) {
                    ground.clear();
                    surface.quadOffsets.clear();
                    cell=next;
                    ++cells;
                    gen::addCellTerrain(ground,plan,cell,lod,nullptr,surface,nullptr);
                    REQUIRE_FALSE(surface.quadOffsets.empty());
                }
                const auto bed=meshHeight(surface,pt-grid::cellOrigin(cell));
                clearance=std::min(clearance,glm::mix(r.from.surface,r.to.surface,t)-bed);
            }
        }
        MESSAGE("LOD ",lod,", ",cells," cells, least water above bed ",clearance);
        CHECK(clearance>.05);
    }
}

inline void check(const town::Plan& plan) {
    const auto& land=plan.island();
    const auto& water=land.watershed();
    std::unordered_set<std::uint64_t> ids;
    glm::dvec2 last(1e9), example{};
    int streams=0,pools=0,low=0,high=0,near=0;
    double length=0., narrow=100.,wide=0.;
    const auto reaches=water.reaches();
    for (std::size_t i=0;i<reaches.size();++i) {
        const auto& r=reaches[i];
        if (r.kind!=terrain::Watercourse::Stream) continue;
        const auto mid=glm::mix(r.from.position,r.to.position,.5);
        const auto hit=water.sample(mid);
        CAPTURE(mid.x);
        CAPTURE(mid.y);
        REQUIRE(hit);
        CHECK(hit->kind==terrain::Watercourse::Stream);
        CHECK(ids.insert(r.id).second);
        CHECK(hit->signedBankDistance<-3.);
        CHECK(plan.waterReserved(mid));
        CHECK(r.from.surface>r.to.surface);
        CHECK(glm::length(mid)<500000.);
        CHECK(land.ground(mid)==doctest::Approx(hit->surface-hit->depth).epsilon(.0001));
        CHECK_FALSE(land.ponds().at(mid,16.));
        if (last!=r.from.position) {
            ++streams;
            low+=r.from.surface<100.;
            high+=r.from.surface>100.;
            near+=glm::length(mid)<100000.;
            example=mid;
        } else {
            CHECK(water.bankOffset(i-1,1.)==water.bankOffset(i,0.));
        }
        narrow=std::min(narrow,r.from.halfWidth);
        wide=std::max(wide,r.to.halfWidth);
        length+=glm::distance(r.from.position,r.to.position);
        last=r.to.position;
        if (i+1==reaches.size() || reaches[i+1].from.position!=last) {
            pools+=phys::swimSurface(land,last,0).has_value();
            CHECK(r.to.halfWidth>=7.);
        }
    }
    MESSAGE("woodland streams ",streams,", ",length*.001," km, ",near," within 100 km, ",
            low," lower, ",high," upland, ",pools," swimmable pools, widths ",2.*narrow," to ",2.*wide);
    REQUIRE(streams>20);
    CHECK(near>0);
    CHECK(low>0);
    CHECK(high>0);
    CHECK(pools==streams);
    CHECK(length/streams>580.);
    const auto image=town::mapImage(plan,64,96.,example);
    constexpr int pixel=(32*64+32)*4;
    CHECK(image[pixel+2]>image[pixel+1]);
    CHECK(image[pixel+1]>image[pixel]);

    const terrain::Watershed shortRun({{81,{{23,35},19.,4.5},{{65,35},18.,8.},terrain::Watercourse::Stream}});
    std::vector<Vertex> mesh;
    gen::addRiverSurface(mesh,shortRun,{0,0},256.,true);
    CHECK(std::any_of(mesh.begin(),mesh.end(),[](auto v){return v.pos.x<20.f && v.pos.y==19.f;}));
    CHECK(std::any_of(mesh.begin(),mesh.end(),[](auto v){return v.pos.x>71.f && v.pos.y==18.f;}));
}
}
