// The play HUD (ImGui, app only): a compass in the lower left corner, turned with the camera,
// with the mission blips in their series colours (the active objective as an arrow on its rim
// and its distance), the completion percentage under it, the run's timer at the top, and an
// arrow at the screen edge pointing to an objective off screen.
#pragma once

#include "camera.hpp"
#include "missions/director.hpp"

#include <imgui.h>

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace hud {

inline ImU32 colourOf(glm::vec3 c, float a = 1.0f) {
    return ImGui::ColorConvertFloat4ToU32({c.r, c.g, c.b, a});
}

// A filled triangle at `p` pointing along unit `d`, `s` pixels long.
inline void arrow(ImDrawList* dl, ImVec2 p, glm::vec2 d, float s, ImU32 fill) {
    const glm::vec2 n(-d.y, d.x);
    const auto at = [&](glm::vec2 q) { return ImVec2(p.x + q.x, p.y + q.y); };
    dl->AddTriangleFilled(at(d * s), at(-d * s * 0.5f + n * s * 0.6f), at(-d * s * 0.5f - n * s * 0.6f), fill);
    dl->AddTriangle(at(d * s), at(-d * s * 0.5f + n * s * 0.6f), at(-d * s * 0.5f - n * s * 0.6f),
                    IM_COL32(0, 0, 0, 200), 1.5f);
}

// A giver talking: a lower-third bar in the series colour, and the key that takes the job.
inline void offer(glm::vec3 colour) {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const float y = size.y * 0.8f;
    dl->AddRectFilled({0.0f, y}, {size.x * 0.42f, y + 10.0f}, colourOf(colour));
    dl->AddRectFilled({0.0f, y + 10.0f}, {size.x * 0.34f, y + 46.0f}, IM_COL32(15, 15, 20, 200));
    ImFont* font = ImGui::GetFont();
    const float px = ImGui::GetFontSize() * 1.6f;
    dl->AddText(font, px, {24.0f, y + 16.0f}, IM_COL32(255, 255, 255, 240), "E  take the job");
}

inline void draw(const Camera& cam, glm::dvec2 player, float playerY, const std::vector<missions::Blip>& blips,
                 const missions::Run* run, float percent) {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    constexpr float kR = 70.0f;
    const ImVec2 c(20.0f + kR, size.y - 20.0f - kR - 18.0f);
    dl->AddCircleFilled(c, kR, IM_COL32(10, 14, 20, 150), 48);
    dl->AddCircle(c, kR, IM_COL32(230, 230, 230, 200), 48, 2.0f);
    // World offset -> compass pixels: up is where the camera looks.
    const glm::vec2 fwd(std::sin(cam.yaw), -std::cos(cam.yaw)), right(std::cos(cam.yaw), std::sin(cam.yaw));
    const auto toCompass = [&](glm::vec2 d) { return glm::vec2(glm::dot(d, right), -glm::dot(d, fwd)); };
    const glm::vec2 north = toCompass({0.0f, -1.0f}) * (kR - 11.0f);
    dl->AddText({c.x + north.x - 4.0f, c.y + north.y - 7.0f}, IM_COL32(255, 255, 255, 230), "N");
    dl->AddCircleFilled(c, 3.0f, IM_COL32(255, 255, 255, 230));

    for (const missions::Blip& b : blips) {
        const glm::vec2 d(b.at - player);
        const float dist = glm::length(d);
        if (dist < 1.0f) continue;
        const glm::vec2 dir = toCompass(d / dist);
        if (b.objective) {
            const glm::vec2 q = dir * (kR - 12.0f);
            arrow(dl, {c.x + q.x, c.y + q.y}, dir, 12.0f, colourOf(b.colour));
            char text[32];
            std::snprintf(text, sizeof text, dist < 1000.0f ? "%.0f m" : "%.1f km", dist < 1000.0f ? dist : dist / 1000.0f);
            dl->AddText({c.x - ImGui::CalcTextSize(text).x * 0.5f, c.y + 14.0f}, IM_COL32(255, 255, 255, 230), text);
        } else {
            const glm::vec2 q = dir * (kR - 6.0f) * std::min(1.0f, 0.25f + dist / 1200.0f);
            dl->AddCircleFilled({c.x + q.x, c.y + q.y}, 5.5f, colourOf(b.colour));
            dl->AddCircle({c.x + q.x, c.y + q.y}, 5.5f, IM_COL32(0, 0, 0, 200), 12, 1.5f);
        }
    }
    char pct[32];
    std::snprintf(pct, sizeof pct, "%.0f %%", double(percent));
    dl->AddText({c.x - ImGui::CalcTextSize(pct).x * 0.5f, c.y + kR + 4.0f}, IM_COL32(255, 255, 255, 230), pct);

    if (run && run->mission().time > 0.0f) {  // the timer, big, at the top
        const int s = int(std::ceil(run->timeLeft()));
        char t[16];
        std::snprintf(t, sizeof t, "%d:%02d", s / 60, s % 60);
        ImFont* font = ImGui::GetFont();
        const float px = ImGui::GetFontSize() * 2.2f;
        const ImVec2 ts = font->CalcTextSizeA(px, 1e9f, 0.0f, t);
        dl->AddText(font, px, {size.x * 0.5f - ts.x * 0.5f, 16.0f}, s <= 10 ? IM_COL32(255, 90, 70, 255)
                                                                          : IM_COL32(255, 255, 255, 240), t);
    }

    // The objective off screen (or behind): an arrow at the edge, towards it.
    for (const missions::Blip& b : blips) {
        if (!b.objective) continue;
        const float aspect = size.x / std::max(size.y, 1.0f);
        const glm::vec3 rel(float(b.at.x) - cam.pos.x, playerY + 1.5f - cam.pos.y, float(b.at.y) - cam.pos.z);
        const glm::vec4 clip = cam.proj(aspect) * cam.view() * glm::vec4(cam.pos + rel, 1.0f);
        glm::vec2 ndc = glm::vec2(clip) / std::max(std::abs(clip.w), 1e-4f);
        if (clip.w > 0.0f && std::abs(ndc.x) < 0.95f && std::abs(ndc.y) < 0.95f) continue;  // in view
        if (clip.w <= 0.0f) ndc = -ndc;
        glm::vec2 d(ndc.x * size.x, -ndc.y * size.y);
        if (glm::length(d) < 1e-3f) d = {0.0f, 1.0f};
        d = glm::normalize(d);
        const glm::vec2 half(size.x * 0.5f - 36.0f, size.y * 0.5f - 36.0f);
        const float t = std::min(half.x / std::max(std::abs(d.x), 1e-4f), half.y / std::max(std::abs(d.y), 1e-4f));
        arrow(dl, {size.x * 0.5f + d.x * t, size.y * 0.5f + d.y * t}, d, 20.0f, colourOf(b.colour));
    }
}

}  // namespace hud
