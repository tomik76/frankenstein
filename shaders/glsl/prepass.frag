#version 450

layout(location = 0) in vec3 inViewNormal;
layout(location = 1) in vec3 inViewPos;
layout(location = 2) in vec3 inWorldPos;

layout(push_constant) uniform ObjPC {
    mat4 model;
    vec4 baseColor;
    vec4 emissiveLayer;
    vec4 matParams;
    vec4 extra;
} pc;

layout(location = 0) out vec4 outNormalRough;

void main() {
    vec3 n = normalize(inViewNormal);
    vec3 v = normalize(-inViewPos);
    // Safe for inverted cylinder/torus winding under VK_CULL_MODE_NONE
    if (dot(n, v) < 0.0) n = -n;
    outNormalRough = vec4(n, clamp(pc.matParams.x, 0.05, 1.0));
}
