#include "gen/plants.hpp"
#include "gen/tree.hpp"
#include "gen/vegetation.hpp"
#include "gen/tree_habitat.hpp"
#include "gen/plant_parts.hpp"
#include "tree_detail.hpp"
#include "tree_batch.hpp"
#include <doctest.h>
#include <algorithm>
#include <utility>
#include <vector>

TEST_CASE("the tallest mature trees extend height and spread together at every detail level") {
    using namespace gen;
    CHECK(matureSize(28.f,35.f,0.f)==28.f);
    CHECK(matureSize(2.4f,3.f,1.f)==doctest::Approx(3.9f));
    for (const auto model:{Model::GrandHardwood,Model::GrandPine}) {
        const auto scale=matureScale(model,matureSize(28.f,35.f,1.f));
        const auto old=matureScale(model,35.f);
        for (int lod:{0,1,2}) {
            const auto frame=impostorFrame(plantMesh(model,lod));
            CHECK(frame.top*scale==doctest::Approx(45.5f));
            CHECK(frame.radius*scale==doctest::Approx(1.3f*frame.radius*old));
        }
    }
}

TEST_CASE("whole tree bakes include every branch, root and leaf at every azimuth") {
    for (int model=0;model<gen::kFirstBush;++model) {
        CAPTURE(model);
        auto m = gen::Model(model);
        auto source = gen::plantMesh(m,0);
        auto frame = gen::impostorFrame(source);
        for (int lod : {1,2}) {
            auto v = gen::plantMesh(m,lod);
            REQUIRE(v.size()==12);
            for (int i=0;i<12;++i) {
                CHECK(v[i].material==std::uint32_t(Material::Impostor));
                CHECK(v[i].windowId==std::uint32_t(2*model+(i>=6)));
                if (i<6) {
                    CHECK(v[i].pos.x==doctest::Approx((2*v[i].uv.x-1)*frame.radius).epsilon(.0001));
                    CHECK(v[i].pos.y==doctest::Approx(glm::mix(frame.bottom,frame.top,v[i].uv.y)));
                }
            }
            float area = .5f*(v[1].pos.x+v[2].pos.x)/frame.radius;
            CHECK(area<=1.00001f);
            if (lod==2 && m>=gen::Model::PalmA && m<=gen::Model::PalmC) CHECK(area<.95f);
            float clipped = 0.f;
            for (const auto& x:source) {
                const auto t = (x.pos.y-frame.bottom)/(frame.top-frame.bottom);
                auto w = glm::mix(v[1].pos.x,v[2].pos.x,t);
                clipped = std::max(clipped,glm::length(glm::vec2(x.pos.x,x.pos.z))-w);
            }
            CHECK(clipped<.0001f);
        }
    }
}

TEST_CASE("trees grow lateral limbs and the trunk extends into the leafy crown") {
    for (int model=0;model<gen::kFirstBush;++model) {
        CAPTURE(model);
        float highestWood = 0, lowestLeaf = 100, lateral = 0;
        int moss = 0;
        for (const auto& v : gen::plantMesh(gen::Model(model),0)) {
            if (v.material==std::uint32_t(Material::Bark)) {
                highestWood=std::max(highestWood,v.pos.y);
                if (v.pos.y>1.f) lateral=std::max(lateral,glm::length(glm::vec2(v.pos.x,v.pos.z)));
            } else {
                const auto kind=v.windowId & 15u;
                CHECK(kind!=gen::plant::kSolid);
                if (kind==gen::plant::kMoss) ++moss;
                else lowestLeaf=std::min(lowestLeaf,v.pos.y);
            }
        }
        CHECK(highestWood>lowestLeaf);
        if (model<int(gen::Model::PalmA) || model>=int(gen::Model::PineA)) CHECK(lateral>1.3f);
        if (model==int(gen::Model::LiveOakA) || model==int(gen::Model::LiveOakB)) CHECK(moss>0);
    }
}

TEST_CASE("tree foliage has within-crown hue variation independent of brightness") {
    for (int model=0;model<gen::kFirstBush;++model) {
        CAPTURE(model);
        float lo=100,hi=0;
        for (auto& v:gen::plantMesh(gen::Model(model),0)) {
            if (v.material!=std::uint32_t(Material::Leaves) || (v.windowId&15u)==gen::plant::kMoss) continue;
            const auto c=v.color;
            REQUIRE(c.x>0);
            REQUIRE(c.y>0);
            REQUIRE(c.z>0);
            lo=std::min(lo,c.x/c.y);
            hi=std::max(hi,c.x/c.y);
        }
        CHECK(hi>lo*1.35f);
    }
}

TEST_CASE("palm views share the same curved stem and frond anchor") {
    for (auto model:{gen::Model::PalmA,gen::Model::PalmB,gen::Model::PalmC}) {
        auto near=gen::plantMesh(model,0);
        auto frame=gen::impostorFrame(near);
        for (int lod:{1,2}) {
            auto card=gen::plantMesh(model,lod);
            const auto p=card.front().color;
            glm::vec3 boot((p.x-.5f)*2*frame.radius,glm::mix(frame.bottom,frame.top,p.z),
                           (p.y-.5f)*2*frame.radius);
            int roots=0;
            for (const auto& v:near) if ((v.windowId&15u)==gen::plant::kFrond &&
                v.material==std::uint32_t(Material::Leaves) && v.uv==glm::vec2(0,.5f)) {
                CHECK(glm::distance(v.pos,boot)<.0001f);
                ++roots;
            }
            CHECK(roots>=2*26);
            for (int i=0;i<6;++i) CHECK(card[i].color==p);
            CHECK(p.z>.5f);
            CHECK(p.z<1.f);
        }
    }
}

TEST_CASE("tree quality responds to sustained work time and recovers without threshold jumps") {
    TreeDetail detail;
    CHECK(detail.farDistance() == gen::kTreeFar);
    detail.sample(80, 1.f / 60);
    CHECK(detail.farDistance() > gen::kTreeFar * .98f);
    for (int i = 0; i < 1200; ++i) detail.sample(40, 1.f / 60);
    const float stressed = detail.farDistance();
    CHECK(stressed == doctest::Approx(gen::kTreeFar * .6f));
    CHECK(detail.nearDistance() == doctest::Approx(gen::kTreeNear * .6f));
    detail.sample(5, 1.f / 60);
    CHECK(detail.farDistance() < stressed + 1);
    for (int i = 0; i < 3600; ++i) detail.sample(5, 1.f / 60);
    CHECK(detail.farDistance() > gen::kTreeFar - 1);
}
TEST_CASE("tree quality ignores stalls and holds its hysteresis band") {
    TreeDetail detail;
    detail.sample(1000, 1);
    detail.sample(-1, .01f);
    CHECK(detail.farDistance() == gen::kTreeFar);
    for (int i = 0; i < 600; ++i) detail.sample(10, 1.f / 60);
    CHECK(detail.farDistance() == gen::kTreeFar);
}

TEST_CASE("tree ages grow different branches and share their frame across seasons and LODs") {
    using namespace gen;
    for (int model=0;model<kFirstBush;++model) {
        const auto m=Model(model);
        const auto normal=plantMesh(m,0);
        CAPTURE(model);
        for (auto age : {TreeAge::Mature,TreeAge::Young,TreeAge::Old}) {
            const auto green=plantMesh(m,0,{age,TreeSeason::Summer});
            if (age==TreeAge::Young) {
                CHECK(impostorFrame(green).top < .82f*impostorFrame(normal).top);
                CHECK(green.size()<normal.size());
            }
            if (age==TreeAge::Old) CHECK(green.size()!=normal.size());
            for (auto season : {TreeSeason::Summer,TreeSeason::Spring,TreeSeason::Autumn,TreeSeason::Winter}) {
                CAPTURE(int(age));
                CAPTURE(int(season));
                const TreeLook look{age,season};
                const auto mesh=plantMesh(m,0,look);
                const auto frame=impostorFrame(mesh);
                CHECK(frame.bottom<0.f);
                CHECK(frame.radius>0.f);
                const bool bare=season==TreeSeason::Winter && (m<=Model::BroadleafC || m==Model::GrandHardwood);
                int leaves=0;
                bool finite=true,changed=false;
                for (std::size_t i=0;i<mesh.size();++i) {
                    const auto& x=mesh[i];
                    finite &= std::isfinite(glm::length(x.pos)+glm::length(x.normal)+glm::length(x.color));
                    leaves+=x.material==std::uint32_t(Material::Leaves);
                    if (i<green.size()) changed |= green[i].color!=x.color;
                }
                CHECK(finite);
                CHECK((leaves==0)==bare);
                if (season!=TreeSeason::Summer && !bare) CHECK(changed);
                if (bare) CHECK(mesh.size()!=green.size());
                for (int lod : {1,2}) {
                    const auto card=plantMesh(m,lod,look);
                    REQUIRE(card.size()==12);
                    CHECK(card.front().pos.y==frame.bottom);
                    CHECK(card[2].pos.y==doctest::Approx(frame.top));
                    CHECK(card[6].pos.x==doctest::Approx(-frame.radius));
                    float error=0;
                    for (const auto& x:mesh) {
                        float t=(x.pos.y-frame.bottom)/(frame.top-frame.bottom);
                        float reach=glm::mix(card[1].pos.x,card[2].pos.x,t);
                        error=std::max(error,glm::length(glm::vec2(x.pos.x,x.pos.z))-reach);
                    }
                    CHECK(error<.0001f);
                }
            }
        }
    }
}

TEST_CASE("tree batching keeps culling gaps, LOD transitions and top slices separate") {
    using namespace tree_batch;
    Batch batch;
    std::vector<Batch> calls;
    auto emit=[&](Draw d,std::uint32_t start,std::uint32_t count){
        calls.push_back({d,start,count});
    };
    Draw side{gen::Model::PineA,2,0,0,0,6};
    auto next=side;
    batch.append(side,0,5,emit);
    batch.append(side,5,2,emit);
    batch.append(side,9,3,emit);
    batch.append(side,12,4,emit);
    next.first=6;
    batch.append(next,16,2,emit);
    next.mode=2;
    next.edge=535.f;
    batch.append(next,16,2,emit);
    next.lod=1;
    batch.append(next,18,1,emit);
    next.model=gen::Model::PineB;
    batch.append(next,19,1,emit);
    next.edge=95.f;
    batch.append(next,20,1,emit);
    batch.flush(emit);
    batch.flush(emit);
    REQUIRE(calls.size()==7);
    CHECK(calls[0].start==0);
    CHECK(calls[0].count==7);
    CHECK(calls[1].start==9);
    CHECK(calls[1].count==7);
    CHECK(calls[2].draw.first==6);
    CHECK(calls[2].draw.sameUniforms(side));
    CHECK_FALSE(calls[3].draw.sameUniforms(calls[2].draw));
    CHECK_FALSE(calls[4].draw.sameUniforms(calls[3].draw));
    CHECK(calls[5].draw.sameUniforms(calls[4].draw));
    CHECK_FALSE(calls[6].draw.sameUniforms(calls[5].draw));
    Draw close{gen::Model::PineA,kCloseMesh,1,kClose.end,0,6};
    auto changed=close;
    changed.model=gen::Model::GrandPine;
    CHECK_FALSE(close.sameUniforms(changed));
    changed=close;
    changed.lod=kInsideMesh;
    CHECK_FALSE(close.sameUniforms(changed));
}

TEST_CASE("tree cells skip only passes outside both fade bands and all prop distances") {
    const auto needs=[](int phase,float run,float rise=0.f) {
        return tree_batch::needsGroups(phase,{0,rise,0},{run,0,-12},{run+256,40,12},551,3250,4200);
    };
    CHECK(needs(-1,600));
    CHECK(needs(0,540));
    CHECK(needs(1,540));
    CHECK(needs(2,540));
    CHECK_FALSE(needs(0,600));
    CHECK_FALSE(needs(1,600));
    CHECK_FALSE(needs(2,600));
    CHECK(needs(0,600,400));
    CHECK(needs(1,600,400));
    CHECK_FALSE(needs(2,600,400));
    CHECK(needs(0,3020));
    CHECK_FALSE(needs(1,3020));
    CHECK(needs(0,4100));
    CHECK_FALSE(needs(-1,4300));
    CHECK_FALSE(needs(0,4300));
    CHECK(needs(0,200,5000));
}

TEST_CASE("evergreen proxy preserves age and season independently") {
    using namespace gen;
    for (auto season : {TreeSeason::Summer,TreeSeason::Spring,TreeSeason::Autumn,TreeSeason::Winter}) {
        auto mature=TreeLook{TreeAge::Mature,season}.pineTone();
        auto young=TreeLook{TreeAge::Young,season}.pineTone();
        auto old=TreeLook{TreeAge::Old,season}.pineTone();
        CHECK(young.a<mature.a);
        CHECK(old.a>mature.a);
        CHECK(glm::vec3(mature)==glm::vec3(young));
        CHECK(glm::vec3(mature)==glm::vec3(old));
        if (season==TreeSeason::Winter) {
            CHECK(mature.b<=mature.g);
            CHECK(std::abs(mature.b-mature.r)<.05f);
        }
    }
}

TEST_CASE("a raised camera sees crown detail by ground distance until the high flight fade") {
    using namespace tree_batch;
    for (const float nearEnd : {21.9f,111.f}) {
        for (const float height : {1.8f,5.f,12.f,28.f,72.f,90.f,100.f}) {
            const CrownRange crown{flightBlend(height),nearEnd};
            const glm::vec3 eye(0,735.f+height,0), root(-3,713.f,-3);
            CHECK(glm::length(crown.project(eye-root))<nearEnd);
            CHECK(glm::length(crown.project({nearEnd-1,height,0}))<nearEnd);
            CHECK(glm::length(crown.project({nearEnd+1,height,0}))>nearEnd);
        }
        float previous=0;
        for (int step=0; step<=100; ++step) {
            const float altitude=100.f+.15f*step;
            const CrownRange crown{flightBlend(altitude),nearEnd};
            const float distance=glm::length(crown.project({0,altitude,0}));
            CHECK(distance>=previous);
            CHECK(distance-previous<1.8f);
            previous=distance;
        }
        for (const float height : {115.f,116.f,500.f}) {
            const CrownRange crown{flightBlend(height),nearEnd};
            for (float dy : {2.f,height,height+60.f}) {
                const auto d=crown.project({0,dy,0});
                CHECK(glm::length(d)>=nearEnd);
                CHECK_FALSE(kInside.visible(d,-1));
                CHECK_FALSE(kInside.visible(d,0));
            }
        }
    }
}

TEST_CASE("tree 3D coverage survives simultaneous frame time and draw distance pressure") {
    using namespace tree_batch;
    TreeDetail detail;
    CHECK(detail.meshRadius(1.f,50.f)==doctest::Approx(100.f));
    for (int i=0;i<1200;++i) detail.sample(35.f,1.f/60);
    for (float scale:{.3f,.6f,1.f}) {
        CHECK(detail.meshRadius(scale,1.8f)>=kClose.end);
        for (float altitude:{18.f,50.f,100.f})
            CHECK(detail.meshRadius(scale,altitude)==doctest::Approx(50.f));
    }
    CHECK(kInside.visible(toCrown({7,27,0},31),-1));
    CHECK_FALSE(kInside.visible(toCrown({0,50,0},31),0));
    CHECK_FALSE(kClose.visible(toCrown({0,50,0},21),-1));
}

TEST_CASE("personal tree detail preserves the scaffold and only enters the close passes") {
    using namespace gen;
    for (auto band:{tree_batch::kInside,tree_batch::kClose}) for (int i=0;i<2600;++i) {
        const float d=i*.01f;
        const float opacity=1.f-glm::smoothstep(band.full,band.end,d);
        for (int phase : {-1,0,1,2}) {
            bool visible=band.visible({d,0,0},phase);
            if (phase<0 && opacity>=.999f) CHECK(visible);
            if (phase==0 && opacity>.001f && opacity<.999f) CHECK(visible);
            if (d>=band.end || phase>0 || (phase==0 && d<band.full)) CHECK_FALSE(visible);
        }
    }
    for (int m=0;m<kFirstBush;++m) for (auto age : {TreeAge::Mature,TreeAge::Young,TreeAge::Old})
        for (auto season : {TreeSeason::Summer,TreeSeason::Winter}) {
            CAPTURE(m);
            TreeLook look{age,season};
            auto base=plantMesh(Model(m),0,look);
            std::vector<Vertex> detail,inside;
            auto same=treeMesh(Model(m),look,{&detail,&inside});
            REQUIRE(base.size()==same.size());
            CHECK(std::equal(base.begin(),base.end(),same.begin(),[](const Vertex& a,const Vertex& b){
                return a.pos==b.pos && a.color==b.color && a.normal==b.normal &&
                       a.uv==b.uv && a.material==b.material && a.windowId==b.windowId;
            }));
            const bool grand=Model(m)==Model::GrandHardwood;
            CHECK(detail.size()/3<(grand ? 10000 : 5000));
            CHECK(inside.size()/3<24000);
            CHECK(inside.size()>detail.size());
            const bool bare=season==TreeSeason::Winter && (Model(m)<=Model::BroadleafC || grand);
            for (auto layer : {&detail,&inside}) {
                REQUIRE(!layer->empty());
                CHECK(layer->size()%3==0);
                bool leaves=false, valid=true;
                for (auto& v:*layer) {
                    leaves |= v.material==std::uint32_t(Material::Leaves);
                    valid &= std::abs(glm::length(v.normal)-1.f)<.001f && glm::length(v.pos)<60.f;
                }
                CHECK(valid);
                CHECK(leaves==!bare);
            }
        }
}

TEST_CASE("season key advances the annual cycle without resetting tree age") {
    gen::TreeLook look{gen::TreeAge::Old};
    for (auto s : {gen::TreeSeason::Autumn,gen::TreeSeason::Winter,gen::TreeSeason::Spring,gen::TreeSeason::Summer}) {
        look.nextSeason();
        CHECK(look.season == s);
        CHECK(look.old());
    }
}

TEST_CASE("all tree layers use only the two specialized bark and foliage materials") {
    using namespace gen;
    for (auto age:{TreeAge::Young,TreeAge::Mature,TreeAge::Old}) {
        for (auto season:{TreeSeason::Summer,TreeSeason::Spring,TreeSeason::Autumn,TreeSeason::Winter}) {
            for (int i=0;i<kFirstBush;++i) {
                CAPTURE(i);
                std::vector<Vertex> close,inside;
                auto base=treeMesh(Model(i),{age,season},{&close,&inside});
                for (const auto* mesh:{&base,&close,&inside})
                    CHECK(std::all_of(mesh->begin(),mesh->end(),[](const auto& v) {
                        return Material(v.material)==Material::Bark || Material(v.material)==Material::Leaves;
                    }));
            }
        }
    }
}
