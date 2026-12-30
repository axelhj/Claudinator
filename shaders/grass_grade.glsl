// Match packPlants. Offset is the horizontal distance from the planted
// root in world axes. Fading and snow shorten blades above this plane.
float grassRise(vec2 tint,vec2 offset) {
    vec2 grade=(vec2(floatBitsToUint(tint)&2047u)-1024.f)/2048.f;
    return dot(grade,offset);
}
