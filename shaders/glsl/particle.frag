#version 450

layout(location = 0) in vec2 inUV;
layout(location = 1) in vec4 inColor;
layout(location = 2) flat in uint inKind;

layout(location = 0) out vec4 outColor;

void main() {
    float r = length(inUV);

    if (inKind == 0u) {
        // Silky tapered rain streak
        float streak = (1.0 - abs(inUV.x)) * smoothstep(1.0, 0.15, abs(inUV.y));
        outColor = vec4(inColor.rgb * streak, inColor.a * streak * 0.65);
    } else if (inKind == 5u) {
        // Delicate subtle rain ripple (no cartoon white circles!)
        float ring = smoothstep(0.92, 0.84, r) * smoothstep(0.74, 0.83, r);
        outColor = vec4(vec3(0.45, 0.56, 0.80), inColor.a * ring * 0.28);
    } else if (inKind == 6u) {
        // Soft translucent rising smoke wisp
        float smoke = smoothstep(1.0, 0.18, r);
        outColor = vec4(inColor.rgb, inColor.a * smoke * smoke * 0.72);
    } else {
        // HDR embers / sparks / ectoplasm / dust motes
        float glow = smoothstep(1.0, 0.0, r);
        glow = glow * glow;
        float hdr = (inKind == 1u || inKind == 4u) ? 3.2 : (inKind == 3u ? 1.8 : 0.85);
        outColor = vec4(inColor.rgb * hdr, inColor.a * glow);
    }
}
