#include "gen/dugout.hpp"
#include "gen/interior.hpp"
#include "mesh_checks.hpp"

#include <algorithm>
#include <cmath>

namespace {
using V = glm::vec3;
using Soup = std::vector<V>;

// Front-face intersections only, as seen by a player walking inside the excavation.
float distanceTo(const Soup& soup, V start, V dir) {
    float hit = 100.f;
    for (std::size_t i = 0; i < soup.size(); i+=3) {
        const auto a = soup[i], u = soup[i+1]-a, v = soup[i+2]-a;
        const auto p = glm::cross(dir,v);
        const float det = glm::dot(u,p);
        if (det < 1e-7f) continue;
        const auto q = glm::cross(start-a,u);
        const float x = glm::dot(start-a,p)/det, y = glm::dot(dir,q)/det;
        if (x < -1e-5f || y < -1e-5f || x+y > 1.00001f) continue;
        const float t = glm::dot(v,q)/det;
        if (t >= 0) hit = std::min(hit,t);
    }
    return hit;
}

void checkShell(const Soup& soup, const battle::Dugout& d) {
    for (float x : {-9.96f,-8.46f,-6.f,-4.f,-.97f,0.f,.97f,4.f,6.f,8.46f,9.96f}) {
        for (float z : {-.85f,-.5f,.5f,.85f}) {
            const bool opening = d.shelter && std::abs(x)<.82f && std::abs(z)<.8f;
            const float floor = opening ? -4.55f : d.floor(x);
            const float y = .2f-distanceTo(soup,{x,.2f,z},{0,-1,0});
            CHECK(y == doctest::Approx(floor).epsilon(.02f));
        }
        for (float s : {-1.f,1.f}) {
            const float wall = distanceTo(soup,{x,.5f*d.floor(x),0},{0,0,s});
            CHECK(wall <= 1.001f);
        }
    }
    if (!d.shelter) return;
    for (float s : {-1.f,1.f}) {
        CHECK(distanceTo(soup,{0,-1.7f,0},{s,0,0}) == doctest::Approx(.82f));
        CHECK(distanceTo(soup,{0,-3.04f,-2.62f},{s,0,0}) <= 3.401f);
        CHECK(distanceTo(soup,{0,-3.04f,0},{0,0,s}) <= (s>0 ? 1.151f : 5.801f));
        CHECK(distanceTo(soup,{2*s,-3.04f,-2.62f},{0,1,0}) == doctest::Approx(1.19f));
    }
    CHECK(distanceTo(soup,{0,-3,0},{0,1,0}) > 5.f);
}
}

TEST_CASE("dugout shells match both ramps, trench, ladder well and roof through all detail levels") {
    for (bool shelter : {false,true}) {
        battle::Dugout d;
        d.shelter = shelter;
        d.wall = d.plate = d.bags = true;
        Soup collision;
        gen::dugoutCollision(collision,d);
        REQUIRE(collision.size()%3 == 0);
        checkShell(collision,d);
        std::size_t previous = 20000;
        for (int lod = 0; lod <= 2; ++lod) {
            CAPTURE(lod);
            CAPTURE(shelter);
            std::vector<Vertex> mesh;
            gen::addDugout(mesh,d,lod);
            mesh_checks::checkValid(mesh);
            CHECK(mesh.size() <= previous);
            previous = mesh.size();
            Soup rendered;
            for (const auto& v : mesh) rendered.push_back(v.pos);
            checkShell(rendered,d);
            const auto indoor = [](const Vertex& v) { return v.windowId == gen::kIndoorSurface; };
            CHECK(std::any_of(mesh.begin(),mesh.end(),indoor) == shelter);
        }
    }
}

TEST_CASE("shelters have five or seven solid seats, a desk and clear routes from the ladder") {
    for (int n : {5,7}) {
        battle::Dugout d;
        d.shelter = true;
        d.seats = n;
        Soup collision;
        gen::dugoutCollision(collision,d);
        for (int i = 0; i < n; ++i) {
            const auto at = d.seat(i);
            CHECK(distanceTo(collision,at+V(0,1,0),{0,-1,0}) == doctest::Approx(.54f));
        }
        CHECK(distanceTo(collision,{0,-3,-4.5f},{0,-1,0}) == doctest::Approx(.768f));
        for (float x : {-1.85f,-1.48f,-1.11f,1.11f,1.48f,1.85f}) {
            CHECK(distanceTo(collision,{x,-4.21f,-.25f},{0,0,-1}) >= 5.2f);
            CHECK(distanceTo(collision,{x,-3.79f,-.25f},{0,0,-1}) >= 5.2f);
        }
        for (float x : {-.39f,0.f,.39f}) {
            CHECK(distanceTo(collision,{x,-4.12f,0},{0,0,-1}) >= 3.95f);
            CHECK(distanceTo(collision,{x,-4.12f,0},{0,1,0}) > 5.f);
        }
    }
}
