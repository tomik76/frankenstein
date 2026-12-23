#version 450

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

layout(push_constant) uniform VolPC {
    vec4 posRadius; // xyz = center, w = radius
    vec4 colorMode; // rgb = color, a = mode (0=moonbeam shaft, 1=ground mist)
} pc;

layout(location = 0) out vec2 outUV;
layout(location = 1) out vec3 outWorldPos;

void main() {
    const vec2 corners[6] = vec2[](
        vec2(-0.5, 0.0), vec2( 0.5, 0.0), vec2( 0.5, 1.0),
        vec2(-0.5, 0.0), vec2( 0.5, 1.0), vec2(-0.5, 1.0)
    );
    vec2 c = corners[gl_VertexIndex];
    vec3 wp;
    if (pc.colorMode.a < 0.5) {
        // Slanted soft moonlight shaft billboard (zero hard cone edges!)
        vec3 right = normalize(vec3(ubo.view[0][0], ubo.view[1][0], ubo.view[2][0]));
        vec3 axis = normalize(ubo.moonDirIntensity.xyz);
        float w = mix(pc.posRadius.w * 2.2, pc.posRadius.w * 1.15, c.y);
        wp = pc.posRadius.xyz + right * (c.x * w) + axis * (c.y * 8.4);
    } else {
        // Horizontal ground-hugging FBM mist sheet
        wp = pc.posRadius.xyz + vec3(c.x * pc.posRadius.w * 2.0, 0.0, (c.y - 0.5) * pc.posRadius.w * 2.0);
    }

    outUV = vec2(c.x + 0.5, c.y);
    outWorldPos = wp;
    gl_Position = ubo.viewProj * vec4(wp, 1.0);
}
