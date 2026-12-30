#pragma once

#include "airfields.hpp"
#include "mesh.hpp"

#include <array>
#include <string_view>

namespace gen::air_sign {

// Five-by-seven airport boards, with rows ordered from the top. Both the
// signs and the existing illuminated ticket dispenser use the same forms.
constexpr std::array<unsigned,7> glyph(char c) {
    switch (c) {
        case 'A': return {14,17,17,31,17,17,17};
        case 'B': return {30,17,17,30,17,17,30};
        case 'C': return {15,16,16,16,16,16,15};
        case 'D': return {30,17,17,17,17,17,30};
        case 'E': return {31,16,16,30,16,16,31};
        case 'F': return {31,16,16,30,16,16,16};
        case 'G': return {14,17,16,23,17,17,15};
        case 'H': return {17,17,17,31,17,17,17};
        case 'I': return {14,4,4,4,4,4,14};
        case 'K': return {17,18,20,24,20,18,17};
        case 'L': return {16,16,16,16,16,16,31};
        case 'M': return {17,27,21,21,17,17,17};
        case 'N': return {17,25,25,21,19,19,17};
        case 'O': return {14,17,17,17,17,17,14};
        case 'P': return {30,17,17,30,16,16,16};
        case 'R': return {30,17,17,30,20,18,17};
        case 'S': return {15,16,16,14,1,1,30};
        case 'T': return {31,4,4,4,4,4,4};
        case 'U': return {17,17,17,17,17,17,14};
        case 'V': return {17,17,17,17,17,10,4};
        case 'X': return {17,17,10,4,10,17,17};
        case 'Y': return {17,17,10,4,4,4,4};
        case '0': return {14,17,19,21,25,17,14};
        case '1': return {4,12,4,4,4,4,14};
        case '2': return {14,17,1,2,4,8,31};
        case '3': return {30,1,1,14,1,1,30};
        case '4': return {2,6,10,18,31,2,2};
        case '5': return {31,16,16,30,1,1,30};
        case '6': return {14,16,16,30,17,17,14};
        case '7': return {31,1,2,2,4,4,4};
        case '8': return {14,17,17,14,17,17,14};
        case '9': return {14,17,17,15,1,1,14};
        case '-': return {0,0,0,31,0,0,0};
        default: return {};
    }
}

inline bool reversed(const town::Airfield& a) {
    return a.along.x*a.side.y-a.along.y*a.side.x<0.;
}

// Reflect the inscription inside its own rectangle on left-handed fields.
// The face normals remain outward. The final airfield transform swaps the
// triangle winding exactly once, together with the rest of the structure.
inline void text(MeshBuilder& m,const Frame& f,float x,float y,float depth,
                 std::string_view word,float h,bool mirror) {
    const float sy=h/7, sx=sy*.82f;
    float start=-.5f*(6.f*float(word.size())-1.f);
    for (char c : word) {
        const auto mask=glyph(c);
        for (int j=0;j<7;) {
            // Merge identical rows and adjacent dots before making faces.
            int end=j+1;
            while (end<7 && mask[end]==mask[j]) ++end;
            for (int k=0;k<5;) {
                if (!(mask[j] & (16u>>k))) { ++k; continue; }
                const int from=k++;
                while (k<5 && (mask[j] & (16u>>k))) ++k;
                const float l=(start+float(from))*sx, r=(start+float(k))*sx;
                m.face(f,{{x+(mirror ? -r : l),y+(3.5f-end)*sy},
                          {x+(mirror ? -l : r),y+(3.5f-j)*sy}},depth);
            }
            j=end;
        }
        start+=6.f;
    }
}

// Plane silhouette on vertical wayfinding signs and apron markers.
inline void plane(MeshBuilder& m,const Frame& f,float x,float y,float depth,float h) {
    const auto at=[&](float u,float v){return f.at(x+h*u,y+h*v,depth);};
    m.face(f,{{x-.055f*h,y-.47f*h},{x+.055f*h,y+.426f*h}},depth);
    m.tri(at(-.055f,.426f),at(.055f,.426f),at(0,.5f),{0,0},{.11f,0},{.055f,.074f});
    for (float side : {-1.f,1.f}) {
        const auto wing=[&](float span,float start,float width,float sweep,float tip) {
            const auto a=at(.055f*side,start), b=at(side*span,start-sweep);
            const auto c=at(side*span,start-sweep+tip),d=at(.055f*side,start+width);
            if (side>0) m.quad(a,b,c,d,{0,0},{span,0},{span,tip},{0,width});
            else m.quad(a,d,c,b,{0,0},{0,width},{span,tip},{span,0});
        };
        wing(.467f,.028f,.161f,.152f,.073f);
        wing(.178f,-.421f,.087f,.054f,.055f);
    }
}
} // namespace gen::air_sign
