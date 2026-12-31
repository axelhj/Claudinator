#include "missions/progress.hpp"

#include "missions/mission.hpp"

#include <fstream>
#include <sstream>
#include <string>
#include <utility>

namespace missions {

Progress::Progress(std::filesystem::path file, std::uint64_t worldSeed,
                   const std::filesystem::path& legacy) : file_(std::move(file)) {
    if (file_.empty() || !saves::readMissions(file_, seeds_) || legacy.empty()) return;
    if (seeds_[worldSeed].imported) return;
    std::ifstream in(legacy);
    if (!in) return;
    auto record = seeds_[worldSeed];
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream s(line);
        std::uint64_t seed = 0;
        char colon = 0;
        if (!(s >> seed >> colon) || colon != ':') continue;
        if (seed != worldSeed) continue;
        std::string word;
        while (s >> word) {
            if (word == "trophy") record.trophy = true;
            else if (word.find_first_not_of("0123456789") == std::string::npos && word.size() < 4) {
                const int id = std::stoi(word);
                if (id < kMissions) record.ids.insert(id);
            }
        }
    }
    if (in.bad()) return;
    record.imported = true;
    seeds_[worldSeed] = std::move(record);
    save();
}

bool Progress::passed(std::uint64_t seed, int id) const {
    const auto it = seeds_.find(seed);
    return it != seeds_.end() && it->second.ids.count(id) > 0;
}

void Progress::pass(std::uint64_t seed, int id) {
    if (id < 0 || id >= kMissions || !seeds_[seed].ids.insert(id).second) return;
    save();
}

int Progress::count(std::uint64_t seed) const {
    const auto it = seeds_.find(seed);
    return it == seeds_.end() ? 0 : int(it->second.ids.size());
}

float Progress::percent(std::uint64_t seed) const { return 100.0f * float(count(seed)) / float(kMissions); }

bool Progress::trophy(std::uint64_t seed) const {
    const auto it = seeds_.find(seed);
    return it != seeds_.end() && it->second.trophy;
}

void Progress::award(std::uint64_t seed) {
    if (seeds_[seed].trophy) return;
    seeds_[seed].trophy = true;
    save();
}

// A mission can finish after the next province has started loading.
void Progress::inherit(std::uint64_t seed, const Progress& previous) {
    auto it = previous.seeds_.find(seed);
    if (it == previous.seeds_.end()) return;
    auto& current = seeds_[seed];
    const auto& from = it->second;
    current.ids.insert(from.ids.begin(), from.ids.end());
    current.trophy |= from.trophy;
    current.imported |= from.imported;
}

bool Progress::save() const {
    return file_.empty() || saves::writeMissions(file_, seeds_);
}

}
