#include "gen/formula_body.hpp"

namespace gen::formula {
using namespace detail;

glm::vec3 paint(Model model) {
    if (model==Model::FormulaGreen) return {.014f,.419f,.203f};
    if (model==Model::FormulaBlue) return {.024f,.159f,.828f};
    return {.934f,.021f,.009f};
}

static Colours colours(Model model) {
    if (model==Model::FormulaGreen) return {white,yellow,42};
    if (model==Model::FormulaBlue) return {dark,{Material::TrimPaint,{.026f,.834f,.983f}},86};
    return {white,carbon,17};
}

CarSpec spec(Model model) {
    return {half.z*2,half.x*2,radius,axle*2,track,tyre,805.f,half,622.f,13500.f,1.17f,.014f,false,model};
}

std::array<std::vector<glm::vec3>,3> hull(float bottom) {
    std::array<std::vector<glm::vec3>,3> result;
    for (float s:{-1.f,1.f}) {
        for (float z:{-axle,axle}) {
            result[0].push_back({s*.97f,bottom,z});
            result[0].push_back({s*.942f,.586f,z});
        }
        result[0].push_back({s*.59f,bottom,-2.36f});
        result[0].push_back({s*.956f,bottom,2.489f});
        result[0].push_back({s*.92f,.405f,2.23f});
        result[0].push_back({s*.176f,.562f,2.071f});
        for (float z:{-1.42f,.717f}) result[1].push_back({s*.394f,.443f,z});
        result[1].push_back({s*.127f,1.073f,-.771f});
        result[1].push_back({s*.166f,.921f,-.274f});
        result[1].push_back({s*.241f,.693f,.47f});
        for (float z:{-2.614f,-2.155f}) {
            result[2].push_back({s*.554f,.792f,z});
            result[2].push_back({s*.586f,.975f,z});
        }
        result[2].push_back({s*.493f,bottom,-2.263f});
    }
    return result;
}

glm::mat4 steering(float steer) {
    const auto frame=glm::translate(glm::mat4(1.f),V(0,.614f,.206f));
    return glm::rotate(glm::rotate(frame,.31f,{1,0,0}),1.47f*steer,{0,0,1});
}

Out bar() {
    Out out;
    box(out,{.056f,0,0},{.056f,.005f,.001f},mint);
    return out;
}

glm::mat4 barFrame(float kph) {
    const auto base=glm::translate(glm::mat4(1.f),gauge);
    return glm::scale(base,V(glm::clamp(kph/360.f,.005f,1.f),1,1));
}

namespace {

// Both faces of an open wheel are exposed. A shallow dish, annular tyre
// markings and a single centre-lock nut turn with each independent joint.
void slick(Out& out,V at,bool close) {
    constexpr Surface rubber{Material::Rubber,{.073f,.072f,.071f}};
    constexpr Surface shoulder{Material::Rubber,{.054f,.055f,.057f}};
    const int n=close ? 44 : 12;
    const auto p=[&](int i,float x,float r) {
        const float a=tau*i/n;
        return at+V(x,r*std::cos(a),r*std::sin(a));
    };
    for (int i=0;i<n;++i) {
        const auto band=[&](float x,float r,float y,float a,Surface finish) {
            const V b=p(i,x,r), c=p(i+1,x,r), d=p(i+1,y,a), e=p(i,y,a);
            tri(out,b,c,d,at,finish);
            tri(out,d,e,b,at,finish);
        };
        band(-.141f,radius,.141f,radius,rubber);
        for (float s:{-1.f,1.f}) {
            band(s*.141f,radius,s*.166f,.326f,rubber);
            if (!close) {
                band(s*.166f,.326f,s*tyre,.221f,shoulder);
                tri(out,p(i,s*tyre,.221f),p(i+1,s*tyre,.221f),p(0,s*tyre,0),at,graphite);
                continue;
            }
            band(s*.166f,.326f,s*tyre,.31f,shoulder);
            band(s*tyre,.31f,s*tyre,.303f,yellow);
            band(s*tyre,.303f,s*tyre,.291f,shoulder);
            const int tick=i%(n/2);
            band(s*tyre,.291f,s*tyre,.267f,tick<7 && tick!=4 ? white : shoulder);
            band(s*tyre,.267f,s*.164f,.233f,shoulder);
            band(s*.164f,.233f,s*.166f,.223f,alloy);
            band(s*.166f,.223f,s*.142f,.199f,graphite);
            band(s*.142f,.199f,s*.118f,.167f,dark);
            band(s*.118f,.167f,s*.116f,.141f,graphite);
            band(s*.116f,.141f,s*.116f,.074f,alloy);
            tri(out,p(i,s*.116f,.074f),p(i+1,s*.116f,.074f),p(0,s*.116f,0),at,carbon);
        }
    }
    if (!close) return;
    for (float s:{-1.f,1.f}) {
        for (int i=0;i<n;i+=4) {
            rod(out,p(i,s*.161f,.039f),p(i+1,s*.144f,.202f),.013f,graphite);
            rod(out,p(i,s*.162f,.035f),p(i,s*.143f,.196f),.01f,carbon);
            box(out,p(i,s*.12f,.119f),V(.004f,.007f,.007f),carbon);
        }
        rod(out,p(0,s*.109f,0),p(0,s*.166f,0),.044f,graphite);
        rod(out,p(0,s*.163f,0),p(0,s*.177f,0),.029f,yellow);
        rod(out,p(0,s*.176f,0),p(0,s*.181f,0),.019f,carbon);
    }
}

}

Out wheel() {
    Out out;
    slick(out,V(0),true);
    return out;
}

CarParts parts(Model model,bool parked,bool close) {
    CarParts result;
    auto& out=result.body;
    const Colours c=colours(model);
    tub(out,c.panel,close);
    sidepods(out,c,close);
    nose(out,c,close);
    if (close) raceNumber(out,c,0.f);
    tail(out,c,close);
    wings(out,c,close);
    suspension(out,close);
    controls(result.steering,close);
    if (parked) {
        const auto frame=steering(0);
        for (auto v:result.steering) {
            v.pos=V(frame*glm::vec4(v.pos,1.f));
            v.normal=glm::mat3(frame)*v.normal;
            out.push_back(v);
        }
        result.steering.clear();
        for (float s:{-1.f,1.f}) for (float z:{-axle,axle}) slick(out,{s*track,radius,z},close);
    }
    return result;
}

}
