#include "horse.hpp"
#include "anim/skin_builder.hpp"
#include "anim/human_hair.hpp"

#include <glm/glm.hpp>
#include <cmath>

namespace horse {
namespace {
using V=glm::vec3;
using anim::bind;
using anim::Bind;
using anim::Paint;
using Station=anim::SkinBuilder::Station;
constexpr V x(1,0,0),y(0,1,0),z(0,0,1);
constexpr V black(.018f,.012f,.011f),ivory(.91f,.86f,.76f),hoof(.068f,.052f,.041f);
Paint coat(V rgb) { return {rgb,Material::Skin}; }

struct Horse {
    std::vector<anim::SkinVertex> vertices;
    anim::SkinBuilder b{vertices};
    V bay,mane;

    explicit Horse(bool giant) : bay(giant ? V(.53f,.215f,.065f) : V(.335f,.085f,.032f)),
                                 mane(giant ? V(.155f,.055f,.022f) : black) {
        b.detail=2;
    }
    void ball(V p,V r,V rgb,Bind joint) {
        b.ellipsoid(p,r,16,10,coat(rgb),joint);
    }
    void hair(const std::vector<Station>& profile,V cross,int n,int id) {
        const auto first=vertices.size();
        const float tone=.82f+.36f*glm::fract(float(id)*.618f);
        b.tube(profile,x,cross,n,[&](V,float){return Paint{tone*mane,Material::Cloth};},true,true);
        const float width=6.283185f*profile[profile.size()/2].a;
        for (auto k=first;k<vertices.size();++k) {
            vertices[k].windowId=anim::kHairStrand | std::uint32_t(id);
            vertices[k].uv.x/=width;
        }
    }

    void body() {
        const auto core=bind(Barrel),neck=bind(Neck);
        b.tube({
            {{0,1.31f,-1.035f},.074f,.125f,core},
            {{0,1.26f,-.964f},.233f,.273f,core},
            {{0,1.25f,-.773f},.334f,.372f,core},
            {{0,1.24f,-.60f},.343f,.39f,core},
            {{0,1.214f,-.407f},.327f,.35f,core},
            {{0,1.16f,-.135f},.372f,.37f,core},
            {{0,1.16f,.14f},.39f,.39f,core},
            {{0,1.21f,.4f},.36f,.42f,core},
            {{0,1.236f,.585f},.325f,.437f,core},
            {{0,1.225f,.775f},.276f,.395f,core},
            {{0,1.202f,.89f},.178f,.23f,core},
            {{0,1.212f,.937f},.07f,.093f,core}},
            x,y,16,[&](V p,float){
                return coat(bay*(.75f+.28f*glm::smoothstep(.77f,1.32f,p.y)));
            },true,true);
        b.tube({
            {{0,1.205f,.568f},.238f,.28f,core},
            {{0,1.394f,.702f},.292f,.393f,bind(Barrel,Neck,.29f)},
            {{0,1.55f,.812f},.26f,.353f,bind(Barrel,Neck,.7f)},
            {{0,1.737f,.935f},.193f,.29f,neck},
            {{0,1.89f,1.039f},.143f,.217f,neck},
            {{0,2.008f,1.16f},.12f,.151f,neck},
            {{0,2.06f,1.243f},.085f,.09f,bind(Neck,Head,.5f)}},
            x,V(0,.61f,-.793f),14,[&](V,float){return coat(bay);},true,true);
    }

    void head() {
        const auto head=bind(Head);
        const V brow(0,.68f,.7332f);
        b.tube({
            {{0,2.067f,1.151f},.082f,.081f,head},
            {{0,2.026f,1.213f},.133f,.145f,head},
            {{0,1.959f,1.282f},.156f,.181f,head},
            {{0,1.884f,1.347f},.151f,.19f,head},
            {{0,1.837f,1.441f},.11f,.141f,head},
            {{0,1.753f,1.515f},.093f,.117f,head},
            {{0,1.672f,1.587f},.098f,.104f,head},
            {{0,1.614f,1.641f},.117f,.114f,head},
            {{0,1.567f,1.674f},.097f,.095f,head},
            {{0,1.537f,1.693f},.052f,.055f,head}},
            x,brow,22,[&](V p,float angle){
                const float bridge=std::sin(angle);
                const auto grey=1.f-glm::smoothstep(1.59f,1.79f,p.y);
                const auto stripe=.026f+.024f*glm::smoothstep(1.90f,2.04f,p.y);
                if (bridge>.62f && std::abs(p.x)<stripe && p.z>1.31f && p.y>1.62f) return coat(ivory);
                return coat(glm::mix(bay,V(.07f,.043f,.037f),grey));
            },true,true);
        ball({0,1.565f,1.62f},{.088f,.061f,.089f},{.082f,.057f,.049f},head);
        for (float s:{-1.f,1.f}) {
            ball({s*.142f,1.997f,1.355f},{.022f,.041f,.052f},.58f*bay,head);
            ball({s*.158f,1.994f,1.36f},{.017f,.025f,.032f},{.024f,.012f,.007f},head);
            ball({s*.172f,1.995f,1.367f},{.006f,.017f,.024f},{.005f,.004f,.003f},head);
            ball({s*.178f,2.005f,1.381f},{.003f,.005f,.005f},ivory,head);
            ball({s*.095f,1.646f,1.692f},{.029f,.034f,.046f},{.13f,.073f,.048f},head);
            ball({s*.113f,1.65f,1.706f},{.015f,.024f,.026f},black,head);
            ball({s*.094f,1.566f,1.654f},{.007f,.006f,.052f},black,head);
            b.tube({
                {{s*.079f,2.085f,1.198f},.034f,.039f,head},
                {{s*.095f,2.164f,1.192f},.047f,.045f,head},
                {{s*.105f,2.242f,1.192f},.041f,.031f,head},
                {{s*.116f,2.314f,1.22f},.022f,.016f,head},
                {{s*.126f,height,1.237f},.005f,.004f,head}},
                x,z,9,[&](V p,float a){
                    if (p.y>2.317f) return coat(mane);
                    return coat(std::sin(a)>.58f && p.y>2.17f ? V(.145f,.068f,.041f) : bay*.78f);
                },true,true);
        }
    }

    void leg(int i) {
        const bool front=i<2;
        const int bone=Leg+3*i;
        const auto thigh=bind(bone),shin=bind(bone+1),foot=bind(bone+2),base=bind(Barrel);
        const V a=hip(i),k=knee(i),f=fetlock(i);
        const auto at=[&](float h,float d){ return V(a.x,h,d); };
        std::vector<Station> leg{
            {at(1.508f,a.z),.047f,.084f,base},
            {at(1.354f,a.z),.132f,.193f,bind(Barrel,bone,.12f)},
            {a,.149f,front ? .204f : .245f,bind(Barrel,bone,.23f)},
            {at(1.114f,front ? .591f : -.675f),.168f,front ? .227f : .293f,bind(Barrel,bone,.62f)},
            {at(.97f,front ? .535f : -.594f),.142f,front ? .18f : .23f,thigh},
            {at(.849f,front ? .537f : -.65f),.111f,front ? .127f : .196f,thigh},
            {at(.72f,front ? .578f : -.77f),.078f,front ? .086f : .134f,thigh},
            {at(.63f,k.z),.062f,front ? .071f : .108f,thigh},
            {k,.065f,front ? .08f : .1f,bind(bone,bone+1,.5f)},
            {at(.491f,k.z),.05f,.062f,shin},
            {at(.327f,(k.z+f.z)*.5f),.043f,.052f,shin},
            {at(.236f,f.z),.045f,.055f,shin},
            {f,.064f,.072f,bind(bone+1,bone+2,.5f)},
            {at(.132f,f.z+.022f),.058f,.058f,foot},
            {at(.077f,f.z+.061f),.069f,.073f,foot}};
        const auto start=vertices.size();
        b.tube(leg,x,z,10,[&](V p,float a){
            if (i!=1 && p.y<(i==2 ? .295f : .22f)+.018f*std::sin(3*a)) return coat(ivory);
            return coat(glm::mix(mane*1.25f,bay,glm::smoothstep(.46f,.95f,p.y)));
        },true,true);
        for (auto k=start;k<vertices.size();++k) {
            auto& v=vertices[k];
            const V d=v.pos-a;
            const auto bodyNormal=glm::normalize(V(v.pos.x,.8f*(v.pos.y-1.22f),.63f*d.z));
            const float blend=glm::smoothstep(.88f,1.24f,v.pos.y);
            v.normal=glm::normalize(glm::mix(v.normal,bodyNormal,blend));
            if (v.pos.y>.345f) v.color=glm::mix(mane*1.25f,bay,glm::smoothstep(.46f,.95f,v.pos.y));
        }
        b.tube({{at(.11f,f.z+.052f),.061f,.063f,foot},
                {at(.084f,f.z+.062f),.078f,.087f,foot},
                {at(.017f,f.z+.086f),.088f,.112f,foot},
                {at(0.f,f.z+.086f),.086f,.11f,foot}},
                x,z,12,[&](V p,float){return coat(p.y>.022f ? hoof : hoof*.55f);},true,true,2.28f);
    }

    void haircoat() {
        const auto tail=bind(Tail),end=bind(Switch),head=bind(Head);
        hair({{{0,1.52f,-.898f},.082f,.092f,bind(Barrel)},
              {{0,1.415f,-1.024f},.101f,.135f,tail},
              {{0,1.247f,-1.144f},.116f,.12f,tail},
              {{0,.946f,-1.217f},.098f,.098f,bind(Tail,Switch,.4f)},
              {{0,.594f,-1.263f},.071f,.073f,end},
              {{0,.267f,-1.314f},.018f,.02f,end}},z,9,47);
        b.detail=1;
        for (int i=0;i<19;++i) {
            const float dx=.087f*std::cos(i*2.4f),dz=.092f*std::sin(i*2.4f);
            hair({{{dx*.8f,1.464f,-.97f+dz},.03f,.027f,tail},
                  {{dx,1.24f,-1.142f+dz},.041f,.044f,tail},
                  {{dx,.92f,-1.22f+dz},.032f,.037f,bind(Tail,Switch,.48f)},
                  {{dx,.618f,-1.27f+dz},.034f,.035f,end},
                  {{dx*.82f,.249f+.145f*glm::fract(i*.618f),-1.339f+dz},.004f,.004f,end}},z,7,i);
        }
        for (int i=0;i<33;++i) {
            const float t=i/32.f,h=1.556f+.588f*std::sin(t*1.57f),d=.364f+t*.787f;
            const auto joint=bind(Barrel,Neck,glm::smoothstep(.02f,.72f,t));
            const float reach=.78f-.31f*t+.085f*std::sin(i*3.f);
            const float s=i%5==1 ? -1.f : 1.f;
            hair({{{0,h-.06f,d},.057f,.044f,joint},
                  {{0,h+.033f,d-.014f},.066f,.047f,joint},
                  {{s*.11f*reach,h+.029f,d-.052f},.057f,.049f,joint},
                  {{s*.298f*reach,h-.071f,d-.125f},.033f,.044f,joint},
                  {{s*.38f*reach,h-.288f*reach,d-.165f},.006f,.005f,joint}},z,7,i+51);
        }
        for (int i=-4;i<=4;++i) {
            const float a=.013f*i;
            hair({{{a,2.11f,1.195f},.031f,.05f,head},{{a,2.182f,1.246f},.029f,.038f,head},
                  {{a+.022f,2.153f,1.339f},.018f,.032f,head},
                  {{a+.033f,2.061f+.035f*std::sin(i*1.8f),1.436f},.004f,.005f,head}},V(0,.72f,.694f),6,i+111);
        }
    }
};
}

std::vector<anim::SkinVertex> model(bool giant) {
    Horse h(giant);
    h.body();
    h.head();
    for (int i=0;i<4;++i) h.leg(i);
    h.haircoat();
    return std::move(h.vertices);
}
}
