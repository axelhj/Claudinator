#include "anim/human_hair.hpp"

#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace anim {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

struct Style {
    int roots = 0;
    float width, lift;
    int steps;
    bool falls, tied;
};

Style styleOf(Hair h) {
    switch (h) {
        case Hair::Short: return {675,.009f,.0095f,7,false,false};
        case Hair::Bob:
        case Hair::Long: return {665,.011f,.008f,13,true,false};
        case Hair::Ponytail:
        case Hair::Bun: return {595,.009f,.005f,9,false,true};
        default: return {};
    }
}

}

void hairStrands(SkinBuilder& b, const Look& look, const Scalp& sc) {
    const Style st = styleOf(look.hair);
    if (st.roots == 0) return;
    const float s = sc.scale;
    const glm::vec3 c = sc.centre;
    Rng r(rng::hash(std::uint32_t(look.hairColor.r * 9973.0f), std::uint32_t(look.skin.g * 7919.0f), int(look.hair),
                    std::uint32_t(look.build.height * 1000.0f)));
                                                                                           
    const float part=r.uniform(-.39f,.39f);
    std::vector<glm::vec3> pts;
    for (int tries = 0, placed = 0; placed < st.roots && tries < st.roots * 4; ++tries) {
        const float th = r.uniform(-kPi, kPi), lo = sc.hairline(th);
        const float ph = std::asin(glm::mix(std::sin(lo), 1.0f, r.uniform(0.0f, 1.0f)));
        if (ph > sc.hatLine - 0.03f) continue;
        ++placed;
        const float side=th<part ? -1.f : 1.f;
        const float face=glm::smoothstep(.15f,.93f,std::cos(th));
        const float wave=std::sin(th*8.f+ph*2.f);
        const float lift=st.lift*s*r.uniform(.76f,1.34f);
        const float reach=r.uniform(.73f,1.19f);
        glm::vec3 p=sc.at(th,ph,.003f*s);
        pts.assign(1,p);
        for (int k=1;k<=st.steps;++k) {
            const float t=float(k)/st.steps;
            const float arc=std::sin(kPi*t);
            float theta=th, phi=ph;
            if (st.tied) {
                theta+=side*t*(kPi-std::abs(th))*reach*.57f;
                phi=glm::mix(ph,.49f,t*.63f)+.23f*face*arc;
            } else if (st.falls) {
                // Part away from the face and turn in toward the shoulders.
                const float end=side*(1.12f+.072f*wave);
                theta=glm::mix(th,end,glm::smoothstep(0.f,.5f,t)*face);
                theta+=side*.08f*std::sin(6.f*t+th*4.f)*t;
                phi=glm::mix(ph,-.28f,glm::smoothstep(0.f,.55f,t));
            } else {
                // A coherent sweep across the forehead, fading into the
                // temples. Avoid the singularity at the crown.
                const float crown=glm::smoothstep(.45f,1.36f,ph);
                theta+=side*reach*t*(.14f+face*.58f+crown*.21f+.047f*wave);
                phi+=reach*(.15f*face*arc*(1.f-crown)-t*(.33f-.245f*face+.16f*crown));
                phi=std::max(phi,sc.hairline(theta)-.071f);
            }
            const float volume=lift*(.38f+.83f*arc+.4f*face);
            p=sc.at(theta,phi,.002f*s+volume);
            if (st.falls && t>.38f) {
                const float v=glm::smoothstep(.38f,1.f,t);
                const float fall=look.hair==Hair::Long ? .159f : .087f;
                const float rim=std::abs(theta);
                const float len=fall*(.87f+.09f*reach+.059f*wave)+.013f*std::min(1.f,rim-1.f);
                const float curl=.005f*std::sin(11.f*t+th*6.f);
                const float width=.021f+.008f*arc+curl-.011f*v*v;
                const glm::vec3 end=c+glm::vec3(std::sin(theta)*(sc.radii.x+width*s),
                    -s*len,s*.018f-std::cos(theta)*(sc.radii.z+width*s));
                p=glm::mix(p,end,v);
            }
            if (glm::distance(p,pts.back())>1e-5f) pts.push_back(p);
        }
        const float width = st.width * s * r.uniform(0.75f, 1.25f), tone = r.uniform(0.79f, 1.19f);
        const std::size_t m = pts.size();
        if (m < 2) continue;
        std::vector<SkinVertex> left(m), right(m);
        float along = 0.0f;
        for (std::size_t k = 0; k < m; ++k) {
            const glm::vec3 dir = glm::normalize(pts[std::min(k + 1, m - 1)] - pts[k > 0 ? k - 1 : 0]);
            glm::vec3 out = glm::normalize(pts[k] - c);
            out = glm::normalize(out - dir * glm::dot(out, dir) + glm::vec3(1e-4f, 0.0f, 0.0f));
            const glm::vec3 across = glm::normalize(glm::cross(dir, out));
            const float t = float(k) / float(m - 1), w = width * (1.0f - 0.92f * t*t) * 0.5f;
            if (k > 0) along += glm::length(pts[k] - pts[k - 1]);
            const Bind bb = pts[k].y > c.y - 0.06f * s ? sc.bindAt(pts[k])
                                                        : bind(bone::Head, bone::Chest, 0.7f * std::clamp((c.y - 0.05f * s - pts[k].y) / (0.1f * s), 0.0f, 1.0f));
            SkinVertex vtx;
            vtx.normal = out;
            vtx.color = look.hairColor * tone * (0.8f + 0.3f * t);
            vtx.material = Material::Cloth;
            vtx.windowId = kHairStrand | std::uint32_t(placed);
            vtx.joints = bb.joints, vtx.weights = bb.weights;
            left[k] = right[k] = vtx;
            left[k].normal=glm::normalize(out-across*.14f);
            right[k].normal=glm::normalize(out+across*.14f);
            left[k].pos = pts[k] - across * w, right[k].pos = pts[k] + across * w;
            left[k].uv = {0.0f, along}, right[k].uv = {1.0f, along};
        }
        for (int side = 0; side < 2; ++side)
            for (std::size_t k = 1; k < m; ++k) {
                SkinVertex a = left[k - 1], bb = right[k - 1], cc = right[k], d = left[k];
                if (side == 1) a.normal = -a.normal, bb.normal = -bb.normal, cc.normal = -cc.normal, d.normal = -d.normal;
                b.tri(a, bb, cc);
                b.tri(a, cc, d);
            }
    }
}

}                   
