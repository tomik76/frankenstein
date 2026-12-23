#version 450

layout(location = 0) in vec2 inUV;
layout(location = 0) out float outAO;

layout(set = 0, binding = 0) uniform sampler2D aoMap;
layout(set = 0, binding = 1) uniform sampler2D depthMap;
layout(set = 0, binding = 2) uniform sampler2D normalMap;

layout(push_constant) uniform BlurPC {
    vec2 texelStep;
    float radius;
    float pad;
} pc;

void main() {
    float cD = texture(depthMap, inUV).r;
    if (cD >= 0.9999) {
        outAO = 1.0;
        return;
    }
    vec3 cN = normalize(texture(normalMap, inUV).xyz);

    const float weights[5] = float[](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);
    float sum = texture(aoMap, inUV).r * weights[0];
    float wSum = weights[0];

    for (int i = 1; i < 5; ++i) {
        for (int s = -1; s <= 1; s += 2) {
            vec2 uv = clamp(inUV + pc.texelStep * float(i * s) * pc.radius, 0.0, 1.0);
            float d = texture(depthMap, uv).r;
            vec3 n = normalize(texture(normalMap, uv).xyz);
            float wD = exp(-abs(d - cD) * 420.0);
            float wN = pow(max(dot(cN, n), 0.0), 8.0);
            float w = weights[i] * wD * wN;
            sum += texture(aoMap, uv).r * w;
            wSum += w;
        }
    }

    outAO = clamp(sum / max(wSum, 1e-4), 0.12, 1.0);
}
