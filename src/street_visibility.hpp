#pragma once

#include "street_block.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <span>

namespace cull {

// Construct a small conservative depth buffer directly from this frame's
// closed facades. Screen tiles are filled only when *all four* corners lie
// inside the projected inner volume. Gaps remain visible below the skyline.
class StreetVisibility {
    static constexpr int width=128, height=72;
    static constexpr float pad=.035f;
    using Screen=std::array<glm::vec2,8>;
    glm::mat4 clip_{1};
    glm::vec3 eye_{};
    std::array<float,width*height> depth_{};
    int nearby_=0, below_=0;
    bool ready_=false;

    static float cross(glm::vec2 a,glm::vec2 b) { return a.x*b.y-a.y*b.x; }

    static bool project(glm::vec4 q,glm::vec2& screen,float& depth) {
        if (!(q.w>.5f) || q.z>=q.w || q.z<=0.f) return false;
        screen=(glm::vec2(q)/q.w+1.f)*glm::vec2(width*.5f,height*.5f);
        depth=q.w;
        return std::isfinite(screen.x) && std::isfinite(screen.y);
    }

    // Walk the top and bottom envelopes of the projected inner hull.
    void cover(Screen points, float farthest) {
        std::sort(points.begin(),points.end(),[](auto a,auto b) {
            return a.x<b.x || (a.x==b.x && a.y<b.y);
        });
        const int left=int(std::ceil(std::clamp(points.front().x+pad,0.f,float(width))));
        const int right=int(std::floor(std::clamp(points.back().x-pad,0.f,float(width))));
        if (right<=left) return;
        std::array<glm::vec2,16> hull;
        int n=0;
        const auto append=[&](glm::vec2 p,int start) {
            while (n>=start+2 && cross(hull[n-1]-hull[n-2],p-hull[n-2])<=0.f) --n;
            hull[n++]=p;
        };
        for(auto p:points) append(p,0);
        const int pivot=n-1;
        for(int i=6;i>=0;--i) append(points[i],pivot);
        // Every hull edge defines a half-plane. Constrain the entire width
        // of a column, choosing the restrictive end of each linear function.
        for(int x=left;x<right;++x) {
            float top=0, bottom=float(height);
            for (int k=1;k<n;++k) {
                const auto a=hull[k-1], d=hull[k]-a;
                if (std::abs(d.x)<1.e-6f) {
                    if ((d.y>0 && x+1.f+pad>a.x) || (d.y<0 && x-pad<a.x)) { bottom=-1; break; }
                    continue;
                }
                const float end=d.y>0 ? x+1.f+pad : x-pad;
                const float y=a.y+(end-a.x)*(d.y/d.x);
                if (d.x>0) top=std::max(top,y+pad);
                else bottom=std::min(bottom,y-pad);
            }
            if (top+1.f>bottom) continue;
            const int last=int(std::floor(bottom));
            for (int y=int(std::ceil(top));y<last;++y)
                depth_[y*width+x]=std::min(depth_[y*width+x],farthest);
        }
    }

public:
    void begin(const glm::mat4& projection,glm::vec3 eye) {
        clip_=projection;
        eye_=eye;
        nearby_=below_=0;
        ready_=false;
    }

    // Use real neighbouring cornices, not height above sea level. A single
    // tower beside the helicopter must not turn a rooftop view into a street.
    void survey(const Shell& s,glm::vec3 offset) {
        if (!s.valid()) return;
        const auto d=s.centre+glm::vec2(offset.x-eye_.x,offset.z-eye_.z);
        if (glm::dot(d,d)>160.f*160.f) return;
        ++nearby_;
        if (eye_.y<offset.y+s.top && eye_.y>offset.y+s.bottom-9.f) ++below_;
    }
    bool startMask() {
        ready_=below_>=3 && 2*below_>=nearby_;
        if (ready_) depth_.fill(std::numeric_limits<float>::max());
        return ready_;
    }
    bool active() const { return ready_; }

    void add(const Shell& s,glm::vec3 offset) {
        if (!ready_ || !s.valid()) return;
        const auto d=s.centre+glm::vec2(offset.x-eye_.x,offset.z-eye_.z);
        if (glm::dot(d,d)>220.f*220.f) return;
        if (eye_.y>=s.bottom+offset.y && eye_.y<=s.top+offset.y &&
            std::abs(glm::dot(d,s.front))<=s.half.y &&
            std::abs(glm::dot(d,glm::vec2(s.front.y,-s.front.x)))<=s.half.x) return;
        Screen corners;
        float farthest=0;
        const auto right=glm::vec2(s.front.y,-s.front.x)*s.half.x;
        const auto forward=s.front*s.half.y;
        std::array<glm::vec4,8> box;
        int far=0;
        for(int i=0;i<8;++i) {
            const auto at=s.centre+(i&1 ? right:-right)+(i&2 ? forward:-forward);
            box[i]=clip_*glm::vec4(offset+glm::vec3(at.x,i&4 ? s.top:s.bottom,at.y),1.f);
            if (box[i].w>box[far].w) far=i;
        }
        if (box[far].w<=.75f) return;
        for(int i=0;i<8;++i) {
            auto q=box[i];
            if (q.w<.75f) {
                // A close wall often extends behind the viewer. Keep an
                // inner hull by clipping towards a visible neighbour. If
                // no incident edge crosses the plane, use an interior chord.
                int j=far;
                for (int bit:{1,2,4}) if (box[i^bit].w>.75f) { j=i^bit; break; }
                q=glm::mix(q,box[j],(.75f-q.w)/(box[j].w-q.w));
            }
            float depth;
            if (!project(q,corners[i],depth)) return;
            farthest=std::max(farthest,depth);
        }
        cover(corners,farthest+.25f);
    }

    bool hidden(const Aabb& b,bool cropSides=false) const {
        if (!ready_ || b.empty()) return false;
        glm::vec2 lo(width,height), hi(0);
        float nearest=std::numeric_limits<float>::max();
        for(int i=0;i<8;++i) {
            glm::vec2 at;
            float depth;
            const auto p=glm::vec4(i&1 ? b.max.x:b.min.x,i&2 ? b.max.y:b.min.y,i&4 ? b.max.z:b.min.z,1.f);
            if (!project(clip_*p,at,depth)) return false;
            // Clip only the sides of large cell bounds. Keep tall cells
            // crossing the top or bottom of the view for the skyline.
            if (at.y<pad || at.y>height-pad || (!cropSides && (at.x<pad || at.x>width-pad))) return false;
            nearest=std::min(nearest,depth);
            lo=glm::min(lo,at-pad);
            hi=glm::max(hi,at+pad);
        }
        const auto lower=glm::ivec2(glm::floor(glm::max(lo,glm::vec2(0))));
        const auto upper=glm::ivec2(glm::ceil(glm::min(hi,glm::vec2(width,height))));
        if (lower.x>=upper.x || lower.y>=upper.y) return false;
        for(int y=lower.y;y<upper.y;++y) for(int x=lower.x;x<upper.x;++x)
            if (depth_[y*width+x]>=nearest) return false;
        return true;
    }

    // Test the whole mesh before binding its uniforms. The box includes
    // the tallest crown. Keep a margin on every side and leave morphing
    // terrain alone since its vertices can rise outside the static box.
    bool hiddenCell(const Aabb& b,float terrainMorph) const {
        return ready_ && terrainMorph<=0.f && !b.empty() && hidden({b.min-1.f,b.max+1.f},true);
    }

    // Only the camera pass can use the screen-space depth mask. A tower
    // hidden behind a wall or behind the viewer may shade the entire street.
    template<class Draw>
    std::uint32_t draw(const Frustum& frustum, glm::vec3 offset, std::span<const Building> buildings,
                       std::uint32_t first, std::uint32_t end, Draw emit,
                       std::uint32_t* behindWalls=nullptr) const {
        return ranges(buildings,first,end,emit,[&](const Building& b,std::uint32_t count) {
            const auto bounds=b.bounds.offset(offset);
            if (!visible(frustum,bounds)) return true;
            if (!hidden(bounds)) return false;
            if (behindWalls) *behindWalls+=count/3;
            return true;
        });
    }

    template<class Draw>
    std::uint32_t drawShadow(const Frustum& light, glm::vec3 offset, float texel,
                             std::span<const Building> buildings, std::uint32_t first,
                             std::uint32_t end, Draw emit) const {
        // The scissor rounds out to pixel boundaries. Allow two texels
        // plus float rounding to keep every potential shadow caster.
        const glm::vec3 margin(2.f*texel+.03f);
        return ranges(buildings,first,end,emit,[&](const Building& b,std::uint32_t) {
            const auto bounds=b.bounds.offset(offset);
            return !visible(light,{bounds.min-margin,bounds.max+margin});
        });
    }

private:
    // Merge consecutive visible buildings into one indexed draw. Unrelated
    // geometry before, between and after their ranges is never dropped.
    template<class Draw,class Reject>
    std::uint32_t ranges(std::span<const Building> buildings,std::uint32_t first,std::uint32_t end,
                         Draw emit,Reject reject) const {
        std::uint32_t submitted=0;
        const auto flush=[&](std::uint32_t stop) {
            if (first<stop) {
                emit(first,stop-first);
                submitted+=stop-first;
            }
        };
        if (ready_) for(const auto& building:buildings) {
            if (building.end<=first || building.first>=end) continue;
            const auto start=std::max(first,building.first);
            const auto stop=std::min(building.end,end);
            if (!reject(building,stop-start)) continue;
            flush(start);
            first=stop;
        }
        flush(end);
        return submitted;
    }
};

}
