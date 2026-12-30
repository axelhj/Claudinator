#pragma once

#include "gen/building.hpp"
#include "gen/entry_light.hpp"
#include <algorithm>
#include <cmath>

namespace gen::civic {

inline constexpr Surface bronze{Material::Aluminum,{.69f,.43f,.156f}};
inline constexpr Surface dark{Material::TrimPaint,{.057f,.079f,.084f}};

inline void dial(MeshBuilder& m, const Frame& f, float r, bool clock, int lod) {
    // The projected medallion survives the middle LOD, where the pediment
    // is still conspicuous across a public square.
    const int sectors = lod == 0 ? 24 : 12;
    const auto circle = [&](float radius, float depth) {
        const auto at = [&](int i) {
            const float a = i * (6.2831853f / sectors);
            return glm::vec2{std::cos(a),std::sin(a)} * radius;
        };
        auto prev = at(1);
        const auto first = at(0);
        for (int i = 2; i < sectors; ++i) {
            const auto v = at(i);
            m.tri(f.at(first.x,first.y,depth),f.at(prev.x,prev.y,depth),f.at(v.x,v.y,depth),first,prev,v);
            prev = v;
        }
    };
    m.surface = dark;
    circle(r*1.22f,.054f);
    if (!lod) {
        m.surface = bronze;
        circle(r*1.11f,.068f);
        if (!clock) {
            m.surface = dark;
            circle(r,.079f);
        }
    }
    if (!clock) {
        m.surface = bronze;
        for (int i = 0; i < 8; ++i) {
            const float a = .78539816f*i;
            const glm::vec2 d{std::cos(a),std::sin(a)}, t{-d.y,d.x};
            const auto l = r*(d*.18f-t*.21f), h = r*d*(i%2 ? .72f : 1.f), b = r*(d*.18f+t*.21f);
            m.tri(f.at(l.x,l.y,.089f),f.at(h.x,h.y,.089f),f.at(b.x,b.y,.089f),l,h,b);
        }
        m.surface = {Material::Lamp,{.9f,.55f,.21f}};
        circle(r*.42f,.105f);
        return;
    }
    m.surface = {Material::Lamp,{.86f,.785f,.57f}};
    circle(r,.081f);
    m.surface = dark;
    if (!lod) for (int i = 0; i < 12; ++i) {
        const float a = .523598776f*i;
        const auto d = std::cos(a)*f.up + std::sin(a)*f.right;
        const auto t = std::cos(a)*f.right - std::sin(a)*f.up;
        m.quad(f.at(0,0,.098f)+.816f*r*d,.034f*r*t,r*d*(i%3 ? .084f : .133f));
    }
    const auto hand = [&](float degrees, float length, float halfWidth, float depth) {
        const float a = degrees*.017453293f;
        const auto d = std::cos(a)*f.up + std::sin(a)*f.right;
        const auto t = std::cos(a)*f.right - std::sin(a)*f.up;
        m.quad(f.at(0,0,depth)+r*d*(length-.1f)*.5f,t*halfWidth,r*d*(length+.1f)*.5f);
    };
    hand(-55.f,.585f,.046f,.108f);
    hand(60.f,.815f,.031f,.119f);
    if (!lod) {
        m.surface = bronze;
        circle(r*.097f,.13f);
    }
}

inline void pediment(MeshBuilder& m, const CivicParams& p, const Frame& f,
                     float halfWidth, float rise, int lod) {
    // The two rakes follow the actual outer edges of the gable roof.
    // Its overhang extends sideways, the entablature ends 10 cm behind it.
    const float h = halfWidth;
    m.surface = {Material::Concrete,p.stone.tint*.68f};
    const auto a = glm::vec2(-.83f*h,.105f), b = glm::vec2(.83f*h,.105f), c = glm::vec2(0,.9f*rise);
    m.tri(f.at(a.x,a.y,.018f),f.at(b.x,b.y,.018f),f.at(c.x,c.y,.018f),a,b,c);
    const Frame inset{f.at(0,rise*.397f),f.right,f.up,f.out};
    const float radius = std::min(.722f,.247f*rise);
    if (lod >= 2) {
        m.surface = dark;
        m.face(inset,{{-radius,-radius},{radius,radius}},.052f);
        m.surface = p.clock ? Surface{Material::Lamp,{.86f,.785f,.57f}} : bronze;
        const float half = radius*.73f;
        m.face(inset,{{-half,-half},{half,half}},.082f);
        return;
    }
    m.surface = p.trim;
    for (float side : {-1.f,1.f}) {
        m.beam(f.at(side*h,0,0),f.at(0,rise,0),-f.up*.141f,f.out*.122f);
        if (!lod)
            m.beam(f.at(side*h*.93f,-.044f,0),f.at(0,.93f*rise-.044f,0),-f.up*.054f,f.out*.076f);
    }
    m.block(f,{{-h,-.075f},{h,.095f}},-.098f,.184f);
    m.block(f,{{-h+.196f,-.95f},{h-.196f,-.817f}},-.105f,.065f);
    m.surface = {Material::TrimPaint,p.stone.tint*.43f};
    m.face(f,{{-h+.311f,-.81f},{h-.311f,-.094f}},-.086f);
    m.surface = p.trim;
    for (int i = 0; i <= 2*(p.columns-1); ++i) {
        const float x = .5f*p.spacing*(i-p.columns+1);
        m.block(f,{{x-.166f,-.808f},{x+.166f,-.11f}},-.09f,.018f,lod ? kFront : kNoBack);
        if (!lod) {
            m.surface = p.stone;
            for (float u : {x-.081f,x+.081f}) m.face(f,{{u-.02f,-.762f},{u+.02f,-.17f}},.025f);
            m.surface = p.trim;
        }
    }
    dial(m,inset,radius,p.clock,lod);
    // Radiating gilt branches flank the seal, kept below the rakes.
    if (!lod) for (float sign : {-1.f,1.f}) {
        m.surface = bronze;
        const auto root = f.at(sign*radius*1.39f, rise*.22f,.048f);
        const auto tip = f.at(sign*h*.58f,rise*.31f,.048f);
        const auto span = tip-root;
        m.quad(root+.5f*span, .5f*sign*span, .026f*f.up);
        for (int i=0; i<6; ++i) {
            const auto c0 = root+span*(.056f+i*.154f);
            const auto along = span*.102f;
            for (float side : {-1.f,1.f}) {
                const auto centre = c0+along*.6f+f.up*(side*.079f)+f.out*.006f;
                const auto u = sign*(along+f.up*(side*.13f));
                m.quad(centre,u*.5f,f.up*.039f);
            }
        }
    }
}

inline void column(MeshBuilder& m, const CivicParams& p, glm::vec3 centre, float r, float height, int lod) {
    const auto at = [&](float y){ return centre+glm::vec3(0,y,0); };
    m.surface = p.trim;
    if (lod >= 2) {
        m.cylinder(centre,r,height,6,false);
        return;
    }
    if (lod) m.cylinder(centre,r,height,10,false);
    else {
        // Slight taper, with shallow fluting around the shaft. Smooth distant
        // shafts avoid a bright/dark stripe smaller than a screen pixel.
        const auto radial = [&](int i) {
            const float a = .261799388f*i, radius = (i%2 ? .929f : 1.f)*r;
            return glm::vec3(std::cos(a),0,-std::sin(a))*radius;
        };
        for (int i=0; i<24; ++i) {
            const auto a = radial(i), b = radial(i+1);
            m.quad(at(.31f)+a,at(.31f)+b,at(height-.31f)+b*.88f,at(height-.31f)+a*.88f,
                   {0,0},{.12f,0},{.12f,height},{0,height});
        }
        m.surface = p.stone;
        m.cylinder(at(.23f),r+.049f,.167f,12,true);
        m.cylinder(at(height-.397f),r+.035f,.167f,12,true);
    }
    m.surface = p.trim;
    m.box(at(.127f),{r+.118f,.127f,r+.118f},kNoBottom);
    m.box(at(height-.127f),{r+.111f,.127f,r+.111f},kAllFaces&~kTop);
}

inline void flag(MeshBuilder& m, const CivicParams& p, glm::vec3 hook, int lod) {
    if (lod>=2) return;
    const float side = float(p.poleSide);
    const float phase = rng::hash(p.seed,0xF1A6)%6;
    const auto at = [&](float u, float v) {
        const float fold = std::sin(7.7f*u + phase);
        return hook + glm::vec3(side*(.068f+1.6f*u),v-1.f-u*(.123f-.058f*fold),u*.195f*fold);
    };
    const int strips = lod ? 4 : 9;
    const float lo = p.seed%2 ? .39f : .175f;
    const float edge[] = {0,lo,lo+.21f,1};
    for (int i=0; i<strips; ++i) {
        const float u = float(i)/strips, v = float(i+1)/strips;
        for (int k=0; k<3; ++k) {
            const float a = edge[k], b = edge[k+1];
            m.surface = {Material::Cloth,k==1 ? glm::vec3(.98f,.915f,.72f) : p.flag*(k==0 ? .7f : 1.f)};
            m.quad(at(u,a),at(v,a),at(v,b),at(u,b),{u,a},{v,a},{v,b},{u,b});
            m.quad(at(u,a),at(u,b),at(v,b),at(v,a),{u,a},{u,b},{v,b},{v,a});
        }
    }
}

// Carve the rusticated corners into the reserved edge of the facade. The
// stone never crosses a window or the playable opening between the lamps.
inline void entrance(MeshBuilder& m, const CivicParams& p, const Wall& wall, int lod) {
    if (lod >= 2) return;
    const auto& [f,w] = wall;
    const auto& s = p.facade;
    const float h = facadeHeight(s)-.55f;
    const int courses = std::max(2, int(std::round(h/.62f)));
    const float step = h/courses;
    const float half = s.doorSpec.width*.5f;
    for (float sign : {-1.f,1.f}) {
        m.surface = p.stone;
        const float u = sign>0 ? w : 0.f;
        if (lod) {
            const float edge = u-sign*s.corner*.66f;
            m.face(f,{{std::min(u,edge),0},{std::max(u,edge),h}},.074f);
        } else for (int i=0; i<courses; ++i) {
            const float edge = u-sign*s.corner*(i%2 ? .54f : .91f);
            const float y = i*step;
            m.block(f,{{std::min(u,edge),y},{std::max(u,edge),y+step-.036f}},0,.093f,
                    kFront|kBottom|(sign>0 ? kLeft : kRight));
        }
        const float x = w*.5f+sign*(half+.127f);
        m.block(f,{{x-.118f,0},{x+.118f,3.124f}},0,.138f);
        if (lod) continue;
        const float a = x+sign*.363f;
        m.surface = dark;
        m.block(f,{{a-.112f,1.81f},{a+.112f,2.38f}},0,.13f);
        m.block(f,{{a-.165f,1.86f},{a+.165f,1.948f}},.091f,.418f,kAllFaces);
        m.block(f,{{a-.181f,2.376f},{a+.181f,2.46f}},.091f,.432f,kAllFaces);
        m.surface = {Material::Lamp,{1.f,.72f,.41f}};
        m.windowId=kEntryLight;
        m.block(f,{{a-.127f,1.948f},{a+.127f,2.376f}},.134f,.38f,kFront|kRight|kLeft|kBack);
        m.windowId=0;
    }
    m.surface = p.stone;
    m.block(f,{{w*.5f-half-.335f,3.124f},{w*.5f+half+.335f,3.32f}},0,.258f);
    if (!lod) {
        m.surface = bronze;
        m.block(f,{{w*.5f-half-.314f,3.166f},{w*.5f+half+.314f,3.214f}},.25f,.289f);
    }
}
} // namespace gen::civic
