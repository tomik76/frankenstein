#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inTangent;

struct GPULight {
    vec4 posRadius;
    vec4 colorIntensity;
};

layout(set = 0, binding = 0, std140) uniform FrameUBO {
    mat4 view;
    mat4 proj;
    mat4 viewProj;
    mat4 lightViewProj;
    vec4 camPosTime;
    vec4 moonDirIntensity;
    vec4 moonColorFlash;
    vec4 ambientFogDensity;
    vec4 fogColorDarkness;
    vec4 playerPosLamp;
    ivec4 counts;
    GPULight lights[16];
} uFrame;

layout(push_constant) uniform ObjectPC {
    mat4 model;
    vec4 baseColor;
    vec4 emissiveLayer;
    vec4 matParams;
    vec4 extra;
} pc;

void main() {
    vec4 worldPos = pc.model * vec4(inPos, 1.0);
    gl_Position = uFrame.lightViewProj * worldPos;
}
