#include "vulkan_shader.hpp"

#include "shader_src.hpp"
#include "shader_archive.hpp"

#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>
#include <SPIRV/GlslangToSpv.h>

namespace vk {
namespace {

struct CompilerProcess {
    const bool ready = glslang::InitializeProcess();
    ~CompilerProcess() {
        if (ready) glslang::FinalizeProcess();
    }
};

constexpr auto kMessages = static_cast<EShMessages>(EShMsgSpvRules | EShMsgVulkanRules);

bool initialize(std::string& log) {
    static const CompilerProcess compiler;
    log.clear();
    if (!compiler.ready) log = "Could not initialize glslang";
    return compiler.ready;
}

void addSourceNames(std::string& log, const ShaderSource& source) {
    for (std::size_t i = 0; i < source.files.size(); ++i)
        log += "\n[source " + std::to_string(i) + "=" + source.files[i] + "]";
}

bool parse(glslang::TShader& shader, EShLanguage language, const ShaderSource& source, std::string& log) {
    const char* text = source.text.c_str();
    shader.setStrings(&text, 1);
    shader.setEnvInput(glslang::EShSourceGlsl, language, glslang::EShClientVulkan, 100);
    shader.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_1);
    shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_3);
    if (shader.parse(GetDefaultResources(), 460, false, kMessages)) return true;

    log = shader.getInfoLog();
    addSourceNames(log, source);
    return false;
}

std::vector<std::uint32_t> emit(glslang::TProgram& program, EShLanguage stage) {
    std::vector<std::uint32_t> spirv;
    glslang::GlslangToSpv(*program.getIntermediate(stage), spirv);
    return spirv;
}

}

std::vector<std::uint32_t> compileShader(ShaderStage stage, const ShaderSource& source,
                                         std::string& log) {
    if (!initialize(log)) return {};
    const auto language = stage == ShaderStage::vertex ? EShLangVertex : EShLangFragment;
    glslang::TShader shader(language);
    if (!parse(shader, language, source, log)) return {};

    glslang::TProgram program;
    program.addShader(&shader);
    if (program.link(kMessages)) return emit(program, language);
    log = program.getInfoLog();
    addSourceNames(log, source);
    return {};
}

ShaderProgram compileProgram(const ShaderSource& vertex, const ShaderSource& fragment, std::string& log) {
    if (!initialize(log)) return {};
    auto* archive=ProgramArchive::active;
    ProgramArchive::Key key{};
    if (archive) {
        key=ProgramArchive::key(vertex.text,fragment.text);
        if (auto* stored=archive->lookup(key)) return *stored;
    }
    glslang::TShader vertexShader(EShLangVertex), fragmentShader(EShLangFragment);
    if (!parse(vertexShader, EShLangVertex, vertex, log)
        || !parse(fragmentShader, EShLangFragment, fragment, log)) return {};

    glslang::TProgram program;
    program.addShader(&vertexShader);
    program.addShader(&fragmentShader);
    if (program.link(kMessages)) {
        ShaderProgram result{emit(program, EShLangVertex), emit(program, EShLangFragment)};
        if (archive) archive->add(key,result);
        return result;
    }
    log = program.getInfoLog();
    addSourceNames(log, vertex);
    addSourceNames(log, fragment);
    return {};
}

}
