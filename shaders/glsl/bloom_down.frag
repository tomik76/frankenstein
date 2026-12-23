#version 450

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D srcTex;

layout(push_constant) uniform BloomPC {
    vec2 texelSize;
    float filterRadius;
    float isFirstPass;
} pc;

float luminance(vec3 c) {
    return dot(c, vec3(0.2126, 0.7152, 0.0722));
}

vec3 sampleKaris(vec2 uv) {
    vec3 c = texture(srcTex, clamp(uv, 0.0, 1.0)).rgb;
    if (pc.isFirstPass > 0.5) {
        float l = luminance(c);
        float thresh = 0.85;
        float knee = max(l - thresh, 0.0) / max(l, 1e-4);
        c *= knee;
        c /= (1.0 + luminance(c));
    }
    return c;
}

void main() {
    vec2 t = pc.texelSize;
    vec3 a = sampleKaris(inUV + t * vec2(-2.0, -2.0));
    vec3 b = sampleKaris(inUV + t * vec2( 0.0, -2.0));
    vec3 c = sampleKaris(inUV + t * vec2( 2.0, -2.0));
    vec3 d = sampleKaris(inUV + t * vec2(-1.0, -1.0));
    vec3 e = sampleKaris(inUV + t * vec2( 1.0, -1.0));
    vec3 f = sampleKaris(inUV + t * vec2(-2.0,  0.0));
    vec3 g = sampleKaris(inUV);
    vec3 h = sampleKaris(inUV + t * vec2( 2.0,  0.0));
    vec3 i = sampleKaris(inUV + t * vec2(-1.0,  1.0));
    vec3 j = sampleKaris(inUV + t * vec2( 1.0,  1.0));
    vec3 k = sampleKaris(inUV + t * vec2(-2.0,  2.0));
    vec3 l = sampleKaris(inUV + t * vec2( 0.0,  2.0));
    vec3 m = sampleKaris(inUV + t * vec2( 2.0,  2.0));

    vec3 outC = g * 0.125;
    outC += (a + c + k + m) * 0.03125;
    outC += (b + f + h + l) * 0.0625;
    outC += (d + e + i + j) * 0.125;

    outColor = vec4(max(outC, vec3(0.0)), 1.0);
}
