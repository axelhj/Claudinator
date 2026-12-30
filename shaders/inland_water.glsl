    if (vMaterial == 33u) {
        bool pool = vWindowId == 2u;
        vec2 p = pool ? vUv : vWorldPos.xz;
        ivec2 grid = pool ? ivec2(0) : ivec2(uRenderOrigin);
        float fp = max(length(dFdx(p)),length(dFdy(p)));
        float river = pool ? 0. : step(.5,vUv.y);
        vec2 flow = vNormal.xz * (2.1*river);
        FreshWave wave = inlandWaves(p,grid,flow,uCloudTime,fp);
        vec2 slope = wave.slope*(pool ? .61 : 1.);
        if (uWeather.y>0.) slope += .19*rainSlope(p,fp,uCloudTime);
        vec3 n = normalize(vec3(slope.x,1.,slope.y));
        float sun = cloud*sunShadow(vWorldPos,vec3(0,1,0));
        float ndv = clamp(dot(n,v),0.,1.);
        float fresnel = .023+.977*pow(1.-ndv,5.);
        float fog = fogAmount(uCameraPos,vWorldPos);
        vec3 body;
        float flecks = 0.;
        if (pool) {
            vec2 tile = p*3.+slope*1.1;
            vec2 line = abs(fract(tile+.5)-.5);
            float joint = (1.-smoothstep(.012,.065+fp,min(line.x,line.y)))*(1.-smoothstep(.018,.11,fp));
            float ripple = sin(6.*p.x+8.*slope.y+uCloudTime)+sin(8.*p.y+9.*slope.x-.89*uCloudTime);
            float glimmer = (1.-smoothstep(.02,.23+fp,abs(ripple)))*(1.-smoothstep(.25,2.2,fp));
            body = vec3(.026,.38,.55)*(.81+.24*wave.height+.43*glimmer)+vec3(.11,.14,.12)*joint;
            fresnel = min(.7,.12+.6*fresnel);
        } else {
            // Light sand and gravel show through in the first few metres.
            // At grazing angles a longer path through the water obscures them.
            float depth = max(.0,vUv.x);
            float path = depth/max(.52,ndv);
            float shoal = inlandSwell(p,grid,ivec2(3,2),13).x;
            float grit = mix(.5,inlandSwell(p+wave.slope,grid,ivec2(3,4),2).x,1.-smoothstep(.11,.74,fp));
            vec3 sand = mix(vec3(.113,.145,.074),vec3(.34,.32,.196),shoal)*(.68+.62*grit);
            float green = smoothstep(.13,.88,.43*shoal+.57*wave.wind);
            vec3 shelf = mix(vec3(.028,.178,.169),vec3(.053,.169,.103),green);
            vec3 deep = mix(vec3(.009,.042,.062),vec3(.014,.079,.075),wave.wind);
            if (river>.5) {
                shelf = mix(shelf,vec3(.082,.151,.078),.53);
                deep = mix(deep,vec3(.022,.072,.054),.6);
            }
            vec3 water = mix(deep,shelf,exp(-.39*path));
            body = mix(water,sand,exp(-2.61*path));
            // Break the contact line into flecks of foam and eddies.
            float curl = smoothstep(.68,1.04,wave.height+.17*(grit-.5));
            float bank = 1.-smoothstep(.024,.20+.26*shoal,depth);
            flecks = (.59*bank+.12*river)*curl*(1.-smoothstep(.065,.55,fp));
            float cover = mix(.96,.55,bank);
            fresnel *= (.67+.18*wave.gust)*cover;
            body *= .88+.22*wave.height+.08*grit;
        }
        body *= .46+.54*sun;
        vec3 ray = reflect(-v,n);
        float horizon = smoothstep(-.092,.15,ray.y);
        ray.y = .5*(ray.y+sqrt(ray.y*ray.y+.002));
        vec3 reflected = textureLod(uEnvMap,ray,.64+1.6*smoothstep(.035,.48,fp)).rgb;
        // A low ray sees the shaded bank rather than an unobstructed sky.
        // Keep the near-shore occlusion independent of the view heading.
        reflected *= mix(vec3(.22,.31,.28),vec3(1.),.29+.71*horizon) * (.58+.42*sun);
        vec3 water = mix(body,reflected,fresnel) + waterGlints(n,v,fp,sun);
        water = mix(water,vec3(.58,.68,.59)*(.45+.55*sun),flecks);
        vec3 haze = fogRadiance(-v,length(uCameraPos-vWorldPos));
        vec3 lamps = lanterns(n,body,v,.16);
        oColor = vec4(nightLight(mix(water,haze,fog)) + (1.-fog)*lamps,1.);
        return;
    }
