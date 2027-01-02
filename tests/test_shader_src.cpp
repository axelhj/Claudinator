#include "coast_reflection.hpp"
#include "shader_src.hpp"
#include "startup_task.hpp"
#include "shader_archive.hpp"
#include <sstream>
#include <thread>
#include "plant_shader.hpp"
#include "vulkan_shader.hpp"
#include "vulkan_draw.hpp"
#include "daylight.hpp"
#include "facade_light.hpp"

#include <doctest.h>
#include <SPIRV/spirv.hpp11>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>

namespace {

std::optional<std::string> loadProjectShader(const std::string& name) {
    std::ifstream input(std::filesystem::path(TOWN_SHADER_DIR) / name);
    if (!input) return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(input), {});
}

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
    std::size_t count = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        const auto extension = entry.path().extension();
        if (extension != ".vert" && extension != ".frag") continue;

        ++count;
        const auto name = entry.path().filename().string();
        CAPTURE(name);
        std::string log;
        const auto source = expandIncludes(name, loadProjectShader, log);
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

TEST_CASE("CPU draw members match the Vulkan shader's std140 offsets") {
    constexpr std::size_t offsets[] = {
#define DRAW_VALUE(Type, Name) offsetof(vk::DrawUniforms, Name),
#define DRAW_DEFAULT(Type, Name, Value) DRAW_VALUE(Type, Name)
#define DRAW_ARRAY(Type, Name, Size) DRAW_VALUE(Type, Name)
#include "../shaders/draw_members.glsl"
#undef DRAW_ARRAY
#undef DRAW_DEFAULT
#undef DRAW_VALUE
    };
    std::string log;
    const auto source = expandIncludes("particle.vert", loadProjectShader, log);
    INFO(log);
    REQUIRE(source);
    const auto words = vk::compileShader(vk::ShaderStage::vertex, *source, log);
    INFO(log);
    REQUIRE(words.size() >= 5);
    REQUIRE(words.front() == spv::MagicNumber);

    // The smoke shader also reads the street lights in the Daylight block.
    constexpr auto skyBytes=sizeof(decltype(dayclock::Light{}.uniforms()));
    constexpr std::size_t lighting[] = {0,16,32,36,40,44,48,64,80,
        skyBytes+offsetof(fire::FacadeBlock,header),skyBytes+offsetof(fire::FacadeBlock,patches)};
    std::uint32_t drawId=0, lightId=0;
    std::size_t checked = 0, lightsChecked=0;
    for (std::size_t i = 5; i < words.size();) {
        const auto count = words[i] >> spv::WordCountShift;
        REQUIRE(count > 0);
        REQUIRE(count <= words.size() - i);
        const auto opcode = static_cast<spv::Op>(words[i] & spv::OpCodeMask);
        if (opcode==spv::Op::OpName && count>=3) {
            const auto* name=reinterpret_cast<const char*>(&words[i+2]);
            if (std::strcmp(name,"Draw")==0) drawId=words[i+1];
            if (std::strcmp(name,"Daylight")==0) lightId=words[i+1];
        }
        if (opcode == spv::Op::OpMemberDecorate && count == 5
            && words[i + 3] == static_cast<unsigned>(spv::Decoration::Offset)) {
            const auto member = words[i + 2];
            CAPTURE(member);
            if (words[i+1]==drawId) {
                REQUIRE(member < std::size(offsets));
                CHECK(words[i + 4] == offsets[member]);
                ++checked;
            } else if (words[i+1]==lightId) {
                REQUIRE(member < std::size(lighting));
                CHECK(words[i+4]==lighting[member]);
                ++lightsChecked;
            }
        }
        i += count;
    }
    CHECK(checked == std::size(offsets));
    CHECK(lightsChecked == std::size(lighting));
}

TEST_CASE("the game's graphics shader pairs link under Vulkan rules") {
    struct Files { const char* vertex; const char* fragment; };
    constexpr Files programs[] = {
        {"pbr.vert", "pbr.frag"}, {"pbr.vert", "tree_footprint.frag"},
        {"bark.vert", "bark.frag"}, {"bark.vert", "bark_alpha.frag"},
        {"leaf.vert", "leaf.frag"}, {"leaf.vert", "leaf_alpha.frag"},
        {"atlas.vert", "atlas.frag"}, {"atlas.vert", "atlas_alpha.frag"},
        {"fullscreen.vert", "alpha_composite.frag"},
        {"fullscreen.vert", "contact_shade.frag"},
        {"fullscreen.vert", "sky.frag"}, {"fullscreen.vert", "clouds.frag"},
        {"fullscreen.vert", "cloud_blur.frag"}, {"fullscreen.vert", "cloud_up.frag"},
        {"fullscreen.vert", "tonemap.frag"}, {"shadow.vert", "shadow.frag"},
        {"ocean.vert", "ocean.frag"}, {"ocean.vert", "ocean_single.frag"}, {"ocean.vert", "ocean_coast.frag"}, {"marker.vert", "marker.frag"},
        {"precipitation.vert", "precipitation.frag"},
        {"particle.vert", "particle.frag"}, {"fullscreen.vert", "bake_leaves.frag"},
        {"fullscreen.vert", "bake_material.frag"}, {"fullscreen.vert", "bake_clouds.frag"},
        {"fullscreen.vert", "bake_sky.frag"}, {"pbr.vert", "bake_impostor.frag"}
    };
    const ShaderLoader load = [](const std::string& name) -> std::optional<std::string> {
        if (auto source=plantShader(name)) return source;
        if (name == "ocean_coast.frag")
            return "#version 460 core\n#define COAST_REFLECTIONS\n#include \"ocean.frag\"\n";
        if (name == "ocean_single.frag")
            return "#version 460 core\n#define OCEAN_SINGLE_OUTPUT\n#define COAST_REFLECTIONS\n#include \"ocean.frag\"\n";
        return loadProjectShader(name);
    };
    for (const auto& files : programs) {
        CAPTURE(files.vertex);
        CAPTURE(files.fragment);
        std::string log;
        const auto vertex = expandIncludes(files.vertex, load, log);
        REQUIRE_MESSAGE(vertex, log);
        const auto fragment = expandIncludes(files.fragment, load, log);
        REQUIRE_MESSAGE(fragment, log);
        const auto result = vk::compileProgram(*vertex, *fragment, log);
        CHECK_MESSAGE(static_cast<bool>(result), log);
    }
}

TEST_CASE("scene draws upload all active arrays and omit unused ocean uniforms") {
    vk::DrawUniforms u;
    MESSAGE("default scene draw ",vk::sceneDrawBytes(u)," bytes of ",sizeof(u));
    CHECK(vk::sceneDrawBytes(u) < sizeof(u)/2);
    CHECK(vk::sceneDrawBytes(u)<=offsetof(vk::DrawUniforms,uTrackAt));
    u.uAtlasBatch=true;
    CHECK(vk::sceneDrawBytes(u)>=offsetof(vk::DrawUniforms,uAtlasFrames)+sizeof(u.uAtlasFrames));
    u.uAtlasBatch=false;
    u.uTrackCount=1;
    CHECK(vk::sceneDrawBytes(u)>=offsetof(vk::DrawUniforms,uTrackBox)+sizeof(u.uTrackBox));
    u.uHiddenSlotCount=1;
    CHECK(vk::sceneDrawBytes(u) >= offsetof(vk::DrawUniforms,uHiddenSlots)+sizeof(u.uHiddenSlots));
    u.uOpeningCount=1;
    CHECK(vk::sceneDrawBytes(u) >= offsetof(vk::DrawUniforms,uOpenings)+sizeof(u.uOpenings));
    u.uFenceHoleCount=1;
    CHECK(vk::sceneDrawBytes(u) >= offsetof(vk::DrawUniforms,uFenceHoles)+sizeof(u.uFenceHoles));
    CHECK(vk::sceneDrawBytes(u) < sizeof(u));
}

TEST_CASE("coastal reflections fade equally from sea and land with no pass overhead at altitude") {
    CHECK(coastReflectionWeight(4.,0.)==1.f);
    CHECK(coastReflectionWeight(90.,1050.)==0.f);
    CHECK(coastReflectionWeight(300.,30.)==0.f);
    for (double d=0.;d<1200.;d+=5.) {
        const auto w=coastReflectionWeight(5.,d);
        CHECK(w==coastReflectionWeight(5.,-d));
        CHECK(w>=coastReflectionWeight(5.,d+1.));
        CHECK(w>=coastReflectionWeight(157.,d));
    }
    Camera camera;
    CHECK(coastReflectionWeight(camera,0)==0.f);
}

namespace sun_glint {
using glm::dot;
using glm::vec3;
using std::min;
using std::sqrt;
constexpr float PI = 3.14159265f;
#include "../shaders/specular_filter.glsl"
}

TEST_CASE("glossy surfaces keep reflected energy as a highlight shrinks below a pixel") {
    using namespace sun_glint;
    const auto smooth = specularFootprint(vec3(0), vec3(0));
    const auto textured = specularFootprint(vec3(.24f,0,0), vec3(0,.15f,0));
    const auto edge = specularFootprint(vec3(2,0,0), vec3(0,2,0));
    CHECK(smooth > 0.f);
    CHECK(smooth < textured);
    CHECK(textured < edge);
    CHECK(edge < .05f);
    for (float finish : {0.f, .07f, .16f, .4f, .93f}) {
        float previous = 1.e7f;
        for (auto footprint : {smooth, textured, edge}) {
            float a = specularAlpha(finish, footprint);
            float peak = distributionGGX(1.f,a);
            CHECK(peak > 0.f);
            CHECK(peak < previous);
            CHECK(distributionGGX(1.00001f,a) == peak);
            previous = peak;
            // Integrate D(h) * cos(theta) over the hemisphere. Sampling
            // sin²(theta)=x³ concentrates bins around the clear coat's peak.
            double integral = 0.;
            constexpr int samples = 2048;
            for (int i=0; i<samples; ++i) {
                double x = (i+.5)/samples;
                integral += PI * distributionGGX(float(std::sqrt(1. - x*x*x)),a) * 3.*x*x / samples;
            }
            CHECK(std::abs(integral - 1.) < .005);
        }
    }
}

TEST_CASE("shader includes respect comments across directive boundaries") {
    std::string err;
    const auto src = expandIncludes("a", fakeFiles({
        {"a", "/*\n#include \"bad\"\n*/ #include \"ok\" /*\n#include \"bad\"\n*/\n"
              "// /*\n/* closed */ # include \"ok\"\n"},
        {"ok", "float x;\n"}}), err);
    REQUIRE(src);
    CHECK(src->files == std::vector<std::string>{"a", "ok", "ok"});
    CHECK(src->text.find("float x;\n#line 4 0") != std::string::npos);
    CHECK(src->text.find("float x;\n#line 8 0") != std::string::npos);
    CHECK_FALSE(expandIncludes("a", fakeFiles({{"a", "/*"}}), err));
}

TEST_CASE("graphics startup polls the UI thread throughout a slow compile and propagates errors") {
    const auto caller=std::this_thread::get_id();
    std::promise<void> finish;
    auto ready=finish.get_future();
    int polls=0;
    bool mainThread=true;
    const auto completed=startupTask([&] {
        return std::this_thread::get_id()!=caller &&
            ready.wait_for(std::chrono::seconds(3))==std::future_status::ready;
    },[&] {
        mainThread=mainThread && std::this_thread::get_id()==caller;
        if (++polls==3) finish.set_value();
    });
    CHECK(completed);
    CHECK(mainThread);
    CHECK(polls>=3);
    CHECK_THROWS_AS(startupTask([] { throw std::runtime_error("compile failed"); },[]{}),std::runtime_error);
}

TEST_CASE("startup shader count advances only after the driver creates each pipeline") {
    ShaderProgress progress;
    CHECK(std::string_view(progress.current().text())=="Compiling shaders");
    std::promise<void> resume;
    auto ready=resume.get_future();
    bool observed=false;
    const auto ok=startupTask([&] {
        const ShaderProgress::Watch watch(progress);
        ShaderProgress::startingPipeline();
        if (ready.wait_for(std::chrono::seconds(3))!=std::future_status::ready) return false;
        ShaderProgress::finishedPipeline();
        return true;
    },[&] {
        if (observed) return;
        const auto step=progress.current();
        if (!step.pipeline) return;
        CHECK(step.done==0);
        CHECK(std::string_view(step.text())=="Setting up pipeline");
        ShaderProgress::finishedPipeline(); // A different thread cannot advance the startup count.
        CHECK(progress.current()==step);
        observed=true;
        resume.set_value();
    });
    CHECK(ok);
    CHECK(observed);
    CHECK(progress.current().done==1);
    CHECK_FALSE(progress.current().pipeline);
}

TEST_CASE("pipeline workers use eighty percent of logical CPUs with a two-thread minimum") {
    CHECK(pipelineWorkers(0)==2);
    CHECK(pipelineWorkers(1)==2);
    CHECK(pipelineWorkers(2)==2);
    CHECK(pipelineWorkers(4)==3);
    CHECK(pipelineWorkers(10)==8);
    CHECK(pipelineWorkers(16)==12);
    ShaderProgress progress;
    const ShaderProgress::Watch watch(progress);
    std::array<std::atomic<int>,26> hits{};
    std::atomic<bool> setup{true};
    buildPipelines(unsigned(hits.size()),[&](unsigned i){
        if (!progress.current().pipeline) setup=false;
        ++hits.at(i);
    },10);
    CHECK(setup.load());
    for (const auto& n:hits) CHECK(n.load()==1);
    CHECK(progress.current().done==26);
    CHECK_FALSE(progress.current().pipeline);
    CHECK_THROWS_AS(buildPipelines(3,[](unsigned i){if (i==1) throw std::runtime_error("driver");},1),std::runtime_error);
}

TEST_CASE("startup shader archive rejects changed sources and damaged local binaries") {
    vk::ProgramArchive input,output;
    const auto key=vk::ProgramArchive::key("vertex","fragment");
    const std::vector<std::uint32_t> binary{0x07230203u,1,2,3,4};
    input.add(key,{binary,binary});
    std::stringstream file;
    REQUIRE(input.write(file));
    REQUIRE(output.read(file));
    CHECK_FALSE(output.changed());
    REQUIRE(output.lookup(key));
    CHECK(output.lookup(key)->fragment==binary);
    CHECK_FALSE(output.lookup(vk::ProgramArchive::key("vertex","edited")));
    CHECK_FALSE(output.lookup(vk::ProgramArchive::key("edited","fragment")));
    auto bytes=file.str();
    bytes.back()^=1;
    std::istringstream bad(bytes);
    CHECK_FALSE(output.read(bad));
    std::istringstream shortFile(bytes.substr(0,bytes.size()-3));
    CHECK_FALSE(output.read(shortFile));
}
