#pragma once

#include "battle_map.hpp"
#include "hud.hpp"
#include "map_places.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace mapkey {
inline constexpr ImU32 kWidebodyAirport = IM_COL32(232, 44, 49, 255);
inline constexpr ImU32 kLargeAirport = IM_COL32(255, 227, 33, 255);
inline constexpr ImU32 kAirport = IM_COL32(96, 188, 255, 255);
inline constexpr ImU32 kHarbour = IM_COL32(109, 225, 233, 255);
inline constexpr ImU32 kCity = IM_COL32(118, 223, 246, 255);
inline constexpr ImU32 kVillage = IM_COL32(228, 223, 195, 255);
inline constexpr ImU32 kHighway = IM_COL32(242, 128, 20, 255);
inline constexpr ImU32 kBridge = IM_COL32(255, 200, 64, 255);
inline constexpr ImU32 kGravel = IM_COL32(241, 183, 109, 250);

inline constexpr ImU32 kOrange=IM_COL32(255,131,55,255),kBlue=IM_COL32(75,193,255,255);

inline void unit(ImDrawList* dl,ImVec2 p,battle::Kind kind,int side,double mpp) {
    using K=battle::Kind;
    const auto ink=side==1 ? kOrange : kBlue;
    const float r=std::clamp(float(3.2/mpp),1.25f,3.8f);
    const auto shape=[&](float size,ImU32 color) {
        if (kind==K::Jet || kind==K::Quad || kind==K::Wing) {
            const float edge=1.5f*size;
            dl->AddTriangleFilled({p.x,p.y-edge},{p.x+edge,p.y+size},{p.x-edge,p.y+size},color);
        } else if (kind==K::Gun || kind==K::Tank || kind==K::Truck || kind==K::AA) {
            const float h=size*1.35f;
            dl->AddRectFilled({p.x-h,p.y-h},{p.x+h,p.y+h},color);
        } else dl->AddCircleFilled(p,size,color,8);
    };
    shape(r+.85f,IM_COL32(16,21,28,232));
    shape(r,ink);
}

inline void battlefield(ImDrawList* dl, ImVec2 p, float r) {
    const auto xy=[&](float x,float y){ return ImVec2(p.x+x*r,p.y+y*r); };
    dl->AddCircleFilled(p,r*1.14f,IM_COL32(23,18,24,248),32);
    dl->AddCircleFilled(p,r,IM_COL32(191,46,32,255),32);
    dl->AddCircle(p,r,IM_COL32(255,195,98,255),32,std::max(1.f,.08f*r));
    for (float s:{-1.f,1.f}) {
        dl->AddLine(xy(-s*.55f,.61f),xy(s*.1f,-.1f),IM_COL32(255,191,85,255),r*.13f);
        dl->AddLine(xy(-s*.56f,.2f),xy(-s*.18f,.59f),IM_COL32(255,191,85,255),r*.12f);
        dl->AddQuadFilled(xy(-s*.39f,.31f),xy(s*.44f,-.61f),xy(s*.64f,-.66f),xy(-s*.27f,.44f),IM_COL32_WHITE);
    }
}

// Keep the centre of each engagement visible. Use the same offset
// for the right-click target as for the badge.
inline double frontLift(double mpp) {
    return std::clamp(36. + 80./mpp,36.,56.);
}

inline void front(ImDrawList* dl, ImVec2 street, double mpp) {
    const ImVec2 badge(street.x,street.y-float(frontLift(mpp)));
    if (badge.y<street.y) {
        dl->AddLine(street,badge,IM_COL32(23,18,24,235),3.f);
        dl->AddLine(street,badge,IM_COL32(255,191,85,255),1.f);
    }
    battlefield(dl,badge,20.f);
}

inline ImU32 airportColour(const town::Airfield& field) {
    return field.widebodyAirport() ? kWidebodyAirport : town::largeAirport(field) ? kLargeAirport : kAirport;
}

inline void airportMarker(ImDrawList* dl, ImVec2 p, ImU32 colour, float radius = 12.f) {
    if (colour == kAirport) return hud::arrow(dl, p, {0.f,-1.f}, 8.f, kAirport);
    // A filled badge stays visible against beaches, roads and crowded cities.
    constexpr auto rim = IM_COL32(19, 28, 38, 255);
    const auto ink = colour == kWidebodyAirport ? IM_COL32_WHITE : rim;
    const auto xy = [&](float x, float y) { return ImVec2(p.x + x * radius, p.y + y * radius); };
    dl->AddCircleFilled(p, radius + 1.5f, rim, 24);
    dl->AddCircleFilled(p, radius, colour, 24);
    dl->AddLine(xy(0.f,-.68f), xy(0.f,.67f), ink, .23f * radius);
    dl->AddCircleFilled(xy(0.f,-.67f), .115f * radius, ink);
    dl->AddLine(xy(-.3f,.6f), xy(.3f,.6f), ink, .15f * radius);
    for (float s : {-1.f,1.f})
        dl->AddQuadFilled(xy(0.f,-.36f), xy(s*.72f,.06f), xy(s*.72f,.23f), xy(0.f,-.01f), ink);
}

inline void jetAirport(ImDrawList* dl, ImVec2 p, const town::Airfield& field, double mpp) {
    airportMarker(dl, p, airportColour(field));
    if (mpp > 12.) return;
    char label[64];
    std::snprintf(label, sizeof label, "%s  %.0f m", field.widebodyAirport() ? "Widebody jets" : "Jet airport", field.length);
    const auto size = ImGui::CalcTextSize(label);
    const ImVec2 at{p.x - size.x * .5f, p.y + 16.f};
    dl->AddRectFilled({at.x-5,at.y-2},{at.x+size.x+5,at.y+size.y+2}, IM_COL32(19,28,38,243),4.f);
    dl->AddText(at, field.widebodyAirport() ? IM_COL32_WHITE : kLargeAirport, label);
}

template<class Screen>
void nearbyAirports(ImDrawList* dl, const town::Plan& plan, const Screen& screen, glm::dvec2 player,
                    double edge, double reach) {
    // A nearby airstrip should not hide the bearing to a larger airport.
    for (const auto colour : {kAirport, kLargeAirport, kWidebodyAirport}) {
        double nearest = reach;
        glm::dvec2 direction{};
        for (const auto& field : plan.airfields()) {
            if (field.military || airportColour(field) != colour) continue;
            const auto delta = field.gate() - player;
            const double distance = glm::length(delta);
            if (distance <= edge) airportMarker(dl, screen(field.gate()), colour, 8.f);
            if (distance < nearest) nearest = distance, direction = delta;
        }
        if (nearest > edge && nearest < reach)
            airportMarker(dl, screen(player + direction * (edge / nearest)), colour, 8.f);
    }
}

inline float roadWidth(bool major) { return major ? 2.5f : 1.4f; }
inline ImU32 roadColour(bool major, bool dirt) {
    if (dirt) return mapkey::kGravel;
    return major ? IM_COL32(241, 220, 168, 255) : IM_COL32(173, 191, 206, 230);
}
inline void landmark(ImDrawList* dl, ImVec2 p, ImU32 colour) {
    dl->AddCircleFilled(p, 6.0f, IM_COL32(15, 23, 30, 250));
    dl->AddQuadFilled({p.x, p.y - 4.5f}, {p.x + 4.5f, p.y},
                      {p.x, p.y + 4.5f}, {p.x - 4.5f, p.y}, colour);
}

inline void showroom(ImDrawList* dl, ImVec2 p, float r, town::Showroom kind=town::Showroom::None, bool label=false) {
    constexpr auto dark=IM_COL32(18,30,36,255);
    constexpr auto mint=IM_COL32(98,255,177,255);
    const auto xy=[&](float x,float y){return ImVec2(p.x+x*r,p.y+y*r);};
    dl->AddCircleFilled(p,r+1.5f,dark);
    dl->AddCircleFilled(p,r,mint);
    dl->AddRectFilled(xy(-.74f,-.15f),xy(.74f,.35f),dark,.18f*r);
    dl->AddQuadFilled(xy(-.59f,-.09f),xy(-.39f,-.54f),xy(.39f,-.54f),xy(.59f,-.09f),dark);
    for (float side:{-.47f,.47f}) {
        dl->AddCircleFilled(xy(side,.38f),.18f*r,dark);
        dl->AddCircleFilled(xy(side,.09f),.11f*r,mint);
    }
    if (!label) return;
    using K=town::Showroom;
    const auto text=kind==K::Motorcycles ? "Motorcycles" : kind==K::Classics ? "Vintage roadsters" :
                    kind==K::Performance ? "Supercars & coupes" : "Cars & motorcycles";
    const auto size=ImGui::CalcTextSize(text);
    const ImVec2 at{p.x-size.x*.5f,p.y+r+4.f};
    dl->AddRectFilled({at.x-5,at.y-2},{at.x+size.x+5,at.y+size.y+2},dark,4.f);
    dl->AddText(at,mint,text);
}

inline void draw(ImDrawList* dl, ImVec2 size, double mpp, const town::MapPlaces& places, bool harbours, bool battle) {
    auto* font = ImGui::GetFont();
    const float px = std::min(ImGui::GetFontSize() * 0.8f, size.x / 34.0f);
    const float row = px * 1.4f, left = 1.45f * px, top = size.y - row * 3.0f - px;
    const double target = mpp * px * 9.0;
    const double decade = std::pow(10.0, std::floor(std::log10(target)));
    const double metres = decade * (target >= 5.0 * decade ? 5.0 : target >= 2.0 * decade ? 2.0 : 1.0);
    char scale[32];
    std::snprintf(scale, sizeof scale, metres >= 1000.0 ? "%.0f km" : "%.0f m",
                  metres >= 1000.0 ? metres / 1000.0 : metres);


    const auto layout = [&](bool paint) {
        float x = left, y = top + row * 0.5f;
        const auto text = [&](const char* label, ImU32 colour = IM_COL32(233, 239, 244, 255)) {
            if (paint) dl->AddText(font, px, {x, y - px * 0.5f}, colour, label);
            x += font->CalcTextSizeA(px, 1e9f, 0.0f, label).x + px;
        };
        const auto symbol = [&] {
            const ImVec2 p(x + px * 0.5f, y);
            x += px * 1.3f;
            return p;
        };
        if (!places.bases.empty()) {
            const auto p = symbol();
            if (paint) {
                dl->AddCircleFilled(p, px * 0.56f, IM_COL32(197, 204, 207, 255));
                hud::militaryMarker(dl, {p.x, p.y + 1}, px * 0.43f);
            }
            text("Miljet Shift+A");
        }
        if (!places.airports.empty()) {
            const auto p = symbol();
            if (paint) hud::arrow(dl, {p.x, p.y + 2}, {0, -1}, px * 0.52f, kAirport);
            text("Airport A");
        }
        if (places.hasLargeAirport) {
            const auto p = symbol();
            if (paint) airportMarker(dl, p, kLargeAirport, px * .55f);
            text("Jet airport J");
        }
        if (places.hasWidebodyAirport) {
            const auto p = symbol();
            if (paint) airportMarker(dl, p, kWidebodyAirport, px * .55f);
            text("Widebody J");
        }
        if (harbours) {
            const auto p = symbol();
            const float r = px * 0.37f;
            if (paint) dl->AddQuadFilled({p.x, p.y - r}, {p.x + r, p.y}, {p.x, p.y + r}, {p.x - r, p.y}, kHarbour);
            text("Harbour H");
        }
        if (!places.cities.empty()) {
            const auto p = symbol();
            if (paint) dl->AddCircleFilled(p, px * 0.32f, kCity);
            text("City C");
        }
        const auto village = symbol();
        if (paint) dl->AddCircleFilled(village, px * 0.19f, kVillage);
        text("Village");
        float width = x;
        x = left;
        y += row;
        const auto road = [&](ImU32 colour, const char* label) {
            if (paint) dl->AddLine({x, y}, {x + px, y}, colour, 3.0f);
            x += px * 1.35f;
            text(label);
        };
        road(kHighway, "Highway");
        road(kBridge, "Bridge");
        road(kGravel, "Gravel");
        for (int i = 0; i < missions::kSeries - 1; ++i) {
            if (paint) dl->AddCircleFilled({x + px * 0.23f, y}, px * 0.23f,
                                           hud::colourOf(missions::seriesColour(missions::Series(i))));
            x += px * 0.55f;
        }
        x += px * 0.25f;
        text("Missions");
        const auto taxi = symbol();
        if (paint) dl->AddCircle(taxi, px * 0.32f, hud::colourOf(missions::seriesColour(missions::Series::Taxi)), 0, 2.0f);
        text("Taxi");
        if (battle) {
            const auto p=symbol();
            if (paint) battlefield(dl,p,.54f*px);
            text("Next front B");
            const auto a=symbol(), b=symbol();
            if (paint) {
                dl->AddCircleFilled(a,.35f*px,kOrange);
                dl->AddCircleFilled(b,.35f*px,kBlue);
            }
            text("Units");
        }
        if (!places.overseas.empty()) text("Overseas Shift+C");
        width = std::max(width, x);
        x = left;
        y += row;
        if (places.showrooms) {
            const auto p=symbol();
            if (paint) showroom(dl,p,.54f*px);
            text("Showroom S");
        }
        text("M close   Left pin   Right teleport   Drag pan   Wheel zoom", IM_COL32(199, 205, 215, 255));
        const float bar = float(metres / mpp);
        if (paint) dl->AddLine({x, y}, {x + bar, y}, IM_COL32_WHITE, 2.0f);
        x += bar + px * 0.45f;
        text(scale);
        return std::max(width, x);
    };
    const float right = layout(false);
    dl->AddRectFilled({left - px * 0.65f, top - px * 0.3f}, {right - px * 0.35f, size.y - px * 0.7f},
                      IM_COL32(12, 18, 26, 220), 5.0f);
    layout(true);
}
}
