#version 450

// Per-instance attributes (ParticleVertex = 48 bytes)
layout(location = 0) in vec3 inPos;
layout(location = 1) in float inSize;
layout(location = 2) in vec4 inColor;
layout(location = 3) in uint inKind;

layout(push_constant) uniform BillboardsPC {
    mat4 viewProj;
} pc;

layout(location = 0) out vec2 outUV;
layout(location = 1) out vec4 outColor;
layout(location = 2) flat out uint outKind;

void main() {
    const vec2 corners[6] = vec2[6](
        vec2(-1.0, -1.0),
        vec2( 1.0, -1.0),
        vec2( 1.0,  1.0),
        vec2(-1.0, -1.0),
        vec2( 1.0,  1.0),
        vec2(-1.0,  1.0)
    );
    vec2 c = corners[gl_VertexIndex];
    outUV = c * 0.5 + 0.5;
    outColor = inColor;
    outKind = inKind;

    // Camera-facing basis matching our fixed isometric camera (+16, +14.5, +16) -> (0,0,0)
    vec3 right = normalize(vec3(1.0, 0.0, -1.0));
    vec3 up    = vec3(0.0, 1.0, 0.0);

    vec3 worldOffset;
    if (inKind == 0u) {
        // Rain streak: thin & tall, slight diagonal wind slant
        worldOffset = right * (c.x * inSize * 0.08 + c.y * inSize * 0.14)
                    + up    * (c.y * inSize * 2.2);
    } else {
        worldOffset = right * (c.x * inSize) + up * (c.y * inSize);
    }

    gl_Position = pc.viewProj * vec4(inPos + worldOffset, 1.0);
}
