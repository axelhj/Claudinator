                                                                                              
                                                                                               
                                                                                          
                                                                                                
                                                                                                
                                                                                             
                                                        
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
        jaw_=glm::clamp(.24f*(look.build.girth-1.f),-.05f,.08f)+(female_ ? -.016f : .039f);
        cheeks_=.0064f+.0017f*std::sin(h*79.f);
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
                                                                                          
    // Vary the cheek plane and the width of the jaw independently of age,
    // hair and clothing. Keep the eye landmarks fixed across detail levels.
    glm::vec3 at(float theta,float phi,float lift=0.f) const {
        const float y=std::sin(phi), cosP=std::cos(phi), front=std::cos(theta);
        const float low=std::max(-y,0.f);
        glm::vec3 p=r_*glm::vec3(cosP*std::sin(theta),y,-cosP*front);
        p.x*=1.f+.042f*lump(y,.31f,.37f)+jaw_*lump(y,-.52f,.27f)-.15f*low*low;
        if (front<0.f) p.z*=1.045f-.49f*low*-front;
        else {
            // Carry the mandible forward beneath the lips. Sculpt along Z,
            // so the nose and chin do not drag the eyes and mouth downward.
            p.z*=.926f;
            p.z-=s_*(.019f*lump(y,-.76f,.325f)*cosP*front+relief(theta,phi));
        }
        return c_+p+lift*glm::normalize(p);
    }
    static float lump(float x,float c,float w) {
        const float d=(x-c)/w;
        return std::exp(-d*d);
    }
    float relief(float th,float ph) const {
        const float a=std::abs(std::remainder(th,2.f*kPi));
        if (a>1.5f) return 0.f;
        const float cheek=lump(a,.64f,.35f)*lump(ph,-.112f,.193f);
        const float orbit=lump(a,.409f,.237f)*lump(ph,.071f,.098f);
        const float brow=lump(a,.38f,.37f)*lump(ph,.198f,.078f);
        const float nose=.012f*lump(ph,-.046f,.204f)+.011f*lump(ph,-.177f,.085f);
        const float width=.095f+.054f*glm::smoothstep(-.05f,.19f,-ph);
        float r=nose*lump(a,0.f,fine_ ? width : .18f);
        r+=.008f*lump(a,.173f,.078f)*lump(ph,-.193f,.052f);
        r+=.0052f*brow-.0053f*orbit+cheeks_*cheek;
        r+=.0032f*lump(a,.62f,.35f)*lump(ph,.09f,.33f);
        r-=.0028f*lump(a,.81f,.24f)*lump(ph,-.35f,.2f);
        r+=.0068f*lump(a,0.f,.44f)*lump(ph,-.378f,.129f);
        r+=.009f*lump(a,0.f,.35f)*lump(ph,-.69f,.152f);
        r+=.005f*lump(a,1.05f,.31f)*lump(ph,-.57f,.155f);
        if (fine_) {
            r-=.0017f*lump(a,.268f-.5f*(ph+.3f),.058f)*lump(ph,-.31f,.108f);
            r+=.0013f*lump(a,.061f,.037f)*lump(ph,-.3f,.074f);
            r-=.0018f*lump(a,0.f,.23f)*lump(ph,-.517f,.049f);
        }
        return r*(female_ ? .886f : 1.f);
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

    // Concentrate samples around the eyes, nostrils and lips. Colour the
    // recesses in bind space so soft occlusion follows the head indoors too.
    void skull() {
        const int nu=fine_ ? 96 : 32, nv=fine_ ? 58 : 20;
        std::vector<SkinVertex> prev(nu+1),row(nu+1);
        for (int j=0;j<=nv;++j) {
            const float v=2.f*j/nv-1.f;
            const float ph=.5f*kPi*(v*(.8f+.2f*v*v));
            for (int i=0;i<=nu;++i) {
                const float u=2.f*i/nu-1.f, th=kPi*u*(.47f+.53f*u*u);
                auto& vert=row[i];
                vert.pos=at(th,ph);
                const auto bb=bindAt(vert.pos);
                vert.joints=bb.joints;
                vert.weights=bb.weights;
                vert.material=Material::Skin;
                vert.uv={vert.pos.x+vert.pos.z,vert.pos.y};
                const auto dx=at(th+.005f,ph)-at(th-.005f,ph);
                const auto dy=at(th,ph+.005f)-at(th,ph-.005f);
                vert.normal=j==0 || j==nv ? glm::vec3(0,v,0) : glm::normalize(glm::cross(dy,dx));
                const float a=std::abs(th);
                const float socket=lump(a,.4f,.263f)*lump(ph,.085f,.133f);
                const float flush=lump(a,.64f,.35f)*lump(ph,-.16f,.19f);
                const float nose=lump(a,.108f,.136f)*lump(ph,-.235f,.047f);
                const float fold=lump(a,.314f,.074f)*lump(ph,-.39f,.104f);
                vert.color=look_.skin*(1.f-.16f*socket-.4f*nose-.14f*fold-.22f*glm::smoothstep(.72f,1.3f,-ph))
                         *(glm::vec3(1.f)+glm::vec3(.035f,-.037f,-.028f)*flush);
                if (i && j) {
                    b_.tri(prev[i-1],prev[i],row[i]);
                    b_.tri(row[i],row[i-1],prev[i-1]);
                }
            }
            row.swap(prev);
        }
    }

    void mouth() {
        // The dark seam bridges the two lips as the jaw opens for speech.
        const int n=fine_ ? 24 : 10;
        const auto lip=[&](float u,float v,int part) {
            const float x=2.f*u-1.f, fullness=1.f-x*x;
            const float line=-.415f+.014f*x*x-.005f*lump(x,0.f,.22f);
            const float bow=.052f+.017f*lump(std::abs(x),.31f,.21f);
            const float shape=part>0 ? .006f+bow*v : part<0 ? -.008f-.07f*v : glm::mix(.009f,-.012f,v);
            const float lift=part==0 ? .00165f : .0021f*(1.f-v)+.00225f*std::sin(v*kPi);
            return at((female_ ? .333f : .363f)*x,line+shape*fullness,(.0006f+lift*fullness)*s_);
        };
        for (int part:{1,-1,0}) {
            const auto tint=part==0 ? glm::vec3(.17f,.056f,.057f) :
                            part==1 ? glm::vec3(.78f,.51f,.51f) : glm::vec3(.95f,.71f,.72f);
            b_.surface([&](float u,float v){return lip(u,v,part);},n,fine_ ? 5 : 2,c_,
                {look_.skin*tint,Material::Skin},[&](glm::vec3 p) {
                    const float x=p.x/(.025f*s_);
                    const float seam=std::clamp((c_.y-p.y)/s_-.046f+.001f*x*x,0.f,.002f)/.002f;
                    return bind(bone::Head,bone::Jaw,(part==0 ? seam : float(part<0))*(std::max(.25f,1.f-.64f*x*x)));
                });
        }
    }

    void face() {
        for (float x:{-1.f,1.f}) {
            eye(x);
            const auto ear=at(x*.52f*kPi,-.064f,.001f);
            b_.ellipsoid(ear,glm::vec3(.011f,.027f,.016f)*s_,fine_ ? 14 : 8,fine_ ? 10 : 6,skin(),head());
            if (!fine_) continue;
            b_.ellipsoid(ear+glm::vec3(.0078f*x,.002f,-.003f)*s_,glm::vec3(.004f,.018f,.0095f)*s_,
                         10,8,{look_.skin*glm::vec3(.74f,.51f,.48f),Material::Skin},head());
            b_.ellipsoid(ear+glm::vec3(.009f*x,-.003f,-.009f)*s_,glm::vec3(.0036f,.006f,.004f)*s_,
                         8,6,skin(),head());
            b_.ellipsoid(at(.136f*x,-.218f,.0006f*s_),glm::vec3(.0036f,.00155f,.0014f)*s_,
                         10,6,{look_.skin*glm::vec3(.27f,.15f,.12f),Material::Skin},head());
        }
        mouth();
    }

    void eye(float x) {
        const auto surface=[&](float u,float v,float lift) {
            const float arc=1.f-u*u;
            const float h=.069f+.009f*u+v*.044f;
            auto p=at(x*(.408f+.216f*u),h,.0013f*s_);
            p.z-=s_*(lift+.0041f*std::max(0.f,arc-.39f*v*v));
            return p;
        };
        const auto fixed=[&](glm::vec3){return head();};
        const int slices=fine_ ? 18 : 8;
        b_.surface([&](float u,float v) {
            const float t=2*u-1;
            return surface(t,(1-t*t)*glm::mix(-.82f,1.f,v),0);
        },slices,fine_ ? 6 : 3,c_,{{.51f,.48f,.425f},Material::TrimPaint},fixed);
        const auto iris=[&](float radius,float lift,glm::vec3 colour) {
            b_.surface([&](float u,float v) {
                const float a=(u-.5f)*kPi;
                const float t=.382f*radius*std::sin(a)-.022f;
                const float h=1.16f*radius*std::cos(a);
                return surface(t,glm::clamp(.06f+(2*v-1)*h,-.82f*(1-t*t),1-t*t),lift);
            },slices,fine_ ? 5 : 2,c_,{colour,Material::Glass},fixed);
        };
        if (fine_) iris(1.075f,.00024f,look_.eyes*.38f);
        iris(1.f,.00051f,look_.eyes*1.56f);
        if (fine_) {
            iris(.51f,.00083f,glm::vec3(.005f));
            b_.ellipsoid(surface(-.022f+.13f*x,.37f,.0011f),glm::vec3(.00084f)*s_,8,5,
                         {{1.f,.97f,.92f},Material::TrimPaint},head());
        }
        const auto lid=[&](float edge,float width,const Paint& paint) {
            b_.surface([&](float u,float v) {
                const float t=2*u-1;
                return surface(t,(1-t*t)*(edge+v*width),.0014f-.001f*v);
            },slices,fine_ ? 3 : 1,c_,paint,fixed);
        };
        if (fine_) {
            lid(1.f,1.04f,{look_.skin*glm::vec3(.87f,.74f,.70f),Material::Skin});
            lid(-.82f,-.81f,{look_.skin*.9f,Material::Skin});
        }
        lid(.89f,.25f,{look_.hairColor*.36f,Material::Cloth});
        b_.surface([&](float u,float v) {
            const float mid=.197f+.035f*std::sin(u*kPi)-.026f*u;
            return at(x*glm::mix(.152f,.722f,u),mid+(v-.5f)*.055f*(1-.64f*u),.0016f*s_);
        },fine_ ? 12 : 6,2,c_,{look_.hairColor*.66f,Material::Cloth},fixed);
    }

    void hair() {
        const Hair h = look_.hair;
        if (h == Hair::Bald) return;
        const bool covers = h == Hair::Bob || h == Hair::Long;                  
        const float side = covers ? -.33f : .105f;
        const float front = h == Hair::Buzz ? 0.48f : female_ ? 0.4f : 0.44f;
        const float nape = covers ? -0.9f : -0.7f;
        const bool strands = fine_ && h != Hair::Buzz;                                                 
        const float lift = (h == Hair::Buzz ? 0.004f : strands ? 0.003f : h == Hair::Short ? 0.011f : covers ? 0.015f : 0.009f) * s_;
        const auto hairline = [=](float t) {
            const float c = std::cos(t);
            const float edge=glm::smoothstep(-.02f,.69f,c);
            const float base=c>=0.f ? glm::mix(side,front,edge) : glm::mix(side,nape,-c);
            const float temple=lump(std::abs(std::remainder(t,2.f*kPi)),1.28f,.124f);
            return base-.132f*temple+.026f*std::sin(7.f*t)+.014f*std::cos(13.f*t);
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
            const float bottom = (h == Hair::Long ? 0.855f : 0.892f) * look_.build.height;
            const float top = c_.y + .013f * s_;
            b_.surface([&](float u, float v) {
                const float t = glm::mix(0.355f * kPi, 1.645f * kPi, u);
                const float y = glm::mix(top, bottom, v);
                const float grow = (.006f+.008f*std::sin(kPi*v)-.004f*v) * s_;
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
        // Leave the lips visible. The beard grows lower beneath the chin
        // and meets the sideburns just in front of the ears.
        const auto fixed=[&](glm::vec3 p){return bindAt(p);};
        b_.surface([&](float u,float v) {
            const float t=glm::mix(-1.48f,1.48f,u), a=std::abs(t);
            const float upper=-.569f+.27f*glm::smoothstep(.19f,.64f,a)
                             +.359f*glm::smoothstep(.94f,1.47f,a);
            const float edge=std::sin(v*kPi);
            return at(t,glm::mix(-1.36f,upper,v),s_*(.001f+edge*(.004f+.006f*lump(a,0,.49f))));
        },fine_ ? 45 : 17,fine_ ? 13 : 6,c_,hairPaint(),fixed);
        b_.surface([&](float u,float v) {
            const float t=.38f*(2.f*u-1.f);
            return at(t,-.329f-.075f*std::pow(std::abs(t)/.38f,3.f)+.053f*v,
                      (.0014f+.0024f*std::sin(kPi*v))*s_);
        },fine_ ? 20 : 8,4,c_,hairPaint(),fixed);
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
    float s_ = 1.0f, jaw_=0.f, cheeks_=0.f;
    bool female_ = false, fine_ = false;
    glm::vec3 c_{0.0f}, r_{0.1f};
};

}              

void humanHead(SkinBuilder& b, const Look& look) { Head(b, look).build(); }

}                   
