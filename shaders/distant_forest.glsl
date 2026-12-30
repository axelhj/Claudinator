// Match gen::treeline::kCrowns and Renderer::kNoDistantForest.
// The top row stores its unscaled lift. Shrink that lift continuously
// before individual stands become too small to affect the skyline.
const uint kForestCrowns = 0x464F5253u;
const uint kNoDistantForest = 4096u;
float crownScale(vec3 foot, float pine) {
    vec3 ray = uEye - foot;
    float range = length(ray);
    float fade = smoothstep(2960.*uDrawDistanceScale,4150.*uDrawDistanceScale,range);
    fade *= 1. - smoothstep(11000.,19000.,range);
    // Seen directly from above, the filtered forest surface fills the
    // pixel. A vertical strip there would only add a thin dark line.
    fade *= 1. - smoothstep(.47,.86,abs(ray.y)/max(1.,range));
    float broadleaf = smoothstep(.71,.95,uForestTone.w);
    return fade * sqrt(uPineTone.w) * mix(.64+.36*broadleaf,1.,pine);
}
