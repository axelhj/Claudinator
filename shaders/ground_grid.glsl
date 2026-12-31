// Keep the coarse cell address exact even at the edge of a chart. A
// float world position can advance a metre at a time there. Only the
// small remainder and camera-relative offset participate in derivatives.
// The two rotation coefficients and denominator encode the original
// texture scale. Their largest sum, 133, fits the signed chart range.
struct GroundGrid {
    ivec2 origin;
    vec2 uv;
};

GroundGrid groundGrid(ivec2 anchor, vec2 local, ivec2 axis, int denominator) {
    ivec2 numerator = axis * anchor.x + ivec2(-axis.y, axis.x) * anchor.y;
    ivec2 coarse = numerator / denominator;
    vec2 remainder = vec2(numerator - coarse * denominator);
    mat2 rotation = mat2(vec2(axis), vec2(-axis.y, axis.x));
    return GroundGrid(coarse, (remainder + rotation * local) / float(denominator));
}
