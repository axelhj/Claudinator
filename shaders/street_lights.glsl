vec3 cityBounce(vec3 diffuse, vec3 n, float occlusion, vec3 ray) {
    float night = uDaylight.y * uDaylight.y * uSkyGlow;
    if (night < .001) return vec3(0.);
    float lift = (.82 + .28 * n.y) * (1. + .38 * uWeather.z);
    float local = 1. - smoothstep(122500., 2250000., dot(ray, ray));
    vec3 fill = mix(vec3(.153, .132, .117), vec3(.127, .131, .151), .5 + .5*n.y);
    return fill * diffuse * (night * occlusion * lift * local);
}

vec3 signals(vec3 normal,vec3 base) {
    vec3 glow=vec3(0.);
    for (int i=0;i<int(uFacadeCount.w);++i) {
        vec4 signal=uFacades[4*int(uFacadeCount.x)+i];
        vec3 delta=signal.xyz-vWorldPos;
        float d2=max(dot(delta,delta),.001);
        float diffuse=max(0.,dot(normal,delta)*inversesqrt(d2));
        if (signal.w<0.) {
            if (d2>=144.) continue;
            vec3 tint=signal.w< -1.5 ? vec3(1.,.036,.02) : vec3(.022,.20,1.);
            float pulse=(1.-smoothstep(25.,144.,d2))*(.26+uDaylight.z);
            glow+=tint*(.065+diffuse)*pulse*11./(2.4+d2);
        } else {
            float cutoff=1.-smoothstep(900.,4096.,d2);
            glow+=vec3(1.,.049,.012)*(signal.w*cutoff*(.08+diffuse)*105./(9.+d2));
        }
    }
    return base*glow;
}

vec3 lanterns(vec3 n, vec3 base, vec3 view, float roughness) {
    if (uDaylight.z < .005 || uFacadeCount.y < .5) return vec3(0.);
    vec3 eyeRay = vWorldPos-uCameraPos;
    float cutoff = max(9.,uFacadeCount.z);
    if (dot(eyeRay,eyeRay) > cutoff*2.+950.) return vec3(0.);
    vec3 light = vec3(0.);
    for (int i=0; i<int(uFacadeCount.y); ++i) {
        vec4 lamp = uFacades[191-i];
        vec3 ray = lamp.xyz-vWorldPos;
        float d2 = dot(ray,ray);
        float falloff = d2/(121.*lamp.w*lamp.w);
        if (falloff>=1. || ray.y < -.9*lamp.w) continue;
        vec3 eye = lamp.xyz-uCameraPos;
        float weight = 1.-smoothstep(.59*cutoff,cutoff,dot(eye,eye));
        vec3 l = ray*inversesqrt(max(d2,.001));
        float lambert = max(0.,dot(n,l));
        float road = smoothstep(1.05,1.52,lamp.w);
        float cone = smoothstep(mix(-.43,.04,road),mix(.21,.56,road),l.y);
        float attenuation = (1.-falloff)*(1.-falloff) / (.21+4.4*falloff);
        vec3 hue = mix(vec3(1.,.60,.26),vec3(1.,.79,.52),road);
        if (abs(lamp.w-.78)<.001) hue=vec3(.39,.73,.81);
        float spec = 0.;
        if (roughness<.78) {
            vec3 sum = view+l;
            float h = clamp(dot(n,sum)*inversesqrt(max(.001,dot(sum,sum))),0.,1.);
            spec = pow(h,mix(105.,12.,roughness)) * (1.-smoothstep(.19,.78,roughness));
        }
        light += hue*(base+.37*spec)*lambert*(weight*cone*attenuation);
    }
    return light * uDaylight.z;
}

vec3 headlightGlow(vec3 normal, vec3 albedo) {
    if (uDaylight.z < 0.01) return vec3(0.0);
    float amount = 0.0;
    for (int i = 0; i < uHeadlightCars; ++i) {
        vec3 delta = vWorldPos - uHeadlightPosition[i].xyz;
        if (dot(delta, delta) > 6400.0) continue;
        vec3 forward = normalize(uHeadlightDirection[i].xyz + vec3(0.0, -0.035, 0.0));
        vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), forward));
        for (int side = -1; side <= 1; side += 2) {
            vec3 ray = delta - right * (float(side) * uHeadlightPosition[i].w);
            float d = max(length(ray), 0.2);
            ray /= d;
            float cone = smoothstep(0.94, 0.99, dot(ray, forward));
            float incidence = clamp(dot(normal, -ray) * 2.0, 0.0, 1.0);
            float falloff = (1.0 - smoothstep(50.0, 80.0, d)) / (1.0 + d * d / 380.0);
            amount += cone * incidence * falloff * 7.5;
        }
    }
    return albedo * amount * uDaylight.z * vec3(1.0, 0.91, 0.74);
}
