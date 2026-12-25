                                                                                       
vec3 indoorLook(uint material, vec3 tint, vec3 normal, vec3 position, vec2 uv) {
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
