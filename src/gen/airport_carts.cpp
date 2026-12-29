#include "gen/airport_carts.hpp"
#include "gen/airfield.hpp"
#include "gen/shapes.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <numbers>

namespace gen::cart {

void park(std::vector<Plant>& cars,const town::Airfield& field,grid::CellCoord cell) {
    if (!field.widebodyAirport()) return;
    for (auto model:{Model::GoKart,Model::GolfCart}) {
        const auto site=stand(field,model);
        if (grid::cellAt(site.x,site.y)!=cell) continue;
        const glm::vec2 p(site-grid::cellOrigin(cell));
        const auto paint=model==Model::GoKart ? kScarlet : glm::vec3(.024f,.235f,.16f);
        cars.push_back({model,{p.x,float(field.height)+kApronLift,p.y},
                        float(std::atan2(-field.side.x,-field.side.y)),1.f,paint});
    }
}

CarSpec spec(Model model) {
    if (model==Model::GoKart)
        return {1.88f,1.34f,.145f,1.14f,.555f,.103f,170.f,{.67f,.372f,.94f},19.f,6800.f,.49f,.014f,false,model};
    return {2.58f,1.30f,.225f,1.62f,.505f,.104f,482.f,{.65f,.915f,1.29f},43.f,4800.f,.92f,.016f,false,model};
}

CarCabin cabin(Model model) {
    if (model==Model::GoKart) return {{0,.193f,-.235f},{.65f,0,.32f},-.4f,1.25f,.119f};
    return {{.245f,.65f,-.27f},{.61f,0,.49f},-.55f,1.10f,.25f};
}

glm::mat4 steering(Model model,float steer) {
    const bool kart=model==Model::GoKart;
    const auto centre=cabin(model).seat+glm::vec3(0,kart ? .423f : .439f,.437f);
    const auto rim=glm::rotate(glm::translate(glm::mat4(1),centre),kart ? .61f : .52f,{1,0,0});
    return glm::rotate(rim,steer*(kart ? .86f : 1.24f),{0,0,1});
}

std::array<std::vector<glm::vec3>,3> hull(Model model,float bottom) {
    std::array<std::vector<glm::vec3>,3> result;
    const auto layer=[&](int i,float y,float x,float z0,float z1) {
        for (float side:{-x,x}) for (float z:{z0,z1}) result[i].push_back({side,y,z});
    };
    if (model==Model::GoKart) {
        layer(0,bottom,.59f,-.91f,.92f);
        layer(0,.27f,.64f,-.72f,.73f);
        layer(1,.26f,.36f,-.61f,.41f);
        layer(1,.65f,.21f,-.48f,.23f);
    } else {
        layer(0,bottom,.6f,-1.23f,1.26f);
        layer(0,.56f,.6f,-1.08f,1.14f);
        layer(1,.5f,.52f,-.72f,.89f);
        layer(1,.99f,.5f,-.54f,.64f);
        layer(2,1.76f,.63f,-1.01f,.92f);
        layer(2,1.83f,.57f,-.98f,.89f);
    }
    return result;
}

namespace {
using V=glm::vec3;
constexpr float tau=2.f*std::numbers::pi_v<float>;
constexpr Surface paint{Material::CarPaint}, metal{Material::Aluminum,{.69f,.72f,.75f}};
constexpr Surface dark{Material::TrimPaint,{.034f,.038f,.047f}}, rubber{Material::Rubber,{.068f,.063f,.061f}};
constexpr Surface stripe{Material::TrimPaint,{.92f,.92f,.85f}}, tan{Material::Cloth,{.66f,.50f,.29f}};
constexpr Surface yellow{Material::TrimPaint,{.95f,.56f,.027f}}, red{Material::Lamp,{1.14f,.012f,.008f}};
constexpr Surface white{Material::Lamp,{1.14f,1.08f,.96f}}, glass{Material::CarGlass,{.43f,.65f,.74f}};

void box(Out& out,V at,V half,Surface surface) {
    MeshBuilder m(out);
    m.surface=surface;
    m.box(at,half);
}

// Rounded fairings and cushions, with a narrower crown.
void shell(Out& out,V c,V h,float corner,Surface finish,float taper=.95f) {
    const auto rim=[&](int i,float y) {
        const float angle=tau*(i%4)/12.f+tau*(i/4)/4.f;
        const float x=h.x-corner, z=h.z-corner;
        const V v(i/4==1 || i/4==2 ? -x : x,0,i/4>=2 ? -z : z);
        return c+V(0,y*h.y,0)+(v+V(std::cos(angle),0,std::sin(angle))*corner)*(y>0 ? taper : 1.f);
    };
    for (int i=0;i<16;++i) {
        const int j=(i+1)%16;
        const auto a=rim(i,-1), b=rim(j,-1), d=rim(i,1), e=rim(j,1);
        tri(out,a,b,e,c,finish);
        tri(out,e,d,a,c,finish);
        tri(out,a,b,c-V(0,h.y,0),c,finish);
        tri(out,d,e,c+V(0,h.y,0),c,finish);
    }
}

void rollingWheel(Out& out,Model model,V centre,float side,bool close) {
    const auto s=spec(model);
    const float r=s.wheelR, h=s.wheelHalfWidth;
    const int segments=close ? 28 : 10;
    const auto at=[&](float a,float x,float radius) {
        return centre+V(side*x*h,std::cos(a)*r*radius,std::sin(a)*r*radius);
    };
    for (int i=0;i<segments;++i) {
        const float a=tau*i/segments, b=tau*(i+1)/segments;
        const auto band=[&](float x,float ra,float y,float rb,Surface surface) {
            const V p=at(a,x,ra), q=at(b,x,ra), t=at(a,y,rb), u=at(b,y,rb);
            tri(out,p,q,t,centre,surface);
            tri(out,t,q,u,centre,surface);
        };
        band(-.84f,1,.84f,1,rubber);
        band(-1,.83f,-.84f,1,rubber);
        band(.84f,1,1,.83f,rubber);
        band(1,.83f,1,.57f,rubber);
        band(1,.57f,1.02f,.49f,metal);
        tri(out,at(a,1.02f,.49f),at(b,1.02f,.49f),at(0,1.02f,0),centre,close ? dark : metal);
        tri(out,at(a,-1,.83f),at(b,-1,.83f),at(0,-1,0),centre,dark);
    }
    if (!close) return;
    for (int i=0;i<6;++i) {
        const float a=tau*i/6.f;
        rod(out,at(a,1.07f,.05f),at(a+.11f,1.07f,.505f),r*.049f,metal);
        box(out,at(a,1.145f,.14f),V(.0055f),dark);
    }
    rod(out,at(0,1.04f,0),at(0,1.16f,0),.021f,metal);
}

void cockpit(Out& out,Model model,bool close) {
    const auto wheel=steering(model,0);
    const auto base=cabin(model).seat;
    const V hub(wheel[3]);
    const bool kart=model==Model::GoKart;
    rod(out,hub,base+V(0,-.026f,.77f),.024f,metal);
    if (!close) return;
    for (float side:{-1.f,1.f}) {
        const V pedal(base.x+.117f*side,kart ? .174f : .312f,base.z+.92f);
        rod(out,pedal,pedal+V(0,.046f,.067f),.019f,metal);
        box(out,pedal,{.041f,.017f,.04f},rubber);
    }
    for (int i=-2;i<=2;++i)
        rod(out,base+V(.036f*i,-.002f,-.14f),base+V(.036f*i,.002f,.13f),.0025f,kart ? dark : tan);
}

void rim(Out& out,Model model,glm::mat4 frame,bool close) {
    const float radius=steeringRim(model);
    const int n=close ? 24 : 10;
    const int first=int(out.size());
    const auto point=[&](float angle) {return V(std::cos(angle),std::sin(angle),0)*radius;};
    for (int i=0;i<n;++i)
        rod(out,point(tau*i/n),point(tau*(i+1)/n),.013f,i==n/4 && model==Model::GoKart ? yellow : rubber);
    for (auto to:{V(-radius,0,0),V(radius,0,0),V(0,-radius,0)}) rod(out,V(0),to,.012f,metal);
    box(out,V(0),{.04f,.035f,.023f},dark);
    box(out,{0,0,-.024f},{.025f,.012f,.002f},yellow);
    for (std::size_t i=first;i<out.size();++i) {
        out[i].pos=V(frame*glm::vec4(out[i].pos,1));
        out[i].normal=glm::mat3(frame)*out[i].normal;
    }
}

void racingKart(Out& out,bool close) {
    shell(out,{0,.103f,0},{.344f,.016f,.713f},.106f,dark);
    for (float s:{-1.f,1.f}) {
        rod(out,{s*.301f,.126f,-.67f},{s*.301f,.126f,.7f},.023f,paint);
        rod(out,{s*.64f,.141f,-.57f},{s*.64f,.141f,-.77f},.017f,metal);
        rod(out,{s*.64f,.141f,-.77f},{s*.48f,.141f,-.902f},.017f,metal);
        shell(out,{s*.484f,.173f,-.015f},{.164f,.076f,.338f},.086f,paint,.80f);
        box(out,{s*.634f,.209f,-.018f},{.003f,.019f,.244f},stripe);
        rod(out,{s*.22f,.196f,-.22f},{s*.193f,.428f,-.413f},.045f,dark);
        if (close) {
            rod(out,{s*.265f,.157f,.205f},{s*.536f,.16f,.56f},.014f,metal);
            rod(out,{s*.16f,.16f,.672f},{s*.51f,.16f,.574f},.013f,metal);
            rod(out,{s*.17f,.177f,-.28f},{s*.16f,.56f,-.51f},.013f,metal);
            for (int i=0;i<4;++i)
                box(out,{s*.48f,.251f,-.203f+i*.052f},{.096f,.002f,.015f},dark);
        }
    }
    rod(out,{-.488f,.141f,-.902f},{.488f,.141f,-.902f},.019f,metal);
    for (float z:{-.57f,.57f}) rod(out,{-.54f,.145f,z},{.54f,.145f,z},.023f,dark);
    shell(out,{0,.154f,.81f},{.637f,.066f,.13f},.102f,paint,.89f);
    shell(out,{0,.103f,.81f},{.66f,.023f,.131f},.097f,dark);
    // Raked nose and the centre racing stripe.
    const auto fairing=[&](float x,float y,float w,Surface surface) {
        hexa(out,{{{-w,.208f+y,.907f},{w,.208f+y,.907f},{x,.511f+y,.352f},{-x,.511f+y,.352f},
                   {-w,.166f+y,.802f},{w,.166f+y,.802f},{x,.462f+y,.302f},{-x,.462f+y,.302f}}},surface);
    };
    fairing(.115f,0,.224f,paint);
    fairing(.037f,.005f,.053f,stripe);
    shell(out,{0,.16f,-.24f},{.233f,.033f,.205f},.075f,rubber);
    rod(out,{0,.206f,-.39f},{0,.587f,-.49f},.046f,dark);
    for (float s:{-1.f,1.f}) rod(out,{s*.079f,.239f,-.394f},{s*.079f,.56f,-.481f},.079f,rubber);
    box(out,{.284f,.235f,-.602f},{.134f,.112f,.14f},dark);
    box(out,{.284f,.365f,-.602f},{.103f,.052f,.092f},metal);
    if (!close) return;
    for (int i=0;i<6;++i) box(out,{.284f,.331f+.015f*i,-.602f},{.116f,.003f,.113f},dark);
    shell(out,{.286f,.45f,-.59f},{.12f,.038f,.114f},.052f,paint);
    rod(out,{.295f,.282f,-.68f},{.247f,.271f,-.807f},.022f,metal);
    rod(out,{.264f,.265f,-.803f},{-.29f,.265f,-.803f},.051f,metal);
    rod(out,{-.29f,.265f,-.803f},{-.35f,.265f,-.803f},.027f,dark);
    box(out,{-.286f,.227f,-.57f},{.085f,.074f,.157f},dark);
    for (float y:{.22f,.30f}) rod(out,{-.227f,y,-.566f},{-.227f,y,-.309f},.011f,metal);
}

void golfCart(Out& out,bool close) {
    shell(out,{0,.208f,0},{.58f,.042f,1.14f},.116f,dark);
    shell(out,{0,.452f,-.574f},{.595f,.174f,.546f},.131f,paint);
    shell(out,{0,.47f,.835f},{.596f,.233f,.374f},.135f,paint);
    shell(out,{0,.694f,.82f},{.6f,.078f,.374f},.15f,paint,.80f);
    // Moulded bench, piping and back cushion.
    shell(out,{0,.601f,-.29f},{.502f,.049f,.224f},.069f,tan);
    shell(out,{0,.874f,-.521f},{.482f,.172f,.061f},.051f,tan);
    shell(out,{0,1.775f,-.039f},{.649f,.031f,.965f},.141f,dark);
    shell(out,{0,1.809f,-.039f},{.649f,.026f,.965f},.15f,stripe);
    for (float end:{-1.f,1.f}) {
        shell(out,{0,.285f,1.18f*end},{.571f,.054f,.11f},.085f,rubber);
        rod(out,{-.514f,.225f,.81f*end},{.514f,.225f,.81f*end},.036f,dark);
    }
    for (float s:{-1.f,1.f}) {
        rod(out,{s*.519f,.594f,-.56f},{s*.519f,1.765f,-.65f},.024f,dark);
        rod(out,{s*.526f,.68f,.716f},{s*.526f,1.765f,.48f},.024f,dark);
        rod(out,{s*.507f,.564f,-.532f},{s*.507f,.827f,-.532f},.018f,metal);
        rod(out,{s*.507f,.827f,-.532f},{s*.507f,.827f,-.114f},.022f,dark);
        rod(out,{s*.507f,.827f,-.114f},{s*.507f,.573f,-.114f},.018f,metal);
        box(out,{s*.396f,.528f,1.21f},{.115f,.047f,.013f},white);
        box(out,{s*.43f,.481f,-1.129f},{.093f,.046f,.024f},red);
        box(out,{s*.591f,.555f,-.55f},{.006f,.02f,.398f},yellow);
        if (!close) continue;
        box(out,{s*.512f,.528f,1.212f},{.028f,.045f,.017f},yellow);
        box(out,{s*.57f,1.365f,.572f},{.07f,.053f,.031f},dark);
        box(out,{s*.57f,1.365f,.538f},{.058f,.044f,.004f},metal);
        for (int j=0;j<3;++j) box(out,{s*(.154f+.068f*j),.251f,.235f},{.009f,.003f,.18f},rubber);
        // Loaded golf bags with shoulder straps, collars and offset club heads.
        const V foot(.197f*s,.608f,-.99f), top(.217f*s,1.206f,-.77f);
        rod(out,foot,top,.104f,s>0 ? dark : paint);
        rod(out,foot+V(0,.04f,-.103f),top+V(0,-.015f,-.113f),.018f,tan);
        rod(out,top,top+V(0,.05f,.018f),.114f,stripe);
        for (int i=0;i<4;++i) {
            const V tip=top+V((i-1.5f)*.078f,.21f+.092f*(i%3),.074f);
            rod(out,top+V(.029f*(i-1.5f),0,0),tip,.006f,metal);
            rod(out,tip,tip+V(.055f*s,.026f,.015f),.017f,i==2 ? dark : metal);
        }
    }
    box(out,{0,.641f,.458f},{.494f,.078f,.041f},dark);
    box(out,{0,.435f,1.212f},{.228f,.063f,.011f},dark);
    box(out,{0,.452f,1.225f},{.216f,.012f,.004f},yellow);
    if (!close) return;
    for (int i=-2;i<=2;++i) {
        const V p(i*.049f,.678f,.415f);
        box(out,p,{.018f,.015f,.005f},i==0 ? yellow : metal);
    }
    MeshBuilder m(out);
    m.surface=glass;
    m.windowId=1u;
    m.quad({0,1.043f,.637f},{.504f,0,0},{0,.269f,-.058f});
    m.quad({0,1.519f,.534f},{.504f,0,0},{0,.201f,-.044f});
    rod(out,{-.516f,1.313f,.579f},{.516f,1.313f,.579f},.007f,dark);
}

} // namespace

std::vector<Vertex> wheel(Model model) {
    Out out;
    rollingWheel(out,model,V(0),1,true);
    return out;
}

CarParts parts(Model model,bool parked,bool close) {
    CarParts parts;
    auto& out=parts.body;
    if (model==Model::GoKart) racingKart(out,close);
    else golfCart(out,close);
    cockpit(out,model,close);
    if (parked) {
        const auto s=spec(model);
        for (float x:{-1.f,1.f}) for (float z:{-1.f,1.f})
            rollingWheel(out,model,{s.track*x,s.wheelR,.5f*s.wheelbase*z},x,close);
        rim(out,model,steering(model,0),close);
    } else rim(parts.steering,model,glm::mat4(1),close);
    return parts;
}

}
