                                                                                                
                                                                                                
                                                                       
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <set>

namespace missions {

class Progress {
public:
    explicit Progress(std::filesystem::path file);                          

    bool passed(std::uint64_t seed, int id) const;
    void pass(std::uint64_t seed, int id);          
    int count(std::uint64_t seed) const;
                               
    float percent(std::uint64_t seed) const;
    bool trophy(std::uint64_t seed) const;
    void award(std::uint64_t seed);          
    bool save() const;

private:
    struct Seed {
        std::set<int> ids;
        bool trophy = false;
    };
    std::filesystem::path file_;
    std::map<std::uint64_t, Seed> seeds_;
};

}                       
