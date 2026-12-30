#pragma once

#include "gen/historic_merchant.hpp"

namespace gen::stone::historic {

// These are loose goods on an already placed counter. They inherit the
// room's clearance checks and add no new collision boxes to the aisle.
template<class Box>
void displayStock(const Trade& merchant,const Box& box,float u,float v,Rng& r) {
    constexpr Surface paper{Material::TrimPaint,{.958f,.86f,.631f}};
    constexpr Surface brass{Material::Aluminum,{.817f,.586f,.252f}};
    constexpr Surface oak{Material::TrimPaint,{.43f,.237f,.11f}};
    constexpr Surface scarlet{Material::TrimPaint,{.765f,.111f,.054f}};
    constexpr Surface water{Material::TrimPaint,{.094f,.447f,.545f}};
    constexpr Surface hill{Material::TrimPaint,{.326f,.465f,.194f}};
    constexpr Surface ink{Material::TrimPaint,{.104f,.07f,.055f}};
    const Surface brand{Material::TrimPaint,merchant.paint};
    const Surface covers[]{brand,oak,scarlet,hill,water};
    const auto volume=[&](float x,float z) {
        const auto cover=r.pick(covers);
        const float h=r.uniform(1.047f,1.187f);
        box(x,z,.048f,.126f,.79f,h,cover);
        box(x,z+.133f,.043f,.009f,h-.091f,h-.059f,brass);
        box(x,z,.038f,.112f,h,h+.016f,paper);
    };
    if (merchant.emblem==Emblem::Book) {
        for (int k=-3;k<=3;++k) volume(u+.106f*k,v-.2f);
        for (int k=0;k<4;++k) {
            const float x=u+(k-1.5f)*.39f,z=v+.166f;
            for (int j=0;j<2+(k%2);++j) {
                const auto cover=r.pick(covers);
                const float y=.79f+j*.059f;
                box(x,z,.144f,.177f,y,y+.059f,cover);
                box(x,z+.182f,.134f,.008f,y+.014f,y+.044f,paper);
            }
        }
        return;
    }
    if (merchant.emblem==Emblem::Compass) {
        // A cloth folio, open coastal chart, route rule and atlas rack.
        const float x=u-.204f;
        box(x,v,.51f,.349f,.79f,.829f,brand);
        box(x,v,.482f,.323f,.829f,.846f,paper);
        box(x,v,.419f,.263f,.846f,.861f,water);
        box(x-.226f,v,.19f,.258f,.861f,.877f,hill);
        box(x+.045f,v+.085f,.083f,.102f,.861f,.877f,hill);
        box(x+.249f,v-.087f,.054f,.065f,.861f,.877f,hill);
        box(x-.138f,v-.024f,.145f,.009f,.877f,.892f,scarlet);
        box(x+.268f,v+.209f,.115f,.018f,.861f,.886f,brass);
        for (int i=0;i<4;++i) volume(u+.413f+.107f*i,v-.105f);
        return;
    }
    if (merchant.emblem==Emblem::Gift) {
        for (int i=0;i<5;++i) {
            const auto body=r.pick(covers);
            const float x=u+(i-2)*.319f,z=v+(i%2 ? .069f : -.067f);
            const float h=r.uniform(.99f,1.134f);
            box(x,z,.133f,.174f,.79f,h,body);
            box(x,z,.143f,.184f,h-.033f,h+.01f,body);
            box(x,z,.018f,.188f,h+.01f,h+.027f,brass);
            box(x,z,.145f,.017f,h+.01f,h+.03f,brass);
            for (float end:{-.191f,.191f}) box(x,z+end,.018f,.01f,.79f,h+.027f,brass);
        }
        return;
    }
    // A small framed painting, a wooden stand and labelled paint pots.
    const float x=u-.194f;
    box(x,v-.116f,.342f,.152f,.79f,.849f,oak);
    box(x,v-.116f,.402f,.034f,.849f,1.491f,oak);
    box(x,v-.075f,.371f,.012f,.876f,1.465f,paper);
    box(x,v-.054f,.327f,.013f,.919f,1.413f,water);
    box(x+.174f,v-.031f,.058f,.011f,1.237f,1.352f,brass);
    box(x,v-.031f,.327f,.011f,.919f,1.061f,hill);
    box(x-.178f,v-.031f,.149f,.011f,1.061f,1.147f,hill);
    for (int i=0;i<4;++i) {
        const float a=u+.414f+(i%2)*.207f,z=v+(i<2 ? -.16f : .092f);
        box(a,z,.084f,.087f,.79f,.982f,paper);
        box(a,z,.087f,.09f,.834f,.908f,covers[i]);
        box(a,z,.077f,.079f,.982f,1.022f,ink);
    }
}

}
