#pragma once
#include "gen/shapes.hpp"
#include "mesh.hpp"
#include <numbers>
#include <cmath>

namespace gen::study {

constexpr Surface steel{Material::Aluminum,{.82f,.81f,.78f}}, dark{Material::TrimPaint,{.054f,.062f,.072f}};
constexpr Surface tire{Material::Rubber,{.13f,.13f,.14f}}, stop{Material::Lamp,{1.14f,.014f,.009f}};
constexpr Surface white{Material::Lamp,{1.03f,1.12f,1.17f}}, gold{Material::TrimPaint,{.83f,.52f,.18f}};
constexpr float pi = std::numbers::pi_v<float>;

inline void axle(Out& out, glm::vec3 hub, float radius, float width, Surface material) {
    const auto start=out.size();
    tube(out,{{-width,0,radius,radius},{width,0,radius,radius}},material,24);
    for (auto k=start;k<out.size();++k) {
        auto& v=out[k];
        v.pos=hub+glm::vec3(v.pos.z,v.pos.y,-v.pos.x);
        v.normal={v.normal.z,v.normal.y,-v.normal.x};
    }
}

inline void hoop(Out& out, glm::vec3 hub, float radius, float thickness, Surface finish,
                 float from=0.f, float arc=2*pi) {
    const auto point = [&](int i,int j) {
        const float a=from+arc*i/36.f, b=2*pi*j/10.f;
        const glm::vec3 r(0,std::cos(a),std::sin(a));
        const auto n=r*std::cos(b)+glm::vec3(std::sin(b),0,0);
        return Vertex{hub+radius*r+thickness*n,n,{float(i)/36,float(j)/10},finish.tint,std::uint32_t(finish.material),0};
    };
    for (int i=0;i<36;++i) for (int j=0;j<10;++j) {
        const auto a=point(i,j),b=point(i+1,j),c=point(i+1,j+1),d=point(i,j+1);
        out.insert(out.end(),{a,b,c,a,c,d});
    }
}

inline void sportBody(Out& out, bool road, bool detailed, Out& front) {
    MeshBuilder m(out);
    const Surface red{Material::CarPaint,{.77f,.043f,.018f}};
    const Surface shell{Material::CarPaint,road ? glm::vec3(.11f,.27f,.345f) : red.tint};
    const Surface graphite{Material::TrimPaint,{.025f,.032f,.037f}};
    const Surface vinyl{Material::Cloth,{.049f,.042f,.037f}};
    // A rising subframe carries a tapered one-piece tail and recessed saddle.
    tube(out,{{-.91f,1.008f,.061f,.019f},{-.715f,.962f,.153f,.052f},{-.516f,.856f,.158f,.078f},
              {-.305f,.754f,.145f,.051f},{-.105f,.711f,.124f,.033f}},shell,18);
    tube(out,{{-.69f,1.002f,.098f,.013f},{-.484f,.894f,.143f,.029f},
              {-.345f,.828f,.159f,.042f},{-.14f,.811f,.141f,.041f},{-.073f,.818f,.123f,.024f}},vinyl,detailed ? 36 : 16);
    tube(out,{{-.174f,.806f,.131f,.065f},{-.054f,.92f,.167f,.132f},{.122f,.942f,.202f,.139f},
              {.292f,.934f,.197f,.121f},{.372f,.891f,.116f,.088f}},shell,detailed ? 40 : 22);
    tube(out,{{-.923f,1.006f,.065f,.012f},{-.899f,1.006f,.081f,.016f}},stop,12);
    m.surface=graphite;
    m.box({0,.566f,.021f},{.163f,.222f,.217f});
    axle(out,{0,.451f,.047f},.155f,.176f,dark);
    axle(out,{0,.451f,.047f},.11f,.184f,graphite);
    for (float s : {-1.f,1.f}) {
        const auto bar=[&](glm::vec3 a,glm::vec3 b,float w,Surface mat){rod(out,a,b,w,mat);};
        bar({s*.125f,.475f,-.21f},{s*.13f,.974f,-.71f},.019f,steel);
        bar({s*.125f,.71f,-.35f},{s*.13f,.934f,.346f},.032f,graphite);
        bar({s*.125f,.44f,-.162f},{s*.13f,.934f,.346f},.037f,steel);
        bar({s*.113f,.38f,-.258f},{s*.286f,.389f,-.273f},.019f,dark);
        bar({s*.246f,1.04f,.441f},{s*.368f,1.13f,.562f},.012f,graphite);
        tube(out,{{.533f,1.13f,.071f,.031f,s*.366f},{.58f,1.13f,.063f,.027f,s*.366f}},graphite,12);
        if (!detailed) {
            // Paired front brake rotors and radial calipers.
            const glm::vec3 centre(s*.082f,.335f,.72f);
            axle(front,centre,.151f,.006f,steel);
            axle(front,centre+glm::vec3(s*.009f,0,0),.108f,.005f,graphite);
            for (int k=0;k<12;++k) {
                const float a=2*pi*k/12;
                axle(front,centre+glm::vec3(s*.006f,.13f*std::cos(a),.13f*std::sin(a)),.008f,.002f,dark);
            }
            MeshBuilder caliper(front);
            caliper.surface=gold;
            caliper.box({s*.103f,.369f,.58f},{.025f,.067f,.028f});
        }
        for (int j=0;j<2;++j) {
            const float x=s*(.036f+.067f*j);
            bar({x,.612f,.24f},{x,.24f,.199f},.028f,steel);
            bar({x,.24f,.199f},{x,.212f,-.348f},.028f,steel);
        }
        const float h=road?.946f:1.021f;
        tube(out,{{.205f,.806f,.05f,.044f,s*.146f},{.38f,.9f,.104f,.17f,s*.167f},
                  {.587f,h,.113f,.103f,s*.131f},{.8f,h-.037f,.086f,.031f,s*.065f}},shell,14);
        tube(out,{{.646f,h+.035f,.09f,.033f,s*.142f},{.812f,h-.042f,.061f,.014f,s*.08f}},graphite,12);
        bar({s*.043f,h-.046f,.817f},{s*.217f,h+.043f,.676f},.012f,white);
        if (!road) {
            const float x=s*.175f;
            tube(out,{{-.384f,.255f,.044f,.058f,x},{-.125f,.371f,.057f,.188f,x},
                      {.176f,.588f,.091f,.328f,x},{.32f,.723f,.08f,.244f,x},
                      {.421f,.865f,.054f,.113f,x}},shell,18);
            for (int j=0;j<3;++j) {
                bar({s*.218f,.44f+j*.059f,-.089f},{s*.268f,.553f+j*.065f,.175f},.017f,graphite);
            }
        }
    }
    tube(out,{{-.387f,.239f,.161f,.063f},{.077f,.268f,.205f,.129f},{.239f,.372f,.201f,.154f}},shell,16);
    tube(out,{{-.797f,.537f,.072f,.053f,.206f},{-.411f,.33f,.081f,.069f,.21f},
              {-.258f,.256f,.063f,.048f,.196f}},dark,14);
    tube(out,{{-.81f,.542f,.062f,.044f,.206f},{-.784f,.534f,.068f,.048f,.206f}},steel,12);
    tube(out,{{-.817f,.545f,.046f,.032f,.206f},{-.808f,.542f,.047f,.036f,.206f}},graphite,12);
    tube(out,{{.351f,road?1.098f:1.243f,.119f,.017f},{.531f,1.112f,.146f,.059f},
              {.735f,road?.94f:1.01f,.109f,.06f}},graphite,18);
    for (auto& v : out) if (v.material==std::uint32_t(Material::CarPaint)) v.windowId=0x4D455441u;
}
}
