#version 450

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D srcTex;

layout(push_constant) uniform BloomPC {
    vec2 texelSize;
    float filterRadius;
    float isFirstPass;
} pc;

void main() {
    vec2 r = pc.texelSize * pc.filterRadius;
    vec3 s = vec3(0.0);
    s += texture(srcTex, clamp(inUV + vec2(-r.x, -r.y), 0.0, 1.0)).rgb * 1.0;
    s += texture(srcTex, clamp(inUV + vec2( 0.0, -r.y), 0.0, 1.0)).rgb * 2.0;
    s += texture(srcTex, clamp(inUV + vec2( r.x, -r.y), 0.0, 1.0)).rgb * 1.0;
    s += texture(srcTex, clamp(inUV + vec2(-r.x,  0.0), 0.0, 1.0)).rgb * 2.0;
    s += texture(srcTex, clamp(inUV,                    0.0, 1.0)).rgb * 4.0;
    s += texture(srcTex, clamp(inUV + vec2( r.x,  0.0), 0.0, 1.0)).rgb * 2.0;
    s += texture(srcTex, clamp(inUV + vec2(-r.x,  r.y), 0.0, 1.0)).rgb * 1.0;
    s += texture(srcTex, clamp(inUV + vec2( 0.0,  r.y), 0.0, 1.0)).rgb * 2.0;
    s += texture(srcTex, clamp(inUV + vec2( r.x,  r.y), 0.0, 1.0)).rgb * 1.0;
    outColor = vec4(s * (1.0 / 16.0), 1.0);
}
