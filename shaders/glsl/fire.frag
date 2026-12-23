#version 450

layout(location = 0) in vec2 inUV;
layout(location = 1) in float inSeed;
layout(location = 2) in float inIntensity;

layout(location = 0) out vec4 outColor;

struct GPULight {
    vec4 posRadius;
    vec4 colorIntensity;
};

layout(set = 0, binding = 0) uniform FrameUBO {
    mat4 view;
    mat4 proj;
    mat4 invProj;
    mat4 viewProj;
    mat4 lightViewProj;
    mat4 reflectViewProj;
    vec4 camPosTime;
    vec4 screenParams;
    vec4 moonDirIntensity;
    vec4 moonColorFlash;
    vec4 ambientFogDensity;
    vec4 fogColorDarkness;
    vec4 playerPosLamp;
    vec4 pointShadowPosRad;
    ivec4 counts;
    GPULight lights[16];
} ubo;

float hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.23);
    return fract(p.x * p.y);
}

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    for (int i = 0; i < 4; ++i) {
        v += a * noise(p);
        p *= 2.08;
        a *= 0.5;
    }
    return v;
}

void main() {
    float t = ubo.camPosTime.w;
    vec2 p = vec2((inUV.x - 0.5) * 2.0, inUV.y);

    // Domain-warped rising flame turbulence
    vec2 nUV = vec2(p.x * 2.2, p.y * 2.8 - t * 4.4) + vec2(inSeed * 5.7, inSeed * 2.1);
    float warp = fbm(nUV * 1.15) - 0.5;
    p.x += warp * (0.28 + 0.72 * p.y);

    // Organic teardrop silhouette narrowing toward flickering tip
    float halfW = (1.0 - pow(clamp(p.y, 0.0, 1.0), 0.72)) * 0.78;
    float shape = 1.0 - abs(p.x) / max(halfW, 0.03);
    shape *= smoothstep(0.0, 0.14, p.y) * smoothstep(1.0, 0.18, p.y);

    float turb = fbm(vec2(p.x * 3.1, p.y * 3.8 - t * 6.2) + inSeed * 9.3);
    float heat = clamp(shape * 1.42 + (turb - 0.42) * 0.78 * (0.35 + p.y), 0.0, 1.0);
    if (heat < 0.05) discard;

    // Physical blackbody ramp: deep crimson -> amber-orange -> blinding yellow-white core
    vec3 col = mix(vec3(0.55, 0.04, 0.01), vec3(1.45, 0.36, 0.03), smoothstep(0.06, 0.42, heat));
    col = mix(col, vec3(2.8, 1.35, 0.22), smoothstep(0.38, 0.72, heat));
    col = mix(col, vec3(5.2, 4.4, 2.8), smoothstep(0.70, 0.96, heat));

    // Soft additive HDR halo
    float alpha = smoothstep(0.06, 0.38, heat);
    outColor = vec4(col * inIntensity * alpha, alpha);
}
