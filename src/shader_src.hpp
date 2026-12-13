                                                                                 
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

struct ShaderSource {
    std::string text;
                                                                             
                                                    
    std::vector<std::string> files;
};

                                                                               
using ShaderLoader = std::function<std::optional<std::string>(const std::string&)>;

                                                                                 
                                                                             
std::optional<ShaderSource> expandIncludes(const std::string& name, const ShaderLoader& load,
                                           std::string& error);
