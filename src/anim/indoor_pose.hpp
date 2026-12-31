#pragma once

#include "anim/poser.hpp"

namespace anim {

// World origin for this pose stays on the floor, just like a walking rig.
// The pelvis follows the actual cushion height while the feet remain planted.
// A loose weight shift and occasional glance are offset per resident.
inline Pose chairPose(const Rig& rig,const Build& build,float seat,float time,float slump) {
    using namespace posing;
    Poser p(rig,build);
    const float s=p.scale(),breath=std::sin(time*1.472f),weight=std::sin(time*.452f);
    const float glance=smooth(.56f+std::sin(time*.619f))*std::sin(time*.79f);
    const float awake=1.f-slump;
    const float sway=awake*weight;
    p.hips({.012f*sway*s,seat+.122f*s-p.joint(bone::Hips).y,.006f*s},euler(-.021f-.151f*slump));
    p.torso(.096f+.024f*sway+.013f*awake*breath+.326f*slump,.075f*awake*glance,-.02f);
    p.rot(bone::Neck,euler(-.026f-.283f*slump,.096f*awake*glance,-.081f*slump));
    p.rot(bone::Head,euler(-.02f+.034f*sway-.252f*slump,.203f*awake*glance,-.028f*sway));
    for (int side:{0,1}) {
        const float sign=side ? 1.f : -1.f;
        auto ankle=p.joint(side ? bone::FootR : bone::FootL);
        ankle.x+=sign*.039f*s;
        ankle.z-=s*(.421f+sign*.043f);
        p.leg(side,ankle,0);
        // Hands rest over the thighs instead of reaching for a steering wheel.
        p.arm(side,.167f+.041f*sway*sign,.051f,0);
        const int elbow=side ? bone::LowerArmR : bone::LowerArmL;
        p.rot(elbow,euler(1.012f+.057f*sign-.333f*slump,sign*.383f,-sign*.068f));
    }
    return std::move(p.pose);
}

}
