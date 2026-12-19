                                                                                           
                                                                                                
                                                                                               
                                                                                                
                                                                                            
                                                                                           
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
    static constexpr int kSize = 2048;                                                           

    explicit MapView(const town::Plan& plan)
        : plan_(plan), half_{plan.bounds().mapHalf(), town::kMapHalf}, planHalf_(plan.bounds().half()),
          highways_(town::mapHighways(plan)) {
        if (!plan.metro().metros().empty()) {
            const auto& metro = plan.metro().metros().front();
            origins_[2] = metro.centre;
            half_[2] = metro.radius * 2.4;
        }
    }

    bool open() const { return open_; }
    bool captureReady() const {
        if (!open_) return false;
        const ImVec2 size = ImGui::GetIO().DisplaySize;
        const glm::dvec2 half = glm::dvec2(size.x, size.y) * (.5 * mpp_);
        const bool backdrop = metroCovers(half) ? bool(layers_[2].tex) : bool(layers_[0].tex);
        return backdrop && (std::max(half.x, half.y) > kMapStreetHalf ||
               (glm::all(glm::greaterThanEqual(centre_ - half, localRoads_.lo)) &&
                glm::all(glm::lessThanEqual(centre_ + half, localRoads_.hi))));
    }
                                                          
    void toggle(glm::dvec2 player, double height = 2500.0) {
        open_ = !open_;
        if (open_) {
            centre_ = player;
            if (mpp_ == 0.0) mpp_ = height / std::max(1.0f, ImGui::GetIO().DisplaySize.y);
        }
    }

                                                                                    
    void draw(glm::dvec2 player, glm::vec2 facing, const std::vector<missions::Blip>& blips, double compassRange) {
        if (!open_) return;
        ImGuiIO& io = ImGui::GetIO();
        const ImVec2 size = io.DisplaySize;
        const glm::dvec2 mid(size.x * 0.5, size.y * 0.5);
        const auto screen = [&](glm::dvec2 w) { const glm::dvec2 s = mid + (w - centre_) / mpp_; return ImVec2(float(s.x), float(s.y)); };
        const auto world = [&](ImVec2 s) { return centre_ + (glm::dvec2(s.x, s.y) - mid) * mpp_; };
                                              
        if (io.MouseWheel != 0.0f) {
            const glm::dvec2 under = world(io.MousePos);
            mpp_ = std::clamp(mpp_ * std::pow(0.8, double(io.MouseWheel)), 0.4, 2.0 * half_[0] / std::max(1.0f, size.y));
            centre_ += under - world(io.MousePos);
        }
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) centre_ -= glm::dvec2(io.MouseDelta.x, io.MouseDelta.y) * mpp_;
        const auto& harbours = plan_.harbours();
        const auto& airfields = plan_.airfields();
        const bool airports = std::any_of(airfields.begin(), airfields.end(), [](const auto& a) { return !a.military; });
        if (!harbours.empty() && ImGui::IsKeyPressed(ImGuiKey_H, false)) {
            centre_ = harbours[nextHarbour_ % harbours.size()].gate();
            ++nextHarbour_;
            mpp_ = 1600.0 / std::max(1.0f, size.y);
        }
        if (airports && ImGui::IsKeyPressed(ImGuiKey_A, false)) {
            while (airfields[nextAirport_].military) nextAirport_ = (nextAirport_ + 1) % airfields.size();
            centre_ = airfields[nextAirport_].centre;
            nextAirport_ = (nextAirport_ + 1) % airfields.size();
            mpp_ = 1800.0 / std::max(1.0f, size.y);
        }
        const auto& metros = plan_.metro().metros();
        if (!metros.empty() && ImGui::IsKeyPressed(ImGuiKey_C, false)) {
            centre_ = metros.front().centre;
            mpp_ = metros.front().radius * 1.75 / std::max(1.0f, size.y);
        }
        centre_ = glm::clamp(centre_, -planHalf_, planHalf_);

        const glm::dvec2 viewHalf = mid * mpp_;
        const bool useMetro = half_[2] > 0.0 && glm::all(glm::lessThan(glm::abs(centre_ - origins_[2]), viewHalf + half_[2]));
        if (useMetro) request(2);
        if (!metroCovers(viewHalf)) request(0);
        if (std::max(viewHalf.x, viewHalf.y) <= half_[1] && !metroCovers(viewHalf)) request(1);
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        dl->AddRectFilled({0, 0}, size, IM_COL32(16, 40, 70, 255));
        for (int i = 0; i < 3; ++i) {                                                      
                                                                        
            const float alpha = i == 1 ? float(std::clamp((32.0 - mpp_) / 16.0, 0.0, 1.0)) : 1.0f;
            if (!layers_[i].tex || alpha <= 0.0f) continue;
                                                               
            const glm::dvec2 lo = glm::max(glm::dvec2(world({0, 0})), origins_[i] - half_[i]);
            const glm::dvec2 hi = glm::min(glm::dvec2(world(size)), origins_[i] + half_[i]);
            if (lo.x >= hi.x || lo.y >= hi.y) continue;
            const glm::dvec2 a = town::mapPixel(lo - origins_[i], kSize, half_[i]) / double(kSize), b = town::mapPixel(hi - origins_[i], kSize, half_[i]) / double(kSize);
            dl->AddImage(ImTextureID(std::uintptr_t(layers_[i].tex.get())), screen(lo), screen(hi), {float(a.x), float(a.y)}, {float(b.x), float(b.y)},
                         IM_COL32(255, 255, 255, int(alpha * 255.0f)));
        }
                                                                                          
        const bool localView = std::max(viewHalf.x, viewHalf.y) <= kMapStreetHalf;
        if (localView || compassRange <= kStreetRange) {
            updateRoads(localView ? centre_ : player, localView ? viewHalf : glm::dvec2(compassRange));
            const glm::dvec2 lo = centre_ - viewHalf, hi = centre_ + viewHalf;
            for (int pass = 0; pass < 2; ++pass)
                for (const LocalRoad& road : localRoads_.segments)
                    if (road.major == bool(pass) && intersects(road.a, road.b, lo, hi))
                        dl->AddLine(screen(road.a), screen(road.b), roadColour(road.major), roadWidth(road.major));
        }

                                                                                          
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
                                                                                    
        for (const auto& field : airfields) {
            const ImVec2 a = screen(field.at(-field.length * 0.5, 0.0));
            const ImVec2 b = screen(field.at(field.length * 0.5, 0.0));
            const float width = std::max(2.0f, float(field.width / mpp_));
            dl->AddLine(a, b, IM_COL32(23, 27, 35, 255), width + 2.0f);
            dl->AddLine(a, b, IM_COL32(183, 190, 197, 255), width);
        }
        if (!layers_[0].tex && !layers_[1].tex && (!useMetro || !layers_[2].tex)) {
            dl->AddText({float(mid.x) - 40.0f, float(mid.y)}, IM_COL32(255, 255, 255, 230), "drawing the map...");
        }
        for (const missions::Blip& b : blips) {
            if (b.airbase || (!b.objective && glm::distance(b.at, player) > kLandmarkRange)) continue;
            const ImVec2 p = screen(b.at);
            if (b.objective) {
                dl->AddCircle(p, 11.0f, IM_COL32(0, 0, 0, 220), 0, 6.0f);
                dl->AddCircle(p, 11.0f, hud::colourOf(b.colour), 0, 3.5f);
            } else {
                dl->AddCircleFilled(p, 8.0f, IM_COL32(0, 0, 0, 220));
                dl->AddCircleFilled(p, 6.0f, hud::colourOf(b.colour));
            }
        }
        const auto labelLandmark = [&](glm::dvec2 at, const char* label, ImU32 colour, bool triangle = false) {
            if (glm::distance(at, player) > kLandmarkRange) return;
            const ImVec2 p = screen(at);
            if (p.x < 0 || p.y < 0 || p.x > size.x || p.y > size.y) return;
            if (triangle) hud::arrow(dl, p, {0.0f, -1.0f}, 8.5f, colour);
            else landmark(dl, p, colour);
            const ImVec2 extent = ImGui::CalcTextSize(label);
            const float x = p.x + 12.0f + extent.x + 4.0f <= size.x ? p.x + 12.0f : p.x - extent.x - 12.0f;
            const ImVec2 text(x, std::clamp(p.y - extent.y * 0.5f, 0.0f, std::max(0.0f, size.y - extent.y)));
            dl->AddRectFilled({text.x - 4.0f, text.y - 2.0f},
                              {text.x + extent.x + 4.0f, text.y + extent.y + 2.0f}, IM_COL32(15, 20, 28, 235), 4.0f);
            dl->AddText(text, colour, label);
        };
        for (const town::Harbour& harbour : harbours)
            labelLandmark(harbour.gate(), harbour.terminal() ? "Cargo port" : "Marina", IM_COL32(109, 225, 233, 255));
        for (const auto& field : airfields) {
            const auto p = field.gate();
            if (field.military) labelLandmark(p, "Military airport", hud::colourOf(hud::kAirbaseBlack), true);
            else if (glm::distance(p, player) <= kLandmarkRange) airportMarker(dl, screen(p));
        }
        const float f = glm::length(facing);
        hud::arrow(dl, screen(player), f > 1e-4f ? facing / f : glm::vec2(0.0f, -1.0f), 13.0f, IM_COL32(255, 255, 255, 255));
                                    
        const double decade = std::pow(10.0, std::floor(std::log10(mpp_ * 200.0)));                      
        const double metres = decade * (mpp_ * 200.0 >= 5.0 * decade ? 5.0 : mpp_ * 200.0 >= 2.0 * decade ? 2.0 : 1.0);
        const float px = float(metres / mpp_), y = size.y - 23.0f;
        char keys[128];
        std::snprintf(keys, sizeof keys, "M close   drag to pan   zoom with wheel%s%s%s",
                      harbours.empty() ? "" : "   H harbours", airports ? "   A airports" : "",
                      metros.empty() ? "" : "   C megacity");
        const float panelWidth = ImGui::CalcTextSize(keys).x + 38.0f;
        dl->AddRectFilled({16.0f, y - 49.0f}, {std::max(panelWidth, 120.0f + px), size.y - 4.0f}, IM_COL32(15, 15, 20, 190));
        dl->AddLine({26.0f, y}, {26.0f + px, y}, IM_COL32(255, 255, 255, 255), 3.0f);
        char text[64];
        std::snprintf(text, sizeof text, metres >= 1000.0 ? "%.0f km" : "%.0f m", metres >= 1000.0 ? metres / 1000.0 : metres);
        dl->AddText({34.0f + px, y - ImGui::GetTextLineHeight() * 0.5f}, IM_COL32(255, 255, 255, 255), text);
        dl->AddText({26.0f, y - 43.0f}, IM_COL32(220, 220, 220, 255), keys);
    }

                                                                                              
                                                                                            
                                             
    void mini(ImDrawList* dl, ImVec2 c, float r, glm::dvec2 player, float yaw, double range) {
        const bool fineArea = std::abs(player.x) + range < half_[1] && std::abs(player.y) + range < half_[1];
                                                                                        
                                                                             
        request(fineArea ? 1 : 0);
        if (range <= kStreetRange) updateRoads(player, glm::dvec2(range));
        const glm::dvec2 fwd(std::sin(yaw), -std::cos(yaw)), right(std::cos(yaw), std::sin(yaw));
        const auto world = [&](glm::dvec2 s) { return player + (right * s.x - fwd * s.y) * (range / r); };                        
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
                for (const LocalRoad& road : localRoads_.segments)
                    if (road.major == bool(pass))
                        line(road.a, road.b, roadWidth(road.major), roadColour(road.major));
        for (const town::MapLine& l : highways_)
            line(l.a, l.b, std::clamp(float(l.width * r / range), 2.1f, 4.0f),
                 l.deck ? IM_COL32(255, 206, 91, 255) : IM_COL32(246, 145, 56, 255));

        const auto mark = [&](glm::dvec2 at, ImU32 colour) {
            if (glm::distance(at, player) <= range * (1.0 - 7.0 / r))
                landmark(dl, screen(at), colour);
        };
        for (const auto& harbour : plan_.harbours()) mark(harbour.gate(), IM_COL32(109, 225, 233, 255));
        const double edge = range * (1.0 - 8.0 / r);
        double nearest = kLandmarkRange;
        glm::dvec2 direction{};
        for (const auto& field : plan_.airfields()) {
            if (field.military) continue;
            const auto delta = field.gate() - player;
            const double distance = glm::length(delta);
            if (distance <= edge) airportMarker(dl, screen(field.gate()));
            if (distance < nearest) { nearest = distance; direction = delta; }
        }
        if (nearest > edge && nearest < kLandmarkRange)
            airportMarker(dl, screen(player + direction * (edge / nearest)));
    }

private:
    struct Layer {
        std::future<std::vector<std::uint8_t>> pending;
        gl::Texture tex;
    };
    const town::Plan& plan_;
    double half_[3];
    glm::dvec2 origins_[3]{{0, 0}, {0, 0}, {0, 0}};
    bool metroCovers(glm::dvec2 viewHalf) const {
        return half_[2] > 0.0 && glm::all(glm::lessThanEqual(glm::abs(centre_ - origins_[2]) + viewHalf, glm::dvec2(half_[2])));
    }
    const glm::dvec2 planHalf_;

    static constexpr double kLandmarkRange = 100000.0;
    static constexpr double kStreetRange = 880.0;
    static constexpr double kMapStreetHalf = 3000.0;
    static void airportMarker(ImDrawList* dl, ImVec2 p) {
        hud::arrow(dl, p, {0.0f, -1.0f}, 8.0f, IM_COL32(96, 188, 255, 255));
    }

    static bool intersects(glm::dvec2 a, glm::dvec2 b, glm::dvec2 lo, glm::dvec2 hi) {
        return glm::all(glm::lessThanEqual(glm::min(a, b), hi)) &&
               glm::all(glm::greaterThanEqual(glm::max(a, b), lo));
    }
    static float roadWidth(bool major) { return major ? 2.5f : 1.4f; }
    static ImU32 roadColour(bool major) {
        return major ? IM_COL32(241, 220, 168, 255) : IM_COL32(173, 191, 206, 230);
    }
    static void landmark(ImDrawList* dl, ImVec2 p, ImU32 colour) {
        dl->AddCircleFilled(p, 6.0f, IM_COL32(15, 23, 30, 250));
        dl->AddQuadFilled({p.x, p.y - 4.5f}, {p.x + 4.5f, p.y},
                          {p.x, p.y + 4.5f}, {p.x - 4.5f, p.y}, colour);
    }

    struct LocalRoad {
        glm::dvec2 a, b;
        bool major;
    };
    struct LocalRoads {
        glm::dvec2 lo{1e9}, hi{-1e9};
        std::vector<LocalRoad> segments;
    };
    LocalRoads localRoads_;
    std::future<LocalRoads> roadsPending_;

    void updateRoads(glm::dvec2 centre, glm::dvec2 half) {
        if (roadsPending_.valid() && roadsPending_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
            localRoads_ = roadsPending_.get();
        const glm::dvec2 lo = centre - half, hi = centre + half;
        if (roadsPending_.valid() ||
            (glm::all(glm::greaterThanEqual(lo, localRoads_.lo + 65.0)) &&
             glm::all(glm::lessThanEqual(hi, localRoads_.hi - 65.0)))) return;
        roadsPending_ = std::async(std::launch::async, [plan = &plan_, lo = lo - 180.0, hi = hi + 180.0] {
            LocalRoads result{lo, hi, {}};
            const auto view = plan->roadsNear(lo, hi);
            for (const auto& ref : view.roads) {
                const auto& road = *ref.road;
                if (road.kind == town::RoadKind::Highway) continue;
                for (std::size_t i = 1; i < road.pts.size(); ++i) {
                    const auto a = road.pts[i - 1], b = road.pts[i];
                    if (intersects(a, b, lo, hi))
                        result.segments.push_back({a, b, road.kind != town::RoadKind::Street});
                }
            }
            return result;
        });
    }

    void request(int i) {
        Layer& layer = layers_[i];
        const int size = i == 0 ? 2048 : i == 1 ? 4096 : 8192;
        if (!layer.tex && !layer.pending.valid())
            layer.pending = std::async(std::launch::async, [plan = &plan_, half = half_[i], origin = origins_[i], size] {
                return town::mapImage(*plan, size, half, origin);
            });
        upload(layer, size);
    }
    static void upload(Layer& l, int size) {
        if (l.tex || !l.pending.valid() || l.pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        const std::vector<std::uint8_t> rgba = l.pending.get();
        GLuint id = 0;
        glCreateTextures(GL_TEXTURE_2D, 1, &id);
        l.tex = gl::Texture(id);
        glTextureStorage2D(id, 1 + int(std::log2(double(size))), GL_RGBA8, size, size);
        glTextureSubImage2D(id, 0, 0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        glGenerateTextureMipmap(id);
        glTextureParameteri(id, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTextureParameteri(id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTextureParameteri(id, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(id, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    Layer layers_[3];
    std::size_t nextHarbour_ = 0, nextAirport_ = 0;
    std::vector<town::MapLine> highways_;
    bool open_ = false;
    glm::dvec2 centre_{0.0};
    double mpp_ = 0.0;
};
