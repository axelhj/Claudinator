#include "anim/human_mesh.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace anim {

namespace {

const glm::vec3 kX(1, 0, 0), kY(0, 1, 0), kZ(0, 0, 1);

                                                        
float lump(float x, float c, float w) {
    const float d = (x - c) / w;
    return std::exp(-d * d);
}

                                                                                                     
struct Profile {
    float y, rx, rz, z;
};
constexpr Profile kMaleTorso[] = {
    {0.465f, 0.115f, 0.085f, 0.0f},  {0.5f, 0.165f, 0.105f, 0.005f}, {0.54f, 0.17f, 0.11f, 0.012f},
    {0.58f, 0.158f, 0.1f, 0.008f},   {0.62f, 0.15f, 0.098f, 0.005f}, {0.67f, 0.155f, 0.105f, 0.004f},
    {0.72f, 0.165f, 0.115f, -0.004f}, {0.77f, 0.17f, 0.115f, -0.002f}, {0.795f, 0.188f, 0.1f, 0.004f},
    {0.815f, 0.196f, 0.089f, 0.008f}, {0.832f, 0.154f, 0.074f, 0.011f}, {0.845f, 0.065f, 0.06f, 0.012f}};
constexpr Profile kFemaleTorso[] = {
    {0.465f, 0.12f, 0.085f, 0.0f},   {0.5f, 0.175f, 0.11f, 0.006f},  {0.54f, 0.18f, 0.115f, 0.014f},
    {0.58f, 0.155f, 0.1f, 0.008f},   {0.62f, 0.13f, 0.09f, 0.004f},  {0.67f, 0.14f, 0.095f, 0.0f},
    {0.715f, 0.15f, 0.118f, -0.018f}, {0.755f, 0.15f, 0.11f, -0.01f}, {0.785f, 0.164f, 0.098f, 0.0f},
    {0.807f, 0.174f, 0.085f, 0.006f}, {0.827f, 0.146f, 0.068f, 0.01f}, {0.845f, 0.055f, 0.052f, 0.012f}};

class Body {
public:
    Body(const Look& look, std::vector<SkinVertex>& out, int detail)
        : look_(look), b_(out), j_(humanJoints(look.build)), h_(look.build.height), s_(look.build.height / 1.8f),
          g_(look.build.girth), female_(look.build.sex == Sex::Female) {
        b_.detail = detail;
    }

    void build() {
        torso();
        neck();
        for (int side = 0; side < 2; ++side) arm(side), hand(side), leg(side), shoe(side);
        if (look_.top == Top::Dress || look_.bottom == Bottom::Skirt) skirt();
        details();
        humanHead(b_, look_);
    }

private:
    Paint skin() const { return {look_.skin, Material::Skin}; }
    Paint top() const { return {look_.topColor, look_.top == Top::Flannel ? Material::Plaid : Material::Cloth}; }
    Paint accent() const { return {look_.accent, Material::Cloth}; }
    Paint bottom() const {
        const glm::vec3 c = look_.top == Top::Dress ? look_.topColor : look_.bottomColor;
        return {c, look_.bottom == Bottom::Jeans && look_.top != Top::Dress ? Material::Denim : Material::Cloth};
    }
    bool longPants() const {
        return look_.top != Top::Dress && (look_.bottom == Bottom::Jeans || look_.bottom == Bottom::Chinos ||
                                           look_.bottom == Bottom::TrackPants);
    }
    float topHem() const {
        switch (look_.top) {
            case Top::Flannel: return 0.543f;
            case Top::TrackJacket: return 0.55f;
            case Top::Blazer: return 0.5f;
            case Top::Dress: return 0.0f;
            default: return 0.56f;
        }
    }
    Profile profile(float y) const {                           
        const auto& t = female_ ? kFemaleTorso : kMaleTorso;
        const std::size_t n = std::size(kMaleTorso);
        std::size_t i = 1;
        while (i + 1 < n && t[i].y < y) ++i;
        const float f = std::clamp((y - t[i - 1].y) / (t[i].y - t[i - 1].y), 0.0f, 1.0f);
        const Profile& a = t[i - 1];
        const Profile& c = t[i];
        const float belly = std::clamp(1.0f - std::abs(y - 0.6f) / 0.1f, 0.0f, 1.0f);
        const float depth = g_ * (1.0f + (g_ - 1.0f) * belly);
        return {y, glm::mix(a.rx, c.rx, f) * s_ * g_, glm::mix(a.rz, c.rz, f) * s_ * depth, glm::mix(a.z, c.z, f) * s_};
    }
    Bind torsoBind(float y) const {                
        const float f = y / h_;
        if (f < 0.55f) return bind(bone::Hips);
        if (f < 0.62f) return bind(bone::Hips, bone::Spine, (f - 0.55f) / 0.07f);
        if (f < 0.67f) return bind(bone::Spine);
        if (f < 0.73f) return bind(bone::Spine, bone::Chest, (f - 0.67f) / 0.06f);
        if (f < 0.825f) return bind(bone::Chest);
        return bind(bone::Chest, bone::Neck, std::min((f - 0.825f) / 0.03f, 1.0f) * 0.5f);
    }

    void torso() {
        std::vector<SkinBuilder::Station> st;
        for (const Profile& p : female_ ? kFemaleTorso : kMaleTorso) {

            if (p.y==.58f && look_.bottom!=Bottom::Skirt && look_.top!=Top::Dress) for (float f : {.551f,.565f}) {
                const auto q=profile(f);
                st.push_back({{0,f*h_,q.z},q.rx+.014f,q.rz+.014f,torsoBind(f*h_)});
            }
            const Profile q = profile(p.y);
            const float ease=p.y>=.58f && p.y<.815f ? .009f : 0.f;
            st.push_back({{0.0f, p.y * h_, q.z}, q.rx+ease, q.rz+ease, torsoBind(p.y * h_)});
        }
        const float hem = topHem();
        b_.tube(st, kX, kZ, 24, [&](glm::vec3 p, float t) {
            const float f = p.y / h_;
            const bool front = std::sin(t) < -0.3f;
            if (f < hem) {
                const bool belt = f > 0.585f && longPants() && look_.bottom != Bottom::TrackPants;
                return belt ? Paint{{0.06f, 0.035f, 0.02f}, Material::Rubber} : bottom();
            }
            if (look_.top == Top::TrackJacket && front && std::abs(p.x) < 0.008f) return accent();        
            if (look_.top == Top::Blazer && front && f > 0.6f) {
                const float open = 0.015f + (f - 0.6f) / 0.23f * 0.07f;
                if (std::abs(p.x) < open) {
                    if (!female_ && std::abs(p.x) < 0.014f && f < 0.815f) return Paint{{0.3f, 0.03f, 0.05f}, Material::Cloth};
                    return accent();
                }
            }
            if ((look_.top == Top::Blouse || look_.top == Top::Dress) && front && f > 0.79f &&
                std::abs(p.x) < (f - 0.79f) * 2.2f + 0.02f)
                return skin();
            return top();
        }, true, false, 2.4f, [this](glm::vec3 c, float t, float) {                                     
            const float y = c.y / h_, side = std::abs(std::cos(t)), fr = std::max(0.0f, -std::sin(t)), bk = std::max(0.0f, std::sin(t));
            float k = 1.0f;
            if (female_) k += 0.1f * lump(y, 0.725f, 0.03f) * lump(side, 0.5f, 0.26f) * fr;
            else k += 0.05f * lump(y, 0.748f, 0.032f) * lump(side, 0.5f, 0.3f) * fr;
            k += 0.035f * lump(y, 0.765f, 0.035f) * lump(side, 0.45f, 0.25f) * bk;
            k += (female_ ? 0.11f : 0.08f) * lump(y, 0.49f, 0.035f) * lump(side, 0.45f, 0.3f) * bk;
            const float fold=y-.014f*std::cos(t)-.009f*std::sin(3*t);
            k+=.056f*lump(fold,.59f,.014f)-.025f*lump(fold,.61f,.009f);
            k+=.042f*lump(y+.018f*std::sin(2*t),.645f,.015f)*side;
            k+=.032f*std::cos(7*t+12*y)*lump(y,.64f,.075f);
            return k;
        });
    }

    void neck() {
        const glm::vec3 n = j_[bone::Neck];
        const float r = (female_ ? 0.043f : 0.049f) * s_ * std::sqrt(g_);
        std::vector<SkinBuilder::Station> st;
        for (float f : {0.825f, 0.85f, 0.875f, 0.905f}) {
            const float y = f * h_;
            const Bind bb = y < n.y ? bind(bone::Chest, bone::Neck, std::clamp((y - 0.825f * h_) / (n.y - 0.825f * h_), 0.0f, 1.0f))
                                    : bind(bone::Neck, bone::Head, std::clamp((y - n.y) / (0.05f * h_), 0.0f, 1.0f));
            const float taper=1.04f-.16f*glm::smoothstep(.825f,.87f,f)+.083f*glm::smoothstep(.87f,.905f,f);
            const float depth=r*(.86f+.063f*glm::smoothstep(.875f,.905f,f));
            st.push_back({{0.0f,y,n.z-.012f*s_*glm::smoothstep(.83f,.905f,f)},r*taper,depth,bb});
        }
        b_.tube(st, kX, kZ, 12, [&](glm::vec3, float) { return skin(); }, false, false);
    }

    void arm(int side) {
        const float x = side == 0 ? -1.0f : 1.0f;
        const int o = side == 0 ? 0 : bone::ShoulderR - bone::ShoulderL;
        const glm::vec3 sh = j_[std::size_t(bone::UpperArmL + o)], el = j_[std::size_t(bone::LowerArmL + o)],
                        wr = j_[std::size_t(bone::HandL + o)];
        const float k = s_ * (female_ ? 0.84f : 1.0f) * std::sqrt(g_);
        const bool longSleeve=look_.top==Top::TrackJacket || look_.top==Top::Blazer || look_.top==Top::Flannel;
        const float cloth=longSleeve ? .012f : .004f;
        const int upper = bone::UpperArmL + o, lower = bone::LowerArmL + o, hand = bone::HandL + o;
        struct A {
            float t;                                                             
            float ra, rb;
        };
        constexpr A kArm[] = {{-.2f,.018f,.024f}, {-.1f,.041f,.049f}, {0,.046f,.054f},
                              {.11f,.058f,.059f},
                              {0.25f, 0.05f, 0.052f},   {0.6f, 0.043f, 0.045f},  {1.0f, 0.037f, 0.038f},
                              {1.2f, 0.041f, 0.039f},   {1.55f, 0.034f, 0.031f}, {1.8f,.031f,.028f},
                              {1.9f,.029f,.026f}, {2.0f, 0.026f, 0.021f}};
        std::vector<SkinBuilder::Station> st;
        for (const A& a : kArm) {
            glm::vec3 c;
            Bind bb;
            if (a.t < 0.0f) {
                c = sh + glm::vec3(x * a.t * .27f, -a.t * .165f * k, 0.0f);
                bb = bind(bone::ShoulderL + o, upper, .6f + a.t*2.f);
            } else if (a.t <= 1.0f) {
                c = glm::mix(sh, el, a.t);
                bb = a.t < 0.15f ? bind(bone::ShoulderL + o, upper, 0.6f + 0.4f * a.t / 0.15f)
                                 : bind(upper, lower, std::max(a.t - 0.85f, 0.0f) / 0.15f * 0.5f);
            } else {
                c = glm::mix(el, wr, a.t - 1.0f);
                bb = a.t - 1.0f < 0.15f ? bind(upper, lower, 0.5f + 0.5f * (a.t - 1.0f) / 0.15f)
                                        : bind(lower, hand, std::max(a.t - 1.85f, 0.0f) / 0.15f * 0.5f);
            }
            const float ease=a.t<0.f ? 0.f : a.t<.11f ? .4f : a.t<1.9f ? 1.f : .43f;
            const float add=!longSleeve && a.t>.5f ? 0.f : cloth*ease;
            st.push_back({c, a.ra * k + add, a.rb * k + add, bb});
        }
        float sleeve = wr.y + 0.012f * s_;                                  
        if (look_.top == Top::Tee || look_.top == Top::Polo || look_.top == Top::Blouse) sleeve = sh.y - 0.13f * s_;
        if (look_.top == Top::Dress) sleeve = sh.y + 0.03f * s_;
        const float m = female_ ? 0.6f : 1.0f;           
        b_.tube(st, kX, kZ, 12, [&, x, sleeve](glm::vec3 p, float t) {
            if (p.y < sleeve) return skin();
            if (look_.top == Top::TrackJacket && x * std::cos(t) > 0.85f) return accent();
            if (look_.top == Top::Blazer && p.y < sleeve + 0.012f * s_) return accent();               
            return top();
        }, true, false, 2.0f, [&, x, m](glm::vec3, float t, float s) {                                      
            const std::size_t i = std::min(std::size_t(s), std::size(kArm) - 2);
            const float u = glm::mix(kArm[i].t, kArm[i + 1].t, s - float(i));
            const float fr = std::max(0.0f, -std::sin(t)), bk = std::max(0.0f, std::sin(t)), out = std::max(0.0f, x * std::cos(t));
            const float crease=u+.064f*std::cos(t)+.032f*std::sin(3*t);
            const float folds=longSleeve ? .115f*lump(crease,.85f,.075f)+.094f*lump(crease,1.14f,.061f)
                +.105f*lump(crease,1.73f,.064f)-.066f*lump(crease,1.88f,.042f) : 0.f;
            return 1.f + folds + m * (0.06f * lump(u, 0.15f, 0.12f) * (0.4f + 0.6f * out) + 0.1f * lump(u, 0.5f, 0.17f) * fr +
                               0.06f * lump(u, 0.45f, 0.2f) * bk + 0.08f * lump(u, 1.25f, 0.15f) * (0.6f + 0.4f * std::max(out, fr)));
        });
    }

    void hand(int side) {
        const float x = side == 0 ? -1.0f : 1.0f;
        const int hb = side == 0 ? bone::HandL : bone::HandR;
        const glm::vec3 w = j_[std::size_t(hb)];
        const float k = s_ * (female_ ? 0.9f : 1.0f);
        std::vector<SkinBuilder::Station> st;
        constexpr float kHand[][3] = {{0.0f, 0.02f, 0.028f},  {0.03f, 0.017f, 0.042f}, {0.08f, 0.015f, 0.043f},
                                      {0.13f, 0.012f, 0.038f}, {0.17f, 0.009f, 0.03f},  {0.185f, 0.004f, 0.018f}};
        if (b_.detail > 1) {                                                              
            for (const auto& r : kHand)
                if (r[0] < 0.1f) st.push_back({w + glm::vec3(0.0f, -r[0] * k, -0.004f), r[1] * k, r[2] * k, bind(hb)});
            st.push_back({w + glm::vec3(x * -0.002f, -0.1f * k, -0.004f), 0.011f * k, 0.036f * k, bind(hb)});
            b_.tube(st, kX, kZ, 10, [&](glm::vec3, float) { return skin(); }, false, true);
            constexpr float kFinger[][3] = {{-0.026f, 0.072f, 0.0082f}, {-0.009f, 0.082f, 0.0086f}, {0.009f, 0.077f, 0.0082f},
                                            {0.025f, 0.06f, 0.0072f}};                                    
            for (const auto& f : kFinger) {
                const glm::vec3 base = w + glm::vec3(x * -0.002f, -0.09f * k, -0.004f + f[0] * k);
                std::vector<SkinBuilder::Station> fs;
                for (const float a : {0.0f, 0.35f, 0.7f, 1.0f})
                    fs.push_back({base + glm::vec3(x * -0.012f * a * a, -f[1] * k * a, 0.0f), f[2] * k * (1.0f - 0.25f * a),
                                  f[2] * k * (1.05f - 0.2f * a), bind(hb)});
                b_.tube(fs, kX, kZ, 6, [&](glm::vec3, float) { return skin(); }, false, true);
            }
        } else {
            for (const auto& r : kHand) st.push_back({w + glm::vec3(0.0f, -r[0] * k, -0.004f), r[1] * k, r[2] * k, bind(hb)});
            b_.tube(st, kX, kZ, 10, [&](glm::vec3, float) { return skin(); }, false, true);
        }
        const glm::vec3 base = w + glm::vec3(x * -0.004f, -0.03f * k, -0.03f * k);
        b_.tube({{base, 0.012f * k, 0.012f * k, bind(hb)},
                 {base + glm::vec3(x * -0.008f, -0.035f * k, -0.012f * k), 0.01f * k, 0.01f * k, bind(hb)},
                 {base + glm::vec3(x * -0.01f, -0.055f * k, -0.016f * k), 0.006f * k, 0.007f * k, bind(hb)}},
                kX, kZ, 8, [&](glm::vec3, float) { return skin(); }, false, true);
    }

    void leg(int side) {
        const float x = side == 0 ? -1.0f : 1.0f;
        const int l = side == 0 ? 0 : bone::UpperLegR - bone::UpperLegL;
        const int up = bone::UpperLegL + l, lo = bone::LowerLegL + l, ft = bone::FootL + l;
        const glm::vec3 hip = j_[std::size_t(up)];
        const float k = s_ * std::sqrt(g_), thigh = female_ ? 1.05f : 1.0f, calf = female_ ? 0.92f : 1.0f;
        const float knee = j_[std::size_t(lo)].y / h_, ankle = j_[std::size_t(ft)].y / h_;
        const bool pants = longPants();
        float upperAdd = 0.0f, lowerAdd = 0.0f;
        if (pants) upperAdd = look_.bottom == Bottom::Jeans ? 0.011f : 0.014f, lowerAdd = upperAdd + 0.006f;
        if (look_.bottom == Bottom::Shorts && look_.top != Top::Dress) upperAdd = 0.015f;
        struct L {
            float y, ra, rb, z;
        };
        const L kLeg[] = {{0.56f, 0.035f * thigh, 0.05f, 0.0f},    {0.5f, 0.072f * thigh, 0.085f, 0.0f},
                          {0.44f, 0.083f * thigh, 0.087f, 0.0f},    {0.38f, 0.072f * thigh, 0.075f, 0.0f},
                          {0.31f, 0.058f, 0.062f, 0.0f},            {knee, 0.052f, 0.056f, 0.0f},
                          {0.25f, 0.053f * calf, 0.058f * calf, 0.008f}, {0.2f, 0.055f * calf, 0.06f * calf, 0.01f},
                          {0.14f, 0.044f * calf, 0.047f, 0.005f},   {0.08f, 0.034f, 0.036f, 0.0f},
                          {ankle, 0.03f, 0.034f, 0.0f}};
        const float hem = pants ? 0.055f : look_.bottom == Bottom::Shorts && look_.top != Top::Dress ? 0.36f : 0.45f;
        std::vector<SkinBuilder::Station> st;
        for (const L& a : kLeg) {
            Bind bb;
            if (a.y > 0.5f) bb = bind(bone::Hips, up, (0.56f - a.y) / 0.06f);
            else if (a.y > knee + 0.03f) bb = bind(up);
            else if (a.y >= knee - 0.03f) bb = bind(up, lo, std::clamp(0.5f + (knee - a.y) / 0.06f, 0.0f, 1.0f));
            else if (a.y > ankle + 0.02f) bb = bind(lo);
            else bb = bind(lo, ft, 0.5f);
            const float add = a.y > hem ? (a.y > knee ? upperAdd : lowerAdd) : 0.0f;
            st.push_back({{hip.x, a.y * h_, hip.z + a.z * s_}, a.ra * k + add, a.rb * k + add, bb});
        }
        const bool socks = !pants && look_.shoes == Shoes::Sneakers;
        const float knee_ = knee;
        b_.tube(st, kX, kZ, 12, [&, x, hem, socks](glm::vec3 p, float t) {
            const float f = p.y / h_;
            if (f < hem) return socks && f < 0.085f ? Paint{{0.85f, 0.85f, 0.83f}, Material::Cloth} : skin();
            if (look_.bottom == Bottom::TrackPants && x * std::cos(t) > 0.85f) return accent();
            return bottom();
        }, false, false, 2.0f, [this, hem, knee_, pants](glm::vec3 c, float t, float) {                                  
            const float y = c.y / h_, fr = std::max(0.0f, -std::sin(t)), bk = std::max(0.0f, std::sin(t));
            const float cloth = y > hem ? (pants ? 0.4f : 0.7f) : 1.0f;
            const float crease=y+.011f*std::cos(t)+.005f*std::sin(3*t);
            const float folds=pants ? .092f*lump(crease,knee_+.022f,.012f)+.071f*lump(crease,knee_-.02f,.011f)
                +.12f*lump(crease,.093f,.014f)+.056f*lump(crease,.13f,.01f) : 0.f;
            return 1.f + folds + cloth * (0.07f * lump(y, 0.43f, 0.06f) * fr + 0.04f * lump(y, 0.45f, 0.05f) * bk +
                                   0.06f * lump(y, knee_ + 0.008f, 0.014f) * fr * fr + 0.12f * lump(y, 0.215f, 0.04f) * bk);
        });
    }

    void shoe(int side) {
        const int ft = side == 0 ? bone::FootL : bone::FootR;
        const glm::vec3 a = j_[std::size_t(ft)];
        const float k = s_ * (look_.shoes == Shoes::Smart ? 0.92f : 1.0f) * (female_ ? 0.9f : 1.0f);
        constexpr float kShoe[][4] = {                                                    
                                      {0.065f, 0.036f, 0.028f, 0.034f}, {0.05f, 0.043f, 0.045f, 0.048f},
                                      {0.0f, 0.047f, 0.055f, 0.057f},   {-0.06f, 0.05f, 0.042f, 0.043f},
                                      {-0.12f, 0.049f, 0.033f, 0.034f}, {-0.17f, 0.043f, 0.026f, 0.027f},
                                      {-0.195f, 0.028f, 0.018f, 0.021f}};
        std::vector<SkinBuilder::Station> st;
        for (const auto& r : kShoe)
            st.push_back({{a.x, r[3] * k + 0.008f, a.z + r[0] * k}, r[1] * k, r[2] * k, bind(ft)});
                                                                                               
        const Paint body{look_.shoeColor, look_.shoes == Shoes::Smart ? Material::TrimPaint : Material::Cloth};
        const Paint sole{look_.shoes == Shoes::Sneakers ? glm::vec3(0.8f, 0.8f, 0.78f) : glm::vec3(0.05f), Material::Rubber};
        b_.tube(st, kX, kY, 12, [&](glm::vec3 p, float) { return p.y < 0.016f * k + 0.008f ? sole : body; }, true, true, 3.0f);
        if (look_.shoes == Shoes::Boots)
            b_.tube({{{a.x, 0.05f * k, a.z}, 0.048f * k, 0.05f * k, bind(ft)},
                     {{a.x, 0.11f * k, a.z}, 0.044f * k, 0.046f * k, bind(ft == bone::FootL ? bone::LowerLegL : bone::LowerLegR)}},
                    kX, kZ, 12, [&](glm::vec3, float) { return body; }, false, false);
    }

    void skirt() {
        const bool dress = look_.top == Top::Dress;
        const float knee = j_[bone::LowerLegL].y / h_;
        const float hem = dress ? knee + 0.02f : knee + 0.06f;


        b_.surface([&](float u,float v) {
            const float f=glm::mix(.583f,hem,v), t=6.2831853f*u;
            const Profile p=profile(std::max(f,.5f));
            const float flare=std::max(0.f,.5f-f)/(.5f-hem);
            const float fold=1.f+.048f*flare*std::cos(10*t+.3f*std::sin(3*t));
            const float ra=p.rx+.022f+.048f*s_*flare;
            const float rb=p.rz+.021f+.075f*s_*flare;
            return glm::vec3(ra*fold*std::cos(t),f*h_,p.z+rb*fold*std::sin(t));
        },b_.detail>1 ? 64 : 24,b_.detail>1 ? 15 : 5,{0,.48f*h_,0},bottom(),[&](glm::vec3 p) {
            const float f=p.y/h_;
            if (f>.52f) return torsoBind(p.y);
            const float right=glm::smoothstep(-.095f*s_,.095f*s_,p.x);
            const float duty=.88f*glm::smoothstep(0.f,.115f,.52f-f);
            return mix(bind(bone::Hips),bind(bone::UpperLegL,bone::UpperLegR,right),duty);
        });
    }

    void details() {
        const glm::vec3 n = j_[bone::Neck];
        const float r = (female_ ? 0.043f : 0.049f) * s_ * std::sqrt(g_);
        const bool collar = look_.top == Top::Polo || look_.top == Top::Flannel || look_.top == Top::Blazer ||
                            look_.top == Top::TrackJacket;
        if (collar) {
            const Paint c = look_.top == Top::Blazer ? accent() : top();
            const float tall = look_.top == Top::TrackJacket ? .070f : .059f;
            b_.tube({{{0.0f, 0.828f * h_, n.z}, r + 0.016f, r * 0.92f + 0.016f, torsoBind(0.828f * h_)},
                     {{0.0f, 0.828f * h_ + tall * s_, n.z}, r + 0.01f, r * 0.92f + 0.01f, bind(bone::Neck)}},
                    kX, kZ, 14, [c](glm::vec3, float) { return c; }, false, false);
        }
        if (b_.detail>1 && (look_.top==Top::Flannel || look_.top==Top::Polo)) {
            const Paint fold{look_.topColor*1.28f,Material::Cloth};
            for (float side : {-1.f,1.f})
                b_.surface([&](float u,float v) {
                    const float x=glm::mix(.006f+.06f*u,.061f,v);
                    const float y=glm::mix(.855f-.007f*u,.789f,v);
                    const float z=glm::mix(-.058f+.021f*u,-.122f,v)-.012f*std::sin(3.14f*v);
                    return glm::vec3(side*x*s_*g_,y*h_,z*s_*g_);
                },6,8,n,fold,[&](glm::vec3 p){return torsoBind(p.y);},true);
        }
        const bool buttons = look_.top == Top::Flannel || look_.top == Top::Polo || look_.top == Top::Blouse;
        if (buttons) {
            const float from = look_.top == Top::Polo ? 0.76f : 0.62f;
            for (float f = from; f < 0.815f; f += 0.04f) {
                const Profile p = profile(f);
                b_.ellipsoid({0,f*h_,p.z-p.rz-.012f},{.0055f,.0055f,.003f},8,4,
                       {{0.85f, 0.82f, 0.75f}, Material::TrimPaint}, torsoBind(f * h_));
            }
        }
        if (look_.top == Top::Blazer)                                 
            for (float f : {0.61f, 0.65f}) {
                const Profile p = profile(f);
                b_.box({0.0f, f * h_, p.z - p.rz - .011f}, {0.008f, 0.008f, 0.003f}, glm::mat3(1.0f),
                       {look_.topColor * 0.5f, Material::CarPaint}, torsoBind(f * h_));
            }
    }

    const Look& look_;
    SkinBuilder b_;
    std::array<glm::vec3, bone::Count> j_;
    float h_, s_, g_;
    bool female_;
};

}              

std::vector<SkinVertex> humanMesh(const Look& look, int detail) {
    std::vector<SkinVertex> out;
    Body(look, out, detail).build();
    return out;
}

}                   
