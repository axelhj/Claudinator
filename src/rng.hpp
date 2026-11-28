// Seeded randomness (pure). Every generator gets its own Rng from hash(seed, cellX, cellZ, idx),
// so results never depend on the order cells are loaded. Never use std:: distributions here:
// their output differs between standard libraries, and worlds must be the same everywhere.
#pragma once

#include <cassert>
#include <concepts>
#include <cstdint>
#include <iterator>

namespace rng {

inline constexpr std::uint64_t kGolden = 0x9E3779B97F4A7C15ull;

// SplitMix64 finaliser: a strong 64-bit bit mixer.
constexpr std::uint64_t mix64(std::uint64_t z) {
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

// Order-sensitive hash of a seed and any number of integers (negatives are fine).
template <std::integral... Ts>
constexpr std::uint64_t hash(std::uint64_t seed, Ts... parts) {
    std::uint64_t h = mix64(seed + kGolden);
    ((h = mix64((h ^ static_cast<std::uint64_t>(static_cast<std::int64_t>(parts))) + kGolden)),
     ...);
    return h;
}

}  // namespace rng

// SplitMix64 stream: tiny state, passes BigCrush, plenty for procedural content.
class Rng {
public:
    explicit constexpr Rng(std::uint64_t seed) : state_(seed) {}

    constexpr std::uint64_t next() { return rng::mix64(state_ += rng::kGolden); }

    // Uniform in [0, n); n must be > 0. Multiply-shift: bias below n / 2^32, irrelevant here.
    constexpr std::uint32_t below(std::uint32_t n) {
        assert(n > 0);
        return static_cast<std::uint32_t>(((next() >> 32) * n) >> 32);
    }
    // Uniform integer in [lo, hi], both inclusive.
    constexpr int range(int lo, int hi) {
        assert(lo <= hi);
        return lo + static_cast<int>(below(static_cast<std::uint32_t>(hi - lo) + 1u));
    }
    // Uniform float in [0, 1) (24 bits, so 1.0 is never returned).
    constexpr float uniform() { return static_cast<float>(next() >> 40) * 0x1p-24f; }
    constexpr float uniform(float lo, float hi) { return lo + (hi - lo) * uniform(); }
    constexpr bool chance(float p) { return uniform() < p; }

    // A random element of a non-empty indexable container.
    template <class C>
    constexpr auto& pick(C& c) {
        assert(std::size(c) > 0);
        return c[below(static_cast<std::uint32_t>(std::size(c)))];
    }

private:
    std::uint64_t state_;
};
