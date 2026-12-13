                                                                                             
                                                                                             
                                                                           
uniform int uBendCount;
uniform vec4 uBendAt[8];                                          
uniform vec2 uBendBy[8];                             

                                                                                             
vec3 bend(vec3 pos, vec3 base) {
    for (int i = 0; i < uBendCount; ++i) {
        if (length(base + uOffset - uBendAt[i].xyz) > 0.05) continue;
        float h = max(uBendAt[i].w, 0.1), t = clamp((pos.y - base.y) / h, 0.0, 1.4);
        vec2 by = uBendBy[i] * t * t;
        pos.xz += by;
        pos.y -= 0.5 * dot(by, by) / h;
    }
    return pos;
}
