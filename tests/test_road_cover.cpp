#include "gen/city_ground.hpp"
#include "gen/driveways.hpp"
#include "gen/front_walk.hpp"
#include "gen/grass.hpp"
#include "gen/vegetation.hpp"
#include "gen/metro_skyline.hpp"
#include "gen/road_mesh.hpp"
#include "gen/terrain_mesh.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>

namespace {

// Interpolate both rendered triangles. Sampling island.ground alone misses
// the case where a sloping terrain facet crosses the inside of a road quad.
double top(const std::vector<Vertex>& mesh, Material material, glm::dvec2 p) {
    double y = -1.e6;
    const auto xz = [](auto q) { return glm::dvec2(q.x,q.z); };
    const auto cross = [](auto a, auto b) { return a.x*b.y - a.y*b.x; };
    for (std::size_t k = 0; k < mesh.size(); k += 3) {
        if (mesh[k].material != std::uint32_t(material)) continue;
        const auto a = mesh[k].pos, b = mesh[k+1].pos, c = mesh[k+2].pos;
        const auto u = xz(b)-xz(a), v = xz(c)-xz(a), q = p-xz(a);
        const double area = cross(u,v);
        if (std::abs(area) < 1.e-8) continue;
        const double s = cross(q,v)/area, t = cross(u,q)/area;
        if (s >= -1.e-6 && t >= -1.e-6 && s+t <= 1.+1.e-6)
            y = std::max(y, a.y*(1.-s-t) + b.y*s + c.y*t);
    }
    return y;
}

TEST_CASE("road cover: a local street and its end cap stay above sloping grass") {
    const auto& plan = plan42();
    for (const auto world : {glm::dvec2(-28092.75,4508.25), glm::dvec2(-10325.75,39696.25)}) {
        const auto cell = grid::cellAt(world.x,world.y);
        const auto p = world-grid::cellOrigin(cell);
        const gen::CityGround city(plan,cell);
        for (int lod : {0,1,2}) {
            INFO("At " << world.x << ", " << world.y << " LOD " << lod);
            std::vector<Vertex> ground, bed;
            gen::TerrainSurface surface(ground,gen::terrainQuads(lod),grid::kCellSize);
            gen::addTerrain(ground,plan.island(),cell,lod,&city,&surface);
            gen::addRoadBed(bed,plan,cell,surface,city.roads());
            const double terrain = top(ground,Material::Ground,p);
            REQUIRE(terrain > 0.);
            CHECK(top(bed,Material::Asphalt,p)-terrain == doctest::Approx(.075).epsilon(.0001));
        }
    }
}

TEST_CASE("road cover: opposite cells supply their own street bed right up to a mixed LOD seam") {
    const auto& plan = plan42();
    town::Road street{town::RoadKind::Street, 6., 1.5, 1, false, {{220.,70.},{292.,124.}}};
    town::RoadView view;
    view.roads.push_back({&street, std::uint64_t(-1)});
    const glm::dvec2 mid(256.,97.), axis(.8,.6), across(-.6,.8);
    for (int lod : {0,1,2}) for (double offset : {-2.9,0.,2.9,3.2}) for (double dx : {-.01,.01}) {
        const auto world = mid + offset*across + axis*((dx-offset*across.x)/axis.x);
        const auto cell = grid::cellAt(world.x,world.y);
        const auto p = world-grid::cellOrigin(cell);
        std::vector<Vertex> ground, bed;
        gen::TerrainSurface surface(ground,gen::terrainQuads(lod),grid::kCellSize);
        gen::addTerrain(ground,plan.island(),cell,lod,nullptr,&surface);
        gen::addRoadBed(bed,plan,cell,surface,view);
        const double height = top(bed,Material::Asphalt,p);
        INFO("LOD " << lod << " offset " << offset << " dx " << dx);
        if (offset > 3.) CHECK(height < -1.e5);
        else CHECK(height-top(ground,Material::Ground,p) == doctest::Approx(.075).epsilon(.0001));
    }
}

TEST_CASE("road cover: clip grass banks at the travelled strip and the rounded street end") {
    const auto& plan = plan42();
    for (const auto world : {glm::dvec2(248.25,1111.25), glm::dvec2(-27006.75,-6046.75),
                             glm::dvec2(-15425.75,4097.75)}) {
        const auto cell = grid::cellAt(world.x,world.y);
        const auto p = world-grid::cellOrigin(cell);
        for (int lod : {0,1}) {
            INFO("At " << world.x << ", " << world.y << " LOD " << lod);
            std::vector<Vertex> faces;
            gen::addRoads(faces,plan,cell,lod,false);
            const double road = top(faces,Material::Asphalt,p);
            REQUIRE(road > 0.);
            CHECK(top(faces,Material::Ground,p) <= road+.001);
        }
    }
}

TEST_CASE("road cover: the farm near -471.9 8578.8 keeps paving and tyre strips clear") {
    const auto& plan = plan42();
    const auto cell = grid::cellAt(-471.9,8578.8);
    const auto origin = grid::cellOrigin(cell);
    const auto farms = gen::farmsteadsIn(plan,cell);
    REQUIRE(farms.size() == 1);
    const auto& farm = farms.front();
    const auto buildings = gen::planCell(plan,cell);
    REQUIRE(buildings.size() == 2);
    for (int lod : {0,1,2}) {
        INFO("LOD " << lod);
        const auto plants = gen::plantCell(plan,cell,lod);
        int grass = 0, obstructions = 0;
        for (const auto& group : plants.groups) {
            const bool tuft = gen::plantedGrass(group.model);
            if (!tuft && !gen::shrub(group.model) && !gen::hasImpostor(group.model)) continue;
            for (auto k = group.first; k < group.first+group.count; ++k) {
                const auto& t = plants.data[k];
                const glm::vec2 p(t.pos.x,t.pos.z);
                const auto d = origin+glm::dvec2(p)-farm.site;
                if (glm::length(d) > 32.) continue;
                grass += tuft;
                const double x = glm::dot(d,farm.side), z = glm::dot(d,farm.front);
                // Allow for the width of tufts and for low crowns. The young
                // tree at (-469.78,8580.54) has its trunk beside the rut.
                const float room = tuft ? 1.f : gen::shrub(group.model) ? t.scale : 1.1f;
                obstructions += x > -19.-room && x < 16.+room && z > 16.05-room && z < 19.95+room;
                obstructions += std::abs(x) < 1.85+room && z > -room && z < 16.05+room;
                for (const auto& b : buildings)
                    obstructions += b.walk.covers(p-b.centre,room) || b.drive.covers(p-b.centre,room);
            }
        }
        CHECK(obstructions == 0);
        if (!lod) CHECK(grass > 1000);
        if (lod == 2) continue;
        std::vector<Vertex> ground, paving;
        gen::TerrainSurface surface(ground,gen::cellTerrainQuads(plan.island(),cell,lod),grid::kCellSize);
        gen::addTerrain(ground,plan.island(),cell,lod,nullptr,&surface);
        gen::addFrontWalks(paving,plan,cell,lod,surface);
        for (const auto& b : buildings) {
            REQUIRE(b.drive.width > 0);
            for (float side : {-.8f,.8f}) {
                const auto point = [&](float t) {
                    return glm::dvec2(b.centre + b.drive.at(t) + side*b.drive.right());
                };
                const auto rut = point(.5f), joint = point(.96f);
                CHECK(top(paving,Material::DirtTrack,rut) > top(ground,Material::Ground,rut)+.03);
                REQUIRE(top(paving,Material::DirtTrack,joint) > 0.);
                CHECK(top(paving,Material::Concrete,joint) > top(paving,Material::DirtTrack,joint)+.005);
            }
        }
    }
}

TEST_CASE("road cover: the far end of a shared farm lane stays clear in a neighbouring cell") {
    const auto& plan = plan42();
    for (const auto& track : plan.tracks()) {
        const auto site = track.pts.front();
        const auto owner = grid::cellAt(site.x,site.y);
        for (const auto& farm : gen::farmsteadsIn(plan,owner)) {
            const auto corner = farm.site + 18.*farm.front - 18.*farm.side;
            const auto cell = grid::cellAt(corner.x,corner.y);
            if (owner == cell) continue;
            const gen::Driveways access(plan,cell,{});
            CHECK(access.blocked(glm::vec2(corner-grid::cellOrigin(cell)),.1f));
            return;
        }
    }
    FAIL("No cross-cell farm lane");
}

}
