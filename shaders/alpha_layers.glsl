vec4 compositeAlphaLayers(vec4 colour[4], float depth[4], uint id[4], float minDepth) {

    // The projected shadow quad bounds a volume. Its front depth is for
    // rejecting occlusion only. Fading crowns must composite above the floor.
    if (id[2]==0x80000002u) depth[2]=min(depth[2],1.e-12);
    float weight[4];
    for (int i = 0; i < 4; ++i) {
        float total = 0.0;
        for (int j = 0; j < 4; ++j) if (id[j] == id[i]) total += colour[j].a;
        weight[i] = 1.0 / max(1.0, total);
    }
    vec4 result = vec4(0.0);
    for (int i = 0; i < 4; ++i) {
        if (depth[i] <= minDepth) continue;
        vec4 opacity = vec4(0.0);
        for (int j = 0; j < 4; ++j) {
            if (id[j] == id[i] || depth[j] < depth[i] || (depth[j] == depth[i] && j <= i)) continue;

            int first = j;
            for (int k = 0; k < j; ++k)
                if (id[k] == id[j]) first = min(first, k);
            opacity[first] += colour[j].a * weight[j];
        }
        vec4 uncovered = 1.0 - clamp(opacity, 0.0, 1.0);
        result += colour[i] * (weight[i] * uncovered.x * uncovered.y * uncovered.z * uncovered.w);
    }
    return result;
}
