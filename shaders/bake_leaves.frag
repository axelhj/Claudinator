#version 460 core
#include "draw.glsl"


#include "foliage.glsl"

layout(location = 0) in vec2 vNdc;


layout(location = 0) out vec4 oLeaf;

// Grow paired leaves on staggered lateral twigs. The midrib runs all the
// way back to the attachment point. This runs only during texture baking.
float twig(uint seed,vec2 uv) {
    vec2 p=vec2(uv.x,uv.y-.5);
    float s=p.y<0.?-1.:1.;
    p.y=abs(p.y);
    float shade=p.y<.004*(1.1-.85*p.x) && p.x<.94 ? .47 : 0.;
    const int count=10;
    for (int i=0;i<count;++i) {
        uint h=seed+uint(i)*73u+uint(s>0.)*101u;
        float start=.028+.084*float(i)+.037*foliageRand(h,0u);
        float extent=sqrt(max(.0,1.-pow(abs(start-.39)*1.84,2.)));
        vec2 axis=vec2(min(.22,.91-start),.41*extent)*(.73+.25*foliageRand(h,1u));
        vec2 q=p-vec2(start,0.);
        float t=dot(axis,q)/dot(axis,axis);
        if(t<-.18 || t>1.3) continue;
        vec2 d=normalize(axis);
        vec2 side=vec2(d.y,-d.x);
        if(t>0. && t<1. && abs(dot(q,side))<.003) shade=max(shade,.56);
        for(int j=0;j<2;++j) {
            float sign=j==0?-1.:1.;
            float step=clamp(floor(t*7.-.32),0.,6.);
            float u=(step+.06+.31*float(j))/7.;
            vec2 rel=q-u*axis;
            uint leaf=h+uint(step)*53u+uint(j);
            vec2 dir=normalize(d+side*sign*(.88+.77*foliageRand(leaf,2u)-.7*u));
            float len=.044+.032*foliageRand(leaf,3u);
            float x=dot(rel,dir)/len;
            float y=abs(dot(rel,vec2(-dir.y,dir.x)))/len;
            if(x>0. && x<1. && y<1.49*x*(1.-x))
                shade=max(shade,(.57+.77*foliageRand(leaf,5u))*(.77+.22*x+.12*smoothstep(0.,.04,y)));
        }
    }
    return shade;
}

void main() {
    vec2 uv = vNdc * 0.5 + 0.5;
    float s;
    if (uLayer >= 30) s=twig(uint(uLayer)*139u,uv);
    else if (uLayer < 2) {
        vec2 q = uv * kShellTile;
        s = uLayer == 0 ? leafShell(1u, q, 0.0, 0.55, 0.24, 3u, 0.68, kShellTile)
                        : leafShell(2u, q, 0.0, 0.87, 0.094, 7u, 0.68, kShellTile);
    } else {
        int kind = (uLayer - 2) / kLeafVariants;
        uint seed = uint((uLayer - 2) % kLeafVariants) * 7919u + 13u;
        if (kind == 0) s = leafCard(seed, uv, 0.0, 7.0, 0.55, 0.24, 3u, 0.74);
        else if (kind == 1) s = leafCard(seed, uv, 0.0, 10.0, 0.89, 0.085, 6u, 0.71);
        else if (kind == 2) s = leafCard(seed, uv, 0.0, 10.0, 0.55, 0.27, 3u, 0.7);
        else if (kind == 5) s = mossCard(seed, uv, 0.0);
        else if (kind == 4 || kind == 6) s = bladesCard(seed, uv, 0.0, kind == 6);
        else s = leafCard(seed, uv, 0.0, 5.0, 0.4, 0.36, 2u, 0.5);
    }
    float cover = s > 0.0 ? foliageAlpha : 0.0;
    oLeaf = vec4(s * cover / 1.5, cover, 0.0, 1.0);
}
