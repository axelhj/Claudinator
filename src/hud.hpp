                                                                                              
                                                                                              
                                                                                            
                                                                
#pragma once

#include "camera.hpp"
#include "gen/aircraft.hpp"
#include "weapons.hpp"
#include "police/record.hpp"
#include "report_marker.hpp"
#include "missions/director.hpp"

#include <imgui.h>

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

namespace hud {

inline constexpr glm::vec3 kAirbaseBlack{0.0f};

inline ImU32 colourOf(glm::vec3 c, float a = 1.0f) {
    return ImGui::ColorConvertFloat4ToU32({c.r, c.g, c.b, a});
}

                                                                     
inline void arrow(ImDrawList* dl, ImVec2 p, glm::vec2 d, float s, ImU32 fill,
                  ImU32 outline = IM_COL32(0, 0, 0, 200)) {
    const glm::vec2 n(-d.y, d.x);
    const auto at = [&](glm::vec2 q) { return ImVec2(p.x + q.x, p.y + q.y); };
    dl->AddTriangleFilled(at(d * s), at(-d * s * 0.5f + n * s * 0.6f), at(-d * s * 0.5f - n * s * 0.6f), fill);
    dl->AddTriangle(at(d * s), at(-d * s * 0.5f + n * s * 0.6f), at(-d * s * 0.5f - n * s * 0.6f),
                    outline, 1.5f);
}

                                                                                           
inline void drawPin(ImDrawList* dl, ImVec2 p, float scale, ImU32 colour) {
    ImVec2 points[12];
    int i = 0;
    for (const ImVec2 axis : {ImVec2(1, 0), ImVec2(0, 1), ImVec2(-1, 0), ImVec2(0, -1)}) {
        const auto corner = [&](float along, float across) {
            return ImVec2(p.x + scale * (axis.x * along - axis.y * across),
                          p.y + scale * (axis.y * along + axis.x * across));
        };
        points[i++] = corner(1.0f, -1.0f);
        points[i++] = corner(6.0f, -2.35f);
        points[i++] = corner(6.0f, 2.35f);
    }
    dl->AddConcavePolyFilled(points, 12, colour);
    dl->AddPolyline(points, 12, IM_COL32(58, 21, 86, 255), ImDrawFlags_Closed, 1.0f);
}

inline void militaryMarker(ImDrawList* dl, ImVec2 p, float radius) {
    arrow(dl, p, {0.0f, -1.0f}, radius, colourOf(kAirbaseBlack), IM_COL32(221, 227, 231, 218));
}

inline void offer(glm::vec3 colour, bool seated) {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const float y = size.y * 0.8f;
    dl->AddRectFilled({0.0f, y}, {size.x * 0.42f, y + 10.0f}, colourOf(colour));
    dl->AddRectFilled({0.0f, y + 10.0f}, {size.x * 0.34f, y + 46.0f}, IM_COL32(15, 15, 20, 200));
    ImFont* font = ImGui::GetFont();
    const float px = ImGui::GetFontSize() * 1.6f;
    dl->AddText(font, px, {24.0f, y + 16.0f}, IM_COL32(255, 255, 255, 240), seated ? "F  take the job" : "Return in a vehicle");
}

                                                                            
inline void outcome(const missions::Outcome& o, glm::vec3 colour) {
    if (o.id < 0 || o.age > 4.0f) return;
    using missions::Fail;
    const bool passed = o.state == missions::State::Passed;
    const char* why = o.fail == Fail::Time ? "out of time" : o.fail == Fail::Wrecked ? "the car is wrecked"
                    : o.fail == Fail::Caught ? "caught" : o.fail == Fail::LeftVehicle ? "left the vehicle"
                    : o.fail == Fail::Quit ? "given up" : o.fail == Fail::BlewUp ? "the car blew up"
                    : o.fail == Fail::Died ? "you died" : "";
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    ImFont* font = ImGui::GetFont();
    const float alpha = std::min(1.0f, (4.0f - o.age) / 0.5f);
    const auto centred = [&](const char* text, float px, float y, ImU32 c) {
        const ImVec2 ts = font->CalcTextSizeA(px, 1e9f, 0.0f, text);
        dl->AddText(font, px, {size.x * 0.5f - ts.x * 0.5f + 2.0f, y + 2.0f}, IM_COL32(0, 0, 0, int(180 * alpha)), text);
        dl->AddText(font, px, {size.x * 0.5f - ts.x * 0.5f, y}, c, text);
    };
    const float px = ImGui::GetFontSize() * 3.0f;
    centred(passed ? "MISSION PASSED" : "MISSION FAILED", px, size.y * 0.3f,
            passed ? colourOf(colour, alpha) : IM_COL32(230, 60, 50, int(255 * alpha)));
    if (*why) centred(why, px * 0.5f, size.y * 0.3f + px * 1.1f, IM_COL32(255, 255, 255, int(230 * alpha)));
}

                                                                                               
inline void parachute(const char* hint,double height,float airspeedKmh) {
    auto* list=ImGui::GetForegroundDrawList();
    const auto size=ImGui::GetIO().DisplaySize;
    char line[116];
    std::snprintf(line,sizeof line,"%.0f m    Airspeed %.0f km/h    %s",height,airspeedKmh,hint);
    const auto span=ImGui::CalcTextSize(line);
    const ImVec2 p((size.x-span.x)*.5f,size.y-52.f);
    list->AddRectFilled({p.x-12,p.y-7},{p.x+span.x+12,p.y+span.y+7},IM_COL32(10,18,24,186),5.f);
    list->AddText(p,IM_COL32(255,255,255,248),line);
}

inline float instrumentsTop() { return 49.f+ImGui::GetTextLineHeight(); }

inline void wanted(const police::Record& record,bool tracking) {
    const auto& w=record.wanted();
    const bool witness=!record.history().pending.empty(),alert=!record.history().active.empty();
    auto* list=ImGui::GetForegroundDrawList();
    const float right=ImGui::GetIO().DisplaySize.x-24.f;
    const float bottom=instrumentsTop()-6.f;
    const float y=bottom-ImGui::GetTextLineHeight()-6.f;
    char status[24],distance[32];
    std::snprintf(status,sizeof status,"%d%s",w.level,tracking ? " *" : "");
    if (w.radius>=10'000.) std::snprintf(distance,sizeof distance,"%.1f km",w.radius/1000.);
    else std::snprintf(distance,sizeof distance,"%.0f m",std::ceil(w.radius));
    const float px=ImGui::GetFontSize()*.75f;
    const auto width=ImGui::GetFont()->CalcTextSizeA(px,1.e6f,0.f,distance).x;
    const float step=ImGui::GetTextLineHeight()+2.f;
    const float left=right-width-ImGui::CalcTextSize(status).x-32.f-step*(int(witness)+int(alert));
    const auto accent=tracking ? IM_COL32(255,172,111,255) : w.level ? IM_COL32(116,197,255,255) :
                             IM_COL32(188,201,211,235);
    list->AddRectFilled({left,y-6.f},{right,bottom},IM_COL32(14,24,34,(witness || alert) ? 218 : 148),4.f);
    float x=left+10.f;
    const auto mark=[&](ImU32 colour) {
        plus(list,{x+step*.4f,y+ImGui::GetTextLineHeight()*.5f},ImGui::GetTextLineHeight(),colour);
        x+=step;
    };
    if (witness) mark(kWitness);
    if (alert) mark(kAlert);
    list->AddText({x,y},accent,status);
    const float baseline=y+(ImGui::GetTextLineHeight()-px)*.65f;
    list->AddText(ImGui::GetFont(),px,{right-width-10.f,baseline},IM_COL32(240,245,250,242),distance);
}

inline float flight(float kmh, float height, float throttle, float gear, bool hold, bool parachute) {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    char text[160];
    std::snprintf(text, sizeof text, "%5.0f km/h\n%5.0f m up\n%s %3.0f %%\n%s", kmh, height,
                  gear < 0.0f ? "collective" : throttle < 0.0f ? "reverse" : "throttle", std::abs(throttle) * 100.0f,
                  gear < 0.0f ? (hold ? "H   HOLD ON" : "H   HOLD OFF") :
                  gear > 0.99f ? "gear down" : gear < 0.01f ? "gear up" : "gear moving");
    const bool autopilot=gear>=0.f && hold;
    const ImVec2 a(size.x - 190.0f, instrumentsTop());
    const float bottom=a.y+(autopilot ? 5.f : 4.f)*ImGui::GetTextLineHeight()+12.f;
    dl->AddRectFilled(a,{size.x-24.f,bottom},IM_COL32(15,15,20,170));
    dl->AddText({a.x + 8.0f, a.y + 6.0f}, IM_COL32(255, 255, 255, 235), text);
    const float x=size.x-43.f, y=a.y+6.f+.5f*ImGui::GetTextLineHeight();
    const auto ink=parachute ? IM_COL32(147,243,210,255) : IM_COL32(230,226,217,225);
    dl->PathArcTo({x,y},8.f,3.141593f,6.283186f,12);
    dl->PathFillConvex(ink);
    for (float dx:{-7.f,0.f,7.f}) dl->AddLine({x+dx,y-1.f},{x,y+6.f},ink,1.3f);
    dl->AddCircleFilled({x,y+6.f},1.7f,ink);
    if (!parachute) dl->AddLine({x-9.f,y+8.f},{x+9.f,y-8.f},IM_COL32(255,87,74,255),2.6f);
    if (autopilot) dl->AddText({a.x+8.f,a.y+6.f+4.f*ImGui::GetTextLineHeight()},IM_COL32(126,242,207,255),"H   AUTOPILOT");
    return bottom;
}

                                                               
inline void airWeapons(const Camera& camera, glm::vec3 bore, bool cockpit, gen::Craft craft,float instrumentsBottom) {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const auto size = ImGui::GetIO().DisplaySize;
    const auto line = ImGui::GetTextLineHeight();
    const auto green = IM_COL32(173, 255, 157, 241);
    const bool bomber=craft==gen::Craft::Bomber;
    const auto rows=bomber ? 3 : 4;
    const float rightEdge=size.x-24.f;
    const float width=ImGui::CalcTextSize("Machine gun").x+ImGui::CalcTextSize("RMB / X").x+32.f;
    const ImVec2 a(rightEdge-width,instrumentsBottom+4.f);
    dl->AddRectFilled(a, {rightEdge, a.y + rows * line + 12.f}, IM_COL32(15, 20, 15, 176));
    const auto row=[&](int i,ImU32 color,const char* action,const char* key) {
        const float y=a.y+6+i*line;
        dl->AddText({a.x+8,y},color,action);
        dl->AddText({rightEdge-8-ImGui::CalcTextSize(key).x,y},color,key);
    };
    row(0,green,"Machine gun","LMB / Z");
    if (!bomber) row(1,green,"Missile","RMB / X");
    row(rows-2,IM_COL32(255,198,105,255),gen::helicopter(craft) ? "Incendiary" : "Bombs",bomber ? "Hold C" : "C");
    row(rows-1,green,"Flight replay","R");
    if (!cockpit) return;
    // Keep the cross on the bore line even when looking around the canopy.
    const auto forward = camera.forward(), right = camera.right();
    const float depth = glm::dot(bore, forward);
    if (depth <= .01f) return;
    const float scale = .5f * size.y / (depth * std::tan(.5f * camera.fovY));
    const ImVec2 c(.5f * size.x + scale * glm::dot(bore, right),
                   .5f * size.y - scale * glm::dot(bore, glm::cross(right, forward)));
    for (bool glow : {false, true}) {
        const auto col = glow ? green : IM_COL32(7, 27, 16, 155);
        const float thickness = glow ? 1.6f : 3.2f;
        dl->AddCircle(c, 12.f, col, 36, thickness);
        for (const float side : {-1.f, 1.f}) {
            dl->AddLine({c.x + side*4.f,c.y},{c.x + side*18.f,c.y},col,thickness);
            dl->AddLine({c.x,c.y + side*4.f},{c.x,c.y + side*18.f},col,thickness);
        }
    }
}

inline void damage(float d) {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const ImVec2 a(size.x - 220.0f, instrumentsTop()), b(size.x - 24.0f, a.y+16.f);
    dl->AddRectFilled(a, b, IM_COL32(15, 15, 20, 180));
    const float left = 1.0f - std::clamp(d, 0.0f, 1.0f);
    dl->AddRectFilled(a, {a.x + (b.x - a.x) * left, b.y}, colourOf(glm::mix(glm::vec3(0.9f, 0.15f, 0.1f), glm::vec3(0.2f, 0.8f, 0.3f), left)));
    dl->AddRect(a, b, IM_COL32(255, 255, 255, 200));
    dl->AddText({a.x, b.y + 4.0f}, IM_COL32(255, 255, 255, 230), "car");
}

                                                                                                 
                                                                
inline void draw(const Camera& cam, glm::dvec2 player, const std::vector<missions::Blip>& blips,
                 const missions::Run* run, float percent, const std::function<void(ImDrawList*, ImVec2, float)>& under = {},
                 float range = 0.0f) {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    constexpr float kR = 76.0f;
    const ImVec2 c(20.0f + kR, size.y - 20.0f - kR - 18.0f);
    dl->AddCircleFilled(c, kR, IM_COL32(17, 26, 34, 240), 48);
    if (under) under(dl, c, kR);
    dl->AddCircle(c, kR, IM_COL32(230, 230, 230, 200), 48, 2.0f);
                                                                    
    const glm::vec2 fwd(std::sin(cam.yaw), -std::cos(cam.yaw)), right(std::cos(cam.yaw), std::sin(cam.yaw));
    const auto toCompass = [&](glm::vec2 d) { return glm::vec2(glm::dot(d, right), -glm::dot(d, fwd)); };
    const glm::vec2 north = toCompass({0.0f, -1.0f}) * (kR - 11.0f);
    dl->AddText({c.x + north.x - 4.0f, c.y + north.y - 7.0f}, IM_COL32(255, 255, 255, 230), "N");
    if (!under) dl->AddCircleFilled(c, 3.0f, IM_COL32(255, 255, 255, 230));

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
            const glm::vec2 q = dir * (range > 0.0f ? std::min(kR - 6.0f, dist * kR / range) : (kR - 6.0f) * std::min(1.0f, 0.25f + dist / 1200.0f));
            if (b.airbase) militaryMarker(dl, {c.x + q.x, c.y + q.y}, 8.0f);
            else {
                dl->AddCircleFilled({c.x + q.x, c.y + q.y}, 5.5f, colourOf(b.colour));
                dl->AddCircle({c.x + q.x, c.y + q.y}, 5.5f, IM_COL32(0, 0, 0, 200), 12, 1.5f);
            }
        }
    }
    char pct[32];
    std::snprintf(pct, sizeof pct, "%.0f %%", double(percent));
    dl->AddText({c.x - ImGui::CalcTextSize(pct).x * 0.5f, c.y + kR + 4.0f}, IM_COL32(255, 255, 255, 230), pct);

    if (run && run->mission().time > 0.0f) {                               
        const int s = int(std::ceil(run->timeLeft()));
        char t[16];
        std::snprintf(t, sizeof t, "%d:%02d", s / 60, s % 60);
        ImFont* font = ImGui::GetFont();
        const float px = ImGui::GetFontSize() * 2.2f;
        const ImVec2 ts = font->CalcTextSizeA(px, 1e9f, 0.0f, t);
        dl->AddText(font, px, {size.x * 0.5f - ts.x * 0.5f + 2.0f, 18.0f}, IM_COL32(0, 0, 0, 180), t);
        dl->AddText(font, px, {size.x * 0.5f - ts.x * 0.5f, 16.0f}, s <= 10 ? IM_COL32(255, 90, 70, 255)
                                                                          : IM_COL32(255, 255, 255, 240), t);
    }
    if (run) {                            
        char n[32];
        if (run->mission().kind == missions::Kind::Checkpoints)
            std::snprintf(n, sizeof n, "%d / %d", run->next() + 1, int(run->mission().points.size()));
        else
            std::snprintf(n, sizeof n, "%s", run->carrying() ? "drop off" : run->mission().condition == missions::Condition::KeepCar ? "keep the vehicle intact" : "pick up");
        const float px = ImGui::GetFontSize() * 1.4f;
        const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(px, 1e9f, 0.0f, n);
        const float y = 16.0f + ImGui::GetFontSize() * 2.4f;
        dl->AddText(ImGui::GetFont(), px, {size.x * 0.5f - ts.x * 0.5f + 1.5f, y + 1.5f}, IM_COL32(0, 0, 0, 180), n);
        dl->AddText(ImGui::GetFont(), px, {size.x * 0.5f - ts.x * 0.5f, y},
                    colourOf(missions::seriesColour(run->mission().series)), n);
    }

                                                                              
    for (const missions::Blip& b : blips) {
        if (!b.objective) continue;
        const float aspect = size.x / std::max(size.y, 1.0f);
        const glm::vec3 rel(glm::dvec3(b.at.x, b.elevation + 1.5, b.at.y) - cam.precisePosition());
        const glm::vec4 clip = cam.proj(aspect) * cam.viewRotation() * glm::vec4(rel, 1.0f);
        const glm::vec2 ndc = glm::vec2(clip) / std::max(std::abs(clip.w), 1e-4f);
        if (clip.w > 0.0f && std::abs(ndc.x) < 0.95f && std::abs(ndc.y) < 0.95f) continue;            
        glm::vec2 d(ndc.x * size.x, -ndc.y * size.y);
        if (glm::length(d) < 1e-3f) d = {0.0f, 1.0f};
        d = glm::normalize(d);
        const glm::vec2 half(size.x * 0.5f - 36.0f, size.y * 0.5f - 36.0f);
        const float t = std::min(half.x / std::max(std::abs(d.x), 1e-4f), half.y / std::max(std::abs(d.y), 1e-4f));
        arrow(dl, {size.x * 0.5f + d.x * t, size.y * 0.5f + d.y * t}, d, 20.0f, colourOf(b.colour));
    }
}

inline void sandwich(float health,bool bought) {
    const char* text=bought ? "Sandwich purchased    Health restored" :
                     health>=1.f ? "Sandwiches    Health full" : "F    Buy sandwich    $5    +50 health";
    const auto size=ImGui::GetIO().DisplaySize;
    const auto extent=ImGui::CalcTextSize(text);
    const ImVec2 at(.5f*(size.x-extent.x),size.y-92.f);
    auto* dl=ImGui::GetForegroundDrawList();
    dl->AddRectFilled({at.x-16,at.y-10},{at.x+extent.x+16,at.y+extent.y+10},IM_COL32(8,38,34,238),7.f);
    dl->AddText(at,bought ? IM_COL32(149,247,168,255) : IM_COL32(255,244,204,255),text);
}

inline void health(float value, float fade) {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const ImVec2 at(size.x - 212.0f, size.y - 35.0f);
    dl->AddRectFilled(at, {at.x + 188.0f, at.y + 11.0f}, colourOf({.08f, .08f, .09f}, .9f), 4.0f);
    if (value > 0.0f) {
        const auto color = glm::mix(glm::vec3(.87f, .18f, .16f), glm::vec3(.34f, .78f, .44f), value);
        dl->AddRectFilled({at.x + 2.0f, at.y + 2.0f}, {at.x + 2.0f + 184.0f * value, at.y + 9.0f},
                          colourOf(color), 3.0f);
    }
    if (fade > 0.0f) dl->AddRectFilled({0, 0}, size, colourOf(glm::vec3(0), fade));
}

inline void weapon(const weapons::Inventory& inventory) {
    if (inventory.panel() <= 0.0f) return;
    const auto id = inventory.selected();
    const auto& spec = weapons::spec(id);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float x = ImGui::GetIO().DisplaySize.x - 212.0f;
    const float y=instrumentsTop();
    const float opacity = std::min(inventory.panel() * 4.0f, 1.0f);
    dl->AddRectFilled({x, y}, {x + 188, y+62}, colourOf({.06f, .08f, .1f}, .85f * opacity), 6.0f);
    const int missing = inventory.unavailable();
    const char* title = weapons::category(missing ? missing : spec.group);
    const char* hint = missing == 4 ? "Gun shops or bases" : "Find a gun shop";
    dl->AddText({x + 12, y+7}, colourOf({.73f, .77f, .81f}, opacity), title);
    dl->AddText({x + 12, y+33}, colourOf(glm::vec3(1), opacity), missing ? hint : spec.name);
    if (!missing && !spec.melee()) {
        char ammo[16];
        std::snprintf(ammo, sizeof ammo, "%d", inventory.ammo(id));
        dl->AddText({x + 176 - ImGui::CalcTextSize(ammo).x, y+7}, colourOf(glm::vec3(1), opacity), ammo);
    }
}

}                  
