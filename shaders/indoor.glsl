// Reflect the principal vertical faces into the stone without another
// scene pass. Local dimensions come from the same layout as the mesh.
vec3 lobbyStone(vec2 at, vec3 ray, vec3 base) {
    vec3 r = transpose(mat3(uModel)) * ray;
    float grazing = 1. - clamp(r.y, 0., 1.);
    vec2 ceiling = at + r.xz * (uLobbyCeiling.w / max(.05, r.y));
    vec2 grid = (ceiling - uLobbyCeiling.xy) / vec2(uLobbyCeiling.z, 1.48);
    vec2 d = abs(fract(grid) - vec2(.5, .31));
    float glow = exp(-dot(d, d) * 55.) * smoothstep(.16, .6, r.y);
    vec3 reflected = vec3(.87, .84, .8) + vec3(.54, .45, .32) * glow;
    float occlusion = 0.;
    for (int i = 0; i < 2; ++i) {
        vec4 face = i == 0 ? uLobbyLift : uLobbyDesk;
        if (face.z == 0.) continue;
        vec2 delta = at - face.xy;
        float along = min(abs(delta.x), abs(delta.x - face.w * 2.93));
        if (i == 1) along = abs(delta.x);
        float distanceToBase = length(vec2(max(0., along - face.z), delta.y));
        occlusion += .34 * exp(-distanceToBase * 3.2);
        if (delta.y < 0. || r.z >= -.001) continue;
        float t = -delta.y / r.z;
        float x = delta.x + r.x * t, y = r.y * t;
        float blur = .045 + .075 * t;
        float extent = abs(x) - face.z;
        if (i == 0 && face.w != 0.) extent = min(extent, abs(x - face.w * 2.93) - 1.7);
        float mask = 1. - smoothstep(-blur, blur, extent);
        mask *= 1. - smoothstep(-blur, blur, y - (i == 0 ? uLobbyCeiling.w : face.w));
        vec3 panel = vec3(.56, .51, .45);
        if (i == 0 && y < 2.45) {
            panel *= 1. - .52 * (1. - smoothstep(.71 - blur, .71 + blur, abs(x)));
            panel += vec3(.7, .61, .47) * exp(-abs(abs(x) - .78) / blur);
        }
        reflected = mix(reflected, panel, mask);
    }
    return mix(base, reflected, .19 + .38 * grazing) * (1. - occlusion);
}

                                                                                       
vec3 indoorLook(uint material, vec3 tint, vec3 normal, vec3 position, vec2 uv) {
    // Approximate the bright window bays and ceiling reveals in reflected
    // directions. Use local UVs for the brush grain to keep it fixed in motion.
    if (material == 9u || material == 25u) {
        vec3 eye = normalize(uCameraPos - position);
        vec3 ray = reflect(-eye, normal);
        float edge = pow(1.0 - clamp(dot(eye, normal), 0.0, 1.0), 4.0);
        float angle = atan(ray.x, ray.z + 1.e-6);
        float bays = pow(.5 + .5 * cos(angle * 10.0), 6.0);
        float ribbon = exp(-abs(ray.y - .43) * 24.);
        float soft = .5 + .5 * cos(angle * 5.0 + .6);
        if (material == 9u) {
            float grain = texture(uAlbedo, vec3(uv * vec2(.19, 4.2), 9.)).r;
            float sky = .24 + .62 * soft + .86 * bays + .32 * edge;
            sky += .32 * pow(.5 + .5 * cos(angle * 34. + .8), 8.);
            return tint * (sky * (.93 + .14 * grain) + .13 * normal.y) +
                   vec3(1., .87, .68) * (.44 * ribbon + .18 * pow(soft, 20.));
        }
        vec2 st = uv / vec2(1.7, .85);
        vec2 border = min(fract(st), 1. - fract(st));
        vec2 joint = smoothstep(vec2(0.), .004 + fwidth(st), border);
        vec3 grain = texture(uAlbedo, vec3(uv * .31, float(kConcreteLayer))).rgb;
        float diffuse = .78 + .09 * normal.y + .1 * max(0., dot(normal, normalize(vec3(.4,.6,.7))));
        float glossy = (.045 + .21 * edge) * (soft + .52 * bays + .58 * ribbon);
        vec3 stone = tint * (diffuse + .32 * (grain - .5)) + glossy;
        if (normal.y > .99 && uLobbyCeiling.w > 5.25)
            stone = lobbyStone(vec2(uv.x, -uv.y), ray, stone);
        else stone += vec3(.24, .17, .08) * exp(-abs(uv.y - uLobbyCeiling.w + .44) * 1.7);
        return stone * (.84 + .16 * joint.x * joint.y);
    }
    const uint kFloorBoards = 31u, kFloorTile = 32u;
    if (material != kConcreteLayer && material != kFloorBoards && material != kFloorTile) {
        vec3 light = normalize(vec3(0.52, 0.91, -0.37));
        float diffuse = 0.49 + 0.32 * max(0.0, dot(light, normal)) + 0.09 * normal.y;
        vec4 finish = texture(uAlbedo, vec3(uv / kMaterialTile, float(material)));
        float grain = dot(finish.rgb, vec3(.33));
        float weight = material == 22u ? .36 : .14;
        vec3 reflected = vec3(.06,.046,.03) * max(0.,-normal.y);
        return tint * (diffuse * mix(1.,.6 + grain,weight) + reflected);
    }

    vec3 tile = vec3(uv / kMaterialTile, float(material));
    vec4 colour = texture(uAlbedo, tile), detail = texture(uDetail, tile);
    vec3 n = normalize(cotangentFrame(normal, position, uv) * tangentNormal(detail));
    const vec3 lamp = vec3(0.42, 0.85, 0.32);
    float diffuse = 0.52 * detail.b + 0.35 * max(dot(n, lamp), 0.0);
    vec3 view = normalize(uCameraPos - position);
    float highlight = pow(max(dot(n, normalize(lamp + view)), 0.0), mix(55.0, 8.0, colour.a));
    return tint * colour.rgb * diffuse + vec3(0.045 * (1.0 - colour.a) * highlight);
}
