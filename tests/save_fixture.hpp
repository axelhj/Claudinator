#pragma once

#include <doctest.h>

#include <chrono>
#include <filesystem>

namespace save_test {
struct Folder {
    std::filesystem::path path;
    Folder() {
        path=std::filesystem::temp_directory_path()/
            ("town-state-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        REQUIRE(std::filesystem::create_directory(path));
    }
    ~Folder() {
        std::error_code ec;
        for (auto& f:std::filesystem::directory_iterator(path,ec)) std::filesystem::remove(f.path(),ec);
        std::filesystem::remove(path,ec);
    }
};
}
