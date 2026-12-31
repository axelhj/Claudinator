#include "map_patrol.hpp"

#include <doctest.h>

TEST_CASE("map keeps spotted police on the rotating compass rim and flashes while paused") {
    using Patrol=town::MapPatrol;
    const glm::dvec2 player(8491201.,-7424381.);
    const auto near=player+glm::dvec2(4.,-38.);
    CHECK(Patrol::bearing(player,near,172.)==near);
    CHECK(Patrol::bearing(player,player,172.)==player);
    const auto far=player+glm::dvec2(400.,-300.);
    const auto rim=Patrol::bearing(player,far,172.);
    CHECK(glm::distance(player,rim)==doctest::Approx(172.));
    CHECK(glm::dot(glm::normalize(rim-player),glm::normalize(far-player))==doctest::Approx(1.));
    CHECK(Patrol::bright(1.59));
    CHECK_FALSE(Patrol::bright(1.99));
    CHECK(Patrol::bright(2.37));
}
