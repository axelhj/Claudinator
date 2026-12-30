// The depth and colour snapshots are both from the current opaque pass.
// Work in camera-relative metres, including during a render-scale change.
layout(binding = 18) uniform sampler2D uCoastColour;

vec4 coastalReflection(vec3 origin, vec3 ray, float dist, float weight) {
    float strength = uCoastReflection*weight*(1.-smoothstep(110.,300.,dist))
                   * smoothstep(.014,.09,ray.y);
    if (strength < .006) return vec4(0.);
    vec2 size = vec2(uSceneSize);
    vec4 clip0 = uViewProj*vec4(origin,1.);
    vec4 slope = uViewProj*vec4(ray,0.);
    float stepLength = max(.38,.011*dist);
    float t = stepLength;
    for (int i=0; i<10; ++i) {
        vec4 clip = clip0+t*slope;
        if (clip.w<=0.) break;
        vec2 uv = .5*(clip.xy/clip.w+1.);
        vec2 edge = min(uv,1.-uv);
        if (min(edge.x,edge.y)<=.001) break;
        ivec2 px = clamp(ivec2(uv*size),ivec2(0),uSceneSize-1);
        float depth = texelFetch(uSceneDepth,px,0).r;
        if (depth>0.) {
            vec4 p = uInvViewProj*vec4((vec2(px)+.5)*2./size-1.,depth,1.);
            // A depth crossing is valid only above the waterline and
            // within this step. Discard foreground silhouettes and sand.
            float gap = clip.w-1./max(p.w,1e-7);
            float tolerance = .28+.95*stepLength;
            if (gap>=0. && gap<tolerance && p.y>p.w*(origin.y+.035)) {
                float fade = smoothstep(.002,.065,min(edge.x,edge.y));
                fade *= 1.-smoothstep(.67,1.,gap/tolerance);
                fade *= 1.-smoothstep(75.,190.,t);
                fade *= smoothstep(.035,.46,p.y/p.w-origin.y);
                vec2 pixel = clamp(uv*size,vec2(.5),size-.5);
                vec2 sampleAt = pixel/vec2(textureSize(uCoastColour,0));
                vec3 rgb = textureLod(uCoastColour,sampleAt,0.).rgb;
                return vec4(rgb,strength*fade);
            }
        }
        stepLength *= 1.68;
        t += stepLength;
    }
    return vec4(0.);
}
