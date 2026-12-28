#include "anim/field_kit.hpp"

#include "military_colors.hpp"
#include "rng.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

namespace military::kit {

namespace {

using namespace anim;
using glm::vec3;

const vec3 X(1,0,0), Y(0,1,0), Z(0,0,1);
const auto head = bind(bone::Head), chest = bind(bone::Chest), waist = bind(bone::Hips);
const Paint rubber{{.012f,.014f,.016f},Material::Rubber};
const Paint gunmetal{{.054f,.062f,.068f},Material::Aluminum};
const Paint clip{{.18f,.18f,.15f},Material::Aluminum};
const Paint lens{{.031f,.143f,.147f},Material::CarPaint};
const Paint glove{{.035f,.031f,.025f},Material::Cloth};

const vec3 receiver(.064f,1.24f,-.298f), muzzle = glm::normalize(vec3(-.72f,-.31f,-.64f));
const vec3 right = glm::normalize(glm::cross(muzzle,Y));
const glm::mat3 rifle(right,glm::cross(right,muzzle),-muzzle);
const vec3 controller(0,1.19f,-.38f);

glm::mat3 tilt(float angle, vec3 axis = X) {
    return glm::mat3(glm::rotate(glm::mat4(1),angle,axis));
}

// Sample the cloth in bind space. Bending a knee cannot scroll the print.
// Large patches carry at distance. The smaller broken edges survive up close.
vec3 woodland(vec3 p) {
    const auto coarse = glm::ivec3(glm::floor(p * vec3(14,18,14) + glm::sin(vec3(p.y,p.z,p.x) * 33.f) * .54f));
    const auto fine = glm::ivec3(glm::floor(p * 61.f));
    const int value = int(rng::hash(0x1C4A,coarse.x,coarse.y,coarse.z) % 79) +
                      int(rng::hash(0xEB1,fine.x,fine.y,fine.z) % 22);
    if (value < 21) return {.028f,.037f,.017f};
    if (value < 37) return {.108f,.070f,.035f};
    if (value < 58) return {.084f,.124f,.043f};
    if (value < 78) return {.168f,.196f,.075f};
    return {.265f,.236f,.138f};
}

void dress(SkinVertex& v, bool green, bool pilot) {
    if (green && v.material == Material::Cloth && v.pos.y > .14f)
        v.color = woodland(v.pos);
    if (v.material != Material::Skin) return;
    if (v.joints.x != bone::HandL && v.joints.x != bone::HandR) {
        if (v.joints.x == bone::LowerArmL || v.joints.x == bone::LowerArmR) {
            v.color = glove.color;
            v.material = glove.material;
        }
        return;
    }
    v.color = glove.color;
    v.material = glove.material;
    if (pilot) return;
    const float curl = glm::smoothstep(.078f,.174f,1.8f * .483f - v.pos.y);
    const float sign = v.joints.x == bone::HandR ? 1.f : -1.f;
    v.pos.x -= sign * .043f * curl;
    v.pos.y += .074f * curl;
    if (curl > 0) v.normal = tilt(-sign * 2.2f * curl,Z) * v.normal;
}

class Equipment {
public:
    Equipment(std::vector<SkinVertex>& out, Type t, bool green, bool close)
        : b(out), fine(close), armored(t == Type::Assault || t == Type::Radio), pilot(t == Type::Flight),
          web{green ? vec3(.108f,.11f,.058f) : vec3(.044f,.047f,.052f), Material::Cloth},
          panel{green ? vec3(.061f,.081f,.038f) : vec3(.017f,.021f,.029f), Material::TrimPaint},
          edge{web.color * 1.65f,Material::Cloth} {
        harness({stripe(green ? 2 : 1),Material::Cloth});
        helmet();
        if (pilot) mask();
        else if (t == Type::Radio) handset();
        else carbine();
    }

private:
    SkinBuilder b;
    bool fine, armored, pilot;
    Paint web, panel, edge;

    void box(vec3 p, vec3 r, Paint paint, Bind joint = chest, glm::mat3 rot = glm::mat3(1)) {
        b.box(p,r,rot,paint,joint);
    }
    void pad(vec3 p, vec3 r, Paint paint, Bind joint) {
        b.ellipsoid(p,r,fine ? 14 : 7,fine ? 8 : 4,paint,joint);
    }
    void strap(vec3 a, vec3 z, float w, float depth, Paint paint, Bind joint) {
        const auto axis = glm::normalize(z-a);
        const auto side = glm::normalize(glm::cross(axis,Z));
        box((a+z)*.5f,{w,glm::length(z-a)*.5f,depth},paint,joint,{side,axis,glm::cross(side,axis)});
    }

    void harness(Paint tape) {
        // A contoured vest, strapped at each shoulder, over the jacket.
        b.tube({{{0,1.084f,0},.166f,.123f,bind(bone::Spine)},
                {{0,1.15f,0},.176f,.135f,bind(bone::Spine)},
                {{0,1.345f,-.007f},.189f,.137f,chest},
                {{0,1.43f,0},.17f,.119f,chest},
                {{0,1.47f,.01f},.14f,.095f,chest}},X,Z,fine ? 24 : 12,
                [&](vec3,float){return armored ? panel : web;},true,true,3.3f);
        box({0,1.004f,.003f},{.169f,.027f,.127f},rubber,waist);
        box({0,1.005f,-.128f},{.041f,.022f,.005f},clip,waist);
        if (!pilot) {
            box({0,1.257f,.174f},{.129f,.16f,.064f},web);
            box({0,1.35f,.239f},{.126f,.057f,.02f},edge);
            box({0,1.20f,.241f},{.117f,.074f,.029f},panel);
            for (float x : {-.087f,.087f}) {
                box({x,1.26f,.267f},{.013f,.14f,.004f},rubber);
                if (fine) box({x,1.277f,.273f},{.016f,.016f,.006f},clip);
            }
            if (armored) {
                box({.135f,1.377f,.182f},{.029f,.083f,.043f},rubber);
                box({.146f,1.575f,.19f},{.004f,.139f,.004f},gunmetal,chest,tilt(.10f));
                box({0,1.318f,-.145f},{.114f,.095f,.013f},panel);
                for (int i = 0; i < (fine ? 5 : 2); ++i)
                    box({0,1.283f+.027f*float(i),-.16f},{.093f,.007f,.004f},web);
            }
            for (int i = -1; i <= 1; ++i) {
                const float x = i*.076f;
                box({x,1.176f,-.155f},{.035f,.076f,.027f},web,bind(bone::Spine));
                box({x,1.219f,-.18f},{.036f,.029f,.008f},edge,bind(bone::Spine));
                if (fine) box({x,1.201f,-.19f},{.007f,.007f,.003f},gunmetal,bind(bone::Spine));
            }
        }
        // Sewn above the weapon across the carrier, with matching sleeve
        // bands that follow the upper arms even when aiming or walking.
        box({0,1.385f,armored ? -.167f : -.143f},{.074f,.021f,.005f},tape);
        if (fine) {
            // Stitched tabs and a pair of steel fasteners below the collar.
            box({.054f,1.42f,-.129f},{.036f,.011f,.004f},web);
            for (float s : {-1.f,1.f})
                box({s*.03f,1.4f,-.147f},{.006f,.005f,.006f},clip);
        }
        for (float s : {-1.f,1.f}) {
            const Paint strapPaint = pilot ? edge : armored ? web : panel;
            const auto leg = bind(s < 0 ? bone::UpperLegL : bone::UpperLegR);
            const auto arm = bind(s < 0 ? bone::UpperArmL : bone::UpperArmR);
            strap({.065f*s,1.116f,-.137f},{.118f*s,1.42f,-.122f},.022f,.009f,strapPaint,chest);
            box({.118f*s,1.452f,-.091f},{.022f,.056f,.012f},strapPaint,chest,tilt(.52f));
            box({.118f*s,1.497f,.011f},{.022f,.014f,.081f},strapPaint);
            box({.118f*s,1.448f,.093f},{.022f,.069f,.013f},strapPaint,chest,tilt(-.38f));
            const auto forearm = bind(s < 0 ? bone::LowerArmL : bone::LowerArmR);
            box({s*.216f,.909f,.002f},{.044f,.017f,.04f},rubber,forearm);
            if (fine) box({s*.259f,.909f,.002f},{.004f,.012f,.02f},gunmetal,forearm);
            b.tube({{{s*.215f,1.226f,0},.06f,.068f,arm},
                    {{s*.215f,1.294f,0},.064f,.072f,arm}},X,Z,fine ? 16 : 9,
                   [&](vec3,float){return tape;},false,false);
            if (!armored) {
                box({s*.248f,1.37f,.018f},{.009f,.044f,.04f},panel,arm);
                for (float dy : {-.01f,.01f})
                    box({s*.258f,1.37f+dy,.018f},{.002f,.004f,.027f},tape,arm);
            }
            box({.11f*s,1.372f,-.132f},{.026f,.017f,.008f},clip);
            box({.175f*s,.746f,.006f},{.029f,.085f,.059f},web,leg);
            box({.198f*s,.792f,.006f},{.01f,.025f,.061f},edge,leg);
            if (pilot) continue;
            const auto knee = bind(s < 0 ? bone::LowerLegL : bone::LowerLegR);
            pad({s*.088f,.50f,-.065f},{.067f,.093f,.034f},panel,knee);
            if (armored) {
                pad({s*.228f,1.37f,.01f},{.045f,.095f,.078f},panel,arm);
                box({s*.089f,.358f,-.068f},{.043f,.088f,.013f},panel,knee);
                box({s*.269f,1.365f,.01f},{.005f,.016f,.039f},tape,arm);
            }
            if (fine) {
                box({s*.19f,.96f,.0f},{.029f,.064f,.045f},panel,waist);
                box({s*.088f,.481f,-.098f},{.035f,.006f,.002f},web,knee);
            }
        }
    }

    void helmet() {
        const Paint shell = pilot ? Paint{{.36f,.38f,.37f}, Material::TrimPaint} : panel;
        const float h = pilot ? 1.706f : 1.718f;
        b.tube({{{0,h,.001f},.097f,.122f,head},
                {{0,h+.011f,.001f},.104f,.128f,head},
                {{0,1.763f,.006f},.095f,.109f,head},
                {{0,1.795f,.009f},.073f,.091f,head},
                {{0,1.815f,.011f},.041f,.052f,head},
                {{0,1.82f,.014f},.014f,.018f,head}},X,Z,fine ? 24 : 12,
                [&](vec3 p,float){return p.y < h+.01f ? rubber : shell;},true,true);
        for (float s : {-1.f,1.f}) {
            if (pilot || armored) {
                pad({.085f*s,1.677f,.004f},{.025f,.061f,.047f},shell,head);
                box({.101f*s,1.691f,.012f},{.009f,.029f,.032f},gunmetal,head);
            }
            strap({.086f*s,1.725f,-.044f},{.053f*s,1.604f,-.067f},.009f,.006f,web,head);
            strap({.053f*s,1.604f,-.067f},{.008f*s,1.578f,-.056f},.009f,.006f,web,head);
        }
        // The skirt extends behind the ears, below the front edge of the brim.
        b.surface([](float u,float v) {
            const float a = (u-.5f)*3.25f;
            return vec3(.096f*std::sin(a),1.671f+.073f*v+.024f*std::abs(std::sin(a)),
                        .008f+.109f*std::cos(a));
        },fine ? 15 : 7,1,{0,1.719f,0},shell,[&](vec3){return head;},true);
        if (armored) {
            pad({0,1.631f,-.05f},{.071f,.072f,.079f},rubber,head);
            box({0,1.747f,-.12f},{.026f,.035f,.023f},gunmetal,head);
            for (float s : {-1.f,1.f}) {
                box({s*.025f,1.758f,-.144f},{.026f,.015f,.018f},rubber,head);
                box({s*.033f,1.765f,-.159f},{.021f,.031f,.02f},gunmetal,head,tilt(.25f));
                pad({s*.033f,1.79f,-.154f},{.018f,.012f,.018f},lens,head);
            }
        }
        if (!armored && !pilot) return;
        const Paint glass = pilot ? Paint{{.162f,.088f,.024f},Material::CarPaint} : lens;
        const float radius = pilot ? .053f : .033f;
        // A wrap-around visor with a separately modeled rubber seal.
        pad({0,1.692f,-.063f},{.092f,radius+.007f,.062f},rubber,head);
        pad({0,1.692f,-.069f},{.088f,radius,.062f},glass,head);
        if (fine) {
            const Paint glint{glass.color*1.9f,Material::CarPaint};
            box({0,1.70f,-.130f},{.017f,.0015f,.001f},glint,head);
            box({.042f,1.701f,-.124f},{.013f,.0015f,.001f},glint,head,tilt(-.38f,Y));
        }
    }

    void mask() {
        pad({0,1.635f,-.092f},{.056f,.053f,.056f},web,head);
        box({0,1.631f,-.144f},{.027f,.024f,.008f},rubber,head);
        for (float s : {-1.f,1.f}) {
            strap({s*.084f,1.67f,-.024f},{s*.038f,1.63f,-.12f},.013f,.006f,web,head);
            box({s*.052f,1.64f,-.112f},{.012f,.013f,.014f},clip,head);
            pad({s*.094f,1.45f,-.115f},{.047f,.085f,.039f},edge,chest);
        }
        // Ribbed oxygen hose. Skin the bend across both joints.
        std::vector<SkinBuilder::Station> tube;
        const int steps = fine ? 40 : 9;
        for (int i = 0; i <= steps; ++i) {
            const float t = float(i)/steps;
            const auto p = glm::mix(vec3(0,1.618f,-.139f),vec3(.111f,1.255f,-.126f),t)
                         + vec3(.034f,0,-.076f)*std::sin(3.141593f*t);
            const float radius = fine && i%2 ? .014f : .018f;
            tube.push_back({p,radius,radius,bind(bone::Head,bone::Chest,t)});
        }
        b.tube(tube,X,Z,fine ? 10 : 6,[](vec3,float){return rubber;},true,true);
        box({.1f,1.26f,-.13f},{.03f,.029f,.026f},clip);
    }

    void handset() {
        const auto turn = tilt(.53f);
        const auto part = [&](vec3 offset, vec3 r, Paint paint){
            box(controller + turn*offset,r,paint,chest,turn);
        };
        part({0,0,0},{.121f,.023f,.082f},rubber);
        part({0,.023f,-.016f},{.072f,.004f,.059f},gunmetal);
        part({0,.029f,-.016f},{.063f,.003f,.051f},lens);
        for (float s : {-1.f,1.f}) {
            part({s*.104f,-.01f,.03f},{.024f,.022f,.075f},gunmetal);
            part({s*.095f,.039f,-.009f},{.006f,.016f,.006f},clip);
            part({s*.095f,.054f,-.009f},{.013f,.004f,.012f},rubber);
            const auto aerial = tilt(-.29f);
            const auto socket = controller + turn * vec3(s*.078f,0,-.076f);
            box(socket,{.009f,.013f,.009f},gunmetal);
            box(socket + aerial*vec3(0,.103f,0),{.004f,.104f,.004f},rubber,chest,aerial);
        }
        if (fine) {
            const Paint glow{{.24f,.65f,.38f},Material::TrimPaint};
            for (int i = 0; i < 3; ++i)
                part({-.021f,.033f,-.048f+.014f*i},{.028f-.007f*i,.002f,.003f},glow);
            part({.028f,.033f,.021f},{.018f,.002f,.002f},glow);
            part({.028f,.033f,.021f},{.002f,.002f,.012f},glow);
        }
    }

    void carbine() {
        const auto part = [&](vec3 offset, vec3 r, Paint paint){
            box(receiver+rifle*offset,r,paint,chest,rifle);
        };
        part({0,0,-.062f},{.021f,.036f,.124f},gunmetal);
        part({0,.006f,.137f},{.017f,.018f,.09f},gunmetal);
        part({0,-.009f,.206f},{.025f,.048f,.041f},rubber);
        part({0,-.059f,.01f},{.019f,.062f,.022f},rubber);
        part({0,-.089f,-.082f},{.017f,.073f,.037f},panel);
        part({0,.0f,-.224f},{.024f,.032f,.104f},rubber);
        part({0,0,-.393f},{.011f,.011f,.099f},gunmetal);
        part({0,0,-.472f},{.016f,.016f,.043f},rubber);
        part({0,.041f,-.077f},{.014f,.006f,.131f},rubber);
        part({0,.055f,-.293f},{.007f,.026f,.008f},gunmetal);
        if (armored) {
            part({0,.064f,-.034f},{.023f,.024f,.057f},rubber);
            part({0,.064f,-.093f},{.017f,.017f,.003f},lens);
        }
        if (fine) {
            part({0,-.025f,-.04f},{.012f,.021f,.005f},gunmetal);
            for (int k = 0; k < 6; ++k)
                part({0,0,-.20f-.019f*k},{.025f,.034f,.003f},gunmetal);
        }
    }
};

}

glm::vec3 rifleAxis() { return muzzle; }

glm::vec3 grip(Type t, float side) {
    if (t == Type::Radio) return controller + vec3(side*.12f,0,.033f);
    return receiver + rifle * (side > 0 ? vec3(0,-.06f,.01f) : vec3(0,-.029f,-.232f));
}

std::vector<anim::SkinVertex> dressed(const anim::Look& look, int index, bool close) {
    auto out = anim::humanMesh(look,close ? 2 : 1);
    for (auto& vertex : out) dress(vertex,camo(index),type(index) == Type::Flight);
    Equipment(out,type(index),camo(index),close);
    return out;
}

}
