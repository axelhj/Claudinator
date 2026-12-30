#pragma once

#include "scene.hpp"

namespace gen::drain {

inline constexpr float half=.319f,radius=.176f;

// Partition the channel, including the dark recesses. All strips share
// boundaries with the pavement and are cut to the same terrain triangles.
template<class Tile>
void cover(float x,float y,bool open,int lod,const Tile& tile) {
    constexpr Surface iron{Material::Aluminum,{.237f,.235f,.206f}};
    constexpr Surface edge{Material::Aluminum,{.321f,.319f,.295f}};
    constexpr Surface hole{Material::Concrete,{.056f,.062f,.061f}};
    const float l=x-half,r=x+half,lo=y-radius,hi=y+radius;
    if (lod) {
        tile(l,r,lo,hi,open ? Surface{Material::Aluminum,{.16f,.165f,.149f}} : iron);
        return;
    }
    const float a=lo+.034f,b=hi-.034f;
    tile(l,r,lo,a,edge);
    tile(l,r,b,hi,edge);
    if (open) {
        // Six crossbars, five drainage slots.
        for (int i=0;i<11;++i) {
            const float p=l+i*.058f,q=i==10 ? r : l+(i+1)*.058f;
            tile(p,q,a,b,i%2 ? hole : iron);
        }
    } else {
        const float u=l+.052f,v=r-.052f;
        tile(l,u,a,b,edge);
        tile(v,r,a,b,edge);
        tile(u,v,a,y-.042f,iron);
        tile(u,v,y+.042f,b,iron);
        // Two lifting slots on a solid inspection plate.
        tile(u,u+.053f,y-.042f,y+.042f,hole);
        tile(v-.053f,v,y-.042f,y+.042f,hole);
        tile(u+.053f,v-.053f,y-.042f,y+.042f,iron);
    }
}

} // namespace gen::drain
