// Build each neighbourhood's street layout independently, then merge results in stable order.
#pragma once

#include "roads.hpp"

#include <algorithm>
#include <atomic>
#include <thread>

namespace town {

inline std::vector<std::vector<Road>> buildStreetLayouts(
    const terrain::Island& land, const std::vector<Neighbourhood>& hoods,
    std::vector<std::optional<SquareSite>>& squares) {
    std::vector<std::vector<Road>> layouts(hoods.size());
    squares.resize(hoods.size());
    std::atomic_size_t next{0};
    const auto count = std::min<std::size_t>(
        hoods.size(), std::clamp(std::thread::hardware_concurrency(), 1u, 6u));
    {
        std::vector<std::jthread> workers;
        workers.reserve(count);
        for (std::size_t worker = 0; worker < count; ++worker)
            workers.emplace_back([&] {
                for (std::size_t h = next.fetch_add(1); h < hoods.size(); h = next.fetch_add(1))
                    layouts[h] = buildStreets(land, hoods, int(h), squares[h]);
            });
    }
    return layouts;
}

}  // namespace town
