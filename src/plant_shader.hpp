#pragma once

#include <optional>
#include <string>

// Keep the same lighting code for every plant. A known vertex material
// lets the shader compiler remove paths for roads, glass and characters.
inline std::optional<std::string> plantShader(const std::string& name) {
    if (name!="bark.vert" && name!="bark.frag" && name!="bark_alpha.frag" &&
        name!="leaf.vert" && name!="leaf.frag" && name!="leaf_alpha.frag" &&
        name!="atlas.vert" && name!="atlas.frag" && name!="atlas_alpha.frag") return std::nullopt;
    std::string source="#version 460 core\n";
    source+=name.starts_with("bark") ? "#define PBR_BARK\n" :
            name.starts_with("leaf") ? "#define PBR_LEAVES\n" : "#define PBR_TREE_ATLAS\n";
    if (name.ends_with(".vert")) return source+"#define PBR_INSTANCED\n#include \"pbr.vert\"\n";
    if (name.ends_with("_alpha.frag")) source+="#define PBR_ALPHA_TARGET\n";
    return source+"#define PBR_VULKAN_CASCADES\n#include \"pbr.frag\"\n";
}
