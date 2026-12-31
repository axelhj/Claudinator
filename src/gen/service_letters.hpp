#pragma once

#include "mesh.hpp"

#include <array>
#include <string_view>

namespace gen::lettering {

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
        case 'J': return {7,2,2,2,2,18,12};
        case 'K': return {17,18,20,24,20,18,17};
        case 'L': return {16,16,16,16,16,16,31};
        case 'M': return {17,27,21,21,17,17,17};
        case 'N': return {17,25,25,21,19,19,17};
        case 'O': return {14,17,17,17,17,17,14};
        case 'P': return {30,17,17,30,16,16,16};
        case 'Q': return {14,17,17,17,21,18,13};
        case 'R': return {30,17,17,30,20,18,17};
        case 'S': return {15,16,16,14,1,1,30};
        case 'T': return {31,4,4,4,4,4,4};
        case 'U': return {17,17,17,17,17,17,14};
        case 'V': return {17,17,17,17,17,10,4};
        case 'W': return {17,17,17,21,21,21,10};
        case 'X': return {17,17,10,4,10,17,17};
        case 'Y': return {17,17,10,4,4,4,4};
        case 'Z': return {31,1,2,4,8,16,31};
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
        case 'd': return {1,1,15,17,17,17,15};
        case '.': return {0,0,0,0,0,4,4};
        case '-': return {0,0,0,31,0,0,0};
        default: return {};
    }
}

inline void strokes(std::string_view word,float sx,float sy,const auto& rect) {
    float start=-.5f*(6.f*float(word.size())-1.f);
    for (char c : word) {
        const auto mask=glyph(c);
        for (int j=0;j<7;) {
            int end=j+1;
            while (end<7 && mask[end]==mask[j]) ++end;
            for (int k=0;k<5;) {
                if (!(mask[j] & (16u>>k))) { ++k; continue; }
                const int from=k++;
                while (k<5 && (mask[j] & (16u>>k))) ++k;
                const float l=(start+float(from))*sx, r=(start+float(k))*sx;
                rect(l,r,(3.5f-end)*sy,(3.5f-j)*sy);
            }
            j=end;
        }
        start+=6.f;
    }
}

inline void text(MeshBuilder& m,const Frame& f,float x,float y,float depth,
                 std::string_view word,float h,bool mirror) {
    strokes(word,h/7*.82f,h/7,[&](float l,float r,float b,float t) {
        m.face(f,{{x+(mirror ? -r : l),y+b},{x+(mirror ? -l : r),y+t}},depth);
    });
}

}
