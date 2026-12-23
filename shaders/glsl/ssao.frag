#version 450

layout(location = 0) in vec2 inUV;
layout(location = 0) out float outAO;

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

layout(set = 0, binding = 1) uniform sampler2D depthMap;
layout(set = 0, binding = 2) uniform sampler2D normalMap;

vec3 reconstructViewPos(vec2 uv, float depth) {
    vec4 clip = vec4(uv * 2.0 - 1.0, depth, 1.0);
    vec4 vp = ubo.invProj * clip;
    return vp.xyz / max(abs(vp.w), 1e-6);
}

float interleavedGradientNoise(vec2 p) {
    return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
}

void main() {
    float centerDepth = texture(depthMap, inUV).r;
    if (centerDepth >= 0.9999) {
        outAO = 1.0;
        return;
    }

    vec3 P = reconstructViewPos(inUV, centerDepth);
    vec3 N = normalize(texture(normalMap, inUV).xyz);

    float angle = interleavedGradientNoise(gl_FragCoord.xy) * 6.2831853;
    float ca = cos(angle), sa = sin(angle);
    mat2 rot = mat2(ca, -sa, sa, ca);

    vec3 up = abs(N.z) < 0.99 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
    vec3 T = normalize(cross(up, N));
    vec3 B = cross(N, T);

    const float radius = 0.85;
    const float bias = 0.035;
    float occ = 0.0;

    // 16 cosine-weighted hemisphere directions (spiral)
    const int SAMPLES = 16;
    for (int i = 0; i < SAMPLES; ++i) {
        float fi = (float(i) + 0.5) / float(SAMPLES);
        float phi = float(i) * 2.3999632;
        float rXY = sqrt(fi);
        vec2 disk = rot * (vec2(cos(phi), sin(phi)) * rXY);
        float zH = sqrt(max(0.0, 1.0 - fi));

        vec3 hemiDir = T * disk.x + B * disk.y + N * zH;
        float scale = mix(0.18, 1.0, fi * fi);
        vec3 sp = P + hemiDir * (radius * scale);

        vec4 sc = ubo.proj * vec4(sp, 1.0);
        vec2 suv = sc.xy / max(abs(sc.w), 1e-6) * 0.5 + 0.5;
        if (suv.x < 0.0 || suv.x > 1.0 || suv.y < 0.0 || suv.y > 1.0) continue;

        float sDepth = texture(depthMap, suv).r;
        if (sDepth >= 0.9999) continue;

        vec3 sPos = reconstructViewPos(suv, sDepth);
        float rangeCheck = smoothstep(0.0, 1.0, radius / max(abs(P.z - sPos.z), 1e-3));
        // Right-handed view space: closer to camera = larger (less negative) Z
        occ += (sPos.z >= sp.z + bias ? 1.0 : 0.0) * rangeCheck;
    }

    float ao = 1.0 - (occ / float(SAMPLES));
    outAO = clamp(pow(clamp(ao, 0.0, 1.0), 1.85), 0.14, 1.0);
}
