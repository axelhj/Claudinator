#include "parachute_draw.hpp"
#include "gen/parachute.hpp"

void drawParachute(std::vector<weapons::Draw>& items,const phys::Descent& d,const anim::AirWaterAnchors& body,
                   glm::dvec3 feet,bool firstPerson) {
    using namespace gen::chute;
    using V=weapons::Visual;
    const auto add=[&](V v,glm::mat4 pose) {
        items.push_back({weapons::Id::Count,feet,pose,0.f,v});
    };
    if (!firstPerson) {
        // The pack follows the shoulders during the initial roll.
        const auto x=glm::normalize(body.shoulders[1]-body.shoulders[0]);
        const auto z=glm::normalize(glm::cross(x,body.chest-body.hips));
        const auto center=glm::mix(body.hips,body.chest,.82f);
        add(V::Harness,glm::mat4({x,0},{glm::cross(z,x),0},{z,0},{center,1}));
    }
    const bool cut=d.phase==phys::Descent::Phase::Cut;
    if ((!cut && d.fill<=0.f) || (cut && d.released>=2.6f)) return;
    const float pull=cut ? d.cutFill : d.fill;
    const float drift=cut ? d.released : 0.f;
    const float stretch=glm::smoothstep(0.f,.67f,pull);
    const float spread=glm::smoothstep(.21f,1.f,pull);
    const auto axis=glm::rotate(glm::mat4(1),-(cut ? d.releaseYaw : d.yaw),glm::vec3(0,1,0));
    // Swing the entire suspension about the shoulders so the wing pitches
    // forward with the pilot and the lines retain their length in a dive.
    const glm::vec3 pivot(0,1.52f,0);
    const auto frame=glm::rotate(glm::translate(axis,pivot),-.96f*d.canopyDive(),glm::vec3(1,0,0));
    const auto centre=glm::vec3(0,5.25f*stretch,1.55f*(1.f-spread)+(cut ? 0.f : .11f*d.trim));
    auto pose=glm::translate(frame,centre);
    if (cut) {
        feet=d.releaseAt+glm::dvec3(glm::mat3(axis)*glm::vec3(2.f*drift,-1.7f*drift,-6.8f*drift));
        pose=glm::rotate(pose,drift*1.35f,glm::vec3(1,0,0));
    } else {
        pose=glm::rotate(pose,-.26f*d.steer+.018f*std::sin(d.elapsed*2.f),glm::vec3(0,0,1));
        pose=glm::rotate(pose,-.17f*d.trim,glm::vec3(1,0,0));
    }
    const float width=(.048f+.952f*spread)*(1.f-.84f*glm::smoothstep(.15f,1.85f,drift));
    pose=glm::scale(pose,glm::vec3(width,.29f+.71f*stretch,.14f+.86f*stretch));
    add(V::Canopy,pose);
    if (cut) return;
    const auto cord=[&](glm::vec3 a,glm::vec3 b,float r,V kind) {
        const auto span=b-a;
        if (glm::length(span)<.005f) return;
        const auto dir=glm::normalize(span);
        const auto right=glm::normalize(glm::cross(dir,std::abs(dir.z)<.9f ? glm::vec3(0,0,1) : glm::vec3(1,0,0)));
        add(kind,glm::mat4({r*right,0},{span,0},{r*glm::cross(right,dir),0},{a,1}));
    };
    const auto attachment=[&](int rib,float chord) {
        return glm::vec3(pose*glm::vec4(point(float(rib),chord),1));
    };
    for (int i=0;i<2;++i) {
        const float side=i==0 ? -1.f : 1.f;
        const auto root=body.shoulders[i];
        const auto riser=glm::mix(root,glm::vec3(frame*glm::vec4(side*.4f,1.f,-.08f,1.f)),stretch);
        cord(root,riser,.018f,V::Riser);
        for (int j=0;j<=kCells/2;++j) {
            const int rib=i==0 ? j : kCells-j;
            const auto front=attachment(rib,.25f), rear=attachment(rib,.75f);
            const auto split=glm::mix(riser,(front+rear)*.5f,.64f);
            cord(riser,split,.008f,V::Line);
            cord(split,front,.006f,V::Line);
            cord(split,rear,.006f,V::Line);
        }
        const auto hand=body.hands[i];
        const auto latch=glm::vec3(axis[0])*.078f;
        cord(hand-latch,hand+latch,.022f,V::Toggle);
        cord(hand,attachment(i==0 ? 1 : kCells-1,1.f),.007f,V::Line);
    }
}
