#version 450

layout(location = 0) in vec2 inUV;
layout(location = 1) in vec3 inWorldPos;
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

layout(set = 0, binding = 1) uniform sampler2D depthMap;

layout(push_constant) uniform VolPC {
    vec4 posRadius;
    vec4 colorMode;
} pc;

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
        p *= 2.02;
        a *= 0.5;
    }
    return v;
}

float linearizeOrtho(float z) {
    // Soft intersection fade in NDC depth [0..1] (works seamlessly with ortho)
    return z;
}

void main() {
    float t = ubo.camPosTime.w;
    vec2 sUV = clamp(gl_FragCoord.xy * ubo.screenParams.zw, 0.0, 1.0);
    float sceneD = texture(depthMap, sUV).r;
    float curD = gl_FragCoord.z;
    float softDepth = smoothstep(0.0, 0.045, linearizeOrtho(sceneD) - linearizeOrtho(curD));

    if (pc.colorMode.a < 0.5) {
        // Soft feathered moonlight shaft (ZERO sharp triangle edge, ZERO floor moiré!)
        float horiz = pow(sin(clamp(inUV.x, 0.0, 1.0) * 3.14159265), 2.8);
        float vert = smoothstep(0.0, 0.24, inUV.y) * smoothstep(1.0, 0.22, inUV.y);
        float dust = 0.65 + 0.55 * fbm(vec2(inUV.x * 5.0 + t * 0.06, inUV.y * 4.0 - t * 0.09));
        float alpha = horiz * vert * dust * softDepth * (0.14 + ubo.moonColorFlash.w * 0.14);
        outColor = vec4(pc.colorMode.rgb * alpha, alpha);
    } else {
        // Swirling FBM ground mist illuminated dynamically by warm fire & cold moon!
        vec2 centered = (inUV - 0.5) * 2.0;
        float radial = smoothstep(1.0, 0.28, length(centered));
        float fog = fbm(inWorldPos.xz * 0.34 + vec2(t * 0.055, -t * 0.032));
        float fog2 = fbm(inWorldPos.xz * 0.62 - vec2(t * 0.03, t * 0.045));
        float density = smoothstep(0.32, 0.85, fog * 0.65 + fog2 * 0.35) * radial * softDepth;

        vec3 mistCol = pc.colorMode.rgb;
        for (int i = 0; i < ubo.counts.x; ++i) {
            float d = length(inWorldPos.xz - ubo.lights[i].posRadius.xz);
            float rad = ubo.lights[i].posRadius.w;
            if (d < rad) {
                float att = clamp(1.0 - d / rad, 0.0, 1.0);
                mistCol += ubo.lights[i].colorIntensity.rgb * ubo.lights[i].colorIntensity.w * att * att * 0.075;
            }
        }
        float alpha = density * 0.20;
        outColor = vec4(mistCol * alpha, alpha);
    }
}
