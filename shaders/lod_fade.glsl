// LOD dither fade (src/renderer.hpp, src/instancing.hpp). Two LODs of the same thing are
// drawn together while one replaces the other; vFade (flat, from the vertex shader) is the
// first one's weight. uDither 1 draws the first LOD, keeping pixels whose screen noise lies
// below the weight; 2 draws the second, keeping the rest. Every pixel is drawn by exactly one.
// 0 = no fade.
uniform int uDither;

// Interleaved gradient noise (Jimenez 2014): an even threshold in [0, 1) per pixel.
float lodFadeNoise(vec2 pixel) {
    return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
}

bool lodFadeKeep(float weight) {
    if (uDither == 0) return true;
    bool first = lodFadeNoise(floor(gl_FragCoord.xy)) < weight;
    return uDither == 1 ? first : !first;
}
