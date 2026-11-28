// The ImGui overlay (app only): frame-time graph, camera, streaming and draw stats, debug
// switches and the controls.
#pragma once

#include "camera.hpp"
#include "gl.hpp"
#include "renderer.hpp"
#include "world.hpp"

#include <imgui.h>

// Frame-time history for the overlay graph.
struct FrameStats {
    static constexpr int kCount = 240;
    float ms[kCount] = {};
    int next = 0;
    void add(float v) {
        ms[next] = v;
        next = (next + 1) % kCount;
    }
};

// A small cross in the middle of the screen (aiming).
inline void drawCrosshair() {
    ImDrawList* d = ImGui::GetForegroundDrawList();
    const ImVec2 c(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y * 0.5f);
    for (const ImU32 col : {IM_COL32(0, 0, 0, 160), IM_COL32(255, 255, 255, 230)}) {
        const float w = col == IM_COL32(0, 0, 0, 160) ? 3.0f : 1.5f;
        d->AddLine({c.x - 9, c.y}, {c.x - 3, c.y}, col, w), d->AddLine({c.x + 3, c.y}, {c.x + 9, c.y}, col, w);
        d->AddLine({c.x, c.y - 9}, {c.x, c.y - 3}, col, w), d->AddLine({c.x, c.y + 3}, {c.x, c.y + 9}, col, w);
    }
}

inline void drawOverlay(const FrameStats& stats, const Camera& cam, const char* mode,
                        const World::Stats& ws, const Renderer::Stats& rs, bool& lodTint,
                        unsigned& debugOff) {
    ImGui::SetNextWindowPos({10, 10});
    ImGui::SetNextWindowBgAlpha(0.4f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
                                   ImGuiWindowFlags_AlwaysAutoResize |
                                   ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
    if (ImGui::Begin("overlay", nullptr, flags)) {
        const ImGuiIO& io = ImGui::GetIO();
        ImGui::TextUnformatted(gl::rendererName());
        ImGui::Text("%.2f ms  (%.0f fps)", 1000.0f / io.Framerate, io.Framerate);
        ImGui::PlotLines("##ms", stats.ms, FrameStats::kCount, stats.next, "frame ms", 0.0f,
                         33.3f, {240, 50});
        ImGui::Text("%s  x%.2f  pos %.1f %.1f %.1f", mode, cam.speedScale,
                    cam.pos.x, cam.pos.y, cam.pos.z);
        ImGui::Text("cells L0 %d  L1 %d  L2 %d  pending %d  %.0f MB", ws.resident[0],
                    ws.resident[1], ws.resident[2], ws.pending, double(ws.bytes) / (1 << 20));
        ImGui::Text("drawn %d / %d meshes  %.2f Mtri  %lld plants", rs.meshes[0], rs.total,
                    double(rs.triangles[0]) * 1e-6, rs.plants[0]);
        ImGui::Text("shadow casters %d + %d  %.2f Mtri", rs.meshes[1], rs.meshes[2],
                    double(rs.triangles[1] + rs.triangles[2]) * 1e-6);
        ImGui::Checkbox("tint by LOD", &lodTint);
        ImGui::TextDisabled("debug: turn off");
        ImGui::CheckboxFlags("shadows", &debugOff, Renderer::kNoShadows);
        ImGui::SameLine();
        ImGui::CheckboxFlags("mullions", &debugOff, Renderer::kNoMullions);
        ImGui::CheckboxFlags("interior", &debugOff, Renderer::kNoInterior);
        ImGui::SameLine();
        ImGui::CheckboxFlags("painted", &debugOff, Renderer::kNoPainted);
        ImGui::TextDisabled("click: look (Esc frees)  WASD Q/E Shift Ctrl");
        ImGui::TextDisabled("wheel: speed  Tab: play / fly  F5: shaders");
        ImGui::TextDisabled("play: Space jump  Shift sprint  Ctrl walk");
        ImGui::TextDisabled("F draw  right click aim on/off, left fire  E car");
    }
    ImGui::End();
}
