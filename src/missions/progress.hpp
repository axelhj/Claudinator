// Mission progress kept between games (pure: plain file IO, no SDL). `missions.txt` next to the
// exe has one line per seed: "<seed>: <passed ids>", and "trophy" at the end once that seed was
// completed. Unknown lines are skipped; every change is saved at once.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <set>

namespace missions {

class Progress {
public:
    explicit Progress(std::filesystem::path file);  // loads it if it exists

    bool passed(std::uint64_t seed, int id) const;
    void pass(std::uint64_t seed, int id);  // saves
    int count(std::uint64_t seed) const;
    // Of all kMissions, 0-100.
    float percent(std::uint64_t seed) const;
    bool trophy(std::uint64_t seed) const;
    void award(std::uint64_t seed);  // saves
    bool save() const;

private:
    struct Seed {
        std::set<int> ids;
        bool trophy = false;
    };
    std::filesystem::path file_;
    std::map<std::uint64_t, Seed> seeds_;
};

}  // namespace missions
