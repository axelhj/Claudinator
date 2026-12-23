#include "shader_src.hpp"
#include "vulkan_shader.hpp"

#include <doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>

namespace {

ShaderLoader fakeFiles(std::map<std::string, std::string> files) {
    return [files = std::move(files)](const std::string& name) -> std::optional<std::string> {
        const auto it = files.find(name);
        if (it == files.end()) return std::nullopt;
        return it->second;
    };
}

}              

TEST_CASE("file without includes passes through unchanged") {
    std::string err;
    const auto src = expandIncludes("a.frag", fakeFiles({{"a.frag", "#version 460\nvoid main(){}\n"}}), err);
    REQUIRE(src);
    CHECK(src->text == "#version 460\nvoid main(){}\n");
    CHECK(src->files.size() == 1);
}

TEST_CASE("include is spliced in with #line markers") {
    std::string err;
    const auto src = expandIncludes(
        "a.frag",
        fakeFiles({{"a.frag", "#version 460\r\n  #include \"c.glsl\"\r\nX\r\n"}, {"c.glsl", "C\n"}}),
        err);
    REQUIRE(src);
    CHECK(src->text == "#version 460\n#line 1 1\nC\n#line 3 0\nX\n");
    CHECK(src->files == std::vector<std::string>{"a.frag", "c.glsl"});
}

TEST_CASE("nested includes expand") {
    std::string err;
    const auto src = expandIncludes(
        "a", fakeFiles({{"a", "#include \"b\"\n"}, {"b", "#include \"c\"\n"}, {"c", "C\n"}}), err);
    REQUIRE(src);
    CHECK(src->text.find("C\n") != std::string::npos);
    CHECK(src->files.size() == 3);
}

TEST_CASE("missing include is an error naming the file") {
    std::string err;
    CHECK_FALSE(expandIncludes("a", fakeFiles({{"a", "#include \"nope.glsl\"\n"}}), err));
    CHECK(err.find("nope.glsl") != std::string::npos);
}

TEST_CASE("include cycle is an error, not a hang") {
    std::string err;
    CHECK_FALSE(expandIncludes("a", fakeFiles({{"a", "#include \"b\"\n"}, {"b", "#include \"a\"\n"}}), err));
    CHECK(err.find("cycle") != std::string::npos);
}

TEST_CASE("an included whole shader loses its #version (variants)") {
    std::string err;
    const auto src = expandIncludes("b.frag", fakeFiles({{"b.frag", "#version 460\n#define X\n#include \"a.frag\"\n"},
                                                         {"a.frag", "#version 460\nvoid main(){}\n"}}), err);
    REQUIRE(src);
    CHECK(src->text == "#version 460\n#define X\n#line 1 1\n\nvoid main(){}\n#line 4 0\n");
}

TEST_CASE("every Vulkan shader stage compiles through the linked compiler") {
    const std::filesystem::path dir(TOWN_SHADER_DIR);
    const ShaderLoader load = [&dir](const std::string& name) -> std::optional<std::string> {
        std::ifstream input(dir / name);
        if (!input) return std::nullopt;
        return std::string(std::istreambuf_iterator<char>(input), {});
    };

    std::size_t count = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        const auto extension = entry.path().extension();
        if (extension != ".vert" && extension != ".frag") continue;

        ++count;
        const auto name = entry.path().filename().string();
        CAPTURE(name);
        std::string log;
        const auto source = expandIncludes(name, load, log);
        INFO(log);
        REQUIRE(source);
        const auto stage = extension == ".vert" ? vk::ShaderStage::vertex : vk::ShaderStage::fragment;
        const auto spirv = vk::compileShader(stage, *source, log);
        INFO(log);
        REQUIRE(spirv.size() >= 5);
        CHECK(spirv.front() == 0x07230203u);
    }
    CHECK(count > 0);
}
