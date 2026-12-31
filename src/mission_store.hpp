#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <set>

namespace saves {

struct MissionRecord {
    std::set<int> ids;
    bool trophy = false;
    bool imported = false;
};

using MissionRecords = std::map<std::uint64_t, MissionRecord>;
bool readMissions(const std::filesystem::path& file, MissionRecords& records);
bool writeMissions(const std::filesystem::path& file, const MissionRecords& records);

}
