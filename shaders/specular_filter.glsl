// Cover the sun's angular radius and the change in surface normal over
// a pixel. A subpixel glint now spreads rather than blinking in motion.
float specularFootprint(vec3 dx, vec3 dy) {
    return .0045f*.0045f + min(.048f, .11f * (dot(dx,dx) + dot(dy,dy)));
}

float specularAlpha(float roughness, float angularVariance) {
    float a = roughness * roughness;
    return sqrt(a*a + angularVariance);
}

float distributionGGX(float NdotH, float a) {
    float a2 = a * a;
    // Keep precision at the peak even when the half vector rounds up.
    float nh2 = min(1.f, NdotH * NdotH);
    float d = (1.f - nh2) + nh2 * a2;
    return a2 / (PI * d * d);
}
