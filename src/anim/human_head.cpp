                                                                                              
                                                                                               
                                                                                          
                                                                                                
                                                                                                
                                                                                             
                                                        
#include "anim/human_hair.hpp"
#include "anim/human_mesh.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace anim {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

class Head {
public:
    Head(SkinBuilder& b, const Look& look) : b_(b), look_(look) {
        const float h = look.build.height;
        s_ = h / 1.8f;
        female_ = look.build.sex == Sex::Female;
        fine_ = b.detail > 1;
        c_ = {0.0f, 0.935f * h, -0.005f * s_};
        r_ = (female_ ? glm::vec3(0.072f, 0.108f, 0.093f) : glm::vec3(0.077f, 0.115f, 0.098f)) * s_;
    }

    void build() {
        skull();
        face();
        hair();
        if (look_.beard) beard();
        hat();
    }

private:
                                                                                          
    glm::vec3 at(float theta, float phi, float lift = 0.0f) const {
        glm::vec3 d(std::cos(phi) * std::sin(theta), std::sin(phi), -std::cos(phi) * std::cos(theta));
        glm::vec3 p = d * r_;
        if (d.y < 0.0f) {                                   
            const float t = -d.y;
            p.x *= 1.0f - 0.17f * t * t;
            if (d.z > 0.0f) p.z *= 1.0f - 0.4f * t * d.z;
            if (d.z < 0.0f) p.z *= 1.0f - 0.1f * t;
        }
        if (d.z < 0.0f) p.z *= 0.93f;                              
        if (d.z > 0.0f && d.y > 0.0f) p.z *= 1.05f;                          
        const float len = glm::length(p);
        return c_ + p * (len > 0.0f ? (len + lift + relief(theta, phi)) / len : 1.0f);
    }
    static float lump(float x, float c, float w) {
        const float d = (x - c) / w;
        return std::exp(-d * d);
    }
                                                                             
    float relief(float th, float ph) const {
        th = std::remainder(th, 2.0f * kPi);                                                                   
        if (std::abs(th) > 1.4f) return 0.0f;
        if (!fine_) return .021f * s_ * lump(th, 0.0f, .22f) * lump(ph, -.11f, .14f);
        const float a = std::abs(th), along = std::clamp((0.08f - ph) / 0.2f, 0.0f, 1.0f);
        const float bridge = 0.009f * lump(ph, -.015f, .14f) + 0.015f * lump(ph, -.13f, .073f);
        float r = bridge * lump(th, 0.0f, .064f + .065f * along);                                                 
        r += 0.007f * lump(a, 0.12f, 0.05f) * lump(ph, -0.13f, 0.035f);                   
        r += 0.004f * lump(ph, 0.2f, 0.06f) * lump(a, 0.35f, 0.3f);                            
        r -= 0.0038f * lump(a, 0.40f, 0.19f) * lump(ph, 0.07f, 0.09f);
        r += 0.004f * lump(a, 0.62f, 0.18f) * lump(ph, -0.08f, 0.1f);                      
        r += 0.004f * lump(th, 0.0f, 0.35f) * lump(ph, -0.43f, 0.1f);                     
        r += 0.006f * lump(th, 0.0f, 0.22f) * lump(ph, -0.66f, 0.08f);                   
        r -= 0.0025f * lump(a, 1.05f, 0.15f) * lump(ph, 0.2f, 0.12f);                   
        r += 0.004f * lump(a, 1.05f, 0.2f) * lump(ph, -0.62f, 0.1f);                            
        r -= 0.0014f * lump(th, 0.0f, 0.025f) * lump(ph, -0.33f, 0.04f);                     
        r -= 0.0015f * lump(a, 0.75f, 0.15f) * lump(ph, -0.32f, 0.1f) * (female_ ? 0.5f : 1.0f);                         
        return r * s_ * (female_ ? 0.88f : 1.0f);
    }
    Paint skin() const { return {look_.skin, Material::Skin}; }
    Paint hairPaint() const { return {look_.hairColor, Material::Cloth}; }
    Bind head() const { return bind(bone::Head); }
                                                                                   
    Bind bindAt(glm::vec3 p) const {
        const glm::vec3 q = (p - c_) / r_;
        const float low = std::clamp((-q.y - 0.36f) / 0.2f, 0.0f, 1.0f), front = std::clamp((-q.z - 0.1f) / 0.3f, 0.0f, 1.0f);
        const float t = low * front;
        return t > 0.0f ? bind(bone::Head, bone::Jaw, t) : head();
    }

                                                                                                
    void patch(float t0, float t1, const std::function<float(float)>& lo, float hi, float lift, const Paint& p, int nu, int nv) {
        const int m = fine_ ? 3 : 1;
        b_.surface([&](float u, float v) {
            const float t = glm::mix(t0, t1, u);
            return at(t, glm::mix(lo(t), hi, v), lift * (1.0f + 0.5f * v));
        }, nu * m, nv * m, c_, p, [&](glm::vec3 q) { return bindAt(q); });
    }

    void skull() {
        patch(0.0f, 2.0f * kPi, [](float) { return -0.5f * kPi; }, 0.5f * kPi, 0.0f, skin(), fine_ ? 24 : 18, fine_ ? 18 : 14);
    }

    void face() {
        const float s = s_ * (female_ ? 0.88f : 1.0f);
        for (float x : {-1.0f, 1.0f}) {
            eye(x);
            b_.ellipsoid(at(x*.5f*kPi,-.05f,.002f), glm::vec3(.012f,.03f,.02f)*s_,
                         fine_ ? 16 : 8, fine_ ? 12 : 6, skin(),head());
        }
        const Paint lips{look_.skin * glm::vec3(0.8f, 0.55f, 0.55f), Material::Skin};
        const glm::vec3 upper = at(0.0f, -0.42f, -0.001f), lower = at(0.0f, -0.465f, -0.001f);
        if (fine_) {
            const glm::vec3 in(0.0f, 0.0f, 0.0025f * s);                            
            b_.ellipsoid(upper + in, glm::vec3(0.02f, 0.0035f, 0.004f) * s, 16, 8, lips, head());
            b_.ellipsoid(lower + in, glm::vec3(0.019f, 0.0042f, 0.0045f) * s, 16, 8, lips, bind(bone::Jaw));
        } else {
            b_.box(upper, glm::vec3(0.02f, 0.003f, 0.004f) * s, glm::mat3(1.0f), lips, head());
            b_.box(lower, glm::vec3(0.019f, 0.0035f, 0.004f) * s, glm::mat3(1.0f), lips, bind(bone::Jaw));
        }
        SkinVertex v;
        v.normal = {0.0f, 0.0f, -1.0f};
        v.color = look_.skin * glm::vec3(0.25f, 0.08f, 0.08f);
        v.material = Material::Skin;
        const auto corner = [&](glm::vec3 c, float x, int bone) {
            SkinVertex w = v;
            w.pos = c + glm::vec3(x * 0.017f * s, 0.0f, (0.0015f + 0.0015f * std::abs(x)) * s);
            w.joints = bind(bone).joints, w.weights = bind(bone).weights;
            return w;
        };
        const SkinVertex a = corner(upper, -1.0f, bone::Head), b = corner(upper, 1.0f, bone::Head);
        const SkinVertex c = corner(lower, 1.0f, bone::Jaw), d = corner(lower, -1.0f, bone::Jaw);
        b_.tri(a, b, c);
        b_.tri(a, c, d);
    }

                                                                                                  
                                                                               
    void eye(float x) {
        // Lay the aperture onto the sculpted face. All layers share a corneal
        // bulge so the sockets cannot hide the whites when viewed obliquely.
        const auto surface=[&](float u,float v,float lift) {
            const float arc=1.f-u*u;
            const float h=.071f+.012f*u+v*.061f;
            auto p=at(x*(.401f+.216f*u),h,.0015f*s_);
            p.z-=s_*(lift+.006f*std::max(0.f,arc-.30f*v*v));
            return p;
        };
        const auto fixed=[&](glm::vec3){return head();};
        const int slices=fine_ ? 18 : 8;
        b_.surface([&](float u,float v) {
            const float t=2*u-1;
            return surface(t,(1-t*t)*glm::mix(-.82f,1.f,v),0);
        },slices,fine_ ? 6 : 3,c_,{{.85f,.81f,.74f},Material::TrimPaint},fixed);
        const auto iris=[&](float radius,float lift,glm::vec3 colour) {
            b_.surface([&](float u,float v) {
                const float a=(u-.5f)*kPi;
                const float t=.41f*radius*std::sin(a)-.035f;
                const float h=.94f*radius*std::cos(a);
                return surface(t,glm::clamp(.06f+(2*v-1)*h,-.82f*(1-t*t),1-t*t),lift);
            },slices,fine_ ? 5 : 2,c_,{colour,Material::Glass},fixed);
        };
        iris(1.f,.00045f,look_.eyes*1.35f);
        if (fine_) {
            iris(.51f,.00083f,glm::vec3(.005f));
            b_.ellipsoid(surface(-.035f+.13f*x,.37f,.0011f),glm::vec3(.00125f)*s_,8,5,
                         {{1.f,.97f,.92f},Material::TrimPaint},head());
        }
        const auto lid=[&](float edge,float width,const Paint& paint) {
            b_.surface([&](float u,float v) {
                const float t=2*u-1;
                return surface(t,(1-t*t)*(edge+v*width),.0014f-.001f*v);
            },slices,fine_ ? 3 : 1,c_,paint,fixed);
        };
        if (fine_) {
            lid(1.f,.76f,{look_.skin*glm::vec3(.87f,.74f,.70f),Material::Skin});
            lid(-.82f,-.57f,{look_.skin*.9f,Material::Skin});
        }
        lid(.89f,.25f,{look_.hairColor*.36f,Material::Cloth});
        b_.surface([&](float u,float v) {
            const float mid=.206f+.038f*std::sin(u*kPi)-.019f*u;
            return at(x*glm::mix(.165f,.67f,u),mid+(v-.5f)*.055f*(1-.64f*u),.0016f*s_);
        },fine_ ? 12 : 6,2,c_,{look_.hairColor*.9f,Material::Cloth},fixed);
    }

    void hair() {
        const Hair h = look_.hair;
        if (h == Hair::Bald) return;
        const bool covers = h == Hair::Bob || h == Hair::Long;                  
        const float side = covers ? -0.35f : h == Hair::Buzz ? 0.24f : 0.2f;
        const float front = h == Hair::Buzz ? 0.48f : female_ ? 0.4f : 0.44f;
        const float nape = covers ? -0.9f : -0.7f;
        const bool strands = fine_ && h != Hair::Buzz;                                                 
        const float lift = (h == Hair::Buzz ? 0.004f : strands ? 0.003f : h == Hair::Short ? 0.011f : covers ? 0.015f : 0.009f) * s_;
        const auto hairline = [=](float t) {
            const float c = std::cos(t);
            return c >= 0.0f ? glm::mix(side, front, c) : glm::mix(side, nape, -c);
        };
        const Paint under{look_.hairColor * (strands ? 0.55f : 1.0f), Material::Cloth};
        patch(0.0f, 2.0f * kPi, hairline, 0.5f * kPi, lift, under, 20, 8);
        if (strands) {
            Scalp sc;
            sc.at = [this](float t, float p, float l) { return at(t, p, l); };
            sc.bindAt = [this](glm::vec3 p) { return bindAt(p); };
            sc.hairline = hairline;
            sc.centre = c_, sc.radii = r_, sc.scale = s_;
            sc.hatLine = look_.hat == Hat::Cap ? 0.3f : look_.hat == Hat::Beanie ? 0.12f : 2.0f;
            sc.tie = h == Hair::Bun ? at(kPi, 0.6f, 0.02f * s_) : at(kPi, 0.15f, 0.01f * s_);
            hairStrands(b_, look_, sc);
        }
        if (covers) {                                      
            const float bottom = (h == Hair::Long ? 0.835f : 0.875f) * look_.build.height;
            const float top = c_.y - 0.02f * s_;
            b_.surface([&](float u, float v) {
                const float t = glm::mix(0.3f * kPi, 1.7f * kPi, u);
                const float y = glm::mix(top, bottom, v);
                const float grow = (0.017f + 0.015f * v) * s_;
                return glm::vec3(std::sin(t) * (r_.x + grow), y, c_.z + 0.01f * s_ - std::cos(t) * (r_.z * 0.95f + grow));
            }, 16, 6, glm::vec3(c_.x, (top + bottom) * 0.5f, c_.z), under, [&](glm::vec3 p) {
                const float t = std::clamp((c_.y - 0.05f * s_ - p.y) / (0.1f * s_), 0.0f, 1.0f);
                return bind(bone::Head, bone::Chest, 0.7f * t);
            }, true);
        }
        if (h == Hair::Ponytail) {
            const glm::vec3 p0 = at(kPi, 0.15f, 0.01f * s_);
            b_.tube({{p0, 0.022f * s_, 0.022f * s_, head()},
                     {p0 + glm::vec3(0.0f, -0.05f, 0.03f) * s_, 0.022f * s_, 0.02f * s_, head()},
                     {p0 + glm::vec3(0.0f, -0.15f, 0.045f) * s_, 0.017f * s_, 0.015f * s_, bind(bone::Head, bone::Neck, 0.5f)},
                     {p0 + glm::vec3(0.0f, -0.22f, 0.04f) * s_, 0.006f * s_, 0.006f * s_, bind(bone::Neck)}},
                    glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), 8, [&](glm::vec3, float) { return hairPaint(); }, true, true);
        }
        if (h == Hair::Bun)
            b_.ellipsoid(at(kPi, 0.6f, 0.025f * s_), glm::vec3(0.038f, 0.034f, 0.036f) * s_, 10, 8, hairPaint(), head());
    }

    void beard() {
        patch(-0.5f * kPi, 0.5f * kPi, [](float) { return -1.25f; }, -0.3f, 0.005f * s_, hairPaint(), 14, 5);
        b_.box(at(0.0f, -0.34f, 0.003f * s_), glm::vec3(0.022f, 0.005f, 0.005f) * s_, glm::mat3(1.0f), hairPaint(), head());
    }

    void hat() {
        if (look_.hat == Hat::None) return;
        const Paint p{look_.hatColor, Material::Cloth};
        if (look_.hat == Hat::Cap) {
            patch(0.0f, 2.0f * kPi, [](float) { return 0.3f; }, 0.5f * kPi, 0.02f * s_, p, 18, 6);
            const glm::mat3 down = glm::mat3(glm::rotate(glm::mat4(1.0f), -0.12f, glm::vec3(1, 0, 0)));
            b_.box(at(0.0f, 0.3f, 0.02f * s_) + glm::vec3(0.0f, 0.0f, -0.045f) * s_, glm::vec3(0.07f, 0.004f, 0.05f) * s_,
                   down, p, head());
        } else {
            patch(0.0f, 2.0f * kPi, [](float) { return 0.12f; }, 0.5f * kPi, 0.024f * s_, p, 18, 7);
            patch(0.0f, 2.0f * kPi, [](float) { return 0.12f; }, 0.38f, 0.032f * s_, p, 18, 2);             
        }
    }

    SkinBuilder& b_;
    const Look& look_;
    float s_ = 1.0f;
    bool female_ = false, fine_ = false;
    glm::vec3 c_{0.0f}, r_{0.1f};
};

}              

void humanHead(SkinBuilder& b, const Look& look) { Head(b, look).build(); }

}                   
