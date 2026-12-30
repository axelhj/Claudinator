// Several trees on a single contour, with no material or tree atlas
// lookup. As the crowns merge, integrate their shape before sampling
// the edge so a moving camera does not alternate between tips and gaps.
vec3 crownColour(vec2 uv,vec3 stand,vec3 pos) {
    float pine = stand.x;
    float u = uv.x*(3.25 + 2.45*stand.y + pine) + .71*stand.z;
    float detail = 1.-smoothstep(.18,.56,fwidth(u));
    float x = abs(2.*uv.x-1.);
    float edge = abs(2.*fract(u)-1.);
    float scallop = mix(.42,mix(edge*edge,edge,pine),detail);
    float top = (.95-.82*x*x*x*x) * (1.-(.17+.24*pine)*scallop);
    if (uv.y>top) discard;
    float exposure = clamp(uv.y+.15*stand.y-.10*scallop,0.,1.);
    vec3 oak = vec3(.115,.185,.034)*uForestTone.rgb;
    if (uForestTone.r>1.6)
        oak *= mix(vec3(1.14,1.47,.84),vec3(.68,.62,.81),smoothstep(.16,.88,stand.z));
    vec3 leaf = mix(oak,vec3(.051,.117,.052)*uPineTone.rgb,pine);
    leaf = mix(leaf,vec3(.53,.57,.60),uWeather.x*(.15+.52*pine)*(.48+.65*exposure));
    float shade = (uDebugOff&32u)==0u ? .21+.57*exposure : .87;
    vec3 sky = skyIrradiance(vec3(0.,1.,0.));
    vec3 sun = kSunColor*kSunIlluminance*(.13+.75*max(kSunDir.y,0.))/PI;
    vec3 colour = shade*leaf*(.61*sky+.85*sun*surfaceCloudShadow(pos));
    vec3 ray = pos-uCameraPos;
    return nightLight(mix(colour,fogRadiance(normalize(ray),length(ray)),fogAmount(uCameraPos,pos)));
}
