#include "vulkan_shader.hpp"

#include "shader_src.hpp"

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

} // namespace

std::vector<std::uint32_t> compileShader(ShaderStage stage, const ShaderSource& source,
                                         std::string& log) {
    static const CompilerProcess compiler;
    log.clear();
    if (!compiler.ready) {
        log = "Could not initialize glslang";
        return {};
    }

    const EShLanguage language = stage == ShaderStage::vertex ? EShLangVertex : EShLangFragment;
    glslang::TShader shader(language);
    const char* text = source.text.c_str();
    shader.setStrings(&text, 1);
    shader.setEnvInput(glslang::EShSourceGlsl, language, glslang::EShClientVulkan, 100);
    shader.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_1);
    shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_3);

    constexpr auto messages = static_cast<EShMessages>(EShMsgSpvRules | EShMsgVulkanRules);
    glslang::TProgram program;
    program.addShader(&shader);
    if (!shader.parse(GetDefaultResources(), 460, false, messages) || !program.link(messages)) {
        log = std::string(shader.getInfoLog()) + program.getInfoLog();
        for (std::size_t i = 0; i < source.files.size(); ++i)
            log += "\n[source " + std::to_string(i) + "=" + source.files[i] + "]";
        return {};
    }

    std::vector<std::uint32_t> spirv;
    glslang::GlslangToSpv(*program.getIntermediate(language), spirv);
    return spirv;
}

} // namespace vk
