#pragma once

#include "app_window.hpp"
#include "camera.hpp"
#include "gen/forest.hpp"
#include "gen/terrain_mesh.hpp"
#include "gen/vegetation.hpp"
#include "mesh.hpp"
#include "png.hpp"
#include "renderer.hpp"
#include "vulkan_context.hpp"

#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>

namespace hill_lab {

struct Site {
    glm::dvec2 at, outward;
    double height;
};

// Find a sunlit wall just above the tree line, with room to pull back.
inline Site hillside(const terrain::Island& land) {
    const auto& m = land.massif();
    const auto height = [&](glm::dvec2 p) { return land.ground(p); };
    Site best{};
    double score = -1.e9;
    for (int i = 0; i < 32; ++i) for (int j = 0; j < 42; ++j) {
        const double a = -.35 + .062*i;
        const auto p = m.summit + (1050.+j*48.)*glm::dvec2(std::cos(a),std::sin(a));
        const double h = height(p);
        if (h < 620 || h > 1070) continue;
        const glm::dvec2 x(6,0), z(0,6);
        const auto downhill = glm::dvec2(height(p-x)-height(p+x),height(p-z)-height(p+z))/12.;
        const double slope = glm::length(downhill);
        if (slope < .62 || slope > 2.4) continue;
        const auto n = downhill/slope;
        double quality = glm::dot(n,glm::dvec2(.75,.64)) - .44*std::abs(slope-1.28) - .001*std::abs(h-775.);
        for (double d : {10.,40.,110.,290.})
            quality -= std::max(0.,height(p+n*d)-h+.43*d)*.025;
        if (quality > score) { best = {p,n,h}; score = quality; }
    }
    return best;
}

inline Camera camera(Site s, double distance, double side, double up, float fov) {
    Camera c;
    c.fovY = glm::radians(fov);
    const auto p = s.at + s.outward*distance + glm::dvec2(-s.outward.y,s.outward.x)*side;
    c.place({p.x, s.height+up, p.y});
    c.lookAt({s.at.x,s.height,s.at.y});
    return c;
}

struct Variant { const char* name; int step; unsigned material; };
inline constexpr Variant variants[] = {
    {"original",8,1}, {"stone",8,6}, {"beds",8,2}, {"relief",8,3},
    {"granite",8,5}, {"four",4,6}, {"tuned",4,0}, {"facets",4,4}, {"two",2,6}, {"combined",2,5}
};

inline bool run(SDL_Window* window, const std::string& path, const char* shaders, std::uint64_t seed) {
    namespace fs = std::filesystem;
    fs::create_directories(path);
    Renderer renderer;
    if (!renderer.init(shaders, {}, Renderer::kNoCloudShadows)) return false;
    const town::Plan plan(seed);
    const auto& land = plan.island();
    const Site s = hillside(land);
    if (!s.height) return false;
    const auto centre = grid::cellAt(s.at.x,s.at.y);
    int w,h;
    SDL_GetWindowSizeInPixels(window,&w,&h);
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(appGraphicsContext().physicalDevice(),&props);
    std::ofstream(fs::path(path)/"device.txt") << props.deviceName << '\n' << w << "x" << h << '\n' << seed << '\n';
    std::ofstream csv(fs::path(path)/"frames.csv");
    csv << "view,variant,grid_m,material,frame,scene_ms,triangles,eye_x,eye_y,eye_z\n";
    csv.precision(12);
    const Camera views[] = {camera(s,6.,2.,-1.,63), camera(s,32.,-21.,-4.,61),
                            camera(s,55.,92.,26.,59), camera(s,280.,36.,-70.,56),
                            camera(s,237.,36.,165.,56)};
    // A ridge can intercept the centre ray well before the intended
    // target. Measure the first crossing on the procedural height field.
    std::ofstream ranges(fs::path(path)/"ranges.csv");
    ranges << "view,target_m,first_ground_m\n";
    for (const auto& c : views) {
        const auto eye = c.precisePosition();
        const glm::dvec3 target(s.at.x,s.height,s.at.y);
        const double range = glm::distance(eye,target);
        double first = range;
        for (double d = 0.; d < range; d += .25) {
            const auto p = glm::mix(eye,target,d/range);
            if (land.ground({p.x,p.z}) >= p.y) { first = d; break; }
        }
        ranges << (&c-views)+1 << ',' << range << ',' << first << '\n';
    }
    ranges.close();
    if (!ranges) return false;
    double now = 0;
    for (int step : {8,4,2}) {
        // Only the central nine patches change. Their 8 m edge samples
        // stay on the original boundary even for a 2 m interior grid.
        const int radius = step == 8 ? 12 : 1;
        for (int z=-radius; z<=radius; ++z) for (int x=-radius; x<=radius; ++x) {
            const grid::CellCoord cell{centre.x+x,centre.z+z};
            const auto o = grid::cellOrigin(cell);
            const int ring = std::max(std::abs(x),std::abs(z));
            const int spacing = ring>4 ? 32 : ring>1 ? 16 : step;
            std::vector<Vertex> ground;
            gen::addTerrainPatch(ground,land,o,grid::kCellSize,int(grid::kCellSize)/spacing,
                                 3.f,0.,nullptr,true,nullptr,std::max(1,8/spacing));
            std::vector<gen::Plant> plants;
            if (ring<=2) gen::addForest(plants,plan,cell,1);
            renderer.uploadCell(cell,0,pack::indexedCell(ground),gen::packPlants(std::move(plants)),false,false);
        }
        for (int i=0; i<3; ++i) renderer.stream(256u<<20,now+=1.,s.at);
        if (renderer.busy()) return false;
        for (const auto& variant : variants) {
            if (variant.step != step) continue;
            renderer.stageHills(variant.material);
            int index=0;
            for (const auto& c : views) {
                const auto eye = c.precisePosition();
                const auto name = std::to_string(++index)+"-"+variant.name;
                for (int frame=-6; frame<=12; ++frame) {
                    SDL_Event event;
                    while (SDL_PollEvent(&event)) if (event.type==SDL_EVENT_QUIT) return false;
                    beginUiFrame();
                    ImGui::Render();
                    renderer.draw(c,w,h,false,now+=.016,0.);
                    if (frame==12) requestFrameCapture();
                    presentWindow(window);
                    renderer.collectGpuTimes();
                    if (frame<0 || frame==12) continue;
                    const auto& stats=renderer.stats();
                    csv << index << ',' << variant.name << ',' << step << ',' << variant.material << ',' << frame
                        << ',' << stats.gpuMs[Renderer::kGpuScene] << ',' << stats.triangles[0]
                        << ',' << eye.x << ',' << eye.y << ',' << eye.z << '\n';
                }
                const auto rgb = readFramePixels(w,h);
                if (rgb.empty() || !writeRgbPng((fs::path(path)/(name+".png")).string(),w,h,rgb.data())) return false;
                csv.flush();
            }
        }
    }
    return bool(csv);
}
} // namespace hill_lab
