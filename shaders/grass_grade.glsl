float grassRise(vec2 tint,vec2 offset) {
    vec2 grade=(vec2(floatBitsToUint(tint)&2047u)-1024.f)/2048.f;
    return dot(grade,offset);
}
