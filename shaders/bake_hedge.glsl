// Bake small overlapping leaves into the clipped foliage. The random
// orientations repeat on the material period, including the veins.
void hedgeLeaves(inout Surface s,vec2 p) {
    const ivec2 cells=ivec2(28,33);
    vec2 grid=p*vec2(cells)/kMaterialTile;
    ivec2 base=ivec2(floor(grid));
    float clump=fbm(p,5,265),grain=noise(p,88,279);
    vec3 core=vec3(.039,.073,.021)*(.66+.63*clump+.29*grain);
    vec3 colour=core;
    float high=0.,fold=0.;
    for (int j=0;j<9;++j) {
        ivec2 id=base+ivec2(j%3-1,j/3-1);
        vec2 shift=vec2(hash(id,cells,260),hash(id,cells,261));
        vec2 d=grid-vec2(id)-.18-.64*shift;
        float age=hash(id,cells,262);
        float angle=hash(id,cells,263)*6.2831853;
        vec2 axis=vec2(cos(angle),sin(angle));
        vec2 q=vec2(dot(d,axis),dot(d,vec2(-axis.y,axis.x)));
        q/=vec2(.79,.43)*(.80+.48*shift.x);
        float outline=1.-q.x*q.x-abs(q.y)*(.62+.38*abs(q.y));
        if (outline<=0.) continue;
        float mask=smoothstep(.0,.14,outline);
        float lift=(.24+.56*age+.19*outline)*mask;
        if (lift<=high) continue;
        high=lift;
        float rib=1.-smoothstep(.0,.13,abs(q.y));
        fold=.12*mask*(rib+q.y);
        vec3 leaf=mix(vec3(.061,.108,.023),vec3(.19,.278,.078),age);
        colour=mix(core,leaf*(.8+.28*outline+.13*grain+.22*q.y+.14*rib),mask);
    }
    s.albedo=colour*(.66+.73*clump);
    s.roughness=.91-.24*high;
    s.height=.011*(high+fold)+.019*clump+.0017*grain;
    s.ao=.65+.35*high;
}
