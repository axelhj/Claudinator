const uint kForestCrowns = 0x464F5253u;
const uint kNoDistantForest = 4096u;
float crownScale(vec3 foot, float species) {
    vec3 ray = uEye - foot;
    float range = length(ray);
    float fullHeight = species<.01 ? 3740. : 4200.;
    float fade = smoothstep(3250.*uDrawDistanceScale,fullHeight*uDrawDistanceScale,range);
    fade *= 1. - smoothstep(11000.,19000.,range);
    // Seen directly from above, the filtered forest surface fills the
    // pixel. A vertical strip there would only add a thin dark line.
    fade *= 1. - smoothstep(.47,.86,abs(ray.y)/max(1.,range));
    // The seasonal atlas already contains the bare deciduous branches.
    return fade*sqrt(uPineTone.w);
}
