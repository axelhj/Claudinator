#include "gen/colliders.hpp"
#include "physics.hpp"
#include "railway_curve.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>

TEST_CASE("railway: a closed, graded loop round the mainland with stations, bridged over roads and water") {
    for (const std::uint64_t seed : {42ull, 7ull}) {
        CAPTURE(seed);
        const auto t0 = std::chrono::steady_clock::now();
        const town::Plan& plan = planOf(seed);
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        const town::Railway& rail = plan.railway();
        REQUIRE_FALSE(rail.empty());
        const std::size_t n = rail.pts.size();
        double steepest = 0.0, bridged = 0.0, sharpest = 1e9;
        int low = 0;
        for (std::size_t i = 0; i < n; ++i) {
            const std::size_t j = rail.next(i);
            CHECK(glm::length(rail.pts[j] - rail.pts[i]) == doctest::Approx(rail.step).epsilon(0.05));
            steepest = std::max(steepest, std::abs(double(rail.height[j] - rail.height[i])) / rail.step);
            bridged += rail.bridge[i] ? rail.step : 0.0;
            if (!rail.bridge[i] && !rail.tunnel[i] && std::abs(float(plan.island().ground(rail.pts[i])) - (rail.height[i] - float(town::kRailFloor))) > 0.05f &&
                plan.island().ground(rail.pts[i]) > rail.height[i] - town::kRailFloor) ++low;                         
                                                       
            const glm::dvec2 a = rail.at(double(i) * rail.step - 100.0), b = rail.pts[i], c = rail.at(double(i) * rail.step + 100.0);
            const double turn = std::acos(std::clamp(glm::dot(glm::normalize(b - a), glm::normalize(c - b)), -1.0, 1.0));
            if (turn > 1e-6) sharpest = std::min(sharpest, 100.0 / turn);
        }
        MESSAGE("seed " << seed << ": plan " << secs << " s, line " << rail.length() / 1000.0 << " km, " << rail.stations.size()
                        << " stations, bridges " << bridged / 1000.0 << " km, steepest " << steepest * 100.0 << " %, sharpest radius "
                        << sharpest << " m");
        CHECK(rail.length() > 60000.0);
        CHECK(steepest < town::kRailGrade + 0.006);
        CHECK(low == 0);
        CHECK(bridged < 0.3 * rail.length());
        REQUIRE(rail.stations.size() >= 3);
        CHECK(std::any_of(rail.stations.begin(), rail.stations.end(), [](const town::RailStation& s) { return s.town == 0; }));
        for (std::size_t k = 0; k < rail.stations.size(); ++k) {
            const town::RailStation& st = rail.stations[k];
            float lo = 1e9f, hi = -1e9f;
            for (double s = st.s - town::kPlatform * 0.5; s <= st.s + town::kPlatform * 0.5; s += rail.step) {
                lo = std::min(lo, float(rail.heightAt(s))), hi = std::max(hi, float(rail.heightAt(s)));
            }
            CHECK(hi - lo < 0.3f);                              
            if (k > 0) CHECK(st.s - rail.stations[k - 1].s > 1500.0);
        }
                                                     
        int crossings = 0, under = 0;
        for (std::size_t r = 0; r < plan.roads().roads.size(); ++r) {
            const town::Road& road = plan.roads().roads[r];
            for (std::size_t k = 1; k < road.pts.size(); ++k)
                for (double f = 0.0; f < 1.0; f += 2.0 / std::max(2.0, glm::length(road.pts[k] - road.pts[k - 1]))) {
                    const glm::dvec2 p = glm::mix(road.pts[k - 1], road.pts[k], f);
                    const double s = rail.arcNear(p, 1.0);
                    if (s < 0.0) continue;
                    ++crossings;
                    if (rail.heightAt(s) < town::surfaceHeight(plan.island(), plan.roads(), int(r), p) + town::kRailClear - 0.6 || !rail.bridgeAt(s))
                        ++under;
                }
        }
        MESSAGE("road crossings sampled " << crossings << ", too low or unbridged " << under);
        CHECK(under == 0);
    }
}

TEST_CASE("tickets: an arrival lies on each platform in front of its machine") {
    const auto& plan = planOf(42);
    const auto& rail = plan.railway();
    const int main = rail.mainStation(plan.towns());
    REQUIRE(main >= 0);
    const auto& stop = rail.stations[std::size_t(main)];
    for (const int side : {-1, 1}) {
        const auto p = rail.platform(stop, side);
        CHECK(glm::distance(p.arrival, p.machine) > 1.0);
        CHECK(glm::distance(p.arrival, p.machine) < 2.0);
        CHECK(p.arrival.y == p.machine.y);
        phys::World world;
        const auto cell = grid::cellAt(p.arrival.x, p.arrival.z);
        for (int dx = -1; dx <= 1; ++dx)
            for (int dz = -1; dz <= 1; ++dz)
                world.addStatic(gen::cellColliders(plan, {cell.x + dx, cell.z + dz}));
        world.step();
        const float y = world.groundBelow(float(p.arrival.x), float(p.arrival.z), float(p.arrival.y + 0.3), float(p.arrival.y - 0.3));
        CHECK(y >= p.arrival.y - 0.03);                                         
        CHECK(y <= p.arrival.y + 0.2);
    }
}

TEST_CASE("railway curves: smooth a tight bend without moving remote track") {
    std::vector<glm::dvec2> points;
    constexpr int n = 1200;
    constexpr double pi = 3.14159265358979323846;
    for (int i = 0; i < n; ++i) {
        const double a = 2.0 * pi * i / n;
        points.push_back(glm::dvec2(std::cos(a), std::sin(a)) * 2000.0);
    }
    points[0].x -= 100.0;
    const auto original = points;
    const auto minimumRadius = [](const auto& line) {
        double radius = 1e9;
        for (std::size_t i = 0; i < line.size(); ++i) {
            const auto a = line[i] - line[(i + line.size() - 1) % line.size()];
            const auto b = line[(i + 1) % line.size()] - line[i];
            const double turn = std::acos(std::clamp(glm::dot(glm::normalize(a), glm::normalize(b)), -1.0, 1.0));
            radius = std::min(radius, std::min(glm::length(a), glm::length(b)) / std::max(turn, 1e-9));
        }
        return radius;
    };
    const double before = minimumRadius(points);
    town::rail_detail::smoothTightCurves(points, 2.0 * pi * 2000.0 / n);
    CHECK(minimumRadius(points) > before * 2.0);
    for (std::size_t i = 0; i < points.size(); ++i) {
        CHECK(std::isfinite(points[i].x));
        CHECK(std::isfinite(points[i].y));
        if (i > n / 3 && i < 2 * n / 3) CHECK(points[i] == original[i]);
    }
    std::vector<glm::dvec2> shortLine{{0.0, 0.0}, {10.0, 0.0}};
    const auto saved = shortLine;
    town::rail_detail::smoothTightCurves(shortLine, 10.0);
    CHECK(shortLine == saved);
}
