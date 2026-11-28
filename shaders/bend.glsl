// Bushes pushed aside (src/bushes.hpp, Instancing::setBends): up to 8 plant instances, found
// by their base, lean with their top's offset, more the higher up (and sink a little to keep
// their length). uBendCount = 0 (the default) leaves every instance alone.
uniform int uBendCount;
uniform vec4 uBendAt[8];  // xyz base (render space), w height (m)
uniform vec2 uBendBy[8];  // the top's offset (xz, m)

// pos: an instance's vertex after its transform (mesh space), base: the instance's position.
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
