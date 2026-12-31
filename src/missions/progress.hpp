#pragma once

#include "mission_store.hpp"

#include <cstdint>
#include <filesystem>

namespace missions {

class Progress {
public:
    explicit Progress(std::filesystem::path file, std::uint64_t seed = 0,
                      const std::filesystem::path& legacy = {});

    bool passed(std::uint64_t seed, int id) const;
    void pass(std::uint64_t seed, int id);
    int count(std::uint64_t seed) const;

    float percent(std::uint64_t seed) const;
    bool trophy(std::uint64_t seed) const;
    void award(std::uint64_t seed);
    bool save() const;
    void inherit(std::uint64_t seed, const Progress& previous);

private:
    std::filesystem::path file_;
    saves::MissionRecords seeds_;
};

}
