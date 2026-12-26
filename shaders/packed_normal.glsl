vec3 octNormal(uint bits) {
    vec2 f = vec2(float(bits & 0xfffu), float((bits >> 12) & 0xfffu)) / 4095.0 * 2.0 - 1.0;
    vec3 n = vec3(f, 1.0 - abs(f.x) - abs(f.y));
    float t = max(-n.z, 0.0);
    n.xy += mix(vec2(t), vec2(-t), greaterThanEqual(n.xy, vec2(0.0)));
    return normalize(n);
}
