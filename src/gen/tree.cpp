#include "gen/tree.hpp"

#include "gen/plant_parts.hpp"
#include "gen/tree_stem.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace gen {

using namespace plant;

namespace {

constexpr float kPi = 3.14159265f;

glm::vec3 horizontal(float a) { return {std::cos(a), 0.0f, std::sin(a)}; }

constexpr glm::vec3 up(0,1,0);

// Fold the two sides down around the growth axis. The midrib begins
// inside its parent branch or leaf mass. The leaf texture trims the corners.
void spray(std::vector<Vertex>& v, glm::vec3 a, glm::vec3 b, float width,
           glm::vec3 side, const Brush& brush) {
    for (float sign : {-1.f,1.f}) {
        auto wing = width * (sign * side - up * .54f);
        auto n = glm::normalize(up + .55f * sign * side);
        float edge = sign < 0 ? 0.f : 1.f;
        for (int i : {0,1,2,0,2,3}) {
            const auto tip = i==1 || i==2;
            vertex(v,(tip ? b : a)+(i>=2 ? wing : glm::vec3(0)),n,{float(tip),i>=2 ? edge : .5f},brush);
        }
    }
}

std::vector<Vertex> hardwood(std::uint64_t seed, bool oak, bool grand=false) {
    Rng r(seed), leaves(rng::hash(seed,4));
    const auto height = grand ? 30.f : oak ? r.uniform(10.f,12.f) : r.uniform(8.f,11.3f);
    const auto spread = grand ? 8.6f : oak ? r.uniform(6.5f,7.8f) : height*r.uniform(.29f,.37f);
    const float radius = grand ? .82f : oak ? .54f : height*.024f;
    const auto lean = horizontal(r.uniform(0,2*kPi))*r.uniform(.1f,.45f);
    const auto fork = up * (oak ? 2.1f : .26f*height) + lean;
    const auto leader = up * (.84f*height) + lean*1.6f;
    const auto centre = up * height*.61f;
    const Brush bark{Material::Bark,glm::vec3(oak ? .84f : 1.f),0};
    std::vector<Vertex> v;
    detailedStem(v,-.4f*up,fork,radius,radius*.79f,bark,6,10);
    tube(v,fork-up*.14f,leader,.74f*radius,.045f,7,bark);
    knot(v,fork,.8f*radius,bark);

    auto tuft = [&](glm::vec3 tip,float size) {
        auto tint = (oak ? glm::vec3(.76f,.9f,.63f) : glm::vec3(.95f,1,.82f))*leaves.uniform(.82f,1.14f);
        auto extent = size * glm::vec3(oak ? 2.1f : 1.f, oak ? .88f : 1.08f, oak ? 2.1f : 1.f);
        shell(v,tip,extent*.81f,0,.36f,leaves,centre,{Material::Leaves,tint*.83f,kLeafShell});
        for (int j=0;j<5;++j) {
            float a = j*2.4f+leaves.uniform(-.45f,.45f);
            auto d = glm::normalize(horizontal(a)+up*leaves.uniform(-1.f,1.25f))*extent;
            spray(v,tip+.13f*d,tip+1.49f*d,size*(oak ? 1.26f : .76f),horizontal(a+kPi*.5f),
                  {Material::Leaves,tint,(oak ? kSmallLeaves : kBroadleaf) | (leaves.below(1u<<20)<<8)});
        }
    };
    tuft(leader,height*(grand ? .116f : .15f));
    const int limbs = grand ? 14 : oak ? 9 : 8;
    const float phase = r.uniform(0,2*kPi);
    for (int i=0;i<limbs;++i) {
        float t = float(i)/limbs;
        float a = phase+2.4f*i+r.uniform(-.24f,.24f);
        auto start = glm::mix(fork,leader,t*(oak ? .5f : .72f));
        float reach = spread*r.uniform(.83f,1.07f)*(1-.46f*t*t);
        auto joint = start + horizontal(a)*reach*.42f + up*height*r.uniform(.067f,.149f);
        auto elbow = joint + horizontal(a+r.uniform(-.6f,.6f))*reach*.26f
                     + up*height*r.uniform(.04f,.12f);
        float width = radius*(.48f-.23f*t);
        tube(v,start,joint,width,width*.74f,5,bark);
        tube(v,joint,elbow,width*.78f,width*.5f,5,bark);
        for (int k=-1;k<=1;++k) {
            auto from = k==0 ? joint : elbow;
            auto tip = from + horizontal(a+.95f*k)*reach*(k==0 ? .09f : .36f)
                       + up*height*(k==0 ? r.uniform(.16f,.26f) : r.uniform(.045f,.138f));
            tube(v,from,tip,width*.51f,grand ? .087f : .023f,4,bark);
            if (grand) {
                // Older limbs divide again into pairs of rising lateral shoots.
                for (float sign : {-1.f,1.f}) {
                    auto shoot = tip + horizontal(a+sign*1.35f)*r.uniform(1.1f,2.1f) + up*r.uniform(.4f,1.9f);
                    tube(v,tip,shoot,.093f,.028f,4,bark);
                    tuft(shoot,r.uniform(2.12f,3.04f));
                }
            } else tuft(tip,height*r.uniform(.125f,.177f));
        }
        if (oak && i<6) {
            auto side = horizontal(a)*.67f;
            auto hang = up*leaves.uniform(1.25f,2.1f);
            const Brush moss{Material::Leaves,{.42f,.46f,.39f},kMoss | (leaves.below(1u<<20)<<8)};
            for (int k : {0,1,2,0,2,3}) {
                float x = float(k==1||k==2), y = float(k>=2);
                vertex(v,joint+(x-.5f)*side-(1-y)*hang,horizontal(a+kPi*.5f),{x,y},moss);
            }
        }
    }
    return v;
}
}

std::vector<Vertex> broadleafTree(std::uint64_t seed,bool grand) { return hardwood(seed,false,grand); }
std::vector<Vertex> liveOak(std::uint64_t seed) { return hardwood(seed,true); }

std::vector<Vertex> palmTree(std::uint64_t seed) {
    Rng r(seed);
    const float height = r.uniform(7.0f, 12.0f), trunkR = r.uniform(0.19f, 0.25f);
    const glm::vec3 lean = horizontal(r.uniform(0.0f, 2.0f * kPi)) * r.uniform(0.4f, 1.8f);
    std::vector<Vertex> v;
    const Brush bark{Material::Bark, {1.5f, 1.35f, 1.15f}, 0};
    const int segs = 9, sides = 10;
    auto at = [&](float t) { return glm::vec3(0, (height + 0.4f) * t - 0.4f, 0) + lean * t * t; };
    for (int i = 0; i < segs; ++i) {
        const float t0 = float(i) / segs, t1 = float(i + 1) / segs;
        tube(v, at(t0), at(t1), trunkR * (1.15f - 0.3f * t0), trunkR * (1.15f - 0.3f * t1), sides,
             bark, t0 * height);
    }
    const glm::vec3 top = at(1.0f);
    Rng boot(rng::hash(seed, 5));
    blob(v, top - glm::vec3(0, 0.21f, 0), {0.45f, 0.55f, 0.45f}, 0, 0.3f, boot, top,
         {Material::Bark, {1.3f, 0.95f, 0.6f}, 0});


    const int fronds = r.range(19, 23);
    for (int k = 0; k < fronds; ++k) {
        const float a = 2.0f * kPi * (float(k) + r.uniform(-0.3f, 0.3f)) / float(fronds);
        const float e = r.uniform(-0.24f, 1.19f), len = r.uniform(3.2f, 4.5f);
        const float droop = r.uniform(0.45f, 0.75f), w = r.uniform(0.59f, 0.83f);
        const glm::vec3 h = horizontal(a);
        const int n = 5;
        auto point = [&](float t) {
            return top + h * (len * t * std::cos(e)) +
                   glm::vec3(0, len * t * std::sin(e) - droop * len * t * t, 0);
        };
        const glm::vec3 side = glm::normalize(glm::cross(h, glm::vec3(0, 1, 0))) * w;
        const Brush b{Material::Leaves, glm::vec3(1.15f, 1.15f, 0.8f) * r.uniform(0.85f, 1.1f),
                      kFrond};
        for (int i = 0; i < n; ++i) {
            const float t0 = float(i) / n, t1 = float(i + 1) / n;
            const glm::vec3 a0 = point(t0), a1 = point(t1);
            const glm::vec3 nrm = glm::normalize(glm::cross(side, a1 - a0) + glm::vec3(0, 0.4f, 0));
            const glm::vec3 fold(0, -0.18f * w, 0);

            for (const float s : {-1.0f, 1.0f}) {
                const glm::vec3 q[4] = {a0 + side * s + fold, a1 + side * s + fold, a1, a0};
                const float y = s < 0 ? 0.0f : 1.0f;
                const glm::vec2 t[4] = {{t0, y}, {t1, y}, {t1, 0.5f}, {t0, 0.5f}};
                for (int j : {0, 1, 2, 0, 2, 3}) vertex(v, q[j], nrm, t[j], b);
            }
        }
    }
    return v;
}

std::vector<Vertex> pineTree(std::uint64_t seed,bool grand) {
    Rng r(seed);
    float h = grand ? 31.f : r.uniform(12,17), base = h*r.uniform(.16f,.28f);
    float spread = grand ? 5.2f : h*r.uniform(.16f,.22f);
    const Brush bark{Material::Bark,{1.1f,.8f,.65f},0};
    const glm::vec3 green(.63f,.85f,.74f);
    std::vector<Vertex> v;
    detailedStem(v,-.4f*up,up*(h-.52f),grand ? .59f : .26f,.035f,bark,8,10);
    // Rotate successive whorls. Lower boughs sag, younger tips turn upwards.
    const int tiers = grand ? 22 : r.range(13,15);
    for (int i=0;i<tiers;++i) {
        float t = float(i)/tiers, reach = spread*(1-.89f*t);
        float y = glm::mix(base,h-.46f,t);
        int count = grand ? 7 : r.range(4,6);
        for (int k=0;k<count;++k) {
            auto root = up*(y+r.uniform(-.45f,.45f));
            float a = 2.4f*i + 2*kPi*(float(k)+r.uniform(-.19f,.19f))/count;
            auto side = horizontal(a+kPi*.5f);
            auto end = root + horizontal(a)*reach*r.uniform(.78f,1.1f)+up*(t*.66f+r.uniform(-1.06f,.06f));
            auto colour = green*r.uniform(.73f,1.13f);
            if (grand) {
                auto hinge = glm::mix(root,end,.48f)-up*(1-t)*.65f;
                tube(v,root,hinge,.17f-.1f*t,.079f,5,bark);
                tube(v,hinge,end,.08f,.021f,4,bark);
                for (float sign : {-1.f,1.f})
                    spray(v,hinge,hinge+side*sign*reach*.4f-up*.7f,.78f,horizontal(a),
                          {Material::Leaves,colour,kNeedles|(r.below(1u<<20)<<8)});
            } else tube(v,root,end,.061f-.036f*t,.012f,3,bark);
            auto point = end + .16f*reach*horizontal(a)+up*.37f;
            float w = .32f+reach*.37f;
            if (grand || k%2==0) spray(v,root,point,w,side,{Material::Leaves,colour*.82f,kNeedles|(r.below(1u<<20)<<8)});
            spray(v,root,glm::mix(root,end,.55f)+up*r.uniform(.84f,1.66f),w*.88f,side,
                  {Material::Leaves,colour*.9f,kNeedles|(r.below(1u<<20)<<8)});
            for (float sign : {-1.f,1.f}) {
                auto from = glm::mix(root,end,r.uniform(.22f,.48f));
                auto tip = glm::mix(end,point,.67f)+side*w*sign+up*r.uniform(-.35f,.86f);
                spray(v,from,tip,w*.85f,glm::normalize(side+sign*.8f*up),{Material::Leaves,colour,kNeedles|(r.below(1u<<20)<<8)});
            }
        }
    }
    shell(v,up*(h-.47f),{.48f,.94f,.48f},0,.31f,r,up*(h-1),{Material::Leaves,green,kNeedleShell});
    return v;
}
}
