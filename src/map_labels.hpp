#pragma once

#include <imgui.h>

#include <algorithm>
#include <string>
#include <vector>

// Give the symbols their space first, then fit the highest-priority text
// on either side. A crowded marker can still be identified on hover.
class MapLabels {
public:
    explicit MapLabels(double scale) : scale_(scale) {}

    void add(ImVec2 point, const char* text, ImU32 colour, double threshold, bool military = false) {
        occupied_.push_back({{point.x - 9, point.y - 10}, {point.x + 9, point.y + 10}});
        const auto mouse = ImGui::GetIO().MousePos;
        const float dx = mouse.x - point.x, dy = mouse.y - point.y;
        const bool hover = dx * dx + dy * dy < 100.0f;
        if (scale_ <= threshold || hover)
            labels_.push_back({point, text, colour, hover ? 2 : int(military)});
    }

    void draw(ImDrawList* dl, ImVec2 size) {
        std::stable_sort(labels_.begin(), labels_.end(), [](const auto& a, const auto& b) {
            return a.priority > b.priority;
        });
        for (const auto& label : labels_) {
            const auto p = label.point;
            const auto extent = ImGui::CalcTextSize(label.text.c_str());
            const float w = extent.x + 8.0f, h = extent.y + 4.0f;
            for (const auto offset : {ImVec2(11, -h / 2), ImVec2(-11 - w, -h / 2),
                                      ImVec2(-w / 2, 13), ImVec2(-w / 2, -15 - h)}) {
                const ImVec2 a(p.x + offset.x, p.y + offset.y), b(a.x + w, a.y + h);
                if (a.x < 0 || a.y < 0 || b.x > size.x || b.y > size.y) continue;
                if (std::any_of(occupied_.begin(), occupied_.end(), [&](const Rect& r) {
                    return a.x < r.hi.x + 1 && b.x > r.lo.x - 1 && a.y < r.hi.y + 1 && b.y > r.lo.y - 1;
                })) continue;
                occupied_.push_back({a, b});
                dl->AddRectFilled(a, b, IM_COL32(15, 20, 28, 235), 4.0f);
                dl->AddText({a.x + 4, a.y + 2}, label.colour, label.text.c_str());
                break;
            }
        }
    }

private:
    struct Rect { ImVec2 lo, hi; };
    struct Label { ImVec2 point; std::string text; ImU32 colour; int priority; };
    double scale_;
    std::vector<Rect> occupied_;
    std::vector<Label> labels_;
};
