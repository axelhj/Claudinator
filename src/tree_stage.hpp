#pragma once
#include "app_window.hpp"
#include "renderer.hpp"
#include "mesh.hpp"
#include "gen/vegetation.hpp"
#include "png.hpp"
#include "tree_trials.hpp"
#include "weather.hpp"
#include "vulkan_context.hpp"
#include <imgui.h>
#include <filesystem>
#include <fstream>
#include <numeric>

namespace tree_lab {
struct Counter {
    VkDevice device = appGraphicsContext().device();
    VkQueryPool pool = VK_NULL_HANDLE;
    bool pipeline = false;
    Counter() {
        VkPhysicalDeviceFeatures f{};
        vkGetPhysicalDeviceFeatures(appGraphicsContext().physicalDevice(), &f);
        pipeline = f.pipelineStatisticsQuery;
        if (!pipeline && !f.occlusionQueryPrecise) return;
        VkQueryPoolCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        info.queryCount = 1;
        info.queryType = pipeline ? VK_QUERY_TYPE_PIPELINE_STATISTICS : VK_QUERY_TYPE_OCCLUSION;
        if (pipeline) info.pipelineStatistics = VK_QUERY_PIPELINE_STATISTIC_FRAGMENT_SHADER_INVOCATIONS_BIT;
        vk::require(vkCreateQueryPool(device,&info,nullptr,&pool), "create tree query");
    }
    ~Counter() { if (pool) vkDestroyQueryPool(device,pool,nullptr); }
    long long read() const {
        if (!pool) return -1;
        std::uint64_t value = 0;
        vk::require(vkGetQueryPoolResults(device,pool,0,1,sizeof(value),&value,sizeof(value),
                   VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT), "read tree query");
        return static_cast<long long>(value);
    }
};

inline pack::Mesh floorMesh() {
    std::vector<Vertex> ground;
    MeshBuilder m(ground);
    m.surface = {Material::Concrete, {.56f,.59f,.54f}};
    m.box({128,19.5f,128},{1800,.5f,1800});
    return pack::indexedCell(ground);
}

// Straddle both the old 22.5-degree boundary and the new 11.25-degree one.
inline constexpr float azimuth[] = {0,73,154,5,10,11.25f,12.5f,17,21,24,28,34,39,45};

inline Camera camera(float size, int angle, float width = 0, float yaw = 0) {
    Camera c;
    c.fovY = glm::radians(width ? 46.f : 34.f);
    const float a = glm::radians(angle < 0 ? yaw : azimuth[angle]);
    const float e = glm::radians(width ? 23.f : angle == 2 ? 68.f : 7.f);
    const glm::vec3 centre(128,20.f + size*.48f,128);
    const float d = width ? width * 1.82f : size * 2.26f;
    c.place(centre + glm::vec3(std::sin(a)*std::cos(e),std::sin(e),std::cos(a)*std::cos(e))*d);
    c.lookAt(centre);
    return c;
}

inline std::vector<gen::Plant> grove(int model, int side) {
    std::vector<gen::Plant> trees;
    for (int j=0; j<side; ++j) for (int i=0; i<side; ++i) {
        const float h = (side - 1)*.5f;
        const int id = i+j*side;
        trees.push_back({gen::Model(model >= 0 ? model : id%int(gen::Model::GrandHardwood)),
            {128+(i-h)*11,20,128+(j-h)*11}, id*2.3999632f});
    }
    return trees;
}
}

inline bool treeStage(SDL_Window* window, const std::string& path, const char* shaders, const std::string& study, gen::TreeLook look,
                      unsigned off, bool shortRange, weather::Mode weatherMode) {
    using namespace tree_lab;
    namespace fs = std::filesystem;
    fs::create_directories(path);
    std::ofstream out(fs::path(path)/"metrics.csv");
    Counter counter;
    Renderer r;
    const auto start = SDL_GetTicks();
    // Force the complete terrain handoff below the clouds for paired shots.
    const float range = study=="forest" && shortRange ? .18f : 1.f;
    if (!r.init(shaders, {}, Renderer::kNoCloudShadows | off,range,look)) return false;
    std::ofstream(fs::path(path)/"startup-ms.txt") << SDL_GetTicks()-start;
    if (weatherMode!=weather::Mode::Auto) {
        // Match surface lighting without streaks obscuring the paired crowns.
        dayclock::Light light;
        weather::Current{}.update(light, weather::forecast(look.season, weatherMode, 0, 0.), 0.f, 0.f, true, false, weatherMode);
        r.setDaylight(light);
    }
    int w,h;
    SDL_GetWindowSizeInPixels(window,&w,&h);
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(appGraphicsContext().physicalDevice(),&props);
    std::ofstream(fs::path(path)/"device.txt") << props.deviceName << '\n' << w << "x" << h << '\n';
    out << "model,lod,angle,count,triangles," << (counter.pipeline ? "invocations" : "samples")
        << ",scene_ms,p90_ms,alpha_ms,shadow_ms\n";
    double t = 0;
    if (study=="forest" || study=="close" || study=="grass")
        return treeTrials(window,r,path,w,h,study,floorMesh());
    auto load = [&](int model, int side, bool mature=false) {
        auto plants = grove(model,side);
        if (mature) for (auto& plant:plants) plant.scale = gen::matureScale(plant.model,30.f);
        r.uploadCell({0,0},0,floorMesh(),gen::packPlants(std::move(plants)),false,false);
        r.stream(100000000,t+=1.,{128,128});
        r.stream(100000000,t+=1.,{128,128});
    };
    if (study=="roadside" || study=="shadows" || study=="distance" || study=="seasons") {
        // Same receiver, camera and instance buffer. Alternate block order and
        // flush in-flight timestamps before timing. No readbacks during a lap.
        auto frame=[&](Camera cam,bool roots,bool capture,bool measure=false) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) if (e.type==SDL_EVENT_QUIT) return false;
            beginUiFrame();
            ImGui::Render();
            r.stageTrees(-1,measure ? counter.pool : VK_NULL_HANDLE,counter.pipeline,roots);
            r.draw(cam,w,h,false,t+=.16,0.);
            if (capture) requestFrameCapture();
            presentWindow(window);
            r.collectGpuTimes();
            return true;
        };
        if (study=="roadside") {
            // A lateral camera move along a row of overlapping crowns.
            // Every root is 128 m deep. Each 3 m step should translate the
            // entire row by exactly 1/16 of a frame, including the foliage.
            std::vector<gen::Plant> trees;
            for (int i=0;i<gen::kFirstBush;++i)
                trees.push_back({gen::Model(i),{98.f+5.f*i,20,128},i*2.3999632f});
            r.uploadCell({0,0},0,floorMesh(),gen::packPlants(std::move(trees)),false,false);
            for (int j=0;j<2;++j) r.stream(100000000,t+=1.,{128,128});
            std::vector<unsigned char> last;
            std::ofstream shifts(fs::path(path)/"shifts.csv");
            shifts << "step,changed,compared\n";
            for (int j=-4;j<=4;++j) {
                Camera cam;
                cam.place({128.f+3*j,22,256});
                cam.lookAt({128.f+3*j,22,128});
                cam.fovY=2.f*std::atan(24.f/128.f);
                if (!frame(cam,false,false) || !frame(cam,false,true)) return false;
                const auto rgb=readFramePixels(w,h);
                const auto name="roadside-"+std::to_string(j+4)+".png";
                if (rgb.empty() || !writeRgbPng((fs::path(path)/name).string(),w,h,rgb.data())) return false;
                if (!last.empty()) {
                    // Ignore the ground and count large colour changes in
                    // the registered crowns, allowing for lighting and fog.
                    int changed=0, compared=0;
                    for (int y=h/10;y<h/2;++y) for (int x=0;x<w-w/16;++x) {
                        const int k=(y*w+x)*3;
                        int delta=0;
                        for (int c=0;c<3;++c) delta+=std::abs(rgb[k+c]-last[k+c+3*(w/16)]);
                        changed+=delta>90;
                        ++compared;
                    }
                    shifts << j+4 << ',' << changed << ',' << compared << '\n';
                }
                last=rgb;
            }
            return bool(shifts);
        }
        if (study=="seasons") {
            load(-1,12);
            std::ofstream swaps(fs::path(path)/"seasons.csv");
            swaps << "step,season,change_ms\n";
            for (int step=0;step<=4;++step) {
                const auto before=SDL_GetTicks();
                if (step) r.setSeason(look.nextSeason());
                swaps << step << ',' << int(look.season) << ',' << SDL_GetTicks()-before << '\n';
                for (int d : {81,340}) {
                    Camera cam;
                    cam.fovY=glm::radians(d==81?57.f:30.f);
                    cam.place({128, d==81 ? 29.f:85.f, 128.f+d});
                    cam.lookAt({128,30,128});
                    if (!frame(cam,true,false) || !frame(cam,true,true)) return false;
                    const auto rgb=readFramePixels(w,h);
                    const auto name=std::to_string(step)+"-"+std::to_string(d)+".png";
                    if (rgb.empty() || !writeRgbPng((fs::path(path)/name).string(),w,h,rgb.data())) return false;
                }
            }
            return bool(swaps);
        }
        if (study=="distance") {
            // Fixed vertical FOV and tilt. Do not zoom the impostors to fill
            // the frame. Use normal renderer fades and no forced detail level.
            std::ofstream range(fs::path(path)/"distance.csv");
            range << "metres,fov_y,tree_draws,footprint_draws,opaque_instances,opaque_triangles,scene_ms,alpha_ms\n";
            std::ofstream coverage(fs::path(path)/"coverage.csv");
            coverage << "metres," << (counter.pipeline ? "opaque_invocations" : "opaque_samples") << '\n';
            load(-1,32);
            for (int d : {600,1000,1600,2400,3300,3900,4500}) {
                Camera cam;
                const float tilt=glm::radians(14.f);
                cam.fovY=glm::radians(46.f);
                cam.place({128,25+d*std::sin(tilt),128+d*std::cos(tilt)});
                cam.lookAt({128,25,128});
                for (int k=-8;k<24;++k) {
                    if (!frame(cam,true,false)) return false;
                    if (k<0) continue;
                    const auto& s=r.stats();
                    range << d << ",46," << s.treeDraws << ',' << s.rootDraws << ',' << s.plants[0]
                          << ',' << s.triangles[0]-12 << ',' << s.gpuMs[Renderer::kGpuScene]
                          << ',' << s.gpuMs[Renderer::kGpuAlphaLayers] << '\n';
                }
                if (!frame(cam,true,true,true)) return false;
                coverage << d << ',' << counter.read() << '\n';
                const auto rgb=readFramePixels(w,h);
                const auto file=fs::path(path)/(std::to_string(d)+".png");
                if (rgb.empty() || !writeRgbPng(file.string(),w,h,rgb.data())) return false;
            }
            return bool(range) && bool(coverage);
        }
        std::ofstream times(fs::path(path)/"shadow.csv");
        times << "metres,lap,roots,frame,scene_ms,alpha_ms\n";
        auto overhead=[](float metres, float field) {
            Camera c;
            c.fovY=field;
            c.place({128,20+.8f*metres,128+.6f*metres});
            c.lookAt({128,20,128});
            return c;
        };
        load(-1,32);
        for (int d : {600,1000,1600,2400,3300}) {
            auto cam=overhead(float(d),glm::radians(46.f));
            for (int lap=0;lap<4;++lap) for (int k=0;k<2;++k) {
                bool roots=(lap+k)%2!=0;
                for (int i=-6;i<16;++i) {
                    if (!frame(cam,roots,false)) return false;
                    auto& ms=r.stats().gpuMs;
                    if (i>=0) times << d << ',' << lap << ',' << roots << ',' << i << ','
                                    << ms[Renderer::kGpuScene] << ',' << ms[Renderer::kGpuAlphaLayers] << '\n';
                }
            }
        }
        load(-1,8);
        for (int d : {160,270,296,320,360,600,1000,1600,2400,3300,3900}) {
            // Fixed framing at the crown centre. Telephoto views are for
            // inspecting shadows only and never enter the timing sample.
            auto cam=overhead(float(d),2.f*std::atan(57.f/d));
            for (bool roots : {false,true}) {
                for (int k=0;k<3;++k) if (!frame(cam,roots,k==2)) return false;
                const auto rgb=readFramePixels(w,h);
                auto file=fs::path(path)/(std::to_string(d)+(roots ? "-on.png" : "-off.png"));
                if (rgb.empty() || !writeRgbPng(file.string(),w,h,rgb.data())) return false;
            }
        }
        return bool(times);
    }
    auto record = [&](int model,int lod,int angle,int side,float size,bool photo) {
        const auto cam = camera(size,angle,photo ? 0.f : 11.f*side);
        const auto name = std::to_string(model)+"-"+std::to_string(lod)+"-"+std::to_string(angle)+".png";
        std::vector<float> ms,alpha,shadow;
        long long fragments=-1,triangles=0;
        const int frames = photo ? 3 : 21;
        for (int k=0;k<frames;++k) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) if (event.type==SDL_EVENT_QUIT) return false;
            beginUiFrame();
            ImGui::Render();
            const bool measure = k == 1;
            const bool capture = photo && k+1==frames;
            r.stageTrees(lod,measure ? counter.pool : VK_NULL_HANDLE,counter.pipeline);
            r.draw(cam,w,h,false,t+=.16,0.);
            if (capture) requestFrameCapture();
            presentWindow(window);
            r.collectGpuTimes();
            if (measure) fragments=counter.read();
            if (capture) {
                const auto rgb = readFramePixels(w,h);
                if (rgb.empty() || !writeRgbPng((fs::path(path)/name).string(),w,h,rgb.data())) return false;
            }
            if (k >= (photo ? 2 : 4)) {
                triangles=r.stats().triangles[0]-12;
                ms.push_back(r.stats().gpuMs[Renderer::kGpuScene]);
                alpha.push_back(r.stats().gpuMs[Renderer::kGpuAlphaLayers]);
                shadow.push_back(r.stats().gpuMs[Renderer::kGpuShadows]);
            }
        }
        for (auto list : {&ms,&alpha,&shadow}) std::sort(list->begin(),list->end());
        out << model << ',' << lod << ',' << angle << ',' << r.stats().plants[0] << ',' << triangles << ','
            << fragments << ',' << ms[ms.size()/2] << ',' << ms[(ms.size()-1)*9/10] << ','
            << alpha[alpha.size()/2] << ',' << shadow[shadow.size()/2] << std::endl;
        return bool(out);
    };
    for (int model=0;model<gen::kFirstBush;++model) {
        const bool grand = model>=int(gen::Model::GrandHardwood);
        load(model,1,grand);
        const float size = grand ? 32.f : model>=int(gen::Model::PineA) ? 18.f : model>=int(gen::Model::PalmA) ? 14.f : 12.5f;
        for (int lod=0;lod<gen::kPlantLods;++lod)
            for (int a=0;a<(study=="portraits" ? 3 : int(std::size(azimuth)));++a) if (!record(model,lod,a,1,size,true)) return false;
    }
    if (study=="portraits") return bool(out);
    // Normal LOD selection with a fixed field of view, then a telephoto
    // inspection of the same distant grove beyond the directional cascades.
    load(-1,8);
    for (int distance : {95,240,850,851}) {
        auto cam = camera(12.f,0);
        const float range = float(std::min(850,distance));
        cam.place({128,24.f+.28f*range,128+range});
        cam.lookAt({128,24,128});
        cam.fovY = glm::radians(distance==851 ? 7.f : 46.f);
        r.stageTrees(-1,VK_NULL_HANDLE,false);
        for (int i=0;i<3;++i) {
            beginUiFrame();
            ImGui::Render();
            r.draw(cam,w,h,false,t+=.16,0.);
            if (i==2) requestFrameCapture();
            presentWindow(window);
            r.collectGpuTimes();
        }
        auto rgb = readFramePixels(w,h);
        auto file = fs::path(path)/("range-"+std::to_string(distance)+".png");
        if (rgb.empty() || !writeRgbPng(file.string(),w,h,rgb.data())) return false;
    }
    for (int side : {8,16,32,64}) {
        load(-1,0);
        if (!record(-2,-1,-side,side,12.f,false)) return false;
        load(-1,side);
        for (int lod=0;lod<gen::kPlantLods;++lod) {
            if (side>16 && !lod) continue;
            if (side>32 && lod==1) continue;
            if (!record(-1,lod,-side,side,12.f,false)) return false;
        }
    }
    // Measure a changing view separately. GPU timestamps only, no readback
    // or occlusion query during the orbit. Keep both LODs on the same grid.
    std::ofstream orbit(fs::path(path)/"orbit.csv");
    orbit << "lod,lap,step,scene_ms,alpha_ms,shadow_ms\n";
    load(-1,32);
    for (int lap=0;lap<3;++lap) for (int lod : {1,2}) {
        r.stageTrees(lod,VK_NULL_HANDLE,false);
        for (int step=-8;step<90;++step) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) if (event.type==SDL_EVENT_QUIT) return false;
            beginUiFrame();
            ImGui::Render();
            r.draw(camera(12.f,-1,352.f,step*4.f),w,h,false,t+=.16,0.);
            presentWindow(window);
            r.collectGpuTimes();
            if (step>=0) {
                auto& times=r.stats().gpuMs;
                orbit << lod << ',' << lap << ',' << step << ',' << times[Renderer::kGpuScene] << ','
                      << times[Renderer::kGpuAlphaLayers] << ',' << times[Renderer::kGpuShadows] << '\n';
            }
        }
    }
    return bool(orbit);
}
