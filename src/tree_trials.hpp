#pragma once
#include "app_window.hpp"
#include "gen/vegetation.hpp"
#include "gen/grass_style.hpp"
#include "gen/grass.hpp"
#include "png.hpp"
#include "renderer.hpp"
#include "rng.hpp"
#include "noise.hpp"
#include <imgui.h>
#include <filesystem>
#include <fstream>

namespace tree_lab {
// Three adjacent stands, using the same spacing and occupancy units as
// addForest. Both render paths get the exact same ground and tree instances.
inline gen::Instances stands(pack::Mesh& floor) {
    std::vector<Vertex> ground;
    std::vector<gen::Plant> plants;
    Rng rng(1059);
    for (int band=0;band<3;++band) {
        const float density = .2f+.3f*band;
        const float x = 128.f+(band-1)*88.f;
        const auto start = ground.size();
        addQuad(ground,{x,20,128},{44,0,0},{0,0,-128},{Material::Ground,glm::vec3(1)});
        for (auto k=start;k<ground.size();++k) ground[k].uv={0,-density};
        for (int i=-5;i<=5;++i) for (int j=0;j<32;++j) {
            if (!rng.chance(density)) continue;
            const auto m = rng.chance(.26f) ? gen::Model::PineA : gen::Model(rng.below(5));
            plants.push_back({m,{x+i*8+rng.uniform(-3.f,3.f),20,4+j*8+rng.uniform(-3.f,3.f)},
                              rng.uniform(0.f,6.283185f),rng.uniform(.72f,1.52f)});
        }
    }
    floor=pack::indexedCell(ground);
    return gen::packPlants(std::move(plants));
}

inline bool treeTrials(SDL_Window* window,Renderer& r,const std::filesystem::path& path,int w,int h,const std::string& study,pack::Mesh floor) {
    double now=0;
    std::ofstream out(path/"trial.csv");
    out<<"view,frame,tree_draws,opaque_triangles,scene_ms,alpha_ms\n";
    auto load = [&](gen::Instances plants) {
        r.uploadCell({0,0},0,floor,std::move(plants),false,false);
        for (int i=0;i<2;++i) r.stream(100000000,now+=1.,{128,128});
    };
    auto record = [&](Camera c,std::string name) {
        // This stand sits on a 20 m floor. Feed the true height above it
        // through the same low-flight blend used by the streaming world.
        const auto eye=c.precisePosition();
        r.stream(0,now,{eye.x,eye.z},float(eye.y-20.));
        for (int i=-8;i<=16;++i) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) if (e.type==SDL_EVENT_QUIT) return false;
            beginUiFrame();
            ImGui::Render();
            r.stageTrees(-1,VK_NULL_HANDLE,false);
            r.draw(c,w,h,false,now+=.16,0.);
            if (i==16) requestFrameCapture();
            presentWindow(window);
            r.collectGpuTimes();
            const auto& s=r.stats();
            if (i>=0 && i<16)
                out<<name<<','<<i<<','<<s.treeDraws<<','<<s.triangles[0]<<','
                   <<s.gpuMs[Renderer::kGpuScene]<<','<<s.gpuMs[Renderer::kGpuAlphaLayers]<<'\n';
        }
        const auto pixels=readFramePixels(w,h);
        return !pixels.empty() && writeRgbPng((path/(name+".png")).string(),w,h,pixels.data());
    };
    if (study == "grass") {
        std::vector<Vertex> ground;
        addQuad(ground,{128,20,128},{350,0,0},{0,0,-350},{Material::Ground,glm::vec3(1)});
        for (auto& v : ground) v.uv = {0,0};
        int index = 0;
        for (const auto name : {"pitch", "park", "tall", "dry", "medium"}) {
            const auto style = gen::GrassStyle(index++);
            std::vector<gen::Plant> plants;
            for (int j = -65; j < 5; ++j) for (int i = -65; i < 65; ++i) {
                Rng random(rng::hash(42,0x6A55,i,j));
                const auto p = glm::dvec2(128.) + gen::kGrassPitch *
                    (glm::dvec2(i,j) + glm::dvec2(random.uniform(.1f,.9f),random.uniform(.1f,.9f)));
                const float patch = float(noise::gradient(42 + 0x6C, p/4.5));
                if (random.chance(gen::grassCoverage(style, .23f*patch)))
                    plants.push_back(gen::grassPlant(style,random,{float(p.x),20,float(p.y)},patch,int(p.y/4)&1));
            }
            for (auto& vertex : ground) vertex.color = gen::grassLitter(style == gen::GrassStyle::Dry ? 1.f : 0.f);
            floor = pack::indexedCell(ground);
            load(gen::packPlants(std::move(plants)));
            Camera c;
            c.fovY=glm::radians(59.f);
            c.place({128,21.42,128});
            c.lookAt({128,20,123.8});
            if (!record(c,name)) return false;
            c.place({128,23.2,128});
            c.lookAt({128,20,121});
            if (!record(c,std::string(name)+"-drive")) return false;
        }
    } else if (study == "forest") {
        load(stands(floor));
        for (int height : {50,100,115}) {
            Camera c;
            c.fovY=glm::radians(59.f);
            c.place({128,20.+height,148});
            c.lookAt({128,28,128});
            if (!record(c,"above-"+std::to_string(height))) return false;
        }
        for (int angle : {15,40,75}) {
            Camera c;
            float a=glm::radians(float(angle));
            c.fovY=glm::radians(14.f);
            c.place({128,20+1050*std::sin(a),128+1050*std::cos(a)});
            c.lookAt({128,20,128});
            if (!record(c,std::to_string(angle))) return false;
        }
    } else {
        for (int m=0;m<gen::kFirstBush;++m) {
            load(gen::packPlants({{gen::Model(m),{128,20,128},0.f}}));
            for (int d : {3,4,7,11,20}) {
                Camera c;
                // Inspect the crown from below as well as standing at trunk height.
                const bool tall=m>=int(gen::Model::GrandHardwood);
                c.fovY=glm::radians(d==4 ? 39.f : tall && d==20 ? 79.f : 59.f);
                c.place({128,21.65f,128.f+d});
                const float crown=tall ? 10.f : m>=int(gen::Model::PalmA) && m<=int(gen::Model::PalmC) ? 8.f : 5.2f;
                const float target=d==20 ? (tall ? 13.f : crown) : d==4 ? crown : d==3 ? 2.45f : 4.2f;
                c.lookAt({128,20.f+target,128});
                if (!record(c,std::to_string(m)+"-"+std::to_string(d))) return false;
            }
        }
    }
    return bool(out);
}
}
