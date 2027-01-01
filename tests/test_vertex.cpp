#include <string>
#include <unordered_map>
#include "mesh.hpp"
#include "gen/cell.hpp"
#include "gen/grass.hpp"
#include "gen/grass_style.hpp"
#include "gen/plants.hpp"
#include "plan.hpp"
#include "vertex_pack.hpp"
#include "tree_atlas.hpp"
#include "tree_batch.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <cmath>
#include <cstring>
#include <set>
#include <map>

TEST_CASE("small floats: exact for 0 and 1, ~1.5 % steps, clamped") {
    for (int m : {6, 5}) {
        CHECK(pack::smallFloat(0.0f, m) == 0u);
        CHECK(pack::smallFloat(-3.0f, m) == 0u);
        CHECK(pack::unSmallFloat(pack::smallFloat(1.0f, m), m) == 1.0f);
        CHECK(pack::unSmallFloat(pack::smallFloat(1e9f, m), m) > 60000.0f);
        const float step = m == 6 ? 1.0f / 128.0f : 1.0f / 64.0f;                         
        for (float v = 0.01f; v < 10.0f; v *= 1.37f)
            CHECK(std::abs(pack::unSmallFloat(pack::smallFloat(v, m), m) - v) <= v * step * 1.01f);
        CHECK(pack::unSmallFloat(pack::smallFloat(1e-6f, m), m) < 1e-5f);              
    }
}

TEST_CASE("small floats round every halfway value up, including exponent boundaries") {
    for (int bits:{5,6}) {
        const auto largest=(31u<<bits)-1;
        for (auto i=0u;i<largest;++i) {
            const auto lo=pack::unSmallFloat(i,bits), hi=pack::unSmallFloat(i+1,bits);
            const auto mid=(lo+hi)*.5f;
            CHECK(pack::smallFloat(std::nextafter(mid,lo),bits)==i);
            CHECK(pack::smallFloat(mid,bits)==i+1);
            CHECK(pack::smallFloat(std::nextafter(mid,hi),bits)==i+1);
        }
        CHECK(pack::smallFloat(65536.f,bits)==largest);
    }
}

TEST_CASE("oct normals: within 0.1 degree, zero -> +z") {
    for (float a = 0.1f; a < 6.3f; a += 0.37f)
        for (float b = -1.5f; b < 1.6f; b += 0.29f) {
            const glm::vec3 n(std::cos(a) * std::cos(b), std::sin(b), std::sin(a) * std::cos(b));
            CHECK(glm::dot(pack::unOctNormal(pack::octNormal(n)), glm::normalize(n)) > 0.999998f);
        }
    for (glm::vec3 n : {glm::vec3(0, 1, 0), glm::vec3(0, -1, 0), glm::vec3(0, 0, -1), glm::vec3(-1, 0, 0)})
        CHECK(glm::dot(pack::unOctNormal(pack::octNormal(n)), n) > 0.999999f);
    CHECK(pack::unOctNormal(pack::octNormal(glm::vec3(0.0f))).z > 0.99999f);
}

TEST_CASE("packed cells and plants keep position, uv, material and window exactly") {
    const town::Plan& plan = plan42();
    std::vector<Vertex> v = gen::generateCell(plan, {0, 0}, 0);
    const std::vector<Vertex> tree = gen::plantMesh(gen::Model(0), 0);
    v.insert(v.end(), tree.begin(), tree.end());
    REQUIRE(v.size() > 1000);
    const std::vector<PackedVertex> p = pack::vertices(v);
    REQUIRE(p.size() == v.size());
    for (std::size_t i = 0; i < v.size(); i += 7) {
        const Vertex u = pack::unpack(p[i]);
        CHECK(u.pos == v[i].pos);
        CHECK(u.uv == v[i].uv);
        CHECK(u.material == v[i].material);
        CHECK(u.windowId == v[i].windowId);
        if (glm::length(v[i].normal) > 0.5f)
            CHECK(glm::dot(u.normal, glm::normalize(v[i].normal)) > 0.99999f);
        CHECK(glm::all(glm::lessThanEqual(glm::abs(u.color - v[i].color), v[i].color * 0.017f)));
    }
}

TEST_CASE("indexed meshes: same triangles, each packed vertex once") {
    const town::Plan& plan = plan42();
    for (int lod = 0; lod < 3; ++lod) {
        const std::vector<Vertex> v = gen::generateCell(plan, {0, 0}, lod);
        const pack::Mesh m = pack::indexed(v);
        REQUIRE(m.indices.size() == v.size());
        const std::vector<PackedVertex> flat = pack::vertices(v);
        for (std::size_t i = 0; i < v.size(); ++i)
            REQUIRE(std::memcmp(&m.vertices[m.indices[i]], &flat[i], sizeof(PackedVertex)) == 0);
        CHECK(m.vertices.size() < v.size());
        MESSAGE("lod " << lod << ": " << m.vertices.size() << " of " << v.size() << " vertices, "
                       << m.bytes() / 1024 << " KiB (was " << v.size() * sizeof(PackedVertex) / 1024
                       << ")");
    }
    std::set<std::vector<char>> seen;                       
    const pack::Mesh m = pack::indexed(gen::plantMesh(gen::Model(0), 0));
    for (const PackedVertex& p : m.vertices)
        CHECK(seen.insert(std::vector<char>((const char*)&p, (const char*)&p + sizeof(p))).second);
    CHECK(pack::indexed({}).empty());
}

TEST_CASE("cell indices separate opaque, binary-cutout and translucent triangles") {
    std::vector<Vertex> triangles;
    for (const Material material : {Material::Fence, Material::Brick, Material::CarGlass, Material::Concrete, Material::Leaves,
                                     Material::DirtTrack, Material::Ground, Material::Asphalt, Material::Crop}) {
        for (const glm::vec3 p : {glm::vec3(0, 0, 0), glm::vec3(1, 0, 0), glm::vec3(0, 1, 0)})
            triangles.push_back({p, {0, 0, 1}, {}, glm::vec3(1), std::uint32_t(material)});
    }
    const pack::Mesh cell = pack::indexedCell(triangles);
    REQUIRE(cell.indices.size() == triangles.size());
    CHECK(cell.groundIndices == 3);
    CHECK(cell.surfaceIndices == 9);
    CHECK(cell.opaqueIndices == 15);
    CHECK(cell.translucentOffset == 18);
    const auto spans=pack::indexedCell(triangles,{{0,9,1,{},{}},{9,15,2,{},{}}});
    REQUIRE(spans.buildings.size()==2);
    CHECK(spans.indices==cell.indices);
    CHECK(spans.buildings[0].first==9);
    CHECK(spans.buildings[0].end==12);
    CHECK(spans.buildings[1].first==12);
    CHECK(spans.buildings[1].end==15);
    const auto flat = pack::vertices(triangles);
    const std::size_t source[] = {18, 15, 21, 3, 9, 12, 0, 6, 24};
    for (std::size_t i = 0; i < cell.indices.size(); ++i)
        CHECK(std::memcmp(&cell.vertices[cell.indices[i]], &flat[source[i / 3] + i % 3], sizeof(PackedVertex)) == 0);
}

TEST_CASE("grass range retains the original rooted middle layer over long stretches") {
    for (const auto style : {gen::GrassStyle::Medium, gen::GrassStyle::Tall, gen::GrassStyle::Dry}) {
        CHECK(gen::grassCoverage(style, -.48f, true) >= .95f);
        CHECK(gen::grassCoverage(style, -.48f, false) < .8f);
    }
    for (const auto model : {gen::Model::GrassA, gen::Model::GrassB}) {
        const auto mesh = pack::indexedCell(gen::plantMesh(model,0));
        const auto near = gen::grassIndices(0), mid = gen::grassIndices(gen::kGrassFar);
        REQUIRE(near.count == mesh.indices.size());
        REQUIRE(mid.count * 3 == gen::grassIndices(25.f).count);
        for (auto k=near.first; k<near.first+near.count; ++k) {
            const auto& card=mesh.vertices[mesh.indices[k]];
            CHECK((card.windowId & 15u) == 11u);
            CHECK((card.pos.z == 0.f) == (k >= mid.first && k < mid.first+mid.count));
        }
        CHECK(gen::kGrassCentreFade.x > gen::kGrassFar);
        CHECK(gen::grassIndices(85.f).count == 6u);
        CHECK(gen::grassIndices(gen::kGrassCentreFade.y).count == 0u);
    }
}

TEST_CASE("grass close to the camera has seven times the strands with bounded strip area") {
    const auto near = gen::grassIndices(10.f), original = gen::grassIndices(25.f);
    REQUIRE(near.count == 7 * original.count);
    REQUIRE(gen::grassIndices(17.f).count == 4 * original.count);
    REQUIRE(original.count == 18u);
    for (const auto model : {gen::Model::GrassA, gen::Model::GrassB}) {
        const auto mesh = gen::plantMesh(model,0);
        REQUIRE(mesh.size() == near.count);
        std::set<float> planes;
        float area=0, baseline=0;
        for (std::size_t k=0; k<mesh.size(); k+=6) {
            const auto& a=mesh[k];
            const auto& b=mesh[k+2];
            const auto tier=k<original.count ? 0u : k<4*original.count ? gen::kGrassOuter : gen::kGrassInner;
            CHECK((a.windowId&255u) == (11u|tier));
            CHECK(planes.insert(a.pos.z).second);
            for (auto i=k; i<k+6; ++i) {
                CHECK(mesh[i].pos.z == a.pos.z);
                if (tier) CHECK(glm::length(glm::vec2(mesh[i].pos.x,a.pos.z)) < .78f);
            }
            CHECK(a.uv == glm::vec2(0.f));
            CHECK(b.uv == glm::vec2(1.f));
            area += (b.pos.y-a.pos.y)*(b.pos.x-a.pos.x);
            if (k==12) baseline=area;
        }
        MESSAGE("grass projected area factor " << area/baseline);
        CHECK(area < 3.1f*baseline);
    }
}

TEST_CASE("packed mesh construction preserves the order of first use and every source index") {
    const auto compare=[](const std::vector<Vertex>& src) {
        const auto mesh=pack::indexed(src);
        REQUIRE(mesh.indices.size()==src.size());
        std::vector<PackedVertex> seen;
        std::unordered_map<std::string,std::uint32_t> ids;
        for (std::size_t k=0;k<src.size();++k) {
            const auto v=pack::vertex(src[k]);
            const std::string bytes(reinterpret_cast<const char*>(&v),sizeof(v));
            const auto [it,first]=ids.emplace(bytes,std::uint32_t(seen.size()));
            if (first) seen.push_back(v);
            REQUIRE(mesh.indices[k]==it->second);
        }
        REQUIRE(mesh.vertices.size()==seen.size());
        if (!seen.empty()) CHECK(std::memcmp(mesh.vertices.data(),seen.data(),seen.size()*sizeof(PackedVertex))==0);
    };
    compare({});
    std::vector<Vertex> source;
    MeshBuilder mesh(source);
    for (int i=0;i<127;++i) {
        mesh.surface={Material::Concrete,{1.14f,.5f,.219f}};
        mesh.windowId=i%5;
        mesh.box({float(i%7),2.f,float(i%3)},{1.f,.5f,.9f});
    }
    compare(source);
    for (std::size_t i=0;i<source.size();++i) {
        auto& v=source[i];
        if (i%2) v.windowId^=0xbaa17;
        if (i%3) v.color+=glm::vec3(.001f,.002f,.003f);
        if (i%5) v.normal=-v.normal;
        if (i%7) v.material+=65535;
        if (i%11) v.uv.x=-0.f;
        if (i%13) v.pos.x=-0.f;
    }
    source.pop_back();
    compare(source);
    compare(gen::plantMesh(gen::Model(0),0));
}

TEST_CASE("leaf draws split only at the opaque boundary, preserving grass and billboard slices") {
    using namespace tree_batch;
    const auto check=[](unsigned first,unsigned count,unsigned opaque,unsigned translucent,
                        unsigned ordinary,unsigned foliage) {
        Draw draw{gen::Model::PineA,0,1,80.f,first,count};
        unsigned next=first;
        foliageParts(draw,opaque,translucent,[&](Draw part,bool leaves) {
            REQUIRE(part.first==next);
            REQUIRE(part.indices>0);
            CHECK(part.indices==(leaves ? foliage : ordinary));
            CHECK(part.sameUniforms(draw));
            CHECK(part.model==draw.model);
            next+=part.indices;
        });
        CHECK(next==first+count);
    };
    check(0,39,12,39,12,27);
    check(0,39,39,39,39,0);
    check(0,39,0,39,0,39);
    check(6,6,0,126,0,6);
    check(0,6,0,0,6,0);
    check(6,6,0,0,6,0);
    check(0,42,12,39,42,0);
}

TEST_CASE("atlas batches preserve all eight packed corners, trapezoid UVs and palm anchors") {
    using namespace gen;
    for (TreeLook look:{TreeLook{},TreeLook{TreeAge::Young,TreeSeason::Winter},TreeLook{TreeAge::Old,TreeSeason::Autumn}}) {
        for (int i=0;i<kFirstBush;++i) {
            const auto distant=pack::indexedCell(plantMesh(Model(i),2,look));
            const auto frame=tree_batch::atlasFrame(distant);
            const auto near=pack::indexedCell(plantMesh(Model(i),1,look));
            REQUIRE(near.indices==distant.indices);
            for (const auto* mesh:{&near,&distant}) {
                CAPTURE(i);
                REQUIRE(mesh->vertices.size()==8);
                for (auto k=0;k<8;++k) {
                    const auto v=pack::unpack(mesh->vertices[k]);
                    const bool top=k>=4,right=k%4==1 || k%4==2,high=bool(k&2),mid=mesh==&near;
                    const float w=mid || top ? frame.top.x : high ? frame.profile.y : -frame.profile.x;
                    CHECK(v.pos.x==(right ? w : -w));
                    CHECK(v.pos.y==(top ? frame.top.y : high ? frame.profile.w : frame.profile.z));
                    CHECK(v.pos.z==(top ? high ? -w : w : 0.f));
                    CHECK(v.uv.x==(mid || top ? float(right) : frame.sides[k]));
                    CHECK(v.uv.y==float(high));
                    CHECK(v.windowId==unsigned(2*i+int(top)));
                    CHECK(v.color==(top ? glm::vec3(1) : glm::vec3(frame.anchor)));
                }
            }
        }
    }
}

TEST_CASE("atlas lookup spans missing species, multiple chunks and trailing non-tree instances") {
    using M=gen::Model;
    const auto plants=gen::packPlants({
        {M::Ficus,{5,0,0}},{M::PineA,{2,0,0}},{M::PineA,{99,0,0}},{M::PineA,{11,0,0}},
        {M::BushB,{2,0,0}},{M::PalmA,{3,0,0}},{M::BroadleafB,{3,0,0}},
        {M::Cypress,{5,0,0}},{M::SilverBirch,{2,0,0}},{M::Poplar,{9,0,0}}});
    const auto ends=tree_batch::atlasEnds(plants.groups);
    REQUIRE(ends.back()==9u);
    for (const auto& g:plants.groups) if(gen::hasImpostor(g.model)) {
        for (auto i=g.first;i<g.first+g.count;++i) {
            int m=i>=ends[4] ? 5 : 0;
            for (int step:{8,4,2,1}) if (i>=ends.at(m+step-1)) m+=step;
            CHECK(m==int(g.model));
        }
    }
}

TEST_CASE("opaque plant cells visit nearby bounds first and alpha retains stream order") {
    struct Stand {
        glm::dvec3 origin{};
        struct { glm::vec3 min{},max{10.f}; } bounds;
    };
    std::map<int,Stand> stands;
    stands[1].origin={400.,0.,0.};
    stands[2].origin={1.,0.,0.};
    stands[3].origin={-50.,0.,0.};
    const auto visit=[&](bool alpha) {
        std::vector<int> order;
        tree_batch::ordered(stands,{2,0,0},alpha,[&](const auto& cell){ order.push_back(cell.first); });
        return order;
    };
    CHECK((visit(false)==std::vector<int>{2,3,1}));
    CHECK((visit(true)==std::vector<int>{1,2,3}));
}

TEST_CASE("whole tree cells keep the individual path at view edges and detail boundaries") {
    cull::Frustum frustum{};
    frustum.planes[0]={1,0,0,-580};
    const auto accepts=[&](float x,float height,int phase,float viewer=0.f,float scale=1.f) {
        const cull::Aabb cell{{x,0,-128},{x+256,50,128}};
        return tree_batch::wholeSide(frustum,cell,{0,height,0},{viewer,height,0},phase,551.f,scale);
    };
    CHECK(accepts(600,0,-1));
    CHECK_FALSE(accepts(570,0,-1));      // crosses the side plane
    CHECK_FALSE(accepts(600,0,-1,90));   // player inside the near fade
    CHECK_FALSE(accepts(600,380,-1));    // the overhead view can contribute
    CHECK_FALSE(accepts(600,0,0));
    CHECK_FALSE(accepts(3200,0,0));
    CHECK(accepts(3300,0,0));
    CHECK_FALSE(accepts(3300,0,1));
    CHECK_FALSE(accepts(4000,0,-1));
    CHECK_FALSE(accepts(2000,0,-1,0,.5f));
}
