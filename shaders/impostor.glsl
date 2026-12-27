const uint kImpostorMaterial = 18u;
layout(binding = 6) uniform sampler2DArray uImpostorAlbedo;

bool impostorKeep(uint id, vec2 uv, out vec4 albedo) {
    float base = float(((id>>1u)&127u)*17u);
    bool top = (id&1u)!=0u;
    uint view = (id>>8u)&15u;
    float f = float((id>>12u)&255u)/255.;
    float delta = 0.;
    if ((id>>27u)!=0u) {
        float t = min(1.,uv.y*31./float(id>>27u));
        delta = float(bitfieldExtract(int(id),20,7))*(1./320.)*t*t;
    }
    else if (!top) {
        // Approximate the front of a rounded crown. Reproject only its
        // interior, leaving roots and the outer silhouette in their own frame.
        float x=uv.x*2.-1.;
        float y=(uv.y-.68)*3.25;
        delta=-.094*max(0.,1.-x*x-y*y);
    }
    vec2 a = uv-vec2(f*delta,0.);
    vec2 b = uv+vec2((1.-f)*delta,0.);
    float lod=textureQueryLod(uImpostorAlbedo,uv).x;
    float stem = top ? 0. : 1.-smoothstep(.34,.61,uv.y);
    float threshold=mix(.49,.29,smoothstep(0.,4.,lod));
    threshold=mix(threshold,.035,stem*smoothstep(2.,5.,lod));
    albedo = textureLod(uImpostorAlbedo,vec3(a,base+(top ? 16. : float(view))),lod);
    if (abs(a.x-.5)>.5) albedo=vec4(0.);
    float coverage=albedo.a;
    if (f>0.) {
        vec4 next = textureLod(uImpostorAlbedo,vec3(b,base+float((view+1u)&15u)),lod);
        if (abs(b.x-.5)>.5) next=vec4(0.);
        // Move the outline in small coherent patches. A uniform half-way
        // threshold doubles every bough at once. Per-pixel noise breaks twigs.
        // Keep the entire lower fork on the same side of the transition.
        // Otherwise a limb can switch views independently of its trunk.
        float edge=.5+smoothstep(.41,.6,uv.y)*(.16*sin(uv.y*54.+uv.x*23.)+.12*sin(uv.x*84.-uv.y*67.));
        float turn=smoothstep(edge-.19,edge+.19,f);
        coverage=mix(albedo.a,next.a,turn);
        albedo=mix(albedo,next,f);
    }
    albedo.rgb/=max(albedo.a,.001);
    return coverage>=threshold;
}

float impostorOpacity(uint layer, vec3 view) {
    float overhead = smoothstep(0.50, 0.82, view.y);
    return (layer & 1u) == 0u ? 1.0 - overhead : overhead;
}
