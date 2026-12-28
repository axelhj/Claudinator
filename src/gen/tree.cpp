#include "gen/tree.hpp"

#include "gen/plant_parts.hpp"
#include "gen/tree_stem.hpp"
#include "gen/tree_close.hpp"
#include <optional>
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace gen {

using namespace plant;

namespace {

constexpr float kPi = 3.14159265f;

glm::vec3 horizontal(float a) { return {std::cos(a), 0.0f, std::sin(a)}; }

constexpr glm::vec3 up(0,1,0);

// Model-space colour fields survive baking and don't swim as the camera turns.
// Keeping shoot colour separate from the scaffold lets a future seasonal
// palette change the new growth without tinting wood or lichen.
void crownLight(std::vector<Vertex>& v, float height, float spread, float phase, bool pine=false) {
    for (auto& x : v) {
        const auto p = x.pos / height;
        const float radial = glm::length(glm::vec2(x.pos.x,x.pos.z))/spread;
        if (x.material==std::uint32_t(Material::Bark)) {
            x.color *= glm::mix(glm::vec3(.69f,.72f,.68f),glm::vec3(1.16f,1.05f,.91f),
                                glm::smoothstep(.0f,.65f,p.y));
            continue;
        }
        if ((x.windowId&15u)==kMoss) continue;
        const float clump = std::sin(17*p.x+11*p.z+phase)*std::cos(19*p.y-8*p.z)
                            + .5f*std::sin(37*p.x-29*p.y+11*p.z);
        const float light = glm::smoothstep(.26f,1.06f,p.y*.78f + radial*.29f + .22f*clump);
        const glm::vec3 shade = pine ? glm::vec3(.42f,.64f,.9f) : glm::vec3(.42f,.63f,.83f);
        const glm::vec3 sun = pine ? glm::vec3(1.22f,1.17f,.99f) : glm::vec3(1.36f,1.22f,.92f);
        x.color *= glm::mix(shade,sun,light);
    }
}

enum class Habit { Deciduous, LiveOak, Palm, Pine };

void seasonalColour(std::vector<Vertex>& v,TreeLook look,Habit habit,float height,std::uint64_t seed) {
    if (look.season==TreeSeason::Summer) return;
    for (auto& x : v) {
        if (x.material!=std::uint32_t(Material::Leaves) || (x.windowId&15u)==kMoss) continue;
        const auto p=x.pos/height;
        const float patch=.5f+.5f*std::sin(p.x*19.f+p.y*14.f+float(seed))*std::cos(p.z*18.f-4.f*p.x);
        float sky=glm::smoothstep(.15f,.94f,p.y*.58f+patch*.47f+.12f*x.normal.y);
        glm::vec3 tint(1);
        switch (look.season) {
            case TreeSeason::Spring:
                tint=glm::mix(glm::vec3(1.f,1.08f,.92f),glm::vec3(1.81f,1.46f,.81f),sky);
                break;
            case TreeSeason::Autumn:
                if (habit==Habit::Deciduous) {
                    const auto gold=glm::vec3(2.32f,1.13f,.26f);
                    const auto scarlet=glm::vec3(2.22f,.53f,.25f);
                    const float late=glm::smoothstep(.13f,.87f,.52f*sky+.34f*patch+.16f*float(seed%3));
                    tint=glm::mix(glm::vec3(1.49f,.89f,.32f),glm::mix(gold,scarlet,late),
                                  glm::smoothstep(.04f,.6f,sky+.25f*patch));
                } else tint=glm::mix(glm::vec3(1.55f,.81f,.58f),glm::vec3(.95f,.97f,.92f),sky);
                break;
            case TreeSeason::Winter:
                tint=glm::vec3(.91f,.86f,.79f);
                if (habit==Habit::Pine) {
                    const float frost=glm::smoothstep(.56f,1.14f,patch*.51f+.64f*x.normal.y);
                    // A thin grey rime scatters light independently of the needle pigment.
                    const float value=glm::dot(x.color,glm::vec3(.21f,.72f,.07f));
                    const glm::vec3 rime=glm::vec3(.96f,1.f,.965f)*value*1.85f;
                    x.color=glm::mix(x.color*glm::vec3(.82f,.89f,.78f),rime,.64f*frost);
                    continue;
                }
                break;
            case TreeSeason::Summer: break;
        }
        x.color*=tint;
    }
}

// Overlap tapered segments at the bends. The tiny offset along the tangent
// prevents light showing between the differently oriented end rings.
glm::vec3 limb(std::vector<Vertex>& v, glm::vec3 a, glm::vec3 b, glm::vec3 bend,
          float width,float tip,int sides,const Brush& bark) {
    auto joint = glm::mix(a,b,.46f)+bend;
    float mid = glm::mix(width,tip,.42f);
    tube(v,a,joint+glm::normalize(joint-a)*(.45f*mid),width,mid,sides,bark);
    tube(v,joint-glm::normalize(b-joint)*(.55f*mid),b,mid,tip,sides,bark);
    return joint;
}

// Fold the two sides down around the growth axis. The midrib begins
// inside its parent branch or leaf mass. The leaf texture trims the corners.
void spray(std::vector<Vertex>& v, glm::vec3 a, glm::vec3 b, float width,
           glm::vec3 side, const Brush& brush) {
    for (float sign : {-1.f,1.f}) {
        auto wing = width * (sign * side - up * .27f);
        auto n = glm::normalize(up + .85f * sign * side + .65f*glm::normalize(b-a));
        float edge = sign < 0 ? 0.f : 1.f;
        for (int i : {0,1,2,0,2,3}) {
            const auto tip = i==1 || i==2;
            Brush colour=brush;
            colour.tint *= tip ? glm::vec3(1.18f,1.08f,.96f) : glm::vec3(.56f,.71f,.86f);
            vertex(v,(tip ? b : a)+(i>=2 ? wing : glm::vec3(0)),n,{float(tip),i>=2 ? edge : .5f},colour);
        }
    }
}

std::vector<Vertex> hardwood(std::uint64_t seed, bool oak, bool grand, TreeLook look, TreeLayers layers) {
    Rng r(seed), leaves(rng::hash(seed,4));
    const bool young=look.young(), old=look.old();
    const float growth=young ? .61f : old ? 1.035f : 1.f;
    const auto height = growth*(grand ? 30.f : oak ? r.uniform(10.f,12.f) : r.uniform(8.f,11.3f));
    const auto spread = (young ? .46f : old ? 1.10f : 1.f)*
        (grand ? 8.6f : oak ? r.uniform(8.35f,9.45f) : height/growth*r.uniform(.29f,.37f));
    const float radius = (young ? .33f : old ? 1.53f : 1.f)*(grand ? .82f : oak ? .54f : height*.024f/growth);
    const auto lean = horizontal(r.uniform(0,2*kPi))*r.uniform(.22f,.58f)*(young ? .4f : old ? 1.4f : 1.f);
    const auto fork = up * (oak ? 2.1f*growth : (old ? .21f : .26f)*height) + lean;
    const auto leader = up * ((oak ? .70f : .84f)*height) + lean*1.6f;
    const auto centre = up * height*.61f;
    const Brush bark{Material::Bark,glm::vec3(oak ? .84f : 1.f),0};
    std::vector<Vertex> v;
    std::optional<CloseGrowth> detail,inside;
    if (layers.close) detail.emplace(*layers.close,seed);
    if (layers.inside) inside.emplace(*layers.inside,seed,true);
    detailedStem(v,-.4f*up,fork,radius,radius*.79f,bark,6,10);
    if (detail) detail->roots(-.4f*up,fork,radius,bark);
    const auto crook = glm::mix(fork,leader,.42f)+horizontal(seed)*height*(young ? .024f : old ? .109f : oak ? .092f : .054f);
    if (detail) detail->collar(fork,crook,.84f*radius,bark);
    tube(v,fork-up*.14f,crook,.8f*radius,.51f*radius,8,bark);
    const auto upperBend=limb(v,crook,leader,lean*.7f,.52f*radius,.051f,6,bark);
    knot(v,crook,.53f*radius,bark);
    knot(v,fork,.8f*radius,bark);

    Rng shoots(rng::hash(seed,5));
    auto tuft = [&](glm::vec3 tip,float size) {
        if (!oak && look.season==TreeSeason::Winter) {
            // Terminal shoots emerge from the actual endpoints of the same
            // woody scaffold. Their private RNG leaves the main forks intact.
            const float phase=shoots.uniform(0,2*kPi);
            for (int j=0;j<5;++j) {
                const float a=phase+2.4f*j;
                const auto dir=glm::normalize(horizontal(a)+up*shoots.uniform(-.38f,1.8f));
                const auto joint=tip+dir*(size*shoots.uniform(.35f,.7f));
                const float width=std::clamp(.024f*size,.021f,.078f);
                if (detail && j==0) detail->shoot(joint,joint+dir*.27f,glm::vec3(1),bark,true);
                tube(v,tip,joint,width,width*.59f,3,bark);
                for (float sign : {-1.f,1.f}) {
                    const auto end=joint+(dir+horizontal(a+sign*1.35f)*.7f+up*.48f)*size*shoots.uniform(.21f,.54f);
                    tube(v,joint,end,width*.71f,width*.25f,3,bark);
                    if (inside) inside->shoot(end,end+dir*.33f,glm::vec3(1),bark,true);
                }
            }
            return;
        }
        if (!oak && look.season==TreeSeason::Spring) size*=.86f;
        if (young) size*=.88f;
        const glm::vec3 species = oak ? glm::vec3(.76f,.91f,.8f) :
            seed==12 ? glm::vec3(.79f,1.02f,.72f) : seed==13 ? glm::vec3(1.06f,1.03f,.74f) : glm::vec3(.94f,.99f,.79f);
        const auto tint = species * glm::mix(glm::vec3(.71f,.92f,1.12f),glm::vec3(1.32f,1.09f,.69f),leaves.uniform());
        auto extent = size * glm::vec3(oak ? 2.1f : 1.f, oak ? .72f : .99f, oak ? 2.1f : 1.f);
        shell(v,tip,extent*.75f,0,.34f,leaves,centre,{Material::Leaves,tint*.83f,kLeafShell});
        for (int j=0;j<10;++j) {
            float a = j*2.4f+leaves.uniform(-.45f,.45f);
            auto d = glm::normalize(horizontal(a)+up*leaves.uniform(-1.f,1.25f))*extent;
            const auto end = tip+d*leaves.uniform(1.12f,1.38f);
            auto side = glm::normalize(horizontal(a+kPi*.5f)+up*leaves.uniform(-.72f,.72f));
            if (detail && j==0) detail->shoot(tip,end,tint,bark);
            if (inside && (grand ? j==3 || j==7 : j%2==1)) inside->shoot(tip,end,tint,bark);
            spray(v,tip+.26f*d,end,size*(oak ? .93f : .64f),side,
                  {Material::Leaves,tint,kTwig | (leaves.below(1u<<20)<<8)});
        }
    };
    tuft(leader,height*(grand ? .116f : .15f));
    const int limbs = young ? (grand ? 7 : 5) : old ? (grand ? 15 : 11) : grand ? 14 : oak ? 9 : 8;
    const float phase = r.uniform(0,2*kPi);
    for (int i=0;i<limbs;++i) {
        float t = float(i)/limbs;
        float a = phase+2.4f*i+r.uniform(-.24f,.24f);
        float u=t*(oak ? .45f : .7f);
        auto start = u<=.42f ? glm::mix(fork,crook,u/.42f) :
            glm::mix(crook,upperBend,(u-.42f)/(.58f*.46f));
        float reach = spread*r.uniform(.83f,1.07f)*(1-.46f*t*t);
        auto joint = start + horizontal(a)*reach*.42f + up*height*(oak ? r.uniform(.048f,.104f) : r.uniform(.067f,.149f));
        auto elbow = joint + horizontal(a+r.uniform(-.6f,.6f))*reach*.26f
                     + up*height*r.uniform(.04f,.12f);
        if (young) elbow+=up*height*.068f;
        if (old) elbow-=up*height*.042f*(1.f-t);
        float width = radius*((oak ? .57f : .54f)-.24f*t);
        auto sway = horizontal(a+1.57f)*reach*r.uniform(-.115f,.115f)*(old ? 1.78f : 1.f);
        limb(v,start,joint,sway-up*width*.69f,width,width*.74f,5,bark);
        limb(v,joint,elbow,-.64f*sway+up*width*.28f,width*.78f,width*.5f,4,bark);
        knot(v,joint,.79f*width,bark);
        if (detail) {
            detail->collar(start,joint,1.12f*width,bark);
            detail->collar(joint,elbow,.85f*width,bark);
            detail->collar(elbow,joint,.53f*width,bark);
        }
        if (detail && i<6)
            detail->shoot(joint,joint+horizontal(a+.64f)*.56f-up*.42f,glm::vec3(.85f,1.f,.72f),
                          bark,!oak && look.season==TreeSeason::Winter);
        for (int k=-1;k<=1;++k) {
            auto from = k==0 ? joint : elbow;
            auto tip = from + horizontal(a+.95f*k)*reach*(k==0 ? .09f : .36f)
                       + up*height*(k==0 ? r.uniform(.16f,.26f) : r.uniform(.045f,.138f));
            limb(v,from,tip,horizontal(a+1.57f)*reach*.055f,width*.55f,grand ? .087f : .023f,3,bark);
            if (old && i%4==0 && k==-1) {
                tube(v,tip,tip+horizontal(a)*(.085f*height)+up*width,width*.34f,.019f,4,bark);
            } else if (grand && !young) {
                // Older limbs divide again into pairs of rising lateral shoots.
                for (float sign : {-1.f,1.f}) {
                    auto shoot = tip + horizontal(a+sign*1.35f)*r.uniform(1.1f,2.1f) + up*r.uniform(.4f,1.9f);
                    tube(v,tip,shoot,.093f,.028f,4,bark);
                    tuft(shoot,r.uniform(2.12f,3.04f));
                }
            } else tuft(tip,height*r.uniform(.125f,.177f));
        }
        if (oak && !young && i<(old ? 10 : 6)) {
            auto side = horizontal(a)*.34f;
            auto hang = up*leaves.uniform(.65f,1.47f);
            const Brush moss{Material::Leaves,{.42f,.46f,.39f},kMoss | (leaves.below(1u<<20)<<8)};
            for (int k : {0,1,2,0,2,3}) {
                float x = float(k==1||k==2), y = float(k>=2);
                vertex(v,joint+(x-.5f)*side*(.35f+.65f*y)-(1-y)*hang,horizontal(a+kPi*.5f),{x,y},moss);
            }
        }
    }
    for (auto close:{layers.close,layers.inside}) if (close) {
        crownLight(*close,height,spread*(oak ? .64f : 1.f),phase);
        seasonalColour(*close,look,oak ? Habit::LiveOak : Habit::Deciduous,height,seed);
    }
    crownLight(v,height,spread*(oak ? .64f : 1.f),phase);
    seasonalColour(v,look,oak ? Habit::LiveOak : Habit::Deciduous, height,seed);
    return v;
}
}

std::vector<Vertex> broadleafTree(std::uint64_t seed,bool grand,TreeLook look, TreeLayers layers) { return hardwood(seed,false,grand,look,layers); }
std::vector<Vertex> liveOak(std::uint64_t seed,TreeLook look, TreeLayers layers) { return hardwood(seed,true,false,look,layers); }

std::vector<Vertex> palmTree(std::uint64_t seed,TreeLook look, TreeLayers layers) {
    Rng r(seed);
    const float height = r.uniform(7.0f,12.0f)*(look.young() ? .45f : look.old() ? 1.09f : 1.f);
    const float trunkR = r.uniform(.19f,.25f)*(look.young() ? .65f : look.old() ? 1.23f : 1.f);
    const glm::vec3 lean = horizontal(r.uniform(0.0f, 2.0f * kPi)) * r.uniform(0.4f, 1.8f)*(look.young() ? .27f : look.old() ? 1.38f : 1.f);
    std::vector<Vertex> v;
    std::optional<CloseGrowth> detail,inside;
    if (layers.close) detail.emplace(*layers.close,seed);
    if (layers.inside) inside.emplace(*layers.inside,seed,true);
    const Brush bark{Material::Bark, {1.5f, 1.35f, 1.15f}, 0};
    const int segs = 9, sides = 10;
    auto at = [&](float t) { return glm::vec3(0, (height + 0.4f) * t - 0.4f, 0) + lean * t * t; };
    for (int i = 0; i < segs; ++i) {
        const float t0 = float(i) / segs, t1 = float(i + 1) / segs;
        tube(v, at(t0), at(t1), trunkR * (1.15f - 0.3f * t0), trunkR * (1.15f - 0.3f * t1), sides,
             bark, t0 * height);
    }
    if (detail) detail->roots(at(0),at(.25f),trunkR,bark);
    const glm::vec3 top = at(1.0f);
    Rng boot(rng::hash(seed, 5));
    blob(v, top - glm::vec3(0, 0.21f, 0), {0.45f, 0.55f, 0.45f}, 0, 0.3f, boot, top,
         {Material::Bark, {1.3f, 0.95f, 0.6f}, 0});


    const int fronds = look.young() ? 17 : look.old() ? 34 : r.range(26,31);
    for (int k = 0; k < fronds; ++k) {
        const float a = 2.399963f*k + r.uniform(-.17f,.17f);
        const float age = float(k)/(fronds-1);
        const float e = 1.34f-(look.old() ? 2.04f : look.young() ? 1.42f : 1.74f)*age+r.uniform(-.14f,.14f);
        const float len = r.uniform(3.65f,4.7f)*(look.young() ? .62f : 1.f)*(.64f+.36f*std::sin(age*2.7f));
        // Keep the lowest leaves above the open lower stem even on short palms.
        const float droop = std::min(r.uniform(.41f,.59f)+age*.28f,.31f*height/len+std::sin(e));
        const float w = r.uniform(.55f,.92f);
        const glm::vec3 h = horizontal(a);
        const int n = 5;
        auto point = [&](float t) {
            return top + h * (len * t * std::cos(e)) +
                   glm::vec3(0, len * t * std::sin(e) - droop * len * t * t, 0);
        };
        const glm::vec3 side = glm::normalize(glm::cross(h, glm::vec3(0, 1, 0))) * w;
        auto colour=glm::mix(glm::vec3(1.65f,1.31f,.55f),glm::vec3(.52f,.89f,.86f),glm::smoothstep(.0f,.65f,age));
        colour=glm::mix(colour,glm::vec3(1.34f,.72f,.34f),glm::smoothstep(.79f,1.f,age));
        const Brush b{Material::Leaves,colour*r.uniform(.81f,1.1f),kFrond|(std::uint32_t(k)<<8)};
        for (int i = 0; i < n; ++i) {
            const float t0 = float(i) / n, t1 = float(i + 1) / n;
            const glm::vec3 a0 = point(t0), a1 = point(t1);
            if (detail) detail->palm(a0,a1,side,.5f*(t0+t1),b.tint);
            if (inside) inside->palm(a0,a1,side,.5f*(t0+t1),b.tint);
            const glm::vec3 nrm = glm::normalize(glm::cross(side, a1-a0) + glm::vec3(0, 0.4f, 0));
            const glm::vec3 fold(0, -.41f*w, 0);

            for (const float s : {-1.0f, 1.0f}) {
                const glm::vec3 q[4] = {a0 + side * s + fold, a1 + side * s + fold, a1, a0};
                const float y = s < 0 ? 0.0f : 1.0f;
                const glm::vec2 t[4] = {{t0, y}, {t1, y}, {t1, 0.5f}, {t0, 0.5f}};
                for (int j : {0,1,2,0,2,3}) {
                    auto brush=b;
                    brush.tint *= .61f+.56f*t[j].x;
                    vertex(v,q[j],glm::normalize(nrm+s*side*.31f),t[j],brush);
                }
            }
        }
    }
    for (auto close:{layers.close,layers.inside}) if (close) seasonalColour(*close,look,Habit::Palm,height,seed);
    seasonalColour(v,look,Habit::Palm,height,seed);
    return v;
}

std::vector<Vertex> pineTree(std::uint64_t seed,bool grand,TreeLook look, TreeLayers layers) {
    Rng r(seed);
    float h = grand ? 31.f : r.uniform(12,17), base = h*r.uniform(.16f,.28f);
    float spread = grand ? 5.2f : h*r.uniform(.16f,.22f);
    if (look.young()) { h*=.56f; base=h*.18f; spread*=.61f; }
    if (look.old()) { base=h*.36f; spread*=1.14f; }
    const Brush bark{Material::Bark,{1.1f,.8f,.65f},0};
    const glm::vec3 green = seed==41 ? glm::vec3(.62f,.9f,1.22f) :
        seed==42 ? glm::vec3(.86f,.91f,.64f) : glm::vec3(.65f,.85f,.9f);
    std::vector<Vertex> v;
    std::optional<CloseGrowth> detail,inside;
    if (layers.close) detail.emplace(*layers.close,seed);
    if (layers.inside) inside.emplace(*layers.inside,seed,true);
    detailedStem(v,-.4f*up,up*(h-.52f),(grand ? .59f : .26f)*(look.young() ? .43f : look.old() ? 1.54f : 1.f),.035f,bark,8,10);
    if (detail) detail->roots(-.4f*up,up*(h-.52f),
        (grand ? .59f : .26f)*(look.young() ? .43f : look.old() ? 1.54f : 1.f),bark);
    // Rotate successive whorls. Lower boughs sag, younger tips turn upwards.
    const int tiers = look.young() ? (grand ? 11 : 8) : grand ? 22 : r.range(13,15);
    for (int i=0;i<tiers;++i) {
        float t = float(i)/tiers, reach = spread*(1-.89f*(look.old() ? t*t : t));
        float y = glm::mix(base,h-.46f,t);
        int count = grand ? 7 : r.range(4,6);
        for (int k=0;k<count;++k) {
            auto root = up*(y+r.uniform(-.45f,.45f));
            float a = 2.4f*i + 2*kPi*(float(k)+r.uniform(-.19f,.19f))/count;
            auto side = horizontal(a+kPi*.5f);
            auto end = root + horizontal(a)*reach*r.uniform(.78f,1.1f)+up*(t*.66f+r.uniform(-1.06f,.06f));
            if (look.young()) end.y=std::max(end.y,.94f);
            if (look.old() && (i+3*k)%11==0) {
                tube(v,root,glm::mix(root,end,.48f),.085f,.023f,4,bark);
                continue;
            }
            auto colour = green * glm::mix(glm::vec3(.63f,.78f,1.17f),glm::vec3(1.38f,1.18f,.79f),r.uniform());
            if (grand) {
                auto hinge = glm::mix(root,end,.48f)-up*(1-t)*.65f;
                tube(v,root,hinge,.17f-.1f*t,.079f,5,bark);
                tube(v,hinge,end,.08f,.021f,4,bark);
                for (float sign : {-1.f,1.f})
                    spray(v,hinge,hinge+side*sign*reach*.4f-up*.7f,.78f,horizontal(a),
                          {Material::Leaves,colour,kNeedles|(r.below(1u<<20)<<8)});
            } else tube(v,root,end,.061f-.036f*t,.012f,3,bark);
            const auto start=grand ? glm::mix(root,end,.48f)-up*(1-t)*.65f : root;
            if (detail && i%2==0) detail->needles(start,end,side,colour,bark);
            if (inside) {
                inside->needles(start,end,-side,colour,bark);
                inside->needles(start,glm::mix(start,end,.68f),side,colour,bark);
            }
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
    shell(v,up*(h-.47f),{.32f,.74f,.32f},0,.31f,r,up*(h-1),{Material::Leaves,green,kNeedleShell});
    for (auto close:{layers.close,layers.inside}) if (close) {
        crownLight(*close,h,spread,float(seed),true);
        seasonalColour(*close,look,Habit::Pine,h,seed);
    }
    crownLight(v,h,spread,float(seed),true);
    seasonalColour(v,look,Habit::Pine,h,seed);
    return v;
}
}
