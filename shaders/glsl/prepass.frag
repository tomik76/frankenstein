#version 450

layout(location = 0) in vec3 inViewNormal;
layout(location = 1) in vec3 inViewPos;
layout(location = 2) in vec3 inWorldPos;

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

layout(location = 0) out vec4 outNormalRough;

void main() {
    int flags = int(pc.matParams.w + 0.5);
    if ((flags & 512) != 0 && (ubo.counts.w & 16) != 0) {
        vec3 eye = ubo.playerPosLamp.xyz;
        if (inWorldPos.y > (eye.y - 1.0) + 0.62) {
            vec3 cFwd = normalize(ubo.camPosTime.xyz - eye);
            vec3 vP = inWorldPos - eye;
            if (dot(vP, cFwd) > 0.25) {
                vec3 cR = normalize(cross(vec3(0.0, 1.0, 0.0), cFwd));
                vec3 cU = cross(cFwd, cR);
                float dx = dot(vP, cR) / 5.4;
                float dy = (dot(vP, cU) - 0.85) / 6.4;
                if (dx * dx + dy * dy < 1.0) discard;
            }
        }
    }
    vec3 n = normalize(inViewNormal);
    vec3 v = normalize(-inViewPos);
    if (dot(n, v) < 0.0) n = -n;
    outNormalRough = vec4(n, clamp(pc.matParams.x, 0.05, 1.0));
}
