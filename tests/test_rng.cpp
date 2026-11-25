#include "rng.hpp"

#include <doctest.h>

#include <array>
#include <set>

TEST_CASE("Rng matches reference SplitMix64 (worlds must not change by accident)") {
    Rng r(0);
    CHECK(r.next() == 0xE220A8397B1DCDAFull);
}

TEST_CASE("same seed gives the same stream, different seeds differ") {
    Rng a(42), b(42), c(43);
    for (int i = 0; i < 100; ++i) {
        const std::uint64_t va = a.next();
        CHECK(va == b.next());
        CHECK(va != c.next());
    }
}

TEST_CASE("hash is deterministic, order-sensitive and seed-sensitive") {
    CHECK(rng::hash(7, 3, -5, 2) == rng::hash(7, 3, -5, 2));
    CHECK(rng::hash(7, 3, -5, 2) != rng::hash(7, -5, 3, 2));
    CHECK(rng::hash(7, 3, -5, 2) != rng::hash(8, 3, -5, 2));
    CHECK(rng::hash(7, 1) != rng::hash(7, 1, 0));
    static_assert(rng::hash(1, 2, 3) == rng::hash(1, 2, 3));  // usable at compile time
}

TEST_CASE("hash has no collisions over every cell and a few indices") {
    std::set<std::uint64_t> seen;
    for (int x = -32; x < 32; ++x)
        for (int z = -32; z < 32; ++z)
            for (int i = 0; i < 8; ++i) seen.insert(rng::hash(42, x, z, i));
    CHECK(seen.size() == 64u * 64u * 8u);
}

TEST_CASE("uniform stays in [0, 1) with a sensible mean") {
    Rng r(1);
    double sum = 0.0;
    constexpr int kN = 20000;
    for (int i = 0; i < kN; ++i) {
        const float u = r.uniform();
        REQUIRE(u >= 0.0f);
        REQUIRE(u < 1.0f);
        sum += u;
    }
    CHECK(sum / kN == doctest::Approx(0.5).epsilon(0.02));
    const float v = r.uniform(-3.0f, 5.0f);
    CHECK(v >= -3.0f);
    CHECK(v < 5.0f);
}

TEST_CASE("range is inclusive and hits every value") {
    Rng r(2);
    std::array<int, 7> hits{};
    for (int i = 0; i < 7000; ++i) {
        const int v = r.range(-3, 3);
        REQUIRE(v >= -3);
        REQUIRE(v <= 3);
        ++hits[static_cast<std::size_t>(v + 3)];
    }
    for (int h : hits) CHECK(h > 800);  // ~1000 each
}

TEST_CASE("chance and pick") {
    Rng r(3);
    int yes = 0;
    for (int i = 0; i < 10000; ++i) yes += r.chance(0.25f) ? 1 : 0;
    CHECK(yes == doctest::Approx(2500).epsilon(0.08));
    CHECK_FALSE(r.chance(0.0f));

    const std::array<int, 3> items{10, 20, 30};
    std::set<int> got;
    for (int i = 0; i < 100; ++i) got.insert(r.pick(items));
    CHECK(got == std::set<int>{10, 20, 30});
}
