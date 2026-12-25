#pragma once

#include "gen/car_shape.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gen::car_detail {

// Follow the rounded nose or tail in plan. Each strip runs from the
// inboard edge of one light out towards its wraparound corner.
struct Fascia {
    MeshBuilder& mesh;
    const Shape& s;
    float end, side;

    glm::vec3 at(float x, float y, float height) const {
        const float r = s.endRound;
        const float d = std::max(0.f, x - (.5f*s.width-r));
        const float z = .5f*s.length - r + std::sqrt(std::max(0.f,r*r-d*d));
        return {x*side,y,end*(z+height)};
    }

    void strip(Surface finish, float x0, float x1, float y0, float y1,
               float h0, float h1, float offset, int segments=1, float depth=0.f) const {
        mesh.surface = finish;
        const auto point = [&](int i, float sign) {
            const float t = float(i)/segments;
            return at(glm::mix(x0,x1,t),glm::mix(y0,y1,t)+sign*glm::mix(h0,h1,t),offset);
        };
        for (int i=0; i<segments; ++i) {
            const int a = side==end ? i : i+1, b = 2*i+1-a;
            const auto face = [&](glm::vec3 u,glm::vec3 v,glm::vec3 w,glm::vec3 x) {
                mesh.quad(u,v,w,x,{0,0},{1,0},{1,1},{0,1});
            };
            const auto u=point(a,-1), v=point(b,-1), w=point(b,1), x=point(a,1);
            face(u,v,w,x);
            if (depth<=0.f) continue;
            const glm::vec3 inset(0,0,end*depth);
            face(v,u,u-inset,v-inset);
            face(x,w,w-inset,x-inset);
            if (a==segments || (a==0 && x0>0.f)) face(u,x,x-inset,u-inset);
            if (b==segments || (b==0 && x0>0.f)) face(w,v,v-inset,w-inset);
        }
    }

    void lens(Surface finish, float x, float y, float radius, float offset) const {
        mesh.surface=finish;
        const auto rim = [&](int i) {
            const float angle = side*end*i*std::numbers::pi_v<float>/6.f;
            return at(x+radius*std::cos(angle),y+radius*std::sin(angle),offset);
        };
        const auto centre = at(x,y,offset+.004f);
        for (int i=0; i<12; ++i) mesh.tri(centre,rim(i),rim(i+1),{.5f,.5f},{0,0},{1,0});
    }
};

inline void fascia(MeshBuilder& m, const Shape& s, Model model, Surface paint, int lod) {
    constexpr Surface graphite{Material::TrimPaint,{.029f,.034f,.041f}};
    constexpr Surface bezel{Material::Aluminum,{.38f,.43f,.48f}};
    constexpr Surface red{Material::Lamp,{1.14f,.014f,.009f}}, amber{Material::Lamp,{1.12f,.29f,.015f}};
    constexpr Surface white{Material::Lamp,{1.03f,1.12f,1.17f}}, warm{Material::Lamp,{1.1f,.88f,.58f}};
    constexpr Surface garnet{Material::TrimPaint,{.29f,.006f,.009f}};
    const bool classic = model==Model::Executive || model==Model::Pickup;
    const bool tall = model==Model::Hatchback || model==Model::Van || model==Model::BoxVan;
    const bool sport = model==Model::Coupe || model==Model::Sedan || model==Model::Taxi;
    const float wide = .5f*s.width-.055f, lip=s.sill+.13f;
    const float head = s.nose-(classic ? .189f : .155f);
    const float tail = s.tail-(tall ? .196f : .166f);
    for (float side : {-1.f,1.f}) {
        const Fascia front{m,s,1.f,side}, back{m,s,-1.f,side};
        if (lod) {
            front.strip(classic ? warm : white,.36f,wide,head,head+.04f,.05f,.03f,.025f,3);
            back.strip(red,tall ? wide-.16f : .29f,wide,tail,tail+.046f,tall ? .12f : .05f,.04f,.026f,3);
            continue;
        }
        // A lower valance, rubbing strip and a second intake below the grille.
        for (const auto& face : {front,back}) {
            face.strip(paint,0,wide,lip,lip+.03f,.104f,.069f,.024f,7,.096f);
            face.strip(classic ? kMetal : graphite,0,wide,lip-.049f,lip-.01f,.041f,.029f,.032f,7);
            face.strip(bezel,.18f,wide-.04f,lip-.088f,lip-.06f,.009f,.009f,.04f,6);
        }
        front.strip(graphite,.205f,wide-.075f,lip+.015f,lip+.03f,.041f,.035f,.043f,5);
        const float grille = classic ? .346f : tall ? .40f : .313f;
        const float mouth = classic ? .112f : sport ? .061f : .09f;
        front.strip(classic ? kMetal : bezel,0,grille,head-.02f,head-.009f,mouth,mouth*.76f,.032f);
        front.strip(graphite,0,grille-.014f,head-.02f,head-.009f,mouth-.012f,mouth*.76f-.012f,.039f);
        if (classic) {
            for (int i=0; i<7; ++i) {
                const float x=.022f+.047f*i;
                front.strip(bezel,x-.006f,x+.006f,head-.014f,head-.014f,.066f,.066f,.043f);
            }
        } else for (float d : {-.024f,.014f})
            front.strip(bezel,0,grille-.023f,head+d-.02f,head+d-.013f,.004f,.004f,.043f);
        front.strip(kMetal,0,.043f,head-.018f,head-.018f,.033f,.017f,.047f);
        if (classic) {
            front.strip(graphite,.355f,wide,head,head+.015f,.105f,.084f,.036f,5,.11f);
            for (float x : {.46f,.645f}) {
                front.lens(kMetal,x,head,.085f,.046f);
                front.lens(warm,x,head,.068f,.053f);
            }
            front.strip(amber,.739f,wide,head-.026f,head-.003f,.044f,.042f,.045f,3);
        } else {
            const float tilt = sport ? .078f : .037f;
            front.strip(graphite,grille,wide,head,head+tilt,.074f,.046f,.037f,6,.12f);
            front.strip(white,grille+.012f,wide-.04f,head+.049f,head+tilt+.026f,.011f,.013f,.048f,6);
            front.strip(white,grille+.012f,grille+.047f,head+.007f,head+.026f,.046f,.026f,.05f);
            for (float x : {grille+.11f,grille+.214f}) {
                const float y = head-.015f + tilt*(x-grille)/(wide-grille);
                front.lens(bezel,x,y,.042f,.046f);
                front.lens(white,x,y,.026f,.052f);
            }
            front.strip(amber,wide-.061f,wide,head+tilt,head+tilt,.031f,.024f,.049f,2);
        }
        if (tall || model==Model::Pickup) {
            const float x=wide-.14f;
            back.strip(graphite,x-.032f,wide,tail,tail+.035f,.157f,.122f,.03f,4,.13f);
            for (int i=-1; i<=1; ++i)
                back.strip(i==0 ? white : red,x-.01f,wide-.013f,tail+i*.092f,tail+.033f+i*.077f,.036f,.029f,.044f,4);
        } else if (model==Model::Executive) {
            back.strip(kMetal,0,wide,tail,tail,.104f,.078f,.027f,7,.10f);
            back.strip(graphite,0,wide-.016f,tail,tail,.091f,.061f,.037f,7);
            for (float x : {.405f,.585f,.753f}) {
                back.lens(garnet,x,tail,.077f,.042f);
                back.lens(red,x,tail,.06f,.052f);
            }
        } else {
            const bool bar = model==Model::Coupe || model==Model::Estate;
            const float start = bar ? 0.f : .245f;
            back.strip(garnet,start,wide,tail,tail+.045f,bar ? .031f : .057f,.072f,.032f,7,.11f);
            back.strip(red,start,wide-.008f,tail+.012f,tail+.086f,.012f,.016f,.042f,7);
            back.strip(red,.435f,wide-.008f,tail-.011f,tail+.014f,.011f,.013f,.042f,6);
            back.strip(red,wide-.056f,wide-.008f,tail+.051f,tail+.051f,.042f,.045f,.046f,2);
            back.strip(white,.321f,.428f,tail-.027f,tail-.019f,.012f,.012f,.041f);
        }
        back.strip(red,wide-.235f,wide-.08f,lip+.008f,lip+.021f,.014f,.013f,.046f,3);
        if (sport || classic) {
            back.lens(kMetal,.48f,lip-.077f,.047f,.045f);
            back.lens(graphite,.48f,lip-.077f,.034f,.056f);
        }
    }
}
} // namespace gen::car_detail
