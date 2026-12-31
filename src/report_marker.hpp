#pragma once

#include <imgui.h>

namespace hud {

inline constexpr ImU32 kWitness=IM_COL32(255,215,73,255),kAlert=IM_COL32(255,91,92,255);

inline void plus(ImDrawList* list,ImVec2 centre,float size,ImU32 colour) {
    const auto arm=size*.39f,stroke=size*.11f;
    const auto x=centre.x,y=centre.y;
    list->AddRectFilled({x-arm,y-stroke},{x+arm,y+stroke},colour);
    list->AddRectFilled({x-stroke,y-arm},{x+stroke,y+arm},colour);
}

}
