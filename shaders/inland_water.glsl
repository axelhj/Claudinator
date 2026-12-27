    if (vMaterial == 33u) {
        bool pool = vWindowId == 2u;
        vec2 p = pool ? vUv : vWorldPos.xz + uRenderOrigin;
        float fp = max(length(dFdx(p)), length(dFdy(p)));
        float ripples = 1.0 - smoothstep(0.25, 2.2, fp);
        float river = pool ? 0.0 : step(0.5, vUv.y);
        vec2 flow = vNormal.xz * (2.1 * river);
        vec2 q = p - flow * uCloudTime;
        vec2 warp = vec2(terrainNoise(p / 23.0, fp / 23.0),
                         terrainNoise(p / 31.0 + 19.0, fp / 31.0)) - 0.5;
        float a = terrainNoise(q / 2.4 + 1.4 * warp + vec2(0.04, 0.13) * uCloudTime, fp / 2.4) - 0.5;
        float b = terrainNoise(vec2(q.y, -q.x) / 3.8 - warp + vec2(-0.09, 0.05) * uCloudTime, fp / 3.8) - 0.5;
        vec3 n = normalize(vec3(0.11 * a * ripples, 1.0, 0.14 * b * ripples));
        if (uWeather.y > 0.) {
            vec2 splash = rainSlope(p, fp, uCloudTime);
            n = normalize(n + vec3(splash.x, 0., splash.y) * .19);
        }
        float fresnel = 0.023 + 0.977 * pow(1.0 - max(dot(n, v), 0.0), 5.0);
        vec3 shallow = river > 0.5 ? vec3(0.12, 0.24, 0.19) : vec3(0.085, 0.23, 0.19), deep = vec3(0.019, 0.078, 0.105);
        float path = vUv.x / max(0.38, dot(n, v));
        vec3 bed = shallow * mix(0.86, 1.14, terrainNoise(p / 1.8, fp / 1.8));
        vec3 body = river > 0.5 ? mix(deep, bed, exp(-1.2 * path)) : mix(shallow, deep, smoothstep(0.0, 12.0, vUv.x));
        if (pool) {

            vec2 tile = p*3.0 + vec2(a,b)*.24;
            vec2 line = abs(fract(tile+.5)-.5);
            float joint = (1.-smoothstep(.012,.065+fp,min(line.x,line.y)))*(1.-smoothstep(.018,.11,fp));
            float ripple = sin(6.*p.x+2.7*b+uCloudTime)+sin(8.*p.y+3.*a-.89*uCloudTime);
            float glimmer = (1.-smoothstep(.02,.23+fp,abs(ripple)))*ripples;
            body = vec3(.026,.38,.55)*(.91+.24*a+.43*glimmer)+vec3(.11,.14,.12)*joint;
            body *= .56+.44*sunShadow(vWorldPos,vec3(0,1,0));
            fresnel = min(.7,.12+.6*fresnel);
        }
        vec3 reflected = textureLod(uEnvMap, reflect(-v, n), mix(1.5, 0.6, ripples)).rgb;
        vec3 water = mix(body, reflected, fresnel);
        float fog = fogAmount(uCameraPos, vWorldPos);
        oColor = vec4(nightLight(mix(water, fogRadiance(-v, length(uCameraPos - vWorldPos)), fog)), 1.0);
        return;
    }
