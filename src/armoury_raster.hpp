#pragma once

#include "armoury_preview.hpp"
#include <span>

namespace weapons::shop {

// Resolve the little turntable in a local depth buffer. Sorting by face
// centres made long parts move behind shorter ones halfway through a turn.
// Resolve four subpixels per pixel, then send flat colour spans in a single
// UI batch. No texture allocation, queue wait or readback during browsing.
class Raster {
    using Colour=glm::u8vec4;
    struct Sample {
        float z;
        Colour rgba;
    };
    std::vector<Sample> samples_;
    int width_=0;

    static float cross(glm::vec2 a,glm::vec2 b) { return a.x*b.y-a.y*b.x; }

    void paint(const Triangle& t) {
        const auto scale=float(width_);
        const auto a=(t.points[0]+glm::vec2(1.f,.5f))*scale-.5f;
        const auto e=(t.points[1]-t.points[0])*scale,f=(t.points[2]-t.points[0])*scale;
        const float area=cross(e,f);
        if (std::abs(area)<1.e-5f) return;
        const auto lo=glm::max(glm::ivec2(glm::ceil(a+glm::min(glm::min(e,f),glm::vec2(0)))),glm::ivec2(0));
        const auto hi=glm::min(glm::ivec2(glm::floor(a+glm::max(glm::max(e,f),glm::vec2(0)))),
                               glm::ivec2(2*width_-1,width_-1));
        const Colour ink(glm::u8vec3(glm::clamp(t.colour,0.f,1.f)*255.f+.5f),255);
        const auto base=t.depth[0];
        const float dz=t.depth[1]-base,dw=t.depth[2]-base;
        const float inv=1.f/area;
        for (int y=lo.y;y<=hi.y;++y) {
            for (int x=lo.x;x<=hi.x;++x) {
                const auto p=glm::vec2(x,y)-a;
                const float v=cross(p,f)*inv,w=cross(e,p)*inv;
                if (v<-.00001f || w<-.00001f || v+w>1.00001f) continue;
                auto& s=samples_[std::size_t(2*width_*y+x)];
                const float z=base+v*dz+w*dw;
                if (z>s.z) s={z,ink};
            }
        }
    }

    Colour resolve(int x,int y) const {
        const auto at=std::size_t(2*x+4*width_*y),next=at+2*width_;
        const auto rgba=glm::uvec4(samples_[at].rgba)+glm::uvec4(samples_[at+1].rgba)
                        +glm::uvec4(samples_[next].rgba)+glm::uvec4(samples_[next+1].rgba);
        if (rgba.a==0) return Colour(0);
        return {glm::u8vec3(glm::uvec3(rgba)/(rgba.a/255u)),std::uint8_t((rgba.a+2u)/4u)};
    }

public:
    template<class Row>
    void draw(std::span<const Triangle> mesh,int width,Row row) {
        width_=std::clamp(width/2,36,232)*2;
        samples_.assign(std::size_t(2*width_*width_),Sample{-1.e9f,Colour(0)});
        for (const auto& t:mesh) paint(t);
        const float scale=1.f/width_;
        for (int y=0;y<width_/2;++y) {
            auto ink=resolve(0,y);
            int start=0;
            for (int x=1;x<=width_;++x) {
                const Colour next=x<width_ ? resolve(x,y) : Colour(0);
                if (next==ink) continue;
                if (ink.a) row(start*scale,x*scale,y*scale,(y+1)*scale,ink);
                start=x;
                ink=next;
            }
        }
    }
};
}
