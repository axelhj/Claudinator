void shadeWindows(vec3 view, vec3 geomN, bool leaf, inout vec3 base, inout float roughness,
                  inout vec3 f0, inout float metallic, inout float occlusion, inout vec3 n, inout vec3 emissive) {
    if (vWindowId != 0u && vMaterial != kFenceMaterial && vMaterial != kSignMaterial && !leaf) {
        // Room space for interior mapping: x along +u, y along +v, z into the wall; metres.
        vec3 dpdu, dpdv;
        uvTangents(vWorldPos, vUv, dpdu, dpdv);
        vec2 metres = max(vec2(length(dpdu), length(dpdv)), vec2(1e-4));
        vec2 uvFootprint = fwidth(vUv);
        vec3 ray = -view;
        vec3 dir = vec3(dot(ray, dpdu) / metres.x, dot(ray, dpdv) / metres.y, -dot(ray, geomN));
        if (vMaterial == kGlassMaterial && (vWindowId >> 31) == 0u && (uDebugOff & 4u) == 0u) {
            // Glass strips: uv.x counts panes, each pane is its own window (pane 0 = the id
            // itself); bits 20..27 (the "tenant" of that floor) stay shared. Rooms span a few
            // panes, or the whole floor when open plan.
            float pane = max(floor(vUv.x - 1e-3), 0.0);
            uint id = vWindowId & ~kWindowStrip;
            uint room = id;
            vec2 span = vec2(0.0);
            if ((vWindowId & kWindowStrip) != 0u) {
                if (pane > 0.0)
                    id = (id & 0xFFF00000u) | ((id ^ windowHash(uint(pane))) & 0x000FFFFFu) | 1u;
                uint tenant = (id >> 20) & 0xFFu;
                float n = windowRand(tenant, 20u) < 0.35
                              ? 64.0
                              : max(round(mix(3.5, 7.0, windowRand(tenant, 21u)) / metres.x), 1.0);
                float k = floor(vUv.x / n);
                room = windowHash(vWindowId ^ uint(k + 1.0));
                span = (vec2(k, k + 1.0) * n - pane) * metres.x;
            }
            emissive = windowLook(id, room, vec2(vUv.x - pane, vUv.y), metres, dir, span, vColor,
                                  max(uvFootprint.x, uvFootprint.y), base, roughness, f0);
            if ((vWindowId & kWindowStrip) != 0u && (uDebugOff & 2u) == 0u)
                stripMullions(id, vUv, metres, dpdu / metres.x, dpdv / metres.y, geomN, vColor,
                              base, roughness, metallic, f0, occlusion, n, emissive);
        }
        if ((vWindowId >> 31) != 0u && (uDebugOff & 8u) == 0u) {  // LOD2 wall with painted windows: blend in glass
            uint winId;
            float resolved;
            float cover = paintedWindow(vWindowId, vUv, winId, resolved);
            float distanceToWindow = length(uCameraPos - vWorldPos);
            float visibleLight = 1.0 - smoothstep(4500.0, 10000.0, distanceToWindow);
            vec3 gEmit = paintedRoomLight(winId, resolved) * visibleLight * uDaylight.z;
            vec3 gBase = vec3(0.07), gF0 = vec3(0.06);
            float gRough = 0.09;
            base = mix(base, gBase, cover);
            roughness = mix(roughness, gRough, cover);
            f0 = mix(f0, gF0, cover);
            metallic *= 1.0 - cover;
            occlusion = mix(occlusion, 1.0, cover);
            n = normalize(mix(n, geomN, cover));
            emissive = gEmit * cover;
        }
    }
}
