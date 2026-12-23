#version 450

layout(location = 0) in vec2 inUV;
layout(location = 1) in vec4 inColor;
layout(location = 2) flat in uint inKind;

layout(location = 0) out vec4 outColor;

void main() {
    float r = length(inUV);

    if (inKind == 0u) {
        // Crisp tapered rain streak
        float streak = (1.0 - abs(inUV.x)) * smoothstep(1.0, 0.1, abs(inUV.y));
        outColor = vec4(inColor.rgb * streak, inColor.a * streak);
    } else if (inKind == 5u) {
        // Expanding concentric rain splash ring on wet cobblestones
        float ring = smoothstep(0.95, 0.80, r) * smoothstep(0.55, 0.78, r);
        outColor = vec4(inColor.rgb, inColor.a * ring);
    } else if (inKind == 6u) {
        // Soft translucent rising smoke wisp
        float smoke = smoothstep(1.0, 0.18, r);
        outColor = vec4(inColor.rgb, inColor.a * smoke * smoke);
    } else {
        // HDR embers / sparks / ectoplasm / dust motes
        float glow = smoothstep(1.0, 0.0, r);
        glow = glow * glow;
        float hdr = (inKind == 1u || inKind == 4u) ? 3.2 : (inKind == 3u ? 1.8 : 1.0);
        outColor = vec4(inColor.rgb * hdr, inColor.a * glow);
    }
}
