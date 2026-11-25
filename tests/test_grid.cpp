#include "grid.hpp"

#include <doctest.h>

using namespace grid;

TEST_CASE("floorDiv and floorMod round toward -infinity") {
    CHECK(floorDiv(0, 32) == 0);
    CHECK(floorDiv(31, 32) == 0);
    CHECK(floorDiv(32, 32) == 1);
    CHECK(floorDiv(-1, 32) == -1);
    CHECK(floorDiv(-32, 32) == -1);
    CHECK(floorDiv(-33, 32) == -2);
    CHECK(floorMod(-1, 32) == 31);
    CHECK(floorMod(-32, 32) == 0);
    CHECK(floorMod(33, 32) == 1);
}

TEST_CASE("tileAt puts boundaries in the tile above them") {
    CHECK(tileAt(0.0, 0.0) == TileCoord{0, 0});
    CHECK(tileAt(7.999, 8.0) == TileCoord{0, 1});
    CHECK(tileAt(-0.001, -8.0) == TileCoord{-1, -1});
    CHECK(tileAt(-8.001, 1000.0) == TileCoord{-2, 125});
}

TEST_CASE("cell and local tile round-trip for every tile in a band of cells") {
    for (int x = -70; x < 70; ++x)
        for (int z = -70; z < 70; z += 3) {
            const TileCoord t{x, z};
            const TileCoord l = localTile(t);
            REQUIRE(l.x >= 0);
            REQUIRE(l.x < kCellTiles);
            REQUIRE(l.z >= 0);
            REQUIRE(l.z < kCellTiles);
            REQUIRE(worldTile(cellOf(t), l) == t);
        }
}

TEST_CASE("positions round-trip through tiles and cells") {
    const double xs[] = {-8191.5, -300.25, -0.5, 0.0, 3.0, 255.9, 256.0, 8191.9};
    for (double x : xs)
        for (double z : xs) {
            const TileCoord t = tileAt(x, z);
            const glm::dvec2 o = tileOrigin(t);
            CHECK(x >= o.x);
            CHECK(x < o.x + kTileSize);
            CHECK(z >= o.y);
            CHECK(z < o.y + kTileSize);
            CHECK(tileAt(tileCentre(t).x, tileCentre(t).y) == t);

            const CellCoord c = cellAt(x, z);
            const glm::dvec2 co = cellOrigin(c);
            CHECK(x >= co.x);
            CHECK(x < co.x + kCellSize);
            CHECK(cellOf(t) == c);
            CHECK(inWorld(c));
        }
}

TEST_CASE("world bounds") {
    CHECK(kCellSize == 256.0);
    CHECK(kWorldHalf == 8192.0);
    CHECK(inWorld(cellAt(-kWorldHalf, -kWorldHalf)));
    CHECK(inWorld(cellAt(kWorldHalf - 0.01, kWorldHalf - 0.01)));
    CHECK_FALSE(inWorld(cellAt(kWorldHalf, 0.0)));
    CHECK_FALSE(inWorld(cellAt(0.0, -kWorldHalf - 0.01)));
    CHECK(inWorld(TileCoord{-1024, 1023}));
    CHECK_FALSE(inWorld(TileCoord{1024, 0}));
}

TEST_CASE("zones are rings from downtown outward") {
    CHECK(zoneAt(TileCoord{0, 0}) == Zone::Downtown);
    Zone prev = Zone::Downtown;
    for (int x = 0; x < 1024; ++x) {  // walk out along +X: zones never step back inward
        const Zone z = zoneAt(TileCoord{x, 0});
        CHECK(static_cast<int>(z) >= static_cast<int>(prev));
        prev = z;
    }
    CHECK(prev == Zone::Rural);
    CHECK(zoneAt(tileAt(0.0, 1500.0)) == Zone::Residential);
    CHECK(planTile(TileCoord{-3, 4}).use == Use::Lot);
    CHECK(planTile(TileCoord{-3, 4}).zone == Zone::Downtown);
}

TEST_CASE("ground is flat until terrain") {
    CHECK(groundHeight(TileCoord{5, -9}) == 0.0f);
    CHECK(groundHeight(-1234.5, 777.0) == 0.0f);
}
