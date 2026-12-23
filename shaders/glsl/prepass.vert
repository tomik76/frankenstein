#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inTangent;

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

layout(push_constant) uniform ObjPC {
    mat4 model;
    vec4 baseColor;
    vec4 emissiveLayer;
    vec4 matParams;
    vec4 extra;
} pc;

layout(location = 0) out vec3 outViewNormal;
layout(location = 1) out vec3 outViewPos;
layout(location = 2) out vec3 outWorldPos;

void main() {
    vec4 wp = pc.model * vec4(inPos, 1.0);
    vec4 vp = ubo.view * wp;
    mat3 normalMat = mat3(transpose(inverse(pc.model)));
    vec3 wn = normalize(normalMat * inNormal);
    outViewNormal = mat3(ubo.view) * wn;
    outViewPos = vp.xyz;
    outWorldPos = wp.xyz;
    gl_Position = ubo.proj * vp;
}
