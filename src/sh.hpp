                                                                                              
                                                                                                
                                                                                              
#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cmath>
#include <vector>

namespace sh {

using Coeffs = std::array<glm::vec3, 9>;

                                                                                                
                                                                                                 
inline glm::vec3 cubeDir(int face, float u, float v) {
    switch (face) {
        case 0: return glm::normalize(glm::vec3(1.0f, -v, -u));
        case 1: return glm::normalize(glm::vec3(-1.0f, -v, u));
        case 2: return glm::normalize(glm::vec3(u, 1.0f, v));
        case 3: return glm::normalize(glm::vec3(u, -1.0f, -v));
        case 4: return glm::normalize(glm::vec3(u, -v, 1.0f));
        default: return glm::normalize(glm::vec3(-u, -v, -1.0f));
    }
}

                                                                                                  
inline std::array<float, 9> basis(glm::vec3 d) {
    return {0.282095f,
            0.488603f * d.y,
            0.488603f * d.z,
            0.488603f * d.x,
            1.092548f * d.x * d.y,
            1.092548f * d.y * d.z,
            0.315392f * (3.0f * d.z * d.z - 1.0f),
            1.092548f * d.x * d.z,
            0.546274f * (d.x * d.x - d.y * d.y)};
}

                                                                                              
                                                                       
inline Coeffs project(const std::vector<glm::vec4>& texels, int size) {
    Coeffs c{};
    float total = 0.0f;
    for (int face = 0; face < 6; ++face) {
        for (int j = 0; j < size; ++j) {
            for (int i = 0; i < size; ++i) {
                const float u = (float(i) + 0.5f) / float(size) * 2.0f - 1.0f;
                const float v = (float(j) + 0.5f) / float(size) * 2.0f - 1.0f;
                const float w = 1.0f / std::pow(1.0f + u * u + v * v, 1.5f);
                const std::array<float, 9> b = basis(cubeDir(face, u, v));
                const glm::vec3 rgb(texels[(size_t(face) * size + j) * size + i]);
                for (int k = 0; k < 9; ++k) c[k] += rgb * (b[k] * w);
                total += w;
            }
        }
    }
    const float scale = 4.0f * 3.14159265f / total;                                   
    for (glm::vec3& k : c) k *= scale;
    return c;
}

                                                                                       
                                                                        
inline Coeffs toIrradiance(Coeffs c) {
    constexpr float kBand[3] = {1.0f, 2.0f / 3.0f, 0.25f};             
    for (int k = 0; k < 9; ++k) c[k] *= kBand[k == 0 ? 0 : k < 4 ? 1 : 2];
    return c;
}

inline glm::vec3 evaluate(const Coeffs& c, glm::vec3 n) {
    const std::array<float, 9> b = basis(n);
    glm::vec3 sum(0.0f);
    for (int k = 0; k < 9; ++k) sum += c[k] * b[k];
    return sum;
}

}                 
