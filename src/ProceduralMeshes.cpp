#include "ProceduralMeshes.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

namespace fk {

namespace {

constexpr float PI = glm::pi<float>();
constexpr float TWO_PI = glm::two_pi<float>();

void finalizeTangents(MeshData& m) {
    std::vector<glm::vec3> tan1(m.vertices.size(), glm::vec3(0.0f));
    std::vector<glm::vec3> tan2(m.vertices.size(), glm::vec3(0.0f));

    for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
        uint32_t i0 = m.indices[i];
        uint32_t i1 = m.indices[i + 1];
        uint32_t i2 = m.indices[i + 2];
        const Vertex& v0 = m.vertices[i0];
        const Vertex& v1 = m.vertices[i1];
        const Vertex& v2 = m.vertices[i2];

        glm::vec3 e1 = v1.pos - v0.pos;
        glm::vec3 e2 = v2.pos - v0.pos;
        glm::vec2 d1 = v1.uv - v0.uv;
        glm::vec2 d2 = v2.uv - v0.uv;

        float denom = d1.x * d2.y - d2.x * d1.y;
        float r = (std::abs(denom) > 1e-7f) ? (1.0f / denom) : 0.0f;
        glm::vec3 sdir = (e1 * d2.y - e2 * d1.y) * r;
        glm::vec3 tdir = (e2 * d1.x - e1 * d2.x) * r;

        tan1[i0] += sdir; tan1[i1] += sdir; tan1[i2] += sdir;
        tan2[i0] += tdir; tan2[i1] += tdir; tan2[i2] += tdir;
    }

    for (size_t i = 0; i < m.vertices.size(); ++i) {
        glm::vec3 n = m.vertices[i].normal;
        float nl = glm::length(n);
        n = (nl > 1e-5f) ? (n / nl) : glm::vec3(0.0f, 1.0f, 0.0f);
        glm::vec3 t = tan1[i];
        t = t - n * glm::dot(n, t);
        if (glm::length(t) < 1e-5f) {
            glm::vec3 up = std::abs(n.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
            t = glm::cross(up, n);
        }
        t = glm::normalize(t);
        float w = (glm::dot(glm::cross(n, t), tan2[i]) < 0.0f) ? -1.0f : 1.0f;
        m.vertices[i].normal = n;
        m.vertices[i].tangent = glm::vec4(t, w);
    }
}

void appendBox(MeshData& m, glm::vec3 center, glm::vec3 size, glm::vec2 uvScale = glm::vec2(1.0f), glm::mat4 xform = glm::mat4(1.0f)) {
    const glm::vec3 hs = size * 0.5f;
    struct Face { glm::vec3 n; glm::vec3 v[4]; glm::vec2 uv[4]; };
    Face faces[6] = {
        { {0,0,1},  {{-hs.x,-hs.y, hs.z}, { hs.x,-hs.y, hs.z}, { hs.x, hs.y, hs.z}, {-hs.x, hs.y, hs.z}}, {{0,0},{1,0},{1,1},{0,1}} },
        { {0,0,-1}, {{ hs.x,-hs.y,-hs.z}, {-hs.x,-hs.y,-hs.z}, {-hs.x, hs.y,-hs.z}, { hs.x, hs.y,-hs.z}}, {{0,0},{1,0},{1,1},{0,1}} },
        { {1,0,0},  {{ hs.x,-hs.y, hs.z}, { hs.x,-hs.y,-hs.z}, { hs.x, hs.y,-hs.z}, { hs.x, hs.y, hs.z}}, {{0,0},{1,0},{1,1},{0,1}} },
        { {-1,0,0}, {{-hs.x,-hs.y,-hs.z}, {-hs.x,-hs.y, hs.z}, {-hs.x, hs.y, hs.z}, {-hs.x, hs.y,-hs.z}}, {{0,0},{1,0},{1,1},{0,1}} },
        { {0,1,0},  {{-hs.x, hs.y, hs.z}, { hs.x, hs.y, hs.z}, { hs.x, hs.y,-hs.z}, {-hs.x, hs.y,-hs.z}}, {{0,0},{1,0},{1,1},{0,1}} },
        { {0,-1,0}, {{-hs.x,-hs.y,-hs.z}, { hs.x,-hs.y,-hs.z}, { hs.x,-hs.y, hs.z}, {-hs.x,-hs.y, hs.z}}, {{0,0},{1,0},{1,1},{0,1}} },
    };

    glm::mat3 nMat = glm::mat3(glm::transpose(glm::inverse(xform)));
    for (int f = 0; f < 6; ++f) {
        uint32_t base = static_cast<uint32_t>(m.vertices.size());
        glm::vec3 n = glm::normalize(nMat * faces[f].n);
        for (int k = 0; k < 4; ++k) {
            glm::vec3 p = glm::vec3(xform * glm::vec4(faces[f].v[k] + center, 1.0f));
            m.vertices.push_back({ p, n, faces[f].uv[k] * uvScale, glm::vec4(1,0,0,1) });
        }
        m.indices.push_back(base + 0); m.indices.push_back(base + 1); m.indices.push_back(base + 2);
        m.indices.push_back(base + 0); m.indices.push_back(base + 2); m.indices.push_back(base + 3);
    }
}

void appendCylinder(MeshData& m, glm::vec3 basePos, float rBot, float rTop, float height, int segs, bool capEnds = true, glm::mat4 xform = glm::mat4(1.0f)) {
    uint32_t start = static_cast<uint32_t>(m.vertices.size());
    glm::mat3 nMat = glm::mat3(glm::transpose(glm::inverse(xform)));
    float slope = (rBot - rTop) / std::max(height, 1e-4f);

    for (int i = 0; i <= segs; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(segs);
        float a = t * TWO_PI;
        float ca = std::cos(a), sa = std::sin(a);
        glm::vec3 n = glm::normalize(nMat * glm::vec3(ca, slope, sa));
        glm::vec3 p0 = glm::vec3(xform * glm::vec4(basePos + glm::vec3(ca * rBot, 0.0f, sa * rBot), 1.0f));
        glm::vec3 p1 = glm::vec3(xform * glm::vec4(basePos + glm::vec3(ca * rTop, height, sa * rTop), 1.0f));
        m.vertices.push_back({ p0, n, {t, 0.0f}, {1,0,0,1} });
        m.vertices.push_back({ p1, n, {t, 1.0f}, {1,0,0,1} });
    }
    for (int i = 0; i < segs; ++i) {
        uint32_t a = start + static_cast<uint32_t>(i * 2);
        m.indices.push_back(a + 0); m.indices.push_back(a + 2); m.indices.push_back(a + 3);
        m.indices.push_back(a + 0); m.indices.push_back(a + 3); m.indices.push_back(a + 1);
    }

    if (capEnds) {
        if (rTop > 1e-4f) {
            uint32_t tc = static_cast<uint32_t>(m.vertices.size());
            glm::vec3 tn = glm::normalize(nMat * glm::vec3(0, 1, 0));
            m.vertices.push_back({ glm::vec3(xform * glm::vec4(basePos + glm::vec3(0, height, 0), 1.0f)), tn, {0.5f, 0.5f}, {1,0,0,1} });
            for (int i = 0; i <= segs; ++i) {
                float a = (static_cast<float>(i) / segs) * TWO_PI;
                float ca = std::cos(a), sa = std::sin(a);
                m.vertices.push_back({ glm::vec3(xform * glm::vec4(basePos + glm::vec3(ca * rTop, height, sa * rTop), 1.0f)), tn, {ca * 0.5f + 0.5f, sa * 0.5f + 0.5f}, {1,0,0,1} });
            }
            for (int i = 0; i < segs; ++i) {
                m.indices.push_back(tc); m.indices.push_back(tc + i + 2); m.indices.push_back(tc + i + 1);
            }
        }
        if (rBot > 1e-4f) {
            uint32_t bc = static_cast<uint32_t>(m.vertices.size());
            glm::vec3 bn = glm::normalize(nMat * glm::vec3(0, -1, 0));
            m.vertices.push_back({ glm::vec3(xform * glm::vec4(basePos, 1.0f)), bn, {0.5f, 0.5f}, {1,0,0,1} });
            for (int i = 0; i <= segs; ++i) {
                float a = (static_cast<float>(i) / segs) * TWO_PI;
                float ca = std::cos(a), sa = std::sin(a);
                m.vertices.push_back({ glm::vec3(xform * glm::vec4(basePos + glm::vec3(ca * rBot, 0.0f, sa * rBot), 1.0f)), bn, {ca * 0.5f + 0.5f, sa * 0.5f + 0.5f}, {1,0,0,1} });
            }
            for (int i = 0; i < segs; ++i) {
                m.indices.push_back(bc); m.indices.push_back(bc + i + 1); m.indices.push_back(bc + i + 2);
            }
        }
    }
}

void appendSphere(MeshData& m, glm::vec3 center, glm::vec3 radii, int stacks = 10, int slices = 14) {
    uint32_t start = static_cast<uint32_t>(m.vertices.size());
    for (int st = 0; st <= stacks; ++st) {
        float v = static_cast<float>(st) / stacks;
        float phi = v * PI;
        for (int sl = 0; sl <= slices; ++sl) {
            float u = static_cast<float>(sl) / slices;
            float theta = u * TWO_PI;
            glm::vec3 dir(std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta));
            glm::vec3 p = center + dir * radii;
            glm::vec3 n = glm::normalize(dir / radii);
            m.vertices.push_back({ p, n, {u, v}, {1,0,0,1} });
        }
    }
    int stride = slices + 1;
    for (int st = 0; st < stacks; ++st) {
        for (int sl = 0; sl < slices; ++sl) {
            uint32_t a = start + st * stride + sl;
            uint32_t b = a + stride;
            m.indices.push_back(a); m.indices.push_back(a + 1); m.indices.push_back(b);
            m.indices.push_back(b); m.indices.push_back(a + 1); m.indices.push_back(b + 1);
        }
    }
}

void appendTorus(MeshData& m, glm::vec3 center, float R, float r, int majSegs = 20, int minSegs = 10, glm::mat4 xform = glm::mat4(1.0f)) {
    uint32_t start = static_cast<uint32_t>(m.vertices.size());
    glm::mat3 nMat = glm::mat3(glm::transpose(glm::inverse(xform)));
    for (int i = 0; i <= majSegs; ++i) {
        float u = static_cast<float>(i) / majSegs;
        float a = u * TWO_PI;
        float ca = std::cos(a), sa = std::sin(a);
        for (int j = 0; j <= minSegs; ++j) {
            float v = static_cast<float>(j) / minSegs;
            float b = v * TWO_PI;
            float cb = std::cos(b), sb = std::sin(b);
            glm::vec3 localPos((R + r * cb) * ca, r * sb, (R + r * cb) * sa);
            glm::vec3 localN(cb * ca, sb, cb * sa);
            glm::vec3 p = glm::vec3(xform * glm::vec4(center + localPos, 1.0f));
            glm::vec3 n = glm::normalize(nMat * localN);
            m.vertices.push_back({ p, n, {u * 2.0f, v}, {1,0,0,1} });
        }
    }
    int stride = minSegs + 1;
    for (int i = 0; i < majSegs; ++i) {
        for (int j = 0; j < minSegs; ++j) {
            uint32_t a = start + i * stride + j;
            uint32_t b = a + stride;
            m.indices.push_back(a); m.indices.push_back(b); m.indices.push_back(a + 1);
            m.indices.push_back(a + 1); m.indices.push_back(b); m.indices.push_back(b + 1);
        }
    }
}

void appendDisc(MeshData& m, glm::vec3 center, float rx, float rz, int segs = 24) {
    uint32_t c = static_cast<uint32_t>(m.vertices.size());
    m.vertices.push_back({ center, {0,1,0}, {0.5f, 0.5f}, {1,0,0,1} });
    for (int i = 0; i <= segs; ++i) {
        float a = (static_cast<float>(i) / segs) * TWO_PI;
        float ca = std::cos(a), sa = std::sin(a);
        m.vertices.push_back({ center + glm::vec3(ca * rx, 0.0f, sa * rz), {0,1,0}, {ca * 0.5f + 0.5f, sa * 0.5f + 0.5f}, {1,0,0,1} });
    }
    for (int i = 0; i < segs; ++i) {
        m.indices.push_back(c); m.indices.push_back(c + i + 2); m.indices.push_back(c + i + 1);
    }
}

// Curved tapered organic branch segment helper
void appendBranch(MeshData& m, glm::vec3 a, glm::vec3 b, float rA, float rB, int segs = 8) {
    glm::vec3 d = b - a;
    float len = glm::length(d);
    if (len < 1e-4f) return;
    glm::vec3 up = d / len;
    glm::vec3 ref = std::abs(up.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    glm::vec3 right = glm::normalize(glm::cross(up, ref));
    glm::vec3 fwd = glm::cross(right, up);
    glm::mat4 rot(1.0f);
    rot[0] = glm::vec4(right, 0.0f);
    rot[1] = glm::vec4(up, 0.0f);
    rot[2] = glm::vec4(fwd, 0.0f);
    rot[3] = glm::vec4(a, 1.0f);
    appendCylinder(m, {0, 0, 0}, rA, rB, len, segs, true, rot);
}

} // namespace

ProceduralMeshSet generateProceduralMeshes() {
    ProceduralMeshSet set;

    // 1. Floor Tile (top surface exact y = 0)
    appendBox(set.meshes[MESH_FLOOR_TILE], {0, -0.15f, 0}, {1.0f, 0.30f, 1.0f}, {1.0f, 1.0f});

    // 2. Full Wall Segment (thick gothic ashlar with heavy stepped plinth & molded cornice)
    {
        MeshData& m = set.meshes[MESH_WALL_FULL];
        appendBox(m, {0, WALL_HEIGHT * 0.5f, 0}, {1.02f, WALL_HEIGHT, 0.52f});
        appendBox(m, {0, 0.22f, 0}, {1.04f, 0.44f, 0.68f});
        appendBox(m, {0, 0.48f, 0}, {1.04f, 0.12f, 0.60f});
        appendBox(m, {0, WALL_HEIGHT - 0.14f, 0}, {1.04f, 0.28f, 0.68f});
        appendBox(m, {0, WALL_HEIGHT + 0.06f, 0}, {1.04f, 0.14f, 0.74f});
    }

    // 3. Cutaway Low Wall Curb with beveled dark stone coping cap
    {
        MeshData& m = set.meshes[MESH_WALL_CUTAWAY];
        appendBox(m, {0, CUTAWAY_HEIGHT * 0.5f, 0}, {1.02f, CUTAWAY_HEIGHT, 0.54f});
        appendBox(m, {0, CUTAWAY_HEIGHT + 0.05f, 0}, {1.04f, 0.10f, 0.64f});
        appendBox(m, {0, 0.09f, 0}, {1.04f, 0.18f, 0.62f});
    }

    // 4. Crisp Pointed Gothic Arch Doorway (solid jamb pillars, carved voussoirs, keystone, lintel — ZERO floating chunks!)
    {
        MeshData& m = set.meshes[MESH_WALL_ARCH];
        // Heavy left & right jamb pillars + stepped plinth bases + carved capitals
        for (int side : {-1, 1}) {
            float sx = side * 1.48f;
            appendBox(m, {sx, 0.20f, 0}, {0.64f, 0.40f, 0.80f});
            appendBox(m, {sx, 1.42f, 0}, {0.50f, 2.15f, 0.68f});
            appendBox(m, {sx, 2.48f, 0}, {0.66f, 0.22f, 0.82f});
        }
        // Solid stone header block above the arch opening so it merges seamlessly with adjoining walls
        appendBox(m, {0, WALL_HEIGHT - 0.28f, 0}, {3.58f, 0.62f, 0.58f});
        appendBox(m, {0, WALL_HEIGHT + 0.06f, 0}, {3.62f, 0.16f, 0.74f});

        // Carved voussoir stones tracing a clean pointed gothic arch (left & right arcs meet at apex keystone!)
        const int steps = 5;
        for (int side : {-1, 1}) {
            for (int i = 0; i < steps; ++i) {
                float t0 = static_cast<float>(i) / steps;
                float t = t0 + 0.5f / steps;
                float ang = t * 1.20f; // radians curving upward to apex
                float cx = side * (1.28f * std::cos(ang));
                float cy = 2.08f + 1.05f * std::sin(ang);
                glm::mat4 vx = glm::translate(glm::mat4(1.0f), {cx, cy, 0.0f});
                vx = glm::rotate(vx, side * ang, {0, 0, 1});
                appendBox(m, {0, 0, 0}, {0.36f, 0.34f, 0.72f}, {0.5f, 0.5f}, vx);
            }
        }
        // Prominent carved apex keystone!
        appendBox(m, {0, 3.12f, 0.04f}, {0.34f, 0.48f, 0.80f});
    }

    // 5. Cracked Breakable Wall
    {
        MeshData& m = set.meshes[MESH_WALL_CRACKED];
        appendBox(m, {-0.74f, 1.30f, 0.0f}, {1.06f, 2.6f, 0.48f});
        appendBox(m, { 0.74f, 1.30f, 0.02f}, {1.06f, 2.6f, 0.48f});
        appendBox(m, { 0.0f,  2.22f, -0.02f}, {0.82f, 0.72f, 0.46f});
        appendBox(m, {-0.18f, 0.28f, 0.24f}, {0.46f, 0.50f, 0.38f}, {0.5f,0.5f}, glm::rotate(glm::mat4(1.0f), 0.35f, {0,1,0}));
        appendBox(m, { 0.26f, 0.20f, 0.30f}, {0.38f, 0.36f, 0.32f}, {0.5f,0.5f}, glm::rotate(glm::mat4(1.0f), -0.4f, {0,1,0}));
    }

    // 6. Gothic Buttress Pillar
    {
        MeshData& m = set.meshes[MESH_BUTTRESS];
        appendBox(m, {0, 0.25f, 0}, {0.88f, 0.50f, 0.88f});
        appendBox(m, {0, 1.85f, 0}, {0.66f, 3.55f, 0.66f});
        appendBox(m, {0, 3.65f, 0}, {0.82f, 0.26f, 0.82f});
        // Stepped stone pinnacle cap
        appendCylinder(m, {0, 3.78f, 0}, 0.38f, 0.06f, 0.65f, 4, true,
            glm::rotate(glm::mat4(1.0f), PI * 0.25f, {0,1,0}));
    }

    // 7. Fluted Gothic Pillar
    {
        MeshData& m = set.meshes[MESH_PILLAR];
        appendBox(m, {0, 0.16f, 0}, {0.84f, 0.32f, 0.84f});
        appendTorus(m, {0, 0.34f, 0}, 0.30f, 0.06f, 16, 8);
        appendCylinder(m, {0, 0.36f, 0}, 0.29f, 0.25f, 2.72f, 14);
        appendTorus(m, {0, 3.06f, 0}, 0.28f, 0.06f, 16, 8);
        appendBox(m, {0, 3.22f, 0}, {0.80f, 0.30f, 0.80f});
    }

    // 8. Gravestone (weathered rounded headstone with carved cross relief & pedestal)
    {
        MeshData& m = set.meshes[MESH_GRAVESTONE];
        appendBox(m, {0, 0.10f, 0}, {0.82f, 0.20f, 0.38f});
        appendBox(m, {0, 0.65f, 0}, {0.60f, 0.94f, 0.17f});
        appendCylinder(m, {0, 1.12f, -0.085f}, 0.30f, 0.30f, 0.17f, 14, true,
            glm::rotate(glm::mat4(1.0f), PI * 0.5f, {1,0,0}));
        appendBox(m, {0, 0.80f, 0.095f}, {0.09f, 0.44f, 0.055f});
        appendBox(m, {0, 0.88f, 0.095f}, {0.28f, 0.09f, 0.055f});
    }

    // 9. Grave Mound
    appendSphere(set.meshes[MESH_GRAVE_MOUND], {0, 0.0f, 0}, {0.50f, 0.22f, 0.88f}, 10, 14);

    // 10. Gnarled Multi-Branching Dead Tree (twisting roots, asymmetric curved trunk, branches & twigs!)
    {
        MeshData& m = set.meshes[MESH_DEAD_TREE];
        // Twisting surface roots gripping ground
        appendBranch(m, {0.0f, 0.45f, 0.0f}, { 0.85f, -0.04f,  0.42f}, 0.18f, 0.05f, 7);
        appendBranch(m, {0.0f, 0.42f, 0.0f}, {-0.78f, -0.04f,  0.52f}, 0.17f, 0.05f, 7);
        appendBranch(m, {0.0f, 0.48f, 0.0f}, {-0.22f, -0.04f, -0.92f}, 0.16f, 0.05f, 7);
        appendBranch(m, {0.0f, 0.38f, 0.0f}, { 0.62f, -0.04f, -0.64f}, 0.14f, 0.04f, 7);
        // Segmented leaning gnarled trunk
        glm::vec3 t0(0.0f, 0.0f, 0.0f);
        glm::vec3 t1(0.08f, 1.05f, -0.06f);
        glm::vec3 t2(-0.08f, 2.05f, 0.04f);
        glm::vec3 t3(0.10f, 2.85f, -0.08f);
        appendBranch(m, t0, t1, 0.34f, 0.25f, 10);
        appendBranch(m, t1, t2, 0.25f, 0.18f, 9);
        appendBranch(m, t2, t3, 0.18f, 0.10f, 8);
        // Primary spreading limbs
        glm::vec3 b1a = t2 + glm::vec3( 1.15f, 0.92f,  0.38f);
        glm::vec3 b2a = t2 + glm::vec3(-1.25f, 0.78f, -0.25f);
        glm::vec3 b3a = t3 + glm::vec3( 0.48f, 1.10f, -0.82f);
        glm::vec3 b4a = t1 + glm::vec3(-0.72f, 0.95f,  0.68f);
        appendBranch(m, t2, b1a, 0.14f, 0.06f, 7);
        appendBranch(m, t2, b2a, 0.13f, 0.05f, 7);
        appendBranch(m, t3, b3a, 0.10f, 0.04f, 6);
        appendBranch(m, t1, b4a, 0.11f, 0.045f, 6);
        // Crooked claw-like secondary twigs
        appendBranch(m, b1a, b1a + glm::vec3( 0.58f, 0.72f, -0.22f), 0.055f, 0.015f, 5);
        appendBranch(m, b1a, b1a + glm::vec3( 0.32f, 0.45f,  0.62f), 0.045f, 0.015f, 5);
        appendBranch(m, b2a, b2a + glm::vec3(-0.62f, 0.68f,  0.38f), 0.050f, 0.015f, 5);
        appendBranch(m, b2a, b2a + glm::vec3(-0.28f, 0.85f, -0.52f), 0.040f, 0.012f, 5);
        appendBranch(m, b3a, b3a + glm::vec3( 0.55f, 0.58f, -0.35f), 0.040f, 0.012f, 5);
        appendBranch(m, b4a, b4a + glm::vec3(-0.52f, 0.62f,  0.42f), 0.042f, 0.012f, 5);
    }

    // 11. Iron Gate
    {
        MeshData& m = set.meshes[MESH_IRON_GATE];
        appendBox(m, {0, 0.18f, 0}, {2.5f, 0.14f, 0.14f});
        appendBox(m, {0, 2.25f, 0}, {2.5f, 0.14f, 0.14f});
        for (int i = -4; i <= 4; ++i) {
            appendCylinder(m, {i * 0.26f, 0.0f, 0}, 0.04f, 0.04f, 2.45f, 6);
            appendCylinder(m, {i * 0.26f, 2.45f, 0}, 0.06f, 0.005f, 0.28f, 6); // spear finial
        }
    }

    // 12. Colored Locked Door (recessed panels + wrought-iron hinges + lock escutcheon)
    {
        MeshData& m = set.meshes[MESH_DOOR];
        appendBox(m, {0, 1.24f, 0}, {2.48f, 2.48f, 0.24f});
        appendBox(m, {0, 0.52f, 0.13f}, {2.44f, 0.12f, 0.05f});
        appendBox(m, {0, 1.88f, 0.13f}, {2.44f, 0.12f, 0.05f});
        appendBox(m, {0.68f, 1.18f, 0.16f}, {0.28f, 0.40f, 0.08f});
        appendSphere(m, {0.68f, 1.24f, 0.24f}, {0.10f, 0.10f, 0.10f}, 8, 10);
    }

    // 13. Sanctuary Arch (ornate gothic sanctuary stone ring)
    {
        MeshData& m = set.meshes[MESH_SANCTUARY_ARCH];
        appendCylinder(m, {-1.20f, 0.0f, 0}, 0.28f, 0.22f, 2.38f, 12);
        appendCylinder(m, { 1.20f, 0.0f, 0}, 0.28f, 0.22f, 2.38f, 12);
        appendBox(m, {-1.20f, 0.18f, 0}, {0.72f, 0.36f, 0.72f});
        appendBox(m, { 1.20f, 0.18f, 0}, {0.72f, 0.36f, 0.72f});
        glm::mat4 archRot = glm::rotate(glm::translate(glm::mat4(1.0f), {0, 2.32f, 0}), PI * 0.5f, {1,0,0});
        appendTorus(m, {0,0,0}, 1.20f, 0.19f, 24, 10, archRot);
        appendDisc(m, {0, 0.03f, 0}, 1.45f, 1.45f, 28);
    }

    // 14. Operating Slab
    {
        MeshData& m = set.meshes[MESH_OPERATING_SLAB];
        appendBox(m, {0, 0.40f, 0}, {1.65f, 0.80f, 0.96f});
        glm::mat4 tilt = glm::rotate(glm::translate(glm::mat4(1.0f), {0, 0.98f, 0}), -0.18f, {1,0,0});
        appendBox(m, {0,0,0}, {1.40f, 0.20f, 2.70f}, {1.0f, 1.5f}, tilt);
        appendBox(m, {-0.70f, 0.15f, 0}, {0.09f, 0.09f, 2.65f}, {0.5f, 1.0f}, tilt);
        appendBox(m, { 0.70f, 0.15f, 0}, {0.09f, 0.09f, 2.65f}, {0.5f, 1.0f}, tilt);
    }

    // 15. Tesla Coil
    {
        MeshData& m = set.meshes[MESH_TESLA_COIL];
        appendBox(m, {0, 0.26f, 0}, {1.08f, 0.52f, 1.08f});
        appendCylinder(m, {0, 0.52f, 0}, 0.27f, 0.22f, 2.15f, 14);
        for (int i = 0; i < 6; ++i) {
            appendTorus(m, {0, 0.88f + i * 0.28f, 0}, 0.35f - i * 0.015f, 0.062f, 18, 8);
        }
        appendTorus(m, {0, 2.78f, 0}, 0.46f, 0.135f, 22, 10);
        appendSphere(m, {0, 2.90f, 0}, {0.22f, 0.22f, 0.22f}, 10, 12);
    }

    // 16. Candelabra — SPLIT DARK IRON STAND vs IVORY WAX CANDLES (no yellow glowing metal!)
    {
        MeshData& m = set.meshes[MESH_CANDELABRA_STAND];
        appendCylinder(m, {0, 0.0f, 0}, 0.36f, 0.13f, 0.24f, 12);
        appendTorus(m, {0, 0.24f, 0}, 0.14f, 0.035f, 12, 6);
        appendCylinder(m, {0, 0.24f, 0}, 0.06f, 0.048f, 1.38f, 10);
        appendTorus(m, {0, 0.92f, 0}, 0.09f, 0.03f, 12, 6);
        // Curved wrought-iron cross arms + drip pans
        appendBox(m, {0, 1.58f, 0}, {0.74f, 0.05f, 0.06f});
        for (float ox : {-0.34f, 0.0f, 0.34f}) {
            appendCylinder(m, {ox, 1.58f, 0}, 0.05f, 0.11f, 0.07f, 10);
        }
    }
    {
        MeshData& m = set.meshes[MESH_CANDELABRA_WAX];
        appendCylinder(m, {-0.34f, 1.65f, 0}, 0.044f, 0.038f, 0.28f, 10);
        appendCylinder(m, { 0.00f, 1.65f, 0}, 0.046f, 0.040f, 0.38f, 10);
        appendCylinder(m, { 0.34f, 1.65f, 0}, 0.044f, 0.038f, 0.26f, 10);
    }

    // 17. Wall Torch Sconce Stand (dark iron bracket + wood torch)
    {
        MeshData& m = set.meshes[MESH_TORCH_STAND];
        appendBox(m, {0, 0.0f, 0}, {0.24f, 0.48f, 0.09f});
        appendTorus(m, {0, -0.02f, 0.18f}, 0.08f, 0.025f, 10, 6);
        glm::mat4 tilt = glm::rotate(glm::translate(glm::mat4(1.0f), {0, -0.06f, 0.22f}), 0.42f, {1,0,0});
        appendCylinder(m, {0,0,0}, 0.042f, 0.078f, 0.56f, 8, true, tilt);
        appendCylinder(m, {0,0.48f,0}, 0.11f, 0.13f, 0.10f, 8, true, tilt);
    }

    // 18. Crate
    {
        MeshData& m = set.meshes[MESH_CRATE];
        appendBox(m, {0, 0.42f, 0}, {0.88f, 0.84f, 0.88f});
        appendBox(m, {0, 0.07f, 0}, {0.94f, 0.14f, 0.94f});
        appendBox(m, {0, 0.77f, 0}, {0.94f, 0.14f, 0.94f});
    }

    // 19. Prison Cell Bars
    {
        MeshData& m = set.meshes[MESH_CELL_BARS];
        appendBox(m, {0, 0.14f, 0.86f}, {2.44f, 0.18f, 0.18f});
        appendBox(m, {0, 2.38f, 0.86f}, {2.44f, 0.18f, 0.18f});
        for (int i = -4; i <= 4; ++i) {
            appendCylinder(m, {i * 0.26f, 0.0f, 0.86f}, 0.045f, 0.045f, 2.48f, 6);
        }
        appendCylinder(m, {-1.16f, 0.0f, -0.1f}, 0.045f, 0.045f, 2.48f, 6);
        appendCylinder(m, { 1.16f, 0.0f, -0.1f}, 0.045f, 0.045f, 2.48f, 6);
        appendBox(m, {-1.16f, 2.38f, 0.0f}, {0.14f, 0.14f, 1.85f});
        appendBox(m, { 1.16f, 2.38f, 0.0f}, {0.14f, 0.14f, 1.85f});
    }

    // 20. Switch Console
    {
        MeshData& m = set.meshes[MESH_SWITCH_CONSOLE];
        appendBox(m, {0, 0.58f, 0}, {1.08f, 1.16f, 0.74f});
        appendBox(m, {0, 1.24f, -0.18f}, {0.98f, 0.44f, 0.30f});
        glm::mat4 lever = glm::rotate(glm::translate(glm::mat4(1.0f), {0, 1.20f, 0.24f}), 0.6f, {1,0,0});
        appendCylinder(m, {0,0,0}, 0.036f, 0.036f, 0.60f, 8, true, lever);
        appendSphere(m, {0, 1.66f, 0.56f}, {0.095f, 0.095f, 0.095f}, 8, 10);
    }

    // 21. Wet Puddle Disc
    appendDisc(set.meshes[MESH_PUDDLE], {0, 0, 0}, 0.5f, 0.5f, 28);

    // 22. Soft Moonbeam Shaft (open tapered cylinder)
    appendCylinder(set.meshes[MESH_MOONBEAM], {0, 0.0f, 0}, 2.2f, 0.75f, 7.2f, 20, false);

    // 23-27. Bride of Frankenstein (smooth silhouette, beehive hair + lightning streaks)
    appendCylinder(set.meshes[MESH_BRIDE_DRESS], {0, 0.0f, 0}, 0.48f, 0.20f, 1.04f, 20);
    {
        MeshData& m = set.meshes[MESH_BRIDE_TORSO];
        appendCylinder(m, {0, 0.96f, 0}, 0.185f, 0.225f, 0.42f, 14);
        appendSphere(m, {-0.23f, 1.32f, 0}, {0.09f, 0.09f, 0.09f}, 8, 10);
        appendSphere(m, { 0.23f, 1.32f, 0}, {0.09f, 0.09f, 0.09f}, 8, 10);
        appendCylinder(m, {-0.24f, 0.88f, 0.04f}, 0.052f, 0.068f, 0.44f, 8);
        appendCylinder(m, { 0.24f, 0.88f, 0.04f}, 0.052f, 0.068f, 0.44f, 8);
    }
    {
        MeshData& m = set.meshes[MESH_BRIDE_HEAD];
        appendCylinder(m, {0, 1.36f, 0}, 0.075f, 0.075f, 0.14f, 10);
        appendSphere(m, {0, 1.60f, 0}, {0.16f, 0.19f, 0.17f}, 12, 16);
    }
    {
        MeshData& m = set.meshes[MESH_BRIDE_HAIR];
        glm::mat4 tilt = glm::rotate(glm::translate(glm::mat4(1.0f), {0, 1.62f, -0.05f}), -0.22f, {1,0,0});
        appendCylinder(m, {0,0,0}, 0.21f, 0.14f, 0.46f, 16, true, tilt);
        appendSphere(m, {0, 2.04f, -0.15f}, {0.15f, 0.16f, 0.16f}, 10, 14);
    }
    {
        MeshData& m = set.meshes[MESH_BRIDE_STREAK];
        glm::mat4 sl = glm::rotate(glm::rotate(glm::translate(glm::mat4(1.0f), {-0.17f, 1.65f, -0.02f}), -0.22f, {1,0,0}), -0.16f, {0,0,1});
        glm::mat4 sr = glm::rotate(glm::rotate(glm::translate(glm::mat4(1.0f), { 0.17f, 1.65f, -0.02f}), -0.22f, {1,0,0}),  0.16f, {0,0,1});
        appendBox(m, {0, 0.19f, 0}, {0.062f, 0.44f, 0.095f}, {1,1}, sl);
        appendBox(m, {0, 0.19f, 0}, {0.062f, 0.44f, 0.095f}, {1,1}, sr);
    }

    // 28-29. Frankie
    {
        MeshData& m = set.meshes[MESH_FRANKIE_BODY];
        appendBox(m, {0, 0.18f, -0.10f}, {0.66f, 0.32f, 0.88f});
        appendBox(m, {-0.18f, 0.14f, 0.65f}, {0.22f, 0.24f, 0.80f});
        appendBox(m, { 0.18f, 0.14f, 0.65f}, {0.22f, 0.24f, 0.80f});
        appendBox(m, {-0.44f, 0.14f, -0.02f}, {0.17f, 0.19f, 0.78f});
        appendBox(m, { 0.44f, 0.14f, -0.02f}, {0.17f, 0.19f, 0.78f});
    }
    {
        MeshData& m = set.meshes[MESH_FRANKIE_HEAD];
        appendBox(m, {0, 0.20f, -0.76f}, {0.32f, 0.34f, 0.38f});
        glm::mat4 bolt = glm::rotate(glm::translate(glm::mat4(1.0f), {-0.24f, 0.18f, -0.60f}), PI * 0.5f, {0,0,1});
        appendCylinder(m, {0,0,0}, 0.04f, 0.04f, 0.48f, 8, true, bolt);
    }

    // 30-33. Enemies & Prisoner
    {
        MeshData& m = set.meshes[MESH_GHOST];
        appendCylinder(m, {0, 0.15f, 0}, 0.44f, 0.24f, 1.25f, 16, false);
        appendSphere(m, {0, 1.50f, 0}, {0.27f, 0.30f, 0.27f}, 10, 14);
        appendCylinder(m, {-0.32f, 0.85f, 0.12f}, 0.07f, 0.10f, 0.50f, 8);
        appendCylinder(m, { 0.32f, 0.85f, 0.12f}, 0.07f, 0.10f, 0.50f, 8);
    }
    {
        MeshData& m = set.meshes[MESH_SKELETON];
        appendCylinder(m, {-0.14f, 0.0f, 0}, 0.05f, 0.05f, 0.82f, 6);
        appendCylinder(m, { 0.14f, 0.0f, 0}, 0.05f, 0.05f, 0.82f, 6);
        appendBox(m, {0, 0.86f, 0}, {0.36f, 0.14f, 0.18f});
        appendCylinder(m, {0, 0.90f, 0}, 0.05f, 0.05f, 0.58f, 6);
        for (int i = 0; i < 4; ++i) appendTorus(m, {0, 1.05f + i * 0.10f, 0}, 0.18f, 0.032f, 12, 6);
        appendCylinder(m, {-0.26f, 0.88f, 0.06f}, 0.04f, 0.045f, 0.52f, 6);
        appendCylinder(m, { 0.26f, 0.88f, 0.06f}, 0.04f, 0.045f, 0.52f, 6);
        appendSphere(m, {0, 1.62f, 0.02f}, {0.16f, 0.18f, 0.17f}, 8, 12);
    }
    {
        MeshData& m = set.meshes[MESH_GHOUL];
        appendCylinder(m, {-0.18f, 0.0f, 0}, 0.10f, 0.09f, 0.72f, 8);
        appendCylinder(m, { 0.18f, 0.0f, 0}, 0.10f, 0.09f, 0.72f, 8);
        glm::mat4 hunch = glm::rotate(glm::translate(glm::mat4(1.0f), {0, 0.72f, 0.06f}), 0.22f, {1,0,0});
        appendBox(m, {0, 0.36f, 0}, {0.62f, 0.72f, 0.38f}, {1,1}, hunch);
        appendSphere(m, {0, 1.54f, 0.20f}, {0.20f, 0.21f, 0.21f}, 8, 12);
        glm::mat4 reach = glm::rotate(glm::translate(glm::mat4(1.0f), {0, 1.24f, 0.18f}), 1.15f, {1,0,0});
        appendCylinder(m, {-0.38f, 0.0f, 0}, 0.075f, 0.09f, 0.72f, 8, true, reach);
        appendCylinder(m, { 0.38f, 0.0f, 0}, 0.075f, 0.09f, 0.72f, 8, true, reach);
    }
    {
        MeshData& m = set.meshes[MESH_PRISONER];
        appendCylinder(m, {0, 0.0f, 0}, 0.34f, 0.20f, 0.92f, 10);
        appendSphere(m, {0, 1.08f, 0.04f}, {0.16f, 0.18f, 0.16f}, 8, 10);
    }

    // 34-46. Pickups, Organ Jars, Tools, Cube
    {
        MeshData& m = set.meshes[MESH_ORGAN_JAR];
        appendCylinder(m, {0, 0.0f, 0}, 0.26f, 0.26f, 0.09f, 16);
        appendCylinder(m, {0, 0.09f, 0}, 0.23f, 0.23f, 0.54f, 16, false);
        appendCylinder(m, {0, 0.63f, 0}, 0.26f, 0.24f, 0.10f, 16);
    }
    { MeshData& m = set.meshes[MESH_ORGAN_HEART];   appendSphere(m, {0,0.34f,0}, {0.14f,0.19f,0.13f}, 10, 12); appendCylinder(m, {0.03f,0.48f,0}, 0.045f, 0.04f, 0.14f, 8); }
    { MeshData& m = set.meshes[MESH_ORGAN_BRAIN];   appendSphere(m, {-0.07f,0.35f,0}, {0.11f,0.14f,0.16f}, 8, 10); appendSphere(m, {0.07f,0.35f,0}, {0.11f,0.14f,0.16f}, 8, 10); }
    { MeshData& m = set.meshes[MESH_ORGAN_LUNGS];   appendSphere(m, {-0.10f,0.34f,0}, {0.09f,0.18f,0.10f}, 8, 10); appendSphere(m, {0.10f,0.34f,0}, {0.09f,0.18f,0.10f}, 8, 10); appendCylinder(m, {0,0.44f,0}, 0.035f,0.035f,0.16f, 6); }
    { MeshData& m = set.meshes[MESH_ORGAN_KIDNEYS]; appendSphere(m, {-0.10f,0.34f,0}, {0.08f,0.13f,0.07f}, 8, 10); appendSphere(m, {0.10f,0.36f,0}, {0.08f,0.13f,0.07f}, 8, 10); }
    { MeshData& m = set.meshes[MESH_ORGAN_LIVER];   appendSphere(m, {0.02f,0.34f,0}, {0.17f,0.11f,0.11f}, 8, 10); appendSphere(m, {-0.10f,0.38f,0.02f}, {0.10f,0.08f,0.09f}, 8, 10); }
    {
        MeshData& m = set.meshes[MESH_KEY];
        appendTorus(m, {-0.22f, 0.36f, 0}, 0.14f, 0.035f, 16, 8, glm::rotate(glm::mat4(1.0f), PI * 0.5f, {1,0,0}));
        appendCylinder(m, {-0.08f, 0.36f, 0}, 0.03f, 0.03f, 0.48f, 8, true, glm::rotate(glm::mat4(1.0f), -PI * 0.5f, {0,0,1}));
        appendBox(m, {0.28f, 0.28f, 0}, {0.06f, 0.14f, 0.05f});
        appendBox(m, {0.36f, 0.29f, 0}, {0.05f, 0.11f, 0.05f});
    }
    { MeshData& m = set.meshes[MESH_SPADE]; appendCylinder(m, {0,0.18f,0}, 0.03f,0.03f,0.85f, 8); appendBox(m, {0,1.04f,0}, {0.22f,0.05f,0.05f}); appendBox(m, {0,0.08f,0}, {0.28f,0.30f,0.04f}); }
    {
        MeshData& m = set.meshes[MESH_PICKAXE];
        appendCylinder(m, {0,0,0}, 0.032f,0.032f,0.85f, 8);
        appendBox(m, {0,0,0}, {0.42f,0.09f,0.09f}, {1,1}, glm::rotate(glm::translate(glm::mat4(1.0f), {-0.22f,0.78f,0}),  0.32f, {0,0,1}));
        appendBox(m, {0,0,0}, {0.42f,0.09f,0.09f}, {1,1}, glm::rotate(glm::translate(glm::mat4(1.0f), { 0.22f,0.78f,0}), -0.32f, {0,0,1}));
    }
    {
        MeshData& m = set.meshes[MESH_LAMP];
        appendCylinder(m, {0,0.0f,0}, 0.18f,0.15f,0.10f, 12);
        appendCylinder(m, {0,0.10f,0}, 0.13f,0.13f,0.28f, 12);
        appendCylinder(m, {0,0.38f,0}, 0.19f,0.07f,0.12f, 12);
        appendTorus(m, {0,0.56f,0}, 0.09f,0.02f, 12, 6, glm::rotate(glm::mat4(1.0f), PI * 0.5f, {1,0,0}));
    }
    {
        MeshData& m = set.meshes[MESH_ELIXIR];
        appendSphere(m, {0,0.20f,0}, {0.18f,0.18f,0.18f}, 10, 12);
        appendCylinder(m, {0,0.34f,0}, 0.06f,0.06f,0.20f, 10);
        appendCylinder(m, {0,0.54f,0}, 0.08f,0.07f,0.06f, 10);
    }
    {
        MeshData& m = set.meshes[MESH_FUSE];
        appendCylinder(m, {0,0.0f,0}, 0.11f,0.11f,0.14f, 12);
        appendCylinder(m, {0,0.14f,0}, 0.09f,0.09f,0.38f, 12);
        appendCylinder(m, {0,0.52f,0}, 0.11f,0.11f,0.14f, 12);
    }
    appendBox(set.meshes[MESH_UNIT_CUBE], {0, 0.5f, 0}, {1.0f, 1.0f, 1.0f});

    // 47. Iron Fire Brazier (tripod bowl glowing with coals + volumetric fire!)
    {
        MeshData& m = set.meshes[MESH_BRAZIER];
        appendCylinder(m, {0, 0.0f, 0}, 0.34f, 0.22f, 0.18f, 10);
        appendCylinder(m, {0, 0.18f, 0}, 0.11f, 0.09f, 0.68f, 10);
        appendCylinder(m, {0, 0.82f, 0}, 0.18f, 0.42f, 0.30f, 12);
        appendTorus(m, {0, 1.12f, 0}, 0.42f, 0.05f, 16, 8);
    }

    // 48. Carved Stone Sarcophagus
    {
        MeshData& m = set.meshes[MESH_SARCOPHAGUS];
        appendBox(m, {0, 0.10f, 0}, {1.25f, 0.20f, 2.35f});
        appendBox(m, {0, 0.48f, 0}, {1.06f, 0.60f, 2.12f});
        appendBox(m, {0, 0.86f, 0}, {1.16f, 0.16f, 2.24f});
        appendBox(m, {0, 0.96f, 0}, {0.72f, 0.10f, 1.85f});
    }

    // 49. Rubble / Mossy Boulder Cluster
    {
        MeshData& m = set.meshes[MESH_RUBBLE];
        appendBox(m, {0.0f, 0.14f, 0.0f}, {0.48f, 0.28f, 0.42f}, {0.5f,0.5f}, glm::rotate(glm::mat4(1.0f), 0.35f, {0,1,0}));
        appendBox(m, {0.32f, 0.10f, 0.22f}, {0.32f, 0.20f, 0.28f}, {0.5f,0.5f}, glm::rotate(glm::mat4(1.0f), -0.55f, {0,1,0}));
        appendBox(m, {-0.26f, 0.08f, 0.18f}, {0.26f, 0.16f, 0.22f}, {0.5f,0.5f}, glm::rotate(glm::mat4(1.0f), 0.72f, {0,1,0}));
    }

    // 50. Skull Pile
    {
        MeshData& m = set.meshes[MESH_SKULL_PILE];
        appendSphere(m, {-0.14f, 0.11f,  0.08f}, {0.11f, 0.12f, 0.12f}, 8, 10);
        appendSphere(m, { 0.15f, 0.10f, -0.06f}, {0.10f, 0.11f, 0.11f}, 8, 10);
        appendSphere(m, { 0.00f, 0.25f,  0.00f}, {0.11f, 0.12f, 0.12f}, 8, 10);
        appendCylinder(m, {-0.28f, 0.04f, -0.10f}, 0.03f, 0.03f, 0.48f, 6, true, glm::rotate(glm::mat4(1.0f), PI * 0.48f, {0,0,1}));
    }

    // 51. Gothic Bookshelf
    {
        MeshData& m = set.meshes[MESH_BOOKSHELF];
        appendBox(m, {0, 1.35f, 0}, {1.65f, 2.70f, 0.56f});
        appendBox(m, {0, 0.12f, 0.04f}, {1.75f, 0.24f, 0.64f});
        appendBox(m, {0, 2.72f, 0.05f}, {1.80f, 0.22f, 0.68f});
    }

    // 52. Hanging Crypt Chain
    {
        MeshData& m = set.meshes[MESH_CHAIN_HANG];
        for (int i = 0; i < 8; ++i) {
            glm::mat4 rm = glm::translate(glm::mat4(1.0f), {0, 3.4f - i * 0.24f, 0});
            rm = glm::rotate(rm, (i & 1) ? PI * 0.5f : 0.0f, {0,1,0});
            rm = glm::rotate(rm, PI * 0.5f, {1,0,0});
            appendTorus(m, {0,0,0}, 0.09f, 0.025f, 10, 6, rm);
        }
    }

    // 53. Broken Gothic Cross
    {
        MeshData& m = set.meshes[MESH_CROSS_BROKEN];
        appendBox(m, {0, 0.12f, 0}, {0.62f, 0.24f, 0.48f});
        glm::mat4 lean = glm::rotate(glm::translate(glm::mat4(1.0f), {0, 0.24f, 0}), 0.14f, {0,0,1});
        appendBox(m, {0, 0.68f, 0}, {0.18f, 1.36f, 0.16f}, {1,1}, lean);
        appendBox(m, {-0.04f, 0.96f, 0}, {0.66f, 0.16f, 0.15f}, {1,1}, lean);
    }

    // 54. Carved Stone Threshold Step (replaces ugly flat cyan oval doorway stickers!)
    {
        MeshData& m = set.meshes[MESH_THRESHOLD_STEP];
        appendBox(m, {0, 0.035f, 0}, {2.42f, 0.07f, 0.88f});
        appendBox(m, {0, 0.075f, 0}, {2.24f, 0.03f, 0.58f});
    }

    // 55. Wrought-Iron Fence Spikes (atop outdoor graveyard walls)
    {
        MeshData& m = set.meshes[MESH_FENCE_SPIKES];
        appendBox(m, {0, 0.10f, 0}, {1.0f, 0.06f, 0.06f});
        appendBox(m, {0, 0.56f, 0}, {1.0f, 0.06f, 0.06f});
        for (int i = -2; i <= 2; ++i) {
            appendCylinder(m, {i * 0.20f, 0.0f, 0}, 0.025f, 0.025f, 0.68f, 5);
            appendCylinder(m, {i * 0.20f, 0.68f, 0}, 0.042f, 0.004f, 0.20f, 5);
        }
    }

    // 56. Diorama Foundation Skirt (deep shadowed slab under the entire room)
    appendBox(set.meshes[MESH_DIORAMA_SKIRT], {0, -0.78f, 0}, {ROOM_W + 0.95f, 1.04f, ROOM_D + 0.95f}, {4.0f, 1.0f});

    for (auto& mesh : set.meshes) {
        finalizeTangents(mesh);
    }
    return set;
}

} // namespace fk
