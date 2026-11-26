// --flyover benchmark (app only): the scripted path and the frame-time report.
#pragma once

#include "camera.hpp"
#include "renderer.hpp"
#include "world.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <vector>

// --flyover: waits at the start until streaming is idle, then flies a straight pass over
// downtown at kFlySpeed of real time with vsync off (a benchmark: streaming has to keep up)
// and prints frame-time stats. The path, and so the last pose, is the same every run. Heights
// are above the plaza.
inline constexpr glm::vec3 kFlyFrom{-2400.0f, 160.0f, 1800.0f}, kFlyTo{480.0f, 160.0f, -360.0f};
inline constexpr float kFlySpeed = 180.0f;      // m/s; 3.6 km takes 20 s
inline constexpr float kFlyLookAhead = 500.0f;  // looks at the ground this far ahead
enum class Fly { Off, Warmup, Flying, Done };

// Returns true once `metres` reaches the end of the path.
inline bool flyoverPose(Camera& cam, float metres, float plaza) {
    const float t = std::min(metres / glm::length(kFlyTo - kFlyFrom), 1.0f);
    cam.pos = glm::mix(kFlyFrom, kFlyTo, t) + glm::vec3(0.0f, plaza, 0.0f);
    const glm::vec3 dir = glm::normalize(kFlyTo - kFlyFrom);
    cam.lookAt(glm::vec3(cam.pos.x, plaza, cam.pos.z) + dir * kFlyLookAhead);
    return t >= 1.0f;
}

struct FlyoverReport {
    std::vector<float> ms;
    std::array<std::vector<float>, Renderer::kGpuSections + 1> gpu;  // per section, then total
    long long cells = 0, shadowCells = 0, triangles = 0;
    int maxPending = 0;
    void add(float frameMs, const Renderer::Stats& rs, const World::Stats& ws) {
        ms.push_back(frameMs);
        float total = 0.0f;
        for (float t : rs.gpuMs) total += t;
        if (total > 0.0f) {  // zero until the first timings are read back
            for (std::size_t k = 0; k < rs.gpuMs.size(); ++k) gpu[k].push_back(rs.gpuMs[k]);
            gpu.back().push_back(total);
        }
        cells += rs.meshes[0];
        for (int p = 1; p < Renderer::kPasses; ++p) shadowCells += rs.meshes[p];
        triangles += rs.triangles[0];
        maxPending = std::max(maxPending, ws.pending);
    }
    void print() {
        if (ms.empty()) return;
        const double n = double(ms.size());
        double sum = 0.0;
        for (float v : ms) sum += v;
        std::sort(ms.begin(), ms.end());
        std::printf("flyover: %zu frames  avg %.2f ms (%.0f fps)  p99 %.2f ms  max %.2f ms\n"
                    "         avg drawn %.0f cells, %.2f Mtri, shadow casters %.0f; max pending %d\n",
                    ms.size(), sum / n, 1000.0 * n / sum, ms[std::size_t(n * 0.99)], ms.back(),
                    double(cells) / n, double(triangles) / n * 1e-6, double(shadowCells) / n,
                    maxPending);
        // GPU ms per section: mean and 99th percentile (each sorted on its own).
        for (int k = 0; k <= Renderer::kGpuSections; ++k) {
            std::vector<float>& v = gpu[std::size_t(k)];
            if (v.empty()) continue;
            double s = 0.0;
            for (float x : v) s += x;
            std::sort(v.begin(), v.end());
            std::printf("         gpu %-14s avg %6.2f ms  p99 %6.2f ms\n",
                        k < Renderer::kGpuSections ? Renderer::kGpuNames[k] : "total",
                        s / double(v.size()), v[std::size_t(double(v.size()) * 0.99)]);
        }
        std::fflush(stdout);
    }
};
