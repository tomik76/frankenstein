#version 450

layout(location = 0) in vec2 inUV;
layout(location = 1) in vec4 inColor;
layout(location = 2) flat in uint inKind;

layout(location = 0) out vec4 outColor;

void main() {
    vec2 p = inUV * 2.0 - 1.0;
    float alpha = 1.0;
    if (inKind == 0u) {
        // Rain streak crisp fade
        alpha = (1.0 - abs(p.x)) * (1.0 - abs(p.y) * 0.7);
    } else {
        // Soft radial glow particle
        float r2 = dot(p, p);
        if (r2 > 1.0) discard;
        alpha = pow(1.0 - r2, 1.8);
    }
    vec3 col = inColor.rgb;
    if (inKind == 1u || inKind == 4u) {
        col *= 2.4; // bright HDR embers & Tesla sparks for bloom
    } else if (inKind == 3u) {
        col *= 1.6; // ectoplasm glow
    }
    outColor = vec4(col, inColor.a * alpha);
}
