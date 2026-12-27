                                                                                       
#pragma once

#include <imgui.h>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cstdio>
#include <optional>

                                            
struct FrameStats {
    static constexpr int kCount = 240;
    float ms[kCount] = {};
    int next = 0;
    void add(float v) {
        ms[next] = v;
        next = (next + 1) % kCount;
    }
};

                                                      
inline void drawCrosshair() {
    ImDrawList* d = ImGui::GetForegroundDrawList();
    const ImVec2 c(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y * 0.5f);
    for (const ImU32 col : {IM_COL32(0, 0, 0, 160), IM_COL32(255, 255, 255, 230)}) {
        const float w = col == IM_COL32(0, 0, 0, 160) ? 3.0f : 1.5f;
        d->AddLine({c.x - 9, c.y}, {c.x - 3, c.y}, col, w), d->AddLine({c.x + 3, c.y}, {c.x + 9, c.y}, col, w);
        d->AddLine({c.x, c.y - 9}, {c.x, c.y - 3}, col, w), d->AddLine({c.x, c.y + 3}, {c.x, c.y + 9}, col, w);
    }
}

                                                                                          
                                                                                       
struct ControlNotice {
    char text[48]{};
    double until = 0.;

    void show(const char* label) {
        std::snprintf(text, sizeof text, "%s", label);
        until = ImGui::GetTime() + 1.4;
    }

    void demoSpeed(double multiplier) {
        std::snprintf(text, sizeof text, "Road demo   %.3gx", multiplier);
        until = ImGui::GetTime() + 1.4;
    }

    void draw() const {
        if (ImGui::GetTime() >= until) return;
        const ImVec2 size = ImGui::CalcTextSize(text);
        const float x = (ImGui::GetIO().DisplaySize.x - size.x) * .5f;
        auto* draw = ImGui::GetForegroundDrawList();
        draw->AddRectFilled({x-12,16},{x+size.x+12,32+size.y},IM_COL32(10,14,20,190),6.f);
        draw->AddText({x,24},IM_COL32(245,245,245,255),text);
    }
};

inline void drawFps(const FrameStats& stats, std::optional<float> kmh, bool fps, std::optional<glm::dvec3> position) {
    float sum = 0.0f;
    int n = 0;
    for (int i = 1; i <= 30; ++i)
        if (const float v = stats.ms[(stats.next - i + FrameStats::kCount) % FrameStats::kCount]; v > 0.0f) sum += v, ++n;
    const float ms = n > 0 ? sum / float(n) : 0.0f;
    char text[160], speed[24] = "", coordinates[96] = "";
    if (kmh) std::snprintf(speed, sizeof speed, "%.0f km/h", double(*kmh));
    if (!fps) std::snprintf(text, sizeof text, "%s", speed);
    else {
        if (position) std::snprintf(coordinates, sizeof coordinates, "     X %.1f  Y %.1f  Z %.1f",
                                    position->x, position->y, position->z);
        std::snprintf(text, sizeof text, "%s%s%.0f fps  %.1f ms%s", speed, kmh ? "     " : "",
                      ms > 0.0f ? 1000.0f / ms : 0.0f, double(ms), coordinates);
    }
    if (text[0] == 0) return;
    ImFont* font = ImGui::GetFont();
    const float px = ImGui::GetFontSize() * 0.75f;
    const ImVec2 t = font->CalcTextSizeA(px, 1e9f, 0.0f, text), size = ImGui::GetIO().DisplaySize;
    const ImVec2 at(size.x - t.x - 10.0f, 8.0f);
    ImDrawList* d = ImGui::GetForegroundDrawList();
    d->AddText(font, px, ImVec2(at.x + 1.0f, at.y + 1.0f), IM_COL32(0, 0, 0, 170), text);
    d->AddText(font, px, at, IM_COL32(235, 235, 235, 220), text);
}

