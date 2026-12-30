#pragma once

#include "gen/building.hpp"

namespace gen {

inline void roofCourse(MeshBuilder& m, const Footprint& f, float y0, float y1, float t, float out) {
    const glm::vec2 lo = f.min - out, hi = f.max + out;
    const float cy = (y0 + y1) * 0.5f, hy = (y1 - y0) * 0.5f, w = t + out;
    const float cx = (lo.x + hi.x) * 0.5f, hx = (hi.x - lo.x) * 0.5f;
    const float cz = (lo.y + hi.y) * 0.5f, hz = (hi.y - lo.y) * 0.5f - w;
    m.box({cx, cy, lo.y + w * 0.5f}, {hx, hy, w * 0.5f}, kNoBottom);
    m.box({cx, cy, hi.y - w * 0.5f}, {hx, hy, w * 0.5f}, kNoBottom);
    m.box({lo.x + w * 0.5f, cy, cz}, {w * 0.5f, hy, hz}, kNoBottom);
    m.box({hi.x - w * 0.5f, cy, cz}, {w * 0.5f, hy, hz}, kNoBottom);
}

// The same rim encloses continuous roofs, towers with setbacks and
// office roofs assembled from adjoining service walkways and membranes.
inline void roofRim(MeshBuilder& m,const Footprint& f,float y,float parapet,const Surface& wall,int lod) {
    m.surface=wall;
    if (lod>=2) {
        for (const Wall& w:footprintWalls(f.min,f.max,y))
            m.face(w.frame,{{0,0},{w.width,parapet}});
        return;
    }
    roofCourse(m,f,y,y+parapet,.3f,0);
    m.surface={Material::Concrete,{.85f,.85f,.82f}};
    roofCourse(m,f,y+parapet,y+parapet+.08f,.3f,.05f);
}

} // namespace gen
