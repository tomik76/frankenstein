#version 450

layout(location = 0) in vec3 inWorldPos;

layout(set = 0, binding = 0) uniform PointFaceUBO {
    mat4 faceViewProj;
    vec4 lightPosRadius;
} face;

void main() {
    float dist = length(inWorldPos - face.lightPosRadius.xyz);
    gl_FragDepth = clamp(dist / max(face.lightPosRadius.w, 0.01), 0.0, 1.0);
}
