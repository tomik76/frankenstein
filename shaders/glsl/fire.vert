#version 450

layout(location = 0) in vec3 inPos;       // instance flame base world pos
layout(location = 1) in float inWidth;    // instance width
layout(location = 2) in float inHeight;   // instance height
layout(location = 3) in float inSeed;     // instance seed
layout(location = 4) in float inIntensity;// instance HDR brightness
layout(location = 5) in float inSmokeAmt; // unused/reserved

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

layout(location = 0) out vec2 outUV;      // y=0 base, y=1 tip
layout(location = 1) out float outSeed;
layout(location = 2) out float outIntensity;

void main() {
    const vec2 corners[6] = vec2[](
        vec2(-0.5, 0.0), vec2( 0.5, 0.0), vec2( 0.5, 1.0),
        vec2(-0.5, 0.0), vec2( 0.5, 1.0), vec2(-0.5, 1.0)
    );
    vec2 c = corners[gl_VertexIndex];
    // Upright camera-facing billboard
    vec3 right = normalize(vec3(ubo.view[0][0], ubo.view[1][0], ubo.view[2][0]));
    vec3 up = vec3(0.0, 1.0, 0.0);

    float t = ubo.camPosTime.w;
    float wobble = 1.0 + 0.08 * sin(t * 14.0 + inSeed * 7.1) + 0.05 * sin(t * 23.0 + inSeed * 3.3);
    vec3 wp = inPos + right * (c.x * inWidth * wobble) + up * (c.y * inHeight * wobble);

    outUV = vec2(c.x + 0.5, c.y);
    outSeed = inSeed;
    outIntensity = inIntensity;
    gl_Position = ubo.viewProj * vec4(wp, 1.0);
}
