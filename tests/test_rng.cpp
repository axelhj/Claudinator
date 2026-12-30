#include "rng.hpp"
#include "noise.hpp"

#include <doctest.h>

#include <array>
#include <bit>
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
    static_assert(rng::hash(1, 2, 3) == rng::hash(1, 2, 3));                           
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
    for (int h : hits) CHECK(h > 800);               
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


// Uncached reference for comparing the actual interpolated values, even
// when consecutive samples overwrite each other in the lattice cache.
static double directGradient(std::uint64_t seed, glm::dvec2 p) {
    static constexpr double d = 0.70710678118654752;
    static constexpr std::array<glm::dvec2, 8> kDirs{{
        {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {d, d}, {-d, d}, {d, -d}, {-d, -d}}};
    const glm::dvec2 i = glm::floor(p);
    const glm::dvec2 f = p - i;
    const int ix = static_cast<int>(i.x), iz = static_cast<int>(i.y);
    const auto corner = [&](int dx, int dz) {
        const glm::dvec2 g = kDirs[rng::hash(seed, ix + dx, iz + dz) & 7u];
        return glm::dot(g, f - glm::dvec2(dx, dz));
    };
    const auto fade = [](double t) { return t * t * t * (t * (t * 6.0 - 15.0) + 10.0); };
    const double u = fade(f.x), v = fade(f.y);
    const double a = glm::mix(corner(0, 0), corner(1, 0), u);
    const double b = glm::mix(corner(0, 1), corner(1, 1), u);
    return std::clamp(glm::mix(a, b, v) * 1.41421356, -1.0, 1.0);
}

TEST_CASE("noise lattice keeps every bit across world changes, collisions and mixed frequencies") {
    const auto bits=[](double value) { return std::bit_cast<std::uint64_t>(value); };
    // These deliberate collisions cover the zero-initialized first slot,
    // a change in only the high bit of the world seed, and both axes.
    for (int i=0;i<48;++i) {
        const auto f=glm::dvec2(i/49.,(i*7%43)/44.);
        for (auto seed:{0ull,512ull,0x8000000000000000ull,0ull,42ull,50ull,42ull})
            for (auto tile:{glm::dvec2(0.),{512.,0.},{0.,-512.},{-512.,512.},{0.,0.}}) {
                const auto p=tile+f;
                CHECK(bits(noise::gradient(seed,p))==bits(directGradient(seed,p)));
            }
    }
    Rng rng(150);
    for (int i=0;i<800;++i) {
        const auto p=glm::dvec2(rng.uniform(-2.e6f,2.e6f),rng.uniform(-2.e6f,2.e6f));
        const auto seed=i%2 ? 42ull : 50ull;
        for (double wavelength:{4800.,37.,620000.,4800.}) {
            const int count=1+i%6;
            auto at=p/wavelength;
            double sum=0.,ridges=0.,total=0.,amp=1.;
            for (int o=0;o<count;++o) {
                const auto g=directGradient(rng::hash(seed,o),at);
                const double r=1.-std::abs(g);
                sum+=amp*g;
                ridges+=amp*r*r;
                total+=amp;
                amp*=.5;
                at=at*2.+glm::dvec2(17.3,-9.1);
            }
            CHECK(bits(noise::fbm(seed,p/wavelength,count))==bits(sum/total));
            CHECK(bits(noise::ridged(seed,p/wavelength,count))==bits(ridges/total));
        }
    }
}
