#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in float inSize;
layout(location = 2) in vec4 inColor;
layout(location = 3) in uint inKind;

layout(push_constant) uniform BBPC {
    mat4 viewProj;
} pc;

layout(location = 0) out vec2 outUV;
layout(location = 1) out vec4 outColor;
layout(location = 2) flat out uint outKind;

void main() {
    const vec2 corners[6] = vec2[](
        vec2(-0.5, -0.5), vec2( 0.5, -0.5), vec2( 0.5,  0.5),
        vec2(-0.5, -0.5), vec2( 0.5,  0.5), vec2(-0.5,  0.5)
    );
    vec2 c = corners[gl_VertexIndex];
    vec3 wp;

    if (inKind == 5u) {
        // Horizontal wet-floor rain splash ripple ring
        wp = inPos + vec3(c.x * inSize * 2.0, 0.0, c.y * inSize * 2.0);
    } else if (inKind == 0u) {
        // Slanted motion-blurred rain streak
        vec3 right = vec3(0.7071, 0.0, -0.7071);
        vec3 streak = normalize(vec3(-0.08, 1.0, 0.05));
        wp = inPos + right * (c.x * inSize * 0.085) + streak * (c.y * inSize * 3.1);
    } else {
        // Isometric billboard facing camera
        vec3 right = vec3(0.7071, 0.0, -0.7071);
        vec3 up = vec3(-0.365, 0.857, -0.365);
        wp = inPos + right * (c.x * inSize * 2.0) + up * (c.y * inSize * 2.0);
    }

    outUV = c * 2.0; // -1..1
    outColor = inColor;
    outKind = inKind;
    gl_Position = pc.viewProj * vec4(wp, 1.0);
}
