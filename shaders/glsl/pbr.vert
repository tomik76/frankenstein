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

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec2 outUV;
layout(location = 3) out vec4 outTangent;
layout(location = 4) out vec4 outShadowCoord;
layout(location = 5) out float outLocalY;

void main() {
    int flags = int(pc.matParams.w + 0.5);
    vec3 pos = inPos;

    // Gentle ghostly cloth sway
    if (pc.extra.w > 0.0001) {
        float t = ubo.camPosTime.w;
        float sway = sin(t * 2.8 + pos.y * 3.1) * pc.extra.w * (1.0 - clamp(pos.y * 0.45, 0.0, 0.8));
        pos.x += sway;
    }

    vec4 wp = pc.model * vec4(pos, 1.0);
    mat3 normalMat = mat3(transpose(inverse(pc.model)));
    vec3 wn = normalize(normalMat * inNormal);
    vec3 wt = normalize(mat3(pc.model) * inTangent.xyz);
    float tw = inTangent.w;

    vec2 uv = inUV * pc.matParams.z;
    // Clean box-projected world-space UVs for walls & floors (no stretched/herringbone bricks!)
    if ((flags & 32) != 0) {
        vec3 an = abs(wn);
        if (an.y >= an.x && an.y >= an.z) {
            uv = wp.xz * 0.5 * pc.matParams.z;
            wt = vec3(1.0, 0.0, 0.0);
            tw = 1.0;
        } else if (an.x >= an.z) {
            uv = vec2(wp.z, -wp.y) * 0.42 * pc.matParams.z;
            wt = vec3(0.0, 0.0, 1.0);
            tw = 1.0;
        } else {
            uv = vec2(wp.x, -wp.y) * 0.42 * pc.matParams.z;
            wt = vec3(1.0, 0.0, 0.0);
            tw = 1.0;
        }
    }

    outWorldPos = wp.xyz;
    outNormal = wn;
    outUV = uv;
    outTangent = vec4(wt, tw);
    outShadowCoord = ubo.lightViewProj * wp;
    outLocalY = inPos.y;
    gl_Position = ubo.viewProj * wp;
}
