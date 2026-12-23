#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in float inAlpha;
layout(location = 2) in vec4 inColor;

layout(push_constant) uniform BillboardsPC {
    mat4 viewProj;
} pc;

layout(location = 0) out vec4 outColor;

void main() {
    outColor = vec4(inColor.rgb * 4.5, inColor.a * inAlpha);
    gl_Position = pc.viewProj * vec4(inPos, 1.0);
}
