#include "shader_src.hpp"

#include <doctest.h>

#include <map>

namespace {

ShaderLoader fakeFiles(std::map<std::string, std::string> files) {
    return [files = std::move(files)](const std::string& name) -> std::optional<std::string> {
        const auto it = files.find(name);
        if (it == files.end()) return std::nullopt;
        return it->second;
    };
}

}  // namespace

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
