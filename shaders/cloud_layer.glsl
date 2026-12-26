const float kCloudBase = 1200.0;
const float kCloudTop = 3100.0;

vec2 cloudLayerInterval(float eyeHeight, float directionY) {
    if (abs(directionY) <= 1e-4)
        return eyeHeight < kCloudBase || eyeHeight > kCloudTop ? vec2(0.0) : vec2(0.0, 1e9);
    float base = (kCloudBase - eyeHeight) / directionY;
    float top = (kCloudTop - eyeHeight) / directionY;
    return max(vec2(min(base, top), max(base, top)), vec2(0.0));
}
