// The in-game map (app only: ImGui and GL). M opens it while playing (the game pauses, the
// mouse is free); it shows the land (town::mapImage, built on threads when the game starts: the
// whole world coarse, the town's square fine over it) with the player as an arrow, the offered
// mission starts as dots in their series colours and a run's next point as a ring. Drag to pan,
// the wheel zooms round the cursor, out to the whole world (the other towns, the highways).
// mini() draws the land round the player inside the HUD's compass, turned with the camera.
#pragma once

#include "gl.hpp"
#include "hud.hpp"
#include "map_image.hpp"
#include "missions/director.hpp"

#include <imgui.h>

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <future>
#include <vector>

class MapView {
public:
    static constexpr int kSize = 2048;  // pixels a side: 8 m each in the town, 80 m in the world

    explicit MapView(const town::Plan& plan)
        : plan_(plan), half_{plan.bounds().mapHalf(), town::kMapHalf}, planHalf_(plan.bounds().half()),
          highways_(town::mapHighways(plan)) {}

    bool open() const { return open_; }
    // Opens on the player (about 2.5 km tall), or closes.
    void toggle(glm::dvec2 player, double height = 2500.0) {
        open_ = !open_;
        if (open_) centre_ = player, mpp_ = height / std::max(1.0f, ImGui::GetIO().DisplaySize.y);
    }

    // Draws the open map over everything; facing: the player's view direction (xz).
    void draw(glm::dvec2 player, glm::vec2 facing, const std::vector<missions::Blip>& blips) {
        if (!open_) return;
        upload();
        ImGuiIO& io = ImGui::GetIO();
        const ImVec2 size = io.DisplaySize;
        const glm::dvec2 mid(size.x * 0.5, size.y * 0.5);
        const auto screen = [&](glm::dvec2 w) { const glm::dvec2 s = mid + (w - centre_) / mpp_; return ImVec2(float(s.x), float(s.y)); };
        const auto world = [&](ImVec2 s) { return centre_ + (glm::dvec2(s.x, s.y) - mid) * mpp_; };
        // Zoom round the cursor; drag to pan.
        if (io.MouseWheel != 0.0f) {
            const glm::dvec2 under = world(io.MousePos);
            mpp_ = std::clamp(mpp_ * std::pow(0.8, double(io.MouseWheel)), 0.4, 2.0 * half_[0] / std::max(1.0f, size.y));
            centre_ += under - world(io.MousePos);
        }
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) centre_ -= glm::dvec2(io.MouseDelta.x, io.MouseDelta.y) * mpp_;
        const auto& harbours = plan_.harbours();
        if (!harbours.empty() && ImGui::IsKeyPressed(ImGuiKey_H, false)) {
            centre_ = harbours[nextHarbour_ % harbours.size()].gate();
            ++nextHarbour_;
            mpp_ = 1600.0 / std::max(1.0f, size.y);
        }
        centre_ = glm::clamp(centre_, -planHalf_, planHalf_);

        ImDrawList* dl = ImGui::GetForegroundDrawList();
        dl->AddRectFilled({0, 0}, size, IM_COL32(16, 40, 70, 255));
        for (int i = 0; i < 2; ++i) {  // the world, then the town's square over it (fading out
            // as it is shrunk past its detail, its thin roads too thin)
            const float alpha = i == 0 ? 1.0f : float(std::clamp((32.0 - mpp_) / 16.0, 0.0, 1.0));
            if (!layers_[i].tex || alpha <= 0.0f) continue;
            // The layer's square on the screen, clipped to it.
            const glm::dvec2 lo = glm::max(glm::dvec2(world({0, 0})), glm::dvec2(-half_[i]));
            const glm::dvec2 hi = glm::min(glm::dvec2(world(size)), glm::dvec2(half_[i]));
            if (lo.x >= hi.x || lo.y >= hi.y) continue;
            const glm::dvec2 a = town::mapPixel(lo, kSize, half_[i]) / double(kSize), b = town::mapPixel(hi, kSize, half_[i]) / double(kSize);
            dl->AddImage(ImTextureID(std::uintptr_t(layers_[i].tex.get())), screen(lo), screen(hi), {float(a.x), float(a.y)}, {float(b.x), float(b.y)},
                         IM_COL32(255, 255, 255, int(alpha * 255.0f)));
        }
        // The highways at their width, at least a few pixels (an outline, then the road).
        const float wide = 2.5f;
        for (int pass = 0; pass < 2; ++pass)
            for (const town::MapLine& l : highways_) {
                const ImVec2 a = screen(l.a), b = screen(l.b);
                if (std::max(a.x, b.x) < -50.0f || std::min(a.x, b.x) > size.x + 50.0f || std::max(a.y, b.y) < -50.0f || std::min(a.y, b.y) > size.y + 50.0f) continue;
                const float w = std::max(wide, float(l.width / mpp_)) + (pass == 0 ? 2.0f : 0.0f);
                const ImU32 c = pass == 0 ? IM_COL32(40, 20, 0, 150) : l.deck ? IM_COL32(255, 200, 64, 255) : IM_COL32(242, 128, 20, 255);
                dl->AddLine(a, b, c, w);
                if (w > 3.0f) dl->AddCircleFilled(b, w * 0.5f, c);
            }
        if (!layers_[0].tex && !layers_[1].tex) {
            dl->AddText({float(mid.x) - 40.0f, float(mid.y)}, IM_COL32(255, 255, 255, 230), "drawing the map...");
        }
        for (const missions::Blip& b : blips) {
            const ImVec2 p = screen(b.at);
            if (b.objective) {
                dl->AddCircle(p, 11.0f, IM_COL32(0, 0, 0, 220), 0, 6.0f);
                dl->AddCircle(p, 11.0f, hud::colourOf(b.colour), 0, 3.5f);
            } else {
                dl->AddCircleFilled(p, 8.0f, IM_COL32(0, 0, 0, 220));
                dl->AddCircleFilled(p, 6.0f, hud::colourOf(b.colour));
            }
        }
        for (const town::Harbour& harbour : harbours) {
            const ImVec2 p = screen(harbour.gate());
            if (p.x < 0 || p.y < 0 || p.x > size.x || p.y > size.y) continue;
            const char* label = harbour.terminal() ? "Cargo port" : "Marina";
            const ImVec2 text(p.x + 12.0f, p.y - ImGui::GetTextLineHeight() * .5f);
            const ImVec2 extent = ImGui::CalcTextSize(label);
            dl->AddCircleFilled(p, 8.0f, IM_COL32(0, 0, 0, 225));
            dl->AddCircleFilled(p, 5.0f, IM_COL32(109, 225, 233, 255));
            dl->AddRectFilled({text.x - 4.0f, text.y - 2.0f},
                              {text.x + extent.x + 4.0f, text.y + extent.y + 2.0f}, IM_COL32(15, 20, 28, 235), 4.0f);
            dl->AddText(text, IM_COL32(177, 245, 249, 255), label);
        }
        const float f = glm::length(facing);
        hud::arrow(dl, screen(player), f > 1e-4f ? facing / f : glm::vec2(0.0f, -1.0f), 13.0f, IM_COL32(255, 255, 255, 255));
        // A scale bar and the keys.
        const double decade = std::pow(10.0, std::floor(std::log10(mpp_ * 200.0)));  // 1, 2 or 5 of them
        const double metres = decade * (mpp_ * 200.0 >= 5.0 * decade ? 5.0 : mpp_ * 200.0 >= 2.0 * decade ? 2.0 : 1.0);
        const float px = float(metres / mpp_), y = size.y - 23.0f;
        const char* keys = harbours.empty() ? "M close   drag to pan   wheel to zoom" :
                                              "M close   drag to pan   wheel to zoom   H harbours";
        const float panelWidth = ImGui::CalcTextSize(keys).x + 38.0f;
        dl->AddRectFilled({16.0f, y - 49.0f}, {std::max(panelWidth, 120.0f + px), size.y - 4.0f}, IM_COL32(15, 15, 20, 190));
        dl->AddLine({26.0f, y}, {26.0f + px, y}, IM_COL32(255, 255, 255, 255), 3.0f);
        char text[64];
        std::snprintf(text, sizeof text, metres >= 1000.0 ? "%.0f km" : "%.0f m", metres >= 1000.0 ? metres / 1000.0 : metres);
        dl->AddText({34.0f + px, y - ImGui::GetTextLineHeight() * 0.5f}, IM_COL32(255, 255, 255, 255), text);
        dl->AddText({26.0f, y - 43.0f}, IM_COL32(220, 220, 220, 255), keys);
    }

    // The land within `range` m of the player as a disc of radius r pixels at c, the camera's
    // view (yaw) up: the town's fine layer while the disc lies in it, else the world's; the
    // highways over it, clipped to the disc.
    void mini(ImDrawList* dl, ImVec2 c, float r, glm::dvec2 player, float yaw, double range) {
        const bool fineArea = std::abs(player.x) + range < half_[1] && std::abs(player.y) + range < half_[1];
        // The large world map is generated on demand when opened. Ground navigation has
        // sampled streets and can use the town texture when it is available.
        if (fineArea) request(1);
        updateMiniRoads(player, range);
        const glm::dvec2 fwd(std::sin(yaw), -std::cos(yaw)), right(std::cos(yaw), std::sin(yaw));
        const auto world = [&](glm::dvec2 s) { return player + (right * s.x - fwd * s.y) * (range / r); };  // compass px -> world
        const auto screen = [&](glm::dvec2 w) {
            const glm::dvec2 d = (w - player) * (r / range);
            return ImVec2(c.x + float(glm::dot(d, right)), c.y - float(glm::dot(d, fwd)));
        };
        const bool fine = layers_[1].tex && fineArea;
        const int li = fine ? 1 : 0;
        if (layers_[li].tex) {
            constexpr int kN = 48;
            const auto uv = [&](glm::dvec2 s) {
                const glm::dvec2 t = town::mapPixel(world(s), kSize, half_[li]) / double(kSize);
                return ImVec2(float(t.x), float(t.y));
            };
            const ImU32 col = IM_COL32(157, 177, 191, 118);
            dl->PushTextureID(ImTextureID(std::uintptr_t(layers_[li].tex.get())));
            const unsigned base = dl->_VtxCurrentIdx;
            dl->PrimReserve(kN * 3, kN + 1);
            dl->PrimWriteVtx(c, uv({0.0, 0.0}), col);
            for (int i = 0; i < kN; ++i) {
                const double a = 6.283185307179586 * i / kN;
                const glm::dvec2 s(std::cos(a) * r, std::sin(a) * r);
                dl->PrimWriteVtx({c.x + float(s.x), c.y + float(s.y)}, uv(s), col);
            }
            for (int i = 0; i < kN; ++i) {
                dl->PrimWriteIdx(ImDrawIdx(base));
                dl->PrimWriteIdx(ImDrawIdx(base + 1 + unsigned(i)));
                dl->PrimWriteIdx(ImDrawIdx(base + 1 + unsigned((i + 1) % kN)));
            }
            dl->PopTextureID();
        }
        const auto line = [&](glm::dvec2 a, glm::dvec2 b, float width, ImU32 colour) {
            const glm::dvec2 d = b - a, f = a - player;
            const double a2 = glm::dot(d, d);
            if (a2 < 1e-6) return;
            const double dot = glm::dot(f, d), radius = range * (1.0 - 2.0 / r);
            const double disc = dot * dot - a2 * (glm::dot(f, f) - radius * radius);
            if (disc <= 0.0) return;
            const double root = std::sqrt(disc);
            const double t0 = std::max(0.0, (-dot - root) / a2), t1 = std::min(1.0, (-dot + root) / a2);
            if (t0 >= t1) return;
            dl->AddLine(screen(a + d * t0), screen(a + d * t1), colour, width);
        };
        if (range <= kStreetRange)
            for (int pass = 0; pass < 2; ++pass)
                for (const MiniRoad& road : miniRoads_.segments)
                    if (road.major == bool(pass))
                        line(road.a, road.b, road.major ? 2.5f : 1.4f,
                             road.major ? IM_COL32(241, 220, 168, 255) : IM_COL32(173, 191, 206, 230));
        for (const town::MapLine& l : highways_)
            line(l.a, l.b, std::clamp(float(l.width * r / range), 2.1f, 4.0f),
                 l.deck ? IM_COL32(255, 206, 91, 255) : IM_COL32(246, 145, 56, 255));

        const auto landmark = [&](glm::dvec2 at, ImU32 colour) {
            if (glm::distance(at, player) > range * (1.0 - 7.0 / r)) return;
            const ImVec2 p = screen(at);
            dl->AddCircleFilled(p, 6.0f, IM_COL32(15, 23, 30, 250));
            dl->AddQuadFilled({p.x, p.y - 4.5f}, {p.x + 4.5f, p.y},
                              {p.x, p.y + 4.5f}, {p.x - 4.5f, p.y}, colour);
        };
        for (const auto& harbour : plan_.harbours()) landmark(harbour.gate(), IM_COL32(109, 225, 233, 255));
        for (const auto& field : plan_.airfields()) landmark(field.gate(), IM_COL32(168, 168, 255, 255));
    }

private:
    struct Layer {
        std::future<std::vector<std::uint8_t>> pending;
        gl::Texture tex;
    };
    const town::Plan& plan_;
    const double half_[2];
    const glm::dvec2 planHalf_;

    static constexpr double kStreetRange = 880.0;
    struct MiniRoad {
        glm::dvec2 a, b;
        bool major;
    };
    struct MiniRoads {
        glm::dvec2 centre{1e9};
        double range = 0.0;
        std::vector<MiniRoad> segments;
    };
    MiniRoads miniRoads_;
    std::future<MiniRoads> miniPending_;

    void updateMiniRoads(glm::dvec2 player, double range) {
        if (miniPending_.valid() && miniPending_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
            miniRoads_ = miniPending_.get();
        if (range > kStreetRange || miniPending_.valid() ||
            glm::distance(player, miniRoads_.centre) + range < miniRoads_.range - 65.0) return;
        miniPending_ = std::async(std::launch::async, [plan = &plan_, player, padding = range + 180.0] {
            MiniRoads result{player, padding, {}};
            const auto view = plan->roadsNear(player - padding, player + padding);
            for (const auto& ref : view.roads) {
                const auto& road = *ref.road;
                if (road.kind == town::RoadKind::Highway) continue;
                for (std::size_t i = 1; i < road.pts.size(); ++i) {
                    const auto a = road.pts[i - 1], b = road.pts[i];
                    if (glm::any(glm::greaterThan(glm::min(a, b), player + padding)) ||
                        glm::any(glm::lessThan(glm::max(a, b), player - padding))) continue;
                    result.segments.push_back({a, b, road.kind != town::RoadKind::Street});
                }
            }
            return result;
        });
    }

    void request(int i) {
        Layer& layer = layers_[i];
        if (!layer.tex && !layer.pending.valid())
            layer.pending = std::async(std::launch::async, [plan = &plan_, half = half_[i]] {
                return town::mapImage(*plan, kSize, half);
            });
        upload(layer);
    }
    void upload() {
        request(0);
        request(1);
    }
    static void upload(Layer& l) {
        if (l.tex || !l.pending.valid() || l.pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        const std::vector<std::uint8_t> rgba = l.pending.get();
        GLuint id = 0;
        glCreateTextures(GL_TEXTURE_2D, 1, &id);
        l.tex = gl::Texture(id);
        glTextureStorage2D(id, 1 + int(std::log2(double(kSize))), GL_RGBA8, kSize, kSize);
        glTextureSubImage2D(id, 0, 0, 0, kSize, kSize, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        glGenerateTextureMipmap(id);
        glTextureParameteri(id, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTextureParameteri(id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTextureParameteri(id, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(id, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    Layer layers_[2];
    std::size_t nextHarbour_ = 0;
    std::vector<town::MapLine> highways_;
    bool open_ = false;
    glm::dvec2 centre_{0.0};
    double mpp_ = 4.0;  // metres per screen pixel
};
