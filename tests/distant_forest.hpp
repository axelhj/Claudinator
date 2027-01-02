#pragma once

#include "camera.hpp"
#include <cstring>
#include "distant_draw.hpp"
#include "gen/distant_forest.hpp"
#include "gen/far_terrain.hpp"
#include "gen/forest.hpp"
#include "gen/grass.hpp"
#include "gen/tree_habitat.hpp"
#include "gen/terrain_mesh.hpp"
#include "panorama_view.hpp"
#include "mesh_checks.hpp"
#include "shared_plan.hpp"
#include "vertex_pack.hpp"

namespace treeline_tests {
using namespace gen::treeline;

TEST_CASE("distant forest: individual crowns keep stable positions and avoid roads, water and steep slopes") {
    const auto floor=[](glm::vec2 p)->std::optional<float>{
        if (p.y<256.f) return {};
        return 32.f+.027f*p.x+.071f*p.y;
    };
    Clearings clearings(2048.f);
    clearings.mark({900,-10},{935,2130});
    const auto make=[&](float density,float paving,const auto& height){
        std::vector<Vertex> out;
        add(out,42,{-2300,257},2048.f,clearings,[&](int,int,glm::vec2) {
            return Cover{density,paving};
        },height);
        return out;
    };
    const auto full=make(.88f,0.f,floor);
    REQUIRE(full.size()>6*9000);
    CHECK(full.size()<=6*kCandidates*kCandidates);
    CHECK(full.size()%6==0);
    mesh_checks::checkValid(full);
    const auto repeat=make(.88f,0.f,floor);
    REQUIRE(repeat.size()==full.size());
    CHECK(pack::indexedCell(full).vertices.size()==full.size()*2/3);
    int misplaced=0;
    for (std::size_t i=0;i<full.size();++i) {
        const auto& v=full[i];
        const auto p=glm::vec2(v.pos.x,v.pos.z);
        const auto y=floor(p);
        if (!y || (p.x>=900.f && p.x<=935.f) || std::abs(v.pos.y-std::max(0.f,v.uv.y)+.48f-*y)>.001f ||
            v.windowId!=kCrowns || v.pos!=repeat[i].pos || v.color!=repeat[i].color ||
            v.color.x<=0.f || v.color.x>=1.f) ++misplaced;
    }
    CHECK(misplaced==0);
    // Every trunk must land on the same origin as its full-detail
    // counterpart. Check at world scale before rounding down to floats.
    int shifted=0;
    for (std::size_t i=0;i<full.size();i+=6) {
        const auto a=full[i].pos, b=full[i+1].pos;
        const auto centre=glm::dvec2(a.x+b.x,a.z+b.z)*.5;
        const auto local=glm::ivec2(centre/double(gen::ForestSample::pitch));
        const auto cell=glm::ivec2(-2300,257)*256+local;
        gen::ForestSample site(42,cell);
        const auto expected=(glm::dvec2(local)+site.offset)*double(gen::ForestSample::pitch);
        if (site.chance>.85f || glm::distance(centre,expected)>.001 ||
            glm::distance(glm::vec2(a.x,a.z),glm::vec2(b.x,b.z))>11.51f) ++shifted;
    }
    CHECK(shifted==0);
    CHECK(make(.04f,0.f,floor).empty());
    CHECK(make(.88f,.8f,floor).empty());
    CHECK(make(.88f,0.f,[](glm::vec2){return std::optional<float>(-5.f);}).empty());
    auto terrace=make(.37f,0.f,[](glm::vec2){return std::optional<float>(880.f);});
    REQUIRE(terrace.size()>6*1000);
    CHECK(terrace.size()<full.size());
    CHECK(std::all_of(terrace.begin(),terrace.end(),[](const auto& v){
        return std::abs(v.uv.y)<20.5f*gen::upland::stature(880.f);
    }));
    CHECK(make(.88f,0.f,[](glm::vec2){return std::optional<float>(terrain::kAlpineGrassLimit);}).empty());
    CHECK(make(.88f,0.f,[](glm::vec2 p){return std::optional<float>(p.x);}).size()<full.size()/4);
}

TEST_CASE("distant forest: open pine stands and blade density thin before the alpine line") {
    using namespace gen::upland;
    const auto full=stands(860.,.2,.3,.2,0.);
    CHECK(full>.36);
    CHECK(full<.65);
    CHECK(stands(400.,.2,.3,.2,0.)==0.);
    CHECK(stands(860.,.2,-.25,.2,0.)==0.);
    CHECK(stands(860.,.2,.3,.2,1.)<full*.2);
    CHECK(stands(860.,.62,.3,.2,0.)<full*.5);
    CHECK(stands(860.,.8,.3,.2,0.)==0.);
    CHECK(stands(860.,.2,.3,-.4,0.)<full);
    CHECK(stands(1070.,.2,.3,.2,0.)<full*.5);
    CHECK(stands(terrain::kAlpineGrassLimit,.2,.3,.2,0.)==0.);
    CHECK(stature(900)<stature(685));
    CHECK(stature(600)==1.f);
    const auto blades=[](float h,float slope) {return tufts(h,slope,{slope,0});};
    CHECK(blades(80,.32f)==1.f);
    CHECK(blades(80,.33f)==0.f);
    CHECK(blades(850,.20f)==1.f);
    CHECK(blades(850,.32f)>blades(850,.36f));
    CHECK(blades(850,.36f)>blades(850,.44f));
    CHECK(blades(850,.44f)>0.f);
    CHECK(blades(850,.5f)==0.f);
    CHECK(blades(1100,.22f)<.5f);
    CHECK(blades(terrain::kAlpineGrassLimit,.22f)==0.f);
}

TEST_CASE("distant forest: the grassy shelf has live pine roots, tufts and distant crowns" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto target=views::panorama({"treeline-shelf",{},{}},plan).target;
    const auto at=glm::dvec2(target.x,target.z);
    const auto base=grid::cellAt(at.x,at.y);
    CAPTURE(at.x);
    CAPTURE(at.y);
    REQUIRE(plan.island().ground(at)>810.);
    int pines=0,trees=0,steep=0;
    gen::TerrainProbe surface(plan.island());
    double above=0.,below=0.;
    int best=0;
    auto site=base;
    for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i) {
        const grid::CellCoord cell{base.x+i,base.z+j};
        std::vector<gen::Plant> close,outer;
        gen::addForest(close,plan,cell,0);
        gen::addForest(outer,plan,cell,2);
        int count=0;
        for (const auto& t:outer) if (gen::hasImpostor(t.model) && t.pos.y>810.f) {
            ++count;
            ++trees;
            pines+=gen::isPineModel(t.model);
            const auto root=grid::cellOrigin(cell)+glm::dvec2(t.pos.x,t.pos.z);
            const double error=t.pos.y-surface.height(root);
            above=std::max(above,error);
            below=std::max(below,-error);
            CHECK(t.pos.y<terrain::kAlpineGrassLimit);
            CHECK(std::any_of(close.begin(),close.end(),[&](const auto& p) {
                return t.pos==p.pos && t.model==p.model && t.scale==p.scale;
            }));
        }
        if (count>best) best=count,site=cell;
    }
    std::vector<gen::Plant> grass;
    gen::addGrass(grass,plan,site,{},{});
    for (const auto& t:grass) if (gen::plantedGrass(t.model) && t.pos.y>810.f) {
        const float grade=std::max(std::abs(float(t.pitch)),std::abs(float(t.roll)));
        if (grade>.32f) ++steep;
        if (grade>=.5f || t.pos.y>=terrain::kAlpineGrassLimit) FAIL("Upland blade beyond grade or altitude limit");
    }
    const auto tile=glm::ivec2(glm::floor(at/world::kFarTile[0]));
    const auto far=world::farTerrain(plan,{0,tile.x,tile.y});
    const auto crowns=std::count_if(far.begin(),far.end(),[](const auto& v){
        return v.windowId==kCrowns && v.uv.y<0 && v.pos.y>810.f;
    });
    MESSAGE(pines<<" pines among "<<trees<<" trees, "<<steep<<" steep grass tufts, "<<crowns/3<<" distant crowns");
    CHECK(above<.002);
    CHECK(below<.002);
    CHECK(trees>=20);
    CHECK(pines>.6*trees);
    CHECK(steep>20);
    CHECK(crowns>0);
}

TEST_CASE("distant forest: rotating strips retain their planted axis and face the viewer") {
    std::vector<Vertex> mesh;
    strip(mesh,{37,80},18,{42,88},19,16,glm::vec3(.5f));
    REQUIRE(mesh.size()==6);
    for (auto& v:mesh) v=pack::unpack(pack::vertex(v));
    for (auto view:{glm::vec2{0,1},{0,-1},{1,0},{-1,0}}) {
        const auto vertex=[&](const Vertex& v) {
            const auto root=glm::vec2(v.pos.x,v.pos.z)-glm::vec2(v.normal.z,-v.normal.x)*v.uv.x;
            CHECK(glm::distance(root,glm::vec2(39.5f,84.f))<.015f);
            const auto xz=root+glm::vec2(view.y,-view.x)*v.uv.x;
            CHECK(std::abs(v.uv.y)==16.f);
            return glm::vec3(xz.x,v.pos.y,xz.y);
        };
        for (int i:{0,3}) {
            const auto a=vertex(mesh[i]),b=vertex(mesh[i+1]),c=vertex(mesh[i+2]);
            CHECK(glm::dot(glm::cross(b-a,c-a),glm::vec3(view.x,0,view.y))>0.f);
        }
    }
}

TEST_CASE("distant forest: the packed atlas species and proportions match the source mesh") {
    gen::Stands stands;
    std::array<bool,gen::kFirstBush> seen{};
    for (int i=0;i<600;++i) {
        const glm::ivec2 square{i*23,18};
        gen::ForestSample site(42,square);
        const auto card=temperateCard(nullptr,stands,42,square,site.offset,i%2 ? 40.f : 200.f,.55f,site.random);
        Vertex v{};
        v.color=card.stand;
        v.normal={0,0,1};
        const auto packed=pack::unpack(pack::vertex(v));
        const int index=int(packed.color.x*gen::kFirstBush);
        REQUIRE(index>=0);
        REQUIRE(index<gen::kFirstBush);
        CHECK(index==int(card.stand.x*gen::kFirstBush));
        const auto model=gen::Model(index);
        CHECK(card.radius/card.height==doctest::Approx(gen::crownRadius(model)*gen::matureScale(model,1.f)));
        seen[index]=true;
    }
    for (int i=int(gen::Model::SilverBirch);i<=int(gen::Model::Cypress);++i)
        if (i!=int(gen::Model::Willow)) CHECK(seen[i]);
}

TEST_CASE("distant forest: distant roots remain a subset across tile changes") {
    int mismatch=0;
    for (int z=-90;z<=90;++z) for (int x=-90;x<=90;++x) {
        const auto patch=glm::ivec2(x,z);
        const auto square=rootSquare(42,patch,true);
        const auto local=square-patch*8;
        if (local.x<0 || local.x>=8 || local.y<0 || local.y>=8 ||
            square!=rootSquare(42,patch*4+local/2,false)) ++mismatch;
    }
    CHECK(mismatch==0);
}

TEST_CASE("distant forest: removing out-of-range trees keeps roads, other leaves and translucent surfaces") {
    std::vector<Vertex> mesh(9);
    for (int i=0;i<9;++i) {
        mesh[i].normal={0,1,0};
        mesh[i].material=std::uint32_t(i<3 ? Material::Ground : i<6 ? Material::Leaves : Material::CarGlass);
    }
    strip(mesh,{0,0},34,{4,0},34,16,glm::vec3(.5f));
    const auto packed=pack::indexedCell(mesh);
    REQUIRE(packed.translucentOffset==12);
    REQUIRE(crownCount(packed)==6);
    const cull::Aabb close{glm::vec3(0),glm::vec3(2048,450,2048)};
    CHECK_FALSE(inRange(close,{0,0,0}));
    CHECK(inRange(close,{0,0,0},.5f));
    CHECK(inRange(close,{-1300,0,0}));
    CHECK(inRange({glm::vec3(0),glm::vec3(500)},{19500,0,0}));
    CHECK_FALSE(inRange({glm::vec3(0),glm::vec3(500)},{19550,0,0}));
    for (unsigned first=0;first<15;first+=3) for (unsigned end=first;end<=15;end+=3) {
        std::vector<unsigned> seen;
        auto count=withoutCrowns(first,end,12,6,[&](unsigned at,unsigned n){
            for (unsigned i=0;i<n;++i) seen.push_back(at+i);
        });
        CHECK(count==seen.size());
        std::vector<unsigned> expected;
        for (auto i=first;i<end;++i) if (i<6 || i>=12) expected.push_back(i);
        CHECK(seen==expected);
    }
}

TEST_CASE("distant forest: the camera shares the streamed horizon through cruise") {
    Camera camera;
    CHECK(camera.far()==Camera::kFar);
    float previous=camera.far();
    for (int h=0;h<12000;h+=50) {
        camera.pos.y=float(h);
        CHECK(camera.far()>=world::flightHorizon(h));
        CHECK(camera.far()>=previous);
        previous=camera.far();
    }
    camera.pos.y=7100.f;
    const auto clip=camera.proj(16.f/9.f)*glm::vec4(0.f,-7100.f,-100000.f,1.f);
    CHECK(clip.z>0.f);
    CHECK(clip.z<clip.w);
}

TEST_CASE("distant forest: wooded slopes hand over to the horizon surface" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto p=plan.island().mainCentre()-plan.island().beachDir()*215000.;
    for (int level:{0,1,2}) {
        const auto cell=glm::ivec2(glm::floor(p/world::kFarTile[level]));
        const auto mesh=world::farTerrain(plan,{level,cell.x,cell.y});
        auto count=std::count_if(mesh.begin(),mesh.end(),[](auto& v){return v.windowId==kCrowns;});
        const auto trees=std::count_if(mesh.begin(),mesh.end(),[](auto& v) {
            return v.material==std::uint32_t(Material::Ground) && v.uv.x>.25f;
        });
        CAPTURE(level);
        CHECK(trees>100);
        if (level==0) {
            const auto corner=glm::dvec2(cell)*world::kFarTile[level];
            const auto base=grid::cellAt(corner.x,corner.y);
            constexpr int side=2048/gen::ForestSample::pitch;
            std::vector<std::vector<glm::vec2>> actual(side*side);
            const auto index=[](glm::vec2 at) {
                const auto ix=glm::clamp(glm::ivec2(at/float(gen::ForestSample::pitch)),
                                         glm::ivec2(0),glm::ivec2(side-1));
                return ix.x+ix.y*side;
            };
            for (int j=0;j<8;++j) for (int i=0;i<8;++i) {
                const grid::CellCoord c{base.x+i,base.z+j};
                const auto delta=glm::vec2(grid::cellOrigin(c)-corner);
                std::vector<gen::Plant> plants;
                gen::addForest(plants,plan,c,2);
                for (const auto& t:plants) if (gen::hasImpostor(t.model)) {
                    const auto root=delta+glm::vec2(t.pos.x,t.pos.z);
                    actual[index(root)].push_back(root);
                }
            }
            int anchored=0;
            for (std::size_t k=0;k+5<mesh.size();k+=3) {
                if (mesh[k].windowId!=kCrowns) continue;
                const auto v=(mesh[k].pos+mesh[k+1].pos)*.5f;
                const auto at=glm::vec2(v.x,v.z);
                const auto& roots=actual[index(at)];
                anchored+=std::any_of(roots.begin(),roots.end(),[&](auto root){return glm::distance(at,root)<.001f;});
                k+=3;
            }
            MESSAGE(anchored<<" of "<<count/6<<" silhouettes match a live trunk within 1 mm");
            CHECK(anchored>.8*(count/6));
        }
        if (level==1) {
            const auto distant=world::farTerrain(plan,{level,cell.x,cell.y,false});
            REQUIRE(distant.size()+count==mesh.size());
            const auto full=pack::vertices(mesh),reduced=pack::vertices(distant);
            CHECK(std::memcmp(full.data(),reduced.data(),reduced.size()*sizeof(PackedVertex))==0);
        }
        if (level==2) CHECK(count==0);
        else {
            CHECK(count>=6*24);
            CHECK(count<=6*kCandidates*kCandidates);
            MESSAGE("LOD "<<level<<", "<<count/6<<" individual treetops, "<<trees<<" forest ground vertices");
        }
    }
}

}
