float grassRise(vec2 tint,vec2 offset) {
    vec2 grade=(vec2(floatBitsToUint(tint)&2047u)-1024.f)/2048.f;
    return dot(grade,offset);
}

// Give each short spray a different bearing. The three broad strips
// fan around the root and the middle strip survives the last LOD.
vec2 grassScatter(vec2 root, float u, uint id) {
    if (root.y == 0.f) return root;
    uint seed = id >> 8u;
    float spin = float(seed & 255u) * (1.f/255.f);
    if ((id & (16u|64u)) == 0u) {
        vec2 axis = normalize(vec2(.72f,sign(root.y)*(.38f+.52f*spin)));
        return axis*root.x + vec2(-axis.y,axis.x)*root.y;
    }
    float across = (u-.5f) * .50f;
    vec2 axis = normalize(vec2(.46f,spin*2.f-1.f));
    vec2 jitter = vec2(float((seed>>8u)&63u),float((seed>>14u)&63u))/63.f-.5f;
    return root + (axis-vec2(1.f,0.f))*across + .145f*jitter;
}
