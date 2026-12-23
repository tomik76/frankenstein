#version 450

layout(set = 0, binding = 0) uniform sampler2D uInputTex;

layout(push_constant) uniform BlurPC {
    vec2 texelStep;
    float radius;
    float pad;
} pc;

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

void main() {
    const float weights[5] = float[5](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);
    vec3 result = texture(uInputTex, inUV).rgb * weights[0];
    vec2 stepUV = pc.texelStep * pc.radius;
    for (int i = 1; i < 5; ++i) {
        result += texture(uInputTex, inUV + stepUV * float(i)).rgb * weights[i];
        result += texture(uInputTex, inUV - stepUV * float(i)).rgb * weights[i];
    }
    outColor = vec4(result, 1.0);
}
