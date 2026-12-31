vec3 bend(vec3 pos,vec3 base,float rise) {
    vec3 root=base+uOffset;
    for (int i=0;i<uBendCount;++i) {
        if (length(root-uBendAt[i].xyz)>.05) continue;
        float h=max(uBendAt[i].w,.1),t=clamp((pos.y-base.y)/h,0.,1.4);
        vec2 by=uBendBy[i]*t*t;
        pos.xz+=by;
        pos.y-=.5*dot(by,by)/h;
        return pos;
    }

    // Pin the roots, including grass cards on graded ground. Resolve the
    // closest footprint once so two adjacent cars cannot double the bend.
    float height=clamp(pos.y-base.y-rise,0.,1.6);
    if (uTrackCount==0 || height<=0.) return pos;
    float weight=0.;
    vec2 side=vec2(0.);
    for (int i=0;i<uTrackCount;++i) {
        vec4 at=uTrackAt[i],box=uTrackBox[i];
        vec3 delta=root-at.xyz;
        if (abs(delta.y)>1.5) continue;
        vec2 right=vec2(box.y,-box.x);
        float lateral=dot(delta.xz,right),along=dot(delta.xz,box.xy);
        float edge=abs(lateral)-box.w;
        if (edge>.55 || along>box.z+.55 || along< -box.z-.55-at.w) continue;
        float amount=(1.-smoothstep(-.1,.55,edge))*(1.-smoothstep(-.1,.55,along-box.z))
                    *(1.-smoothstep(0.,.55+at.w,-along-box.z));
        if (amount>weight) {
            weight=amount;
            side=right*(lateral<0. ? -1. : 1.);
        }
    }
    pos.xz+=side*(.91*height*weight);
    pos.y-=.68*height*weight*weight;
    return pos;
}
