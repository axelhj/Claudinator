// Interior surfaces use their own lighting, sheltered from outdoor shadows and clouds.
vec3 indoorLook(uint material, vec3 tint, vec3 normal, vec3 position, vec2 uv) {
    const uint kFloorBoards = 31u, kFloorTile = 32u;
    if (material != kConcreteLayer && material != kFloorBoards && material != kFloorTile)
        return tint * (0.65 + 0.18 * abs(normal.y) + 0.065 * normal.x);

    vec3 tile = vec3(uv / kMaterialTile, float(material));
    vec4 colour = texture(uAlbedo, tile), detail = texture(uDetail, tile);
    vec3 n = normalize(cotangentFrame(normal, position, uv) * tangentNormal(detail));
    const vec3 lamp = vec3(0.42, 0.85, 0.32);
    float diffuse = 0.52 * detail.b + 0.35 * max(dot(n, lamp), 0.0);
    vec3 view = normalize(uCameraPos - position);
    float highlight = pow(max(dot(n, normalize(lamp + view)), 0.0), mix(55.0, 8.0, colour.a));
    return tint * colour.rgb * diffuse + vec3(0.045 * (1.0 - colour.a) * highlight);
}
