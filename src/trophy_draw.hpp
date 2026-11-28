// The trophy on screen (ImGui, app only): the gold cup of missions::cupProfile painted as
// shaded strips (lit from the upper left, with a highlight band) and two handles, the award
// screen when the last mission is passed, and the small cup the menu shows from then on.
#pragma once

#include "missions/cup.hpp"

#include <imgui.h>

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace hud {

// The cup standing on `foot` (screen), `h` pixels tall; `alpha` fades it.
inline void cup(ImDrawList* dl, ImVec2 foot, float h, float alpha = 1.0f) {
    const glm::vec3 gold(1.0f, 0.74f, 0.22f), dark(0.35f, 0.2f, 0.03f);
    const auto at = [&](float x, float y) { return ImVec2(foot.x + x * h, foot.y - y * h); };
    const auto shade = [&](float u) {  // u: -1 left edge .. 1 right edge
        const glm::vec2 n(u, std::sqrt(std::max(1.0f - u * u, 0.0f)));
        const float d = std::max(glm::dot(n, glm::normalize(glm::vec2(-0.55f, 0.85f))), 0.0f);
        const float spec = std::pow(std::max(1.0f - std::abs(u + 0.4f) * 4.0f, 0.0f), 2.0f);
        const glm::vec3 c = glm::min(glm::mix(dark, gold, 0.25f + 0.75f * d) + glm::vec3(spec * 0.7f), glm::vec3(1.0f));
        return ImGui::ColorConvertFloat4ToU32({c.r, c.g, c.b, alpha});
    };
    // Handles behind the bowl: a dark rim, then gold.
    for (const float side : {-1.0f, 1.0f})
        for (int pass = 0; pass < 2; ++pass)
            dl->AddBezierCubic(at(side * 0.33f, 0.88f), at(side * 0.66f, 0.95f), at(side * 0.62f, 0.5f),
                               at(side * 0.15f, 0.52f), pass ? shade(side * 0.5f) : IM_COL32(60, 35, 5, int(255 * alpha)),
                               h * (pass ? 0.035f : 0.05f));
    const std::vector<glm::vec2> p = missions::cupProfile();
    constexpr int kStrips = 14;
    for (std::size_t i = 0; i + 1 < p.size(); ++i)
        for (int k = 0; k < kStrips; ++k) {
            const float u0 = -1.0f + 2.0f * float(k) / kStrips, u1 = -1.0f + 2.0f * float(k + 1) / kStrips;
            // Round: strips are evenly spaced in angle, so they narrow toward the edges.
            const float x0 = -std::cos(3.1416f * float(k) / kStrips), x1 = -std::cos(3.1416f * float(k + 1) / kStrips);
            dl->AddQuadFilled(at(x0 * p[i].x, p[i].y), at(x1 * p[i].x, p[i].y), at(x1 * p[i + 1].x, p[i + 1].y),
                              at(x0 * p[i + 1].x, p[i + 1].y), shade((u0 + u1) * 0.5f));
        }
    // The rim's opening: a dark ellipse.
    const glm::vec2 rim = p.back();
    dl->AddEllipseFilled(at(0.0f, rim.y), ImVec2(rim.x * h * 0.97f, rim.x * h * 0.18f), IM_COL32(70, 40, 6, int(255 * alpha)));
}

// The award screen, `age` seconds after the last mission was passed (shown for 8 s).
inline void award(float age) {
    if (age < 0.0f || age > 8.0f) return;
    const float alpha = std::min({1.0f, age / 0.6f, (8.0f - age) / 0.8f});
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    dl->AddRectFilled({0, 0}, size, IM_COL32(8, 10, 16, int(210 * alpha)));
    const float h = size.y * 0.5f;
    cup(dl, {size.x * 0.5f, size.y * 0.5f + h * 0.5f}, h, alpha);
    ImFont* font = ImGui::GetFont();
    const auto centred = [&](const char* text, float px, float y, ImU32 c) {
        const ImVec2 ts = font->CalcTextSizeA(px, 1e9f, 0.0f, text);
        dl->AddText(font, px, {size.x * 0.5f - ts.x * 0.5f, y}, c, text);
    };
    centred("TROPHY", ImGui::GetFontSize() * 3.4f, size.y * 0.08f, IM_COL32(255, 200, 70, int(255 * alpha)));
    centred("all 75 missions passed", ImGui::GetFontSize() * 1.5f, size.y * 0.84f, IM_COL32(255, 255, 255, int(230 * alpha)));
}

}  // namespace hud
