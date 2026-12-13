// Shared opaque/transparent partition. Partial alpha never writes opaque depth.
uniform bool uAlphaPass = false;
float fragmentAlpha = 1.0;
layout(location = 1) out vec4 oReveal;
void alphaPartition() {
    fragmentAlpha = clamp(fragmentAlpha, 0.0, 1.0);
    if (fragmentAlpha <= 0.001 || (uAlphaPass ? fragmentAlpha >= 0.999 : fragmentAlpha < 0.999)) discard;
}
void alphaOutput() {
    alphaPartition();
    if (uAlphaPass) {
        float weight = clamp(fragmentAlpha * 8.0 + 0.01, 0.01, 8.0);
        oColor = vec4(oColor.rgb * fragmentAlpha, fragmentAlpha) * weight;
        oReveal = vec4(fragmentAlpha);
    }
}
