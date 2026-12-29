#pragma once

#include "vehicle_stage.hpp"
#include <cstdio>
#include <iterator>

namespace vehicle_lab {

// Repeat each moving frame with a cold shadow cache. The renderer must
// invalidate on a clock rewind, so the reverse pass is a reference render
// at identical lighting, camera and pose, down to the last output pixel.
inline bool shadowRun(SDL_Window* window,const std::string& path,const char* shaders) {
    StudyCapture lab;
    if (!lab.init(window,path,shaders)) return false;
    platform(lab);
    const auto camera=view({-57,39,-39},{0,2,0},56);
    constexpr int frames=9;
    const auto render=[&](int i,bool reference) {
        AircraftDraw craft;
        craft.craft=gen::Craft::Widebody;
        // First taxi at 12 m/s. Repeat at takeoff speed with pitch and
        // rising gear. Each group fits within a far cascade cache interval.
        const bool rotate=i>=frames;
        const int frame=i%frames;
        const float dz=(rotate ? 80.f : 12.f)*frame/60.f;
        craft.origin=centre+glm::vec3(0,rotate ? 3.f+.15f*frame : 0.f,dz-9.f);
        craft.joints.fill(glm::rotate(glm::mat4(1),rotate ? -.07f-.006f*frame : 0.f,glm::vec3(1,0,0)));
        if (rotate) {
            const auto hinge=gen::craftSpec(craft.craft).gearPivot();
            for (std::size_t k=2;k<craft.joints.size();++k)
                craft.joints[k]=glm::translate(glm::scale(glm::translate(craft.joints[k],hinge),
                    glm::vec3(1.f-.02f*frame)),-hinge);
        }
        lab.renderer.setVehicles({},{craft});
        const auto name=(reference ? "refresh-" : "live-")+std::to_string(i);
        return lab.capture(camera,name,4.+(rotate ? 1. : 0.)+frame/60.);
    };
    for (int i=0;i<frames*2;++i) if (!render(i,false)) return false;
    // Advance beyond cache expiry before the first reference.
    if (!lab.capture(camera,"end",6.)) return false;
    int failures=0;
    for (int i=frames*2-1;i>=0;--i) {
        if (!render(i,true)) return false;
        const auto suffix=std::to_string(i)+".png";
        std::ifstream live(lab.dir/("live-"+suffix),std::ios::binary);
        std::ifstream refresh(lab.dir/("refresh-"+suffix),std::ios::binary);
        using Byte=std::istreambuf_iterator<char>;
        if (!live || !refresh || !std::equal(Byte(live),Byte(),Byte(refresh),Byte())) {
            std::fprintf(stderr,"Shadow comparison failed at frame %d\n",i);
            ++failures;
        }
    }
    std::printf("Widebody shadow audit: %d / %d match forced refresh\n",frames*2-failures,frames*2);
    return failures==0;
}
}
