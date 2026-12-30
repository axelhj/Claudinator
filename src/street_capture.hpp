#pragma once

#include "app_window.hpp"
#include "options.hpp"
#include "png.hpp"
#include "renderer.hpp"

#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <filesystem>

// Repeat the final still on the same loaded geometry, without a new world
// update, weather tick or camera move. Rebuild both shadow cascades for
// each render. A stale cached shadow could conceal an omitted caster.
inline bool checkStreetCull(const Options& opt,const std::string& path,SDL_Window* window,
                            Renderer& renderer,const Camera& camera,int w,int h,double now,double water) {
    if (!opt.checkStreetCull) return true;
    const auto render=[&](bool enabled) {
        renderer.streetCullForCapture(enabled);
        beginUiFrame();
        ImGui::Render();
        renderer.draw(camera,w,h,opt.lodTint,now,water);
        requestFrameCapture();
        presentWindow(window);
        renderer.collectGpuTimes();
        return readFramePixels(w,h);
    };
    const auto full=render(false);
    const auto before=renderer.stats().triangles;
    const auto reduced=render(true);
    const auto after=renderer.stats().triangles;
    if (full.empty() || reduced.size()!=full.size()) {
        std::fprintf(stderr,"Street culling check failed to read both frames for %s\n",path.c_str());
        return false;
    }
    int changed=0,peak=0;
    for (std::size_t i=0;i<full.size();i+=3) {
        int d=0;
        for (int c=0;c<3;++c) d=std::max(d,std::abs(int(full[i+c])-int(reduced[i+c])));
        changed+=d!=0;
        peak=std::max(d,peak);
    }
    std::printf("Street comparison %s, %d changed pixels, peak %d, geometry %u to %u, shadows %u to %u\n",
                path.c_str(),changed,peak,unsigned(before[0]),unsigned(after[0]),
                unsigned(before[1]+before[2]),unsigned(after[1]+after[2]));
    if (!changed) return true;
    const auto base=std::filesystem::path(path).replace_extension().string();
    writeRgbPng(base+"-reference.png",w,h,full.data());
    writeRgbPng(base+"-culled.png",w,h,reduced.data());
    return false;
}
