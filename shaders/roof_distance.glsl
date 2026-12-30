// The last office LOD uses just two roof triangles. Retain the main
// shapes as filtered coverage on the roof when the meshes disappear.
float rooftopBox(vec2 p, vec2 a, vec2 b, vec2 width) {
    vec2 span = clamp(.5 + (p-a)/width, 0., 1.) - clamp(.5 + (p-b)/width, 0., 1.);
    return span.x * span.y;
}

void distantRooftop(uint id, vec2 p, inout vec3 base) {
    vec2 size = .5 * vec2((id>>17u)&127u, (id>>10u)&127u);
    vec2 footprint = max(fwidth(p), vec2(.15));
    float metres = max(footprint.x,footprint.y);
    float visibility = 1. - smoothstep(2.8, 7.5, metres);
    if (visibility <= 0.) return;

    float inset = .75 + .37 * float((id>>8u)&3u);
    float end = 6. + .5 * float((id>>4u)&15u);
    vec3 surface = base;
    float rim = rooftopBox(p, vec2(.55), size-.55, footprint);
    surface *= .69 + .31*rim;
    float entry = rooftopBox(p, vec2(inset, end-6.7), vec2(inset+1.57,end), footprint);
    float path = rooftopBox(p,vec2(inset+.22,end+.16),vec2(size.x-2.03,end+1.19),footprint);
    surface = mix(surface, mix(surface,vec3(.18),.45),path);
    surface = mix(surface, vec3(.24,.23,.22),entry);

    uint banks = (id>>2u)&3u;
    if (banks!=0u) {
        float width = min(min(size.x-inset-4.67,size.x*.562),banks==3u ? 6.6 : 8.48);
        float depth = banks==3u ? 1.986 : min(4.26,size.y-7.92);
        vec2 a = vec2(size.x-1.37-width,1.25);
        vec2 b = a + vec2(width,depth);
        float cover = rooftopBox(p,a,b,footprint);
        vec3 tone = banks==2u ? vec3(.022,.035,.067) : vec3(.155,.166,.167);
        if (banks==1u) {
            cover -= rooftopBox(p,a+vec2(0,.796),b-vec2(0,.796),footprint);
            tone = vec3(.058,.093,.041);
        }
        surface = mix(surface,tone,cover);
    }
    uint unit = id&3u;
    if (unit!=0u) {
        vec2 d = unit==3u ? vec2(2.53,1.8) : unit==2u ? vec2(1.52) : vec2(1.25,.85);
        float cover = rooftopBox(p-size+vec2(2.6,3.2),-d,d,footprint);
        surface = mix(surface,unit==3u ? vec3(.44,.327,.20) : vec3(.125,.138,.145),cover);
    }
    base = mix(base,surface,visibility);
}
