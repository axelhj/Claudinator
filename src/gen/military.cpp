#include "gen/military.hpp"

#include "gen/military_motor.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace gen {
namespace military {

struct Mount {
    float height, elevation, length, radius, recoil;
};
Mount mount(MilitaryKind kind) {
    if (kind == MilitaryKind::Tank) return {2.03f,.043f,5.64f,.087f,.32f};
    if (kind == MilitaryKind::Artillery) return {1.529f,.512f,4.496f,.11f,.493f};
    return {1.786f,.827f,2.447f,.047f,.118f};
}

void gun(Out& barrel, Out& tip, MilitaryKind kind, const Kit& k) {
    const auto g=mount(kind);
    const bool aa=kind==MilitaryKind::AntiAir, tank=kind==MilitaryKind::Tank;
    for (int i=0; i<(aa ? 2 : 1); ++i) {
        const float x=aa ? (i==0 ? -.371f : .371f) : 0;
        const float r=g.radius, z=g.length;
        const int n=k.detail ? 12 : 6;
        box(barrel,{x,0,.084f},{r*2.15f,r*2.f,aa ? .517f : .781f},k.dark);
        tube(barrel,{{.39f,0,r*1.65f,r*1.65f,x},{z*.79f,0,r,r,x},{z-.2f,0,r,r,x}},k.field,n);
        tube(barrel,{{z-.236f,0,r*1.45f,r*1.45f,x},{z,0,r*1.45f,r*1.45f,x}},iron,n);
        tube(barrel,{{z-.017f,0,r,r,x},{z+.006f,0,r,r,x}},rubber,n);
        if (!tank) {
            tube(barrel,{{-.81f,-2.36f*r,r,r,x},{z*.46f,-2.36f*r,r,r,x}},iron,n);
            box(barrel,{x,-1.62f*r,.68f},{r*.865f,r*1.389f,.417f},k.field);
        }
        if (k.detail) {
            tube(barrel,{{z*.591f,0,r*1.312f,r*1.312f,x},{z*.69f,0,r*1.312f,r*1.312f,x}},k.dark,n);
            tube(barrel,{{z*.57f,0,r*1.3f,r*1.3f,x},{z*.592f,0,r*1.3f,r*1.3f,x}},k.band,n);
            if (!tank) for (float end : {-.17f,-.062f})
                box(barrel,{x,0,z+end},{r*1.47f,r*.437f,.024f},rubber);
        }
        // Offset flash origins are shared with each muzzle. The flash is
        // visible during the first fraction of the recoil animation only.
        tube(tip,{{0,0,r*.78f,r*.78f,x},{r*3,0,r*2.43f,r*2.43f,x},{r*13,0,.008f,.008f,x}},
             {Material::Lamp,{1.f,.61f,.088f}},6);
    }
}

void emplacement(Out& body, Out& top, bool aa, const Kit& k) {
    // Deployed towed ordnance. A single axle and split braced trails
    // distinguish the howitzer from the low four-point air defence trailer.
    const float axle=aa ? .408f : .569f;
    box(body,{0,axle,0},{1.157f,.113f,.159f},iron);
    box(body,{0,.812f,0},{.782f,.285f,.704f},k.dark);
    MeshBuilder base(body);
    base.surface=steel;
    base.cylinder({0,1.076f,0},.713f,.099f,k.detail ? 16 : 8);
    for (float s : {-1.f,1.f}) {
        roadWheel(body,k,s*1.114f,0,axle,.158f);
        if (aa) {
            for (float z : {-1.553f,1.553f}) {
                rod(body,{s*.516f,.708f,0},{s*1.448f,.249f,z},.106f,k.field);
                rod(body,{s*1.448f,.079f,z},{s*1.448f,.532f,z},.057f,steel);
                box(body,{s*1.448f,.056f,z},{.186f,.056f,.172f},iron);
            }
            box(top,{s*.585f,1.681f,-.031f},{.104f,.486f,.459f},k.field);
            box(top,{s*.712f,1.498f,-.075f},{.112f,.205f,.341f},k.dark);
            drum(top,{s*.63f,1.786f,0},.188f,.111f,steel,k.detail ? 12 : 6);
            box(top,{s*.597f,2.08f,.419f},{.105f,.041f,.052f},k.band);
        } else {
            rod(body,{s*.478f,.852f,-.285f},{s*1.397f,.181f,-3.15f},.123f,k.field);
            box(body,{s*1.4f,.136f,-3.161f},{.293f,.136f,.15f},iron);
            if (k.detail) {
                rod(body,{s*.509f,.799f,-.766f},{s*1.233f,.253f,-2.829f},.041f,steel);
                rod(body,{s*.441f,.821f,-.754f},{s*.939f,.526f,-1.934f},.068f,iron);
                box(body,{s*1.408f,.31f,-3.161f},{.183f,.041f,.124f},k.dark);
            }
            // Two inward-canted shield leaves guard the breech.
            const float x=s*.367f;
            MeshBuilder shield(top);
            shield.surface=k.field;
            shield.beam({x,.957f,.662f},{x+s*.735f,.957f,.492f},{0,1.146f,-.151f},{0,0,.065f});
            box(top,{s*.324f,1.376f,0},{.111f,.32f,.326f},k.dark);
            drum(top,{s*.372f,1.529f,0},.181f,.172f,iron,k.detail ? 12 : 6);
            rod(top,{s*.424f,1.161f,.027f},{s*.652f,1.075f,.621f},.068f,k.field);
            if (k.detail) {
                rod(top,{s*.37f,1.063f,.551f},{s*.935f,1.063f,.409f},.038f,k.band);
                rod(top,{s*.32f,1.39f,0},{s*.912f,1.048f,.536f},.048f,steel);
            }
        }
    }
    if (aa) {
        box(top,{0,1.214f,0},{.687f,.107f,.567f},k.dark);
        drum(top,{0,1.786f,0},.073f,.554f,steel,k.detail ? 12 : 6);
        rod(top,{0,1.217f,-.47f},{0,2.247f,-.777f},.084f,iron);
        box(top,{0,2.372f,-.766f},{.542f,.263f,.096f},k.dark);
        box(top,{0,2.372f,-.659f},{.485f,.212f,.018f},iron);
        if (k.detail) for (int i=-4; i<=4; ++i)
            box(top,{i*.103f,2.372f,-.633f},{.008f,.202f,.009f},steel);
    } else {
        drum(top,{0,1.529f,0},.094f,.342f,steel,k.detail ? 12 : 6);
        box(top,{-.544f,1.941f,.023f},{.112f,.102f,.209f},iron);
        rod(top,{-.544f,1.603f,.11f},{-.544f,1.909f,.11f},.027f,steel);
        box(top,{-.544f,1.96f,.245f},{.086f,.073f,.024f},lens);
    }
}

constexpr glm::vec3 motor(int i) {
    return {(i&1 ? .411f : -.411f), .061f, (i&2 ? .39f : -.39f)};
}

void quad(Out& body, Out& rotor, const Kit& k) {
    armour(body,{-.051f,-.176f,.156f,.088f,.101f},{.071f,-.16f,.215f,.126f,.13f},k.dark);
    box(body,{0,.073f,0},{.116f,.033f,.159f},k.field);
    box(body,{0,-.076f,.112f},{.062f,.061f,.063f},iron);
    box(body,{0,-.076f,.181f},{.043f,.044f,.017f},lens);
    for (int i=0; i<4; ++i) {
        const auto tip=motor(i);
        rod(body,{},tip,.029f,iron);
        MeshBuilder m(body);
        m.surface=k.field;
        m.cylinder(tip-glm::vec3(0,.039f,0),.052f,.105f,k.detail ? 10 : 6);
        box(body,tip+glm::vec3(0,.061f,0),{.046f,.014f,.043f},i>=2 ? k.band : red);
        if (k.detail) rod(body,tip*.494f,tip*glm::vec3(.698f,-3.1f,.684f),.012f,rubber);
    }
    panel(rotor,{{0,0},{.342f,.004f},{-.027f,.036f},{-.04f,.002f},.017f,.008f},rubber);
}

void wing(Out& body, Out& rotor, const Kit& k) {
    tube(body,{{-1.189f,0,.089f,.072f},{-.471f,0,.196f,.166f},{.722f,0,.217f,.222f},
               {1.114f,-.048f,.146f,.128f},{1.287f,-.066f,.032f,.037f}},k.field,k.detail ? 12 : 6);
    panel(body,{{.087f,.023f},{2.269f,.113f},{-.573f,.469f},{-.652f,-.245f},.146f,.063f},k.field);
    panel(body,{{2.26f,.113f},{2.467f,.122f},{-.652f,-.245f},{-.658f,-.311f},.063f,.048f},k.band);
    panel(body,{{2.437f,.111f},{2.556f,.369f},{-.641f,-.315f},{-.626f,-.54f},.042f,.019f,true},k.dark,false);
    panel(body,{{-2.437f,.111f},{-2.556f,.369f},{-.641f,-.315f},{-.626f,-.54f},.042f,.019f,true},k.dark,false);
    panel(body,{{0,.049f},{.631f,.493f},{-.963f,-.492f},{-1.367f,-1.149f},.089f,.037f},k.dark);
    box(body,{0,-.173f,.742f},{.108f,.131f,.123f},iron);
    box(body,{0,-.205f,.863f},{.074f,.069f,.024f},lens);
    if (k.detail) {
        for (float s : {-1.f,1.f})
            rod(body,{s*.741f,.087f,-.511f},{s*2.131f,.139f,-.566f},.009f,k.dark);
        rod(body,{0,.087f,.31f},{0,.389f,.253f},.016f,iron);
    }
    tube(body,{{-1.264f,0,.032f,.032f},{-1.167f,0,.072f,.072f}},iron,8);
    box(rotor,{0,0,0},{.405f,.029f,.018f},rubber);
}

} // namespace military

MilitaryMeshes militaryMeshes(MilitaryKind kind, int side, bool detailed) {
    MilitaryMeshes meshes;
    const auto part=[&](MilitaryPart p) -> Out& { return meshes[std::size_t(p)]; };
    auto& body=part(MilitaryPart::Body);
    auto& mount=part(MilitaryPart::Mount);
    auto& rotor=part(MilitaryPart::Rotor);
    const military::Kit kit(detailed,side);
    switch (kind) {
    case MilitaryKind::Earthwork: {
        using namespace military;
        armour(body,{-.37f,-.5f,.62f,1.56f,1.34f},{.34f,-.19f,.32f,1.11f,1.06f},
               {Material::DirtTrack,{.39f,.294f,.20f}});
        // A flattened sack bulges in the middle and tapers at the seams.
        for (int row=0;row<3;++row) for (int i=0;i<5-row%2;++i) {
            const float x=(i-2.f+.5f*(row%2))*.48f, seed=float(5*row+i);
            const float y=.325f+.16f*row+.012f*std::sin(seed*2.7f);
            const float z=.04f*std::cos(seed*1.6f);
            const float tone=1.f-.044f*((i*2+row)%5);
            const Surface fabric{Material::Cloth,glm::vec3(.373f,.331f,.204f)*tone};
            const auto start=body.size();
            armour(body,{y-.082f,z-.134f,z+.14f,.207f,.219f},{y,z-.18f,z+.18f,.249f,.247f},fabric);
            armour(body,{y,z-.18f,z+.18f,.249f,.247f},{y+.089f,z-.123f,z+.127f,.18f,.167f},fabric);
            for (auto v=start;v<body.size();++v) body[v].pos.x+=x+.01f*std::sin(seed);
        }
        break;
    }
    case MilitaryKind::Transport: military::transport(body,kit); break;
    case MilitaryKind::Tank: military::tank(body,mount,kit); break;
    case MilitaryKind::AntiAir:
    case MilitaryKind::Artillery: military::emplacement(body,mount,kind==MilitaryKind::AntiAir,kit); break;
    case MilitaryKind::Quad: military::quad(body,rotor,kit); break;
    case MilitaryKind::Wing: military::wing(body,rotor,kit); break;
    }
    if (!mount.empty()) military::gun(part(MilitaryPart::Gun),part(MilitaryPart::Flash),kind,kit);
    return meshes;
}

MilitaryPose militaryPose(const MilitaryDraw& draw) {
    const glm::vec3 heading(std::sin(draw.yaw),0,std::cos(draw.yaw));
    const auto up=glm::normalize(draw.up);
    const auto right=glm::normalize(glm::cross(up,heading));
    const glm::mat4 body(glm::vec4(right,0),glm::vec4(up,0),glm::vec4(glm::cross(right,up),0),{0,0,0,1});
    MilitaryPose pose{};
    const auto add=[&](MilitaryPart part,const glm::mat4& m) { pose.joints[pose.count++]={part,m}; };
    if (draw.wreck) {
        add(MilitaryPart::Body,glm::scale(glm::rotate(body,.105f,{0,0,1}),{1,.61f,1}));
        return pose;
    }
    add(MilitaryPart::Body,body);
    switch (draw.kind) {
    case MilitaryKind::Earthwork:
    case MilitaryKind::Transport: break;
    case MilitaryKind::Quad:
        for (int i=0; i<4; ++i) {
            const auto at=military::motor(i)+glm::vec3(0,.083f,0);
            const float spin=draw.phase*(i==1 || i==2 ? -148.f : 148.f);
            add(MilitaryPart::Rotor,glm::rotate(glm::translate(body,at),spin+i*.709f,{0,1,0}));
        }
        break;
    case MilitaryKind::Wing:
        add(MilitaryPart::Rotor,glm::rotate(glm::translate(body,{0,0,-1.249f}),draw.phase*123.f,{0,0,1}));
        break;
    default: {
        const auto g=military::mount(draw.kind);
        const auto mount=glm::rotate(body,draw.aim,{0,1,0});
        add(MilitaryPart::Mount,mount);
        const float kick=std::clamp(draw.firing,0.f,1.f);
        const auto pivot=glm::translate(mount,{0,g.height,0});
        const auto gun=glm::translate(glm::rotate(pivot,-g.elevation,{1,0,0}),{0,0,-g.recoil*kick});
        add(MilitaryPart::Gun,gun);
        if (kick>.63f) add(MilitaryPart::Flash,glm::translate(gun,{0,0,g.length}));
    }
    }
    return pose;
}

}
