#pragma once

#include "battle_map.hpp"
#include "hud.hpp"
#include "map_places.hpp"
#include "map_patrol.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace mapkey {
inline constexpr ImU32 kPin = IM_COL32(198, 104, 255, 255);
inline constexpr ImU32 kWidebodyAirport = IM_COL32(232, 44, 49, 255);
inline constexpr ImU32 kLargeAirport = IM_COL32(255, 227, 33, 255);
inline constexpr ImU32 kAirport = IM_COL32(96, 188, 255, 255);
inline constexpr ImU32 kShowroom = IM_COL32(98, 255, 177, 255);
inline constexpr float kJetRadius = 12.f;
inline constexpr ImU32 kHarbour = IM_COL32(109, 225, 233, 255);
inline constexpr ImU32 kCity = IM_COL32(118, 223, 246, 255);
inline constexpr ImU32 kVillage = IM_COL32(228, 223, 195, 255);
inline constexpr ImU32 kHighway = IM_COL32(242, 128, 20, 255);
inline constexpr ImU32 kUrbanHighway = IM_COL32(241, 53, 44, 255);
inline constexpr ImU32 kBridge = IM_COL32(255, 200, 64, 255);
inline constexpr ImU32 kPass = IM_COL32(202,144,255,255);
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

inline void triangle(ImDrawList* dl, ImVec2 p, ImU32 colour, float radius = 8.f) {
    hud::arrow(dl, p, {0.f, -1.f}, radius, colour);
}

template<class Screen>
void nearbyAirports(ImDrawList* dl, const town::Plan& plan, const Screen& screen, glm::dvec2 player,
                    double edge, double reach) {
    for (const auto colour : {kAirport, kLargeAirport, kWidebodyAirport}) {
        double nearest = reach;
        glm::dvec2 direction{};
        for (const auto& field : plan.airfields()) {
            if (field.military || airportColour(field) != colour) continue;
            const auto delta = field.gate() - player;
            const double distance = glm::length(delta);
            if (distance <= edge) triangle(dl, screen(field.gate()), colour);
            if (distance < nearest) nearest = distance, direction = delta;
        }
        if (nearest > edge && nearest < reach)
            triangle(dl, screen(player + direction * (edge / nearest)), colour);
    }
}

inline float roadWidth(bool major) { return major ? 2.5f : 1.4f; }
inline ImU32 roadColour(bool major, bool dirt) {
    if (dirt) return mapkey::kGravel;
    return major ? IM_COL32(241, 220, 168, 255) : IM_COL32(173, 191, 206, 230);
}
inline void gunshop(ImDrawList* dl,ImVec2 p,float radius=5.f,float scale=.2f) {
    dl->AddCircleFilled(p,(radius+1.6f)*scale,IM_COL32(6,27,17,255),18);
    dl->AddCircleFilled(p,radius*scale,IM_COL32(56,240,74,255),18);
}
inline void abandonedField(ImDrawList* dl,ImVec2 p,float radius=2.15f) {
    dl->AddCircleFilled(p,radius+.95f,IM_COL32(45,24,10,244),16);
    dl->AddCircleFilled(p,radius,IM_COL32(255,132,15,255),16);
}
inline void barracks(ImDrawList* dl,ImVec2 p,float radius=2.15f) {
    dl->AddCircleFilled(p,radius+.95f,IM_COL32(228,231,214,220),16);
    dl->AddCircleFilled(p,radius,IM_COL32(0,0,0,255),16);
}
inline void fuel(ImDrawList* dl,ImVec2 p) {
    dl->AddCircleFilled(p,2.f,IM_COL32(0,0,0,255),10);
}
inline void landmark(ImDrawList* dl, ImVec2 p, ImU32 colour) {
    dl->AddCircleFilled(p, 6.0f, IM_COL32(15, 23, 30, 250));
    dl->AddQuadFilled({p.x, p.y - 4.5f}, {p.x + 4.5f, p.y},
                      {p.x, p.y + 4.5f}, {p.x - 4.5f, p.y}, colour);
}

inline void showroomLabel(ImDrawList* dl, ImVec2 p, float radius, town::Showroom kind) {
    using K = town::Showroom;
    const auto text = kind == K::Motorcycles ? "Motorcycles" : kind == K::Classics ? "Vintage roadsters" :
                      kind == K::Performance ? "Supercars & coupes" : "Cars & motorcycles";
    const auto size = ImGui::CalcTextSize(text);
    const auto screen = ImGui::GetIO().DisplaySize;
    ImVec2 at{std::clamp(p.x - size.x * .5f, 6.f, std::max(6.f, screen.x - size.x - 6.f)), p.y + radius + 4.f};
    if (at.y + size.y + 3.f > screen.y) at.y = p.y - radius - size.y - 5.f;
    dl->AddRectFilled({at.x-5,at.y-2},{at.x+size.x+5,at.y+size.y+2}, IM_COL32(18,30,36,255), 4.f);
    dl->AddText(at, kShowroom, text);
}

inline void mountain(ImDrawList* dl,ImVec2 p) {
    dl->AddCircleFilled(p,9.f,IM_COL32(37,25,52,248),12);
    dl->AddTriangleFilled({p.x-7.f,p.y+4.f},{p.x-2.f,p.y-5.f},{p.x+3.f,p.y+4.f},kPass);
    dl->AddTriangleFilled({p.x-1.f,p.y+4.f},{p.x+3.f,p.y-2.f},{p.x+7.f,p.y+4.f},IM_COL32(248,238,255,255));
}

inline void passLabel(ImDrawList* dl,ImVec2 p,ImVec2 player,const town::MapPass& pass) {
    char title[96];
    std::snprintf(title,sizeof title,"Mountain pass   %.1f km   ~%.0f m",pass.metres*.001,pass.high);
    const auto size=ImGui::CalcTextSize(title);
    const auto window=ImGui::GetIO().DisplaySize;
    const float x=std::clamp(p.x-size.x*.5f,6.f,std::max(6.f,window.x-6.f-size.x));
    const float top=p.y-size.y-19.f;
    const bool crowded=player.x>x-18.f && player.x<x+size.x+18.f &&
                       player.y>top-18.f && player.y<p.y+1.f;
    const bool roomBelow=p.y+24.f+size.y+4.4f*ImGui::GetFontSize()<window.y;
    const float y=top<6.f || (crowded && roomBelow) ? p.y+19.f : top;
    dl->AddRectFilled({x-5,y-3},{x+size.x+5,y+size.y+3},IM_COL32(37,25,52,240),5.f);
    dl->AddText({x,y},IM_COL32(250,237,255,255),title);
}

inline void station(ImDrawList* dl,ImVec2 p,float r=5.f) {
    dl->AddRectFilled({p.x-r-1.f,p.y-r-1.f},{p.x+r+1.f,p.y+r+1.f},IM_COL32(13,28,44,240),2.f);
    dl->AddRectFilled({p.x-r,p.y-r},{p.x+r,p.y+r},IM_COL32(218,236,237,255),1.f);
    for (float dx:{-.35f*r,.35f*r})
        dl->AddLine({p.x+dx,p.y-.7f*r},{p.x+dx,p.y+.7f*r},IM_COL32(13,38,53,255),1.6f);
}

inline void quarry(ImDrawList* dl,ImVec2 p,float r=6.f) {
    dl->AddCircleFilled(p,r+1.6f,IM_COL32(42,33,27,246),16);
    const auto bar=[&](float y,float size) {
        dl->AddRectFilled({p.x-size*r,p.y+r*(y-.145f)},{p.x+size*r,p.y+r*(y+.145f)},kGravel);
    };
    bar(-.45f,.83f);
    bar(0.f,.61f);
    bar(.45f,.34f);
}

inline void oasis(ImDrawList* dl,ImVec2 p,float r=4.8f) {
    dl->AddCircleFilled(p,r+1.6f,IM_COL32(23,66,34,245),16);
    dl->AddCircleFilled(p,r,IM_COL32(127,214,119,255),16);
    dl->AddCircleFilled(p,r*.60f,IM_COL32(36,139,226,255),16);
}

inline void cityLabel(ImDrawList* dl,const town::MapPlaces::City& city) {
    if (city.population<=0) return;
    char text[64];
    std::snprintf(text,sizeof text,"City   Population %d",city.population);
    const auto mouse=ImGui::GetIO().MousePos;
    const auto size=ImGui::CalcTextSize(text);
    const float x=std::max(2.f,std::min(mouse.x+14.f,ImGui::GetIO().DisplaySize.x-size.x-20.f));
    const float y=std::max(2.f,mouse.y-size.y-16.f);
    dl->AddRectFilled({x,y},{x+size.x+16.f,y+size.y+10.f},IM_COL32(10,22,32,224),4.f);
    dl->AddText({x+8.f,y+5.f},IM_COL32_WHITE,text);
}

inline void police(ImDrawList* dl,ImVec2 p,float r=5.1f) {
    const bool lit=town::MapPatrol::bright(ImGui::GetTime());
    const int alpha=lit ? 255 : 118;
    if (lit) dl->AddCircleFilled(p,r+3.3f,IM_COL32(24,118,255,90),20);
    dl->AddCircleFilled(p,r+1.6f,IM_COL32(4,17,51,alpha),16);
    dl->AddCircleFilled(p,r,IM_COL32(27,107,255,alpha),16);
    if (lit) dl->AddCircle(p,r-.45f,IM_COL32(188,233,255,245),16,1.3f);
}

inline void draw(ImDrawList* dl, ImVec2 size, double mpp, const town::MapPlaces& places, bool harbours,
                 bool battle, bool pursued) {
    auto* font = ImGui::GetFont();
    float px=std::min(ImGui::GetFontSize()*.8f,size.x/34.f);
    float row=px*1.4f,left=1.45f*px,top=size.y-row*3.f-px;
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
            if (paint) hud::militaryMarker(dl, {p.x, p.y + 2}, px * .54f);
            text("Airbase Shift+A");
        }
        if (!places.airports.empty()) {
            const auto p = symbol();
            if (paint) triangle(dl, {p.x, p.y + 2}, kAirport, px * .54f);
            text("Airport A");
        }
        if (places.hasLargeAirport) {
            const auto p = symbol();
            if (paint) triangle(dl, {p.x, p.y + 2}, kLargeAirport, px * .54f);
            text("Jet airport J");
        }
        if (places.hasWidebodyAirport) {
            const auto p = symbol();
            if (paint) triangle(dl, {p.x, p.y + 2}, kWidebodyAirport, px * .54f);
            text("Widebody J");
        }
        if (!places.abandonedFields.dots.empty()) {
            const auto p=symbol();
            if (paint) abandonedField(dl,p,px*.21f);
            text("Abandoned strip");
        }
        if (!places.barracks.empty()) {
            const auto p=symbol();
            if (paint) barracks(dl,p,px*.21f);
            text("Barracks");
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
        const auto station=symbol();
        if (paint) {
            dl->AddCircleFilled(station,3.8f,IM_COL32(218,227,233,255),12);
            fuel(dl,station);
        }
        text("Fuel");
        const auto store=symbol();
        if (paint) gunshop(dl,store,.31f*px,1.f);
        text("Gunshop");
        float width = x;
        x = left;
        y += row;
        const auto road = [&](ImU32 colour, const char* label) {
            if (paint) dl->AddLine({x, y}, {x + px, y}, colour, 3.0f);
            x += px * 1.35f;
            text(label);
        };
        road(kHighway, "Highway");
        road(kUrbanHighway, "Crosstown");
        road(kBridge, "Bridge");
        road(kGravel, "Gravel");
        if (!places.passes.all.empty()) road(kPass,"Pass P / Shift+P high");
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
        if (pursued) {
            const auto p=symbol();
            if (paint) police(dl,p,px*.32f);
            text("Police");
        }
        if (!places.overseas.empty()) text("Overseas Shift+C");
        width = std::max(width, x);
        x = left;
        y += row;
        if (places.showrooms) {
            const auto p=symbol();
            if (paint) triangle(dl, {p.x, p.y + 2}, kShowroom, px * .54f);
            text("Showroom S");
        }
        if (!places.railStops.empty()) {
            const auto p=symbol();
            if (paint) mapkey::station(dl,p,px*.33f);
            text("Local rail R");
        }
        if (!places.quarries.empty()) {
            const auto p=symbol();
            if (paint) quarry(dl,p,px*.38f);
            text("Quarry Q");
        }
        if (!places.oases.empty()) {
            const auto p=symbol();
            if (paint) oasis(dl,p,px*.33f);
            text("Oasis O");
        }
        text("G world   M close   Left pin   Right travel   Drag pan   Wheel zoom", IM_COL32(199, 205, 215, 255));
        const float bar = float(metres / mpp);
        if (paint) dl->AddLine({x, y}, {x + bar, y}, IM_COL32_WHITE, 2.0f);
        x += bar + px * 0.45f;
        text(scale);
        return std::max(width, x);
    };
    // Local airports and active pursuit both change the legend.
    // Fit its widest row with these actual labels and the chosen scale.
    float right=layout(false);
    if (right>size.x) {
        const float bar=float(metres/mpp);
        px*=std::max(.1f,(size.x-bar)/(right-bar));
        row=px*1.4f;
        left=1.45f*px;
        top=size.y-row*3.f-px;
        right=layout(false);
    }
    dl->AddRectFilled({left - px * 0.65f, top - px * 0.3f}, {right - px * 0.35f, size.y - px * 0.7f},
                      IM_COL32(12, 18, 26, 220), 5.0f);
    layout(true);
}
}
