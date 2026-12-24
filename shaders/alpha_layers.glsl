vec4 compositeAlphaLayers(vec4 colour[3], float depth[3], uint id[3], float minDepth) {
    // Complementary representations share coverage but keep their own surface depths.
    float weight[3];
    for (int i = 0; i < 3; ++i) {
        float total = 0.0;
        for (int j = 0; j < 3; ++j) if (id[j] == id[i]) total += colour[j].a;
        weight[i] = 1.0 / max(1.0, total);
    }
    vec4 result = vec4(0.0);
    for (int i = 0; i < 3; ++i) {
        if (depth[i] <= minDepth) continue;
        int a = (i + 1) % 3, b = (i + 2) % 3;
        float fa = id[a] != id[i] && (depth[a] > depth[i] || (depth[a] == depth[i] && a > i)) ? colour[a].a * weight[a] : 0.0;
        float fb = id[b] != id[i] && (depth[b] > depth[i] || (depth[b] == depth[i] && b > i)) ? colour[b].a * weight[b] : 0.0;
        float visible = id[a] == id[b] ? 1.0 - fa - fb : (1.0 - fa) * (1.0 - fb);
        result += colour[i] * (weight[i] * visible);
    }
    return result;
}
