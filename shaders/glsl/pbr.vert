#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inTangent;

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec2 outUV;
layout(location = 3) out vec4 outTangent;
layout(location = 4) out vec4 outShadowCoord;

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
    vec3 localPos = inPos;
    // Gentle ghost/sway vertex displacement
    if (pc.extra.w > 0.001) {
        float t = uFrame.camPosTime.w;
        localPos.x += sin(t * 2.8 + localPos.y * 3.2) * pc.extra.w;
        localPos.z += cos(t * 2.3 + localPos.y * 2.7) * pc.extra.w;
    }

    vec4 worldPos = pc.model * vec4(localPos, 1.0);
    mat3 normalMat = mat3(transpose(inverse(pc.model)));
    outWorldPos = worldPos.xyz;
    outNormal = normalize(normalMat * inNormal);
    outTangent = vec4(normalize(normalMat * inTangent.xyz), inTangent.w);
    outUV = inUV * pc.matParams.z;
    outShadowCoord = uFrame.lightViewProj * worldPos;
    gl_Position = uFrame.viewProj * worldPos;
}
