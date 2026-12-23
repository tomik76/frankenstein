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
        glm::vec3 n = glm::normalize(m.vertices[i].normal);
        if (glm::length(n) < 1e-5f) n = glm::vec3(0.0f, 1.0f, 0.0f);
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
        // +Z
        { {0,0,1}, {{-hs.x,-hs.y, hs.z}, { hs.x,-hs.y, hs.z}, { hs.x, hs.y, hs.z}, {-hs.x, hs.y, hs.z}}, {{0,0},{1,0},{1,1},{0,1}} },
        // -Z
        { {0,0,-1}, {{ hs.x,-hs.y,-hs.z}, {-hs.x,-hs.y,-hs.z}, {-hs.x, hs.y,-hs.z}, { hs.x, hs.y,-hs.z}}, {{0,0},{1,0},{1,1},{0,1}} },
        // +X
        { {1,0,0}, {{ hs.x,-hs.y, hs.z}, { hs.x,-hs.y,-hs.z}, { hs.x, hs.y,-hs.z}, { hs.x, hs.y, hs.z}}, {{0,0},{1,0},{1,1},{0,1}} },
        // -X
        { {-1,0,0}, {{-hs.x,-hs.y,-hs.z}, {-hs.x,-hs.y, hs.z}, {-hs.x, hs.y, hs.z}, {-hs.x, hs.y,-hs.z}}, {{0,0},{1,0},{1,1},{0,1}} },
        // +Y
        { {0,1,0}, {{-hs.x, hs.y, hs.z}, { hs.x, hs.y, hs.z}, { hs.x, hs.y,-hs.z}, {-hs.x, hs.y,-hs.z}}, {{0,0},{1,0},{1,1},{0,1}} },
        // -Y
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
        float ca = std::cos(a);
        float sa = std::sin(a);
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

} // namespace

ProceduralMeshSet generateProceduralMeshes() {
    ProceduralMeshSet set;

    // 1. Floor Tile (1x0.2x1, top surface at y=0)
    {
        MeshData& m = set.meshes[MESH_FLOOR_TILE];
        appendBox(m, {0, -0.1f, 0}, {1.0f, 0.2f, 1.0f}, {1.0f, 1.0f});
    }

    // 2. Full Wall Segment (1 unit wide x WALL_HEIGHT x 0.48 thick, with plinth & cornice)
    {
        MeshData& m = set.meshes[MESH_WALL_FULL];
        appendBox(m, {0, WALL_HEIGHT * 0.5f, 0}, {1.02f, WALL_HEIGHT, 0.46f}, {1.0f, 1.5f});
        appendBox(m, {0, 0.16f, 0}, {1.04f, 0.32f, 0.56f}, {1.0f, 0.3f});
        appendBox(m, {0, WALL_HEIGHT - 0.12f, 0}, {1.04f, 0.24f, 0.58f}, {1.0f, 0.25f});
    }

    // 3. Cutaway Low Wall Curb
    {
        MeshData& m = set.meshes[MESH_WALL_CUTAWAY];
        appendBox(m, {0, CUTAWAY_HEIGHT * 0.5f, 0}, {1.02f, CUTAWAY_HEIGHT, 0.48f}, {1.0f, 0.35f});
        appendBox(m, {0, CUTAWAY_HEIGHT + 0.04f, 0}, {1.04f, 0.08f, 0.54f}, {1.0f, 0.2f});
    }

    // 4. Gothic Arch Wall Frame (spans 3.0 wide, opening ~2.4 wide)
    {
        MeshData& m = set.meshes[MESH_WALL_ARCH];
        appendBox(m, {-1.38f, WALL_HEIGHT * 0.5f, 0}, {0.38f, WALL_HEIGHT, 0.60f}, {0.5f, 1.5f});
        appendBox(m, { 1.38f, WALL_HEIGHT * 0.5f, 0}, {0.38f, WALL_HEIGHT, 0.60f}, {0.5f, 1.5f});
        appendBox(m, { 0.0f,  WALL_HEIGHT - 0.26f, 0}, {3.18f, 0.52f, 0.60f}, {1.5f, 0.4f});
        // Pointed gothic arch shoulders
        glm::mat4 l = glm::rotate(glm::translate(glm::mat4(1.0f), {-0.75f, 2.38f, 0}), -0.45f, {0,0,1});
        glm::mat4 r = glm::rotate(glm::translate(glm::mat4(1.0f), { 0.75f, 2.38f, 0}),  0.45f, {0,0,1});
        appendBox(m, {0,0,0}, {1.05f, 0.36f, 0.56f}, {0.6f, 0.3f}, l);
        appendBox(m, {0,0,0}, {1.05f, 0.36f, 0.56f}, {0.6f, 0.3f}, r);
    }

    // 5. Cracked Breakable Wall
    {
        MeshData& m = set.meshes[MESH_WALL_CRACKED];
        appendBox(m, {-0.68f, 1.25f, 0.0f}, {1.02f, 2.5f, 0.44f}, {0.8f, 1.2f});
        appendBox(m, { 0.68f, 1.25f, 0.03f}, {1.02f, 2.5f, 0.44f}, {0.8f, 1.2f});
        appendBox(m, { 0.0f,  2.15f, -0.02f}, {0.72f, 0.72f, 0.42f}, {0.5f, 0.5f});
        // Jagged rubble base
        appendBox(m, {-0.18f, 0.25f, 0.22f}, {0.42f, 0.45f, 0.36f}, {0.4f, 0.4f}, glm::rotate(glm::mat4(1.0f), 0.35f, {0,1,0}));
        appendBox(m, { 0.26f, 0.18f, 0.28f}, {0.34f, 0.32f, 0.30f}, {0.4f, 0.4f}, glm::rotate(glm::mat4(1.0f), -0.4f, {0,1,0}));
    }

    // 6. Gothic Buttress
    {
        MeshData& m = set.meshes[MESH_BUTTRESS];
        appendBox(m, {0, 1.6f, 0}, {0.55f, 3.2f, 0.55f}, {0.6f, 1.8f});
        appendBox(m, {0, 0.65f, 0.32f}, {0.48f, 1.3f, 0.48f}, {0.5f, 0.8f});
        glm::mat4 tilt = glm::rotate(glm::translate(glm::mat4(1.0f), {0, 1.85f, 0.38f}), 0.48f, {1,0,0});
        appendBox(m, {0,0,0}, {0.36f, 1.5f, 0.32f}, {0.4f, 0.9f}, tilt);
    }

    // 7. Fluted Gothic Pillar
    {
        MeshData& m = set.meshes[MESH_PILLAR];
        appendBox(m, {0, 0.18f, 0}, {0.76f, 0.36f, 0.76f}, {0.6f, 0.3f});
        appendCylinder(m, {0, 0.36f, 0}, 0.28f, 0.25f, 2.5f, 12);
        appendBox(m, {0, 2.98f, 0}, {0.72f, 0.28f, 0.72f}, {0.6f, 0.3f});
    }

    // 8. Gravestone
    {
        MeshData& m = set.meshes[MESH_GRAVESTONE];
        appendBox(m, {0, 0.10f, 0}, {0.76f, 0.20f, 0.34f}, {0.6f, 0.2f});
        appendBox(m, {0, 0.62f, 0}, {0.58f, 0.92f, 0.16f}, {0.6f, 0.8f});
        appendCylinder(m, {0, 1.08f, -0.08f}, 0.29f, 0.29f, 0.16f, 12, true,
            glm::rotate(glm::mat4(1.0f), PI * 0.5f, {1,0,0}));
        // Subtle gothic cross relief
        appendBox(m, {0, 0.78f, 0.09f}, {0.09f, 0.42f, 0.05f});
        appendBox(m, {0, 0.86f, 0.09f}, {0.26f, 0.09f, 0.05f});
    }

    // 9. Grave Mound
    {
        MeshData& m = set.meshes[MESH_GRAVE_MOUND];
        appendSphere(m, {0, 0.0f, 0}, {0.48f, 0.20f, 0.85f}, 8, 12);
    }

    // 10. Dead Twisted Tree
    {
        MeshData& m = set.meshes[MESH_DEAD_TREE];
        appendCylinder(m, {0, 0.0f, 0}, 0.36f, 0.18f, 2.2f, 9);
        glm::mat4 b1 = glm::rotate(glm::rotate(glm::translate(glm::mat4(1.0f), {0.05f, 1.85f, 0.0f}), 0.55f, {0,0,1}), 0.3f, {0,1,0});
        glm::mat4 b2 = glm::rotate(glm::rotate(glm::translate(glm::mat4(1.0f), {-0.05f, 1.6f, 0.05f}), -0.68f, {0,0,1}), -0.8f, {0,1,0});
        glm::mat4 b3 = glm::rotate(glm::rotate(glm::translate(glm::mat4(1.0f), {0.0f, 2.0f, -0.05f}), 0.45f, {1,0,0}), 1.9f, {0,1,0});
        glm::mat4 b4 = glm::rotate(glm::translate(b1, {0, 1.2f, 0}), 0.52f, {1,0,0});
        glm::mat4 b5 = glm::rotate(glm::translate(b2, {0, 1.1f, 0}), -0.48f, {0,0,1});
        appendCylinder(m, {0,0,0}, 0.15f, 0.06f, 1.65f, 7, true, b1);
        appendCylinder(m, {0,0,0}, 0.13f, 0.05f, 1.50f, 7, true, b2);
        appendCylinder(m, {0,0,0}, 0.12f, 0.05f, 1.35f, 7, true, b3);
        appendCylinder(m, {0,0,0}, 0.06f, 0.02f, 0.95f, 5, true, b4);
        appendCylinder(m, {0,0,0}, 0.05f, 0.02f, 0.85f, 5, true, b5);
    }

    // 11. Iron Gate
    {
        MeshData& m = set.meshes[MESH_IRON_GATE];
        appendBox(m, {0, 0.15f, 0}, {2.4f, 0.14f, 0.14f});
        appendBox(m, {0, 2.15f, 0}, {2.4f, 0.14f, 0.14f});
        for (int i = -4; i <= 4; ++i) {
            appendCylinder(m, {i * 0.25f, 0.0f, 0}, 0.04f, 0.04f, 2.4f, 6);
        }
    }

    // 12. Colored Locked Door
    {
        MeshData& m = set.meshes[MESH_DOOR];
        appendBox(m, {0, 1.18f, 0}, {2.35f, 2.36f, 0.22f}, {1.0f, 1.2f});
        // Iron straps & keyhole escutcheon
        appendBox(m, {0, 0.55f, 0.12f}, {2.32f, 0.12f, 0.04f});
        appendBox(m, {0, 1.75f, 0.12f}, {2.32f, 0.12f, 0.04f});
        appendBox(m, {0.65f, 1.12f, 0.15f}, {0.26f, 0.36f, 0.07f});
        appendSphere(m, {0.65f, 1.18f, 0.22f}, {0.09f, 0.09f, 0.09f}, 6, 8);
    }

    // 13. Sanctuary Arch (ornate soothing gothic arch with glowing ring)
    {
        MeshData& m = set.meshes[MESH_SANCTUARY_ARCH];
        appendCylinder(m, {-1.15f, 0.0f, 0}, 0.26f, 0.21f, 2.3f, 10);
        appendCylinder(m, { 1.15f, 0.0f, 0}, 0.26f, 0.21f, 2.3f, 10);
        appendBox(m, {-1.15f, 0.16f, 0}, {0.68f, 0.32f, 0.68f});
        appendBox(m, { 1.15f, 0.16f, 0}, {0.68f, 0.32f, 0.68f});
        glm::mat4 archRot = glm::rotate(glm::translate(glm::mat4(1.0f), {0, 2.25f, 0}), PI * 0.5f, {1,0,0});
        appendTorus(m, {0,0,0}, 1.15f, 0.18f, 22, 10, archRot);
        // Inner sanctuary floor rune disc
        appendDisc(m, {0, 0.025f, 0}, 1.35f, 1.35f, 24);
    }

    // 14. Operating Slab (inclined marble slab with brass rails)
    {
        MeshData& m = set.meshes[MESH_OPERATING_SLAB];
        appendBox(m, {0, 0.40f, 0}, {1.6f, 0.80f, 0.90f});
        glm::mat4 tilt = glm::rotate(glm::translate(glm::mat4(1.0f), {0, 0.96f, 0}), -0.18f, {1,0,0});
        appendBox(m, {0,0,0}, {1.35f, 0.18f, 2.65f}, {1.0f, 1.5f}, tilt);
        appendBox(m, {-0.68f, 0.14f, 0}, {0.09f, 0.09f, 2.6f}, {0.5f, 1.0f}, tilt);
        appendBox(m, { 0.68f, 0.14f, 0}, {0.09f, 0.09f, 2.6f}, {0.5f, 1.0f}, tilt);
    }

    // 15. Tesla Coil
    {
        MeshData& m = set.meshes[MESH_TESLA_COIL];
        appendBox(m, {0, 0.25f, 0}, {1.05f, 0.50f, 1.05f});
        appendCylinder(m, {0, 0.50f, 0}, 0.26f, 0.22f, 2.1f, 14);
        for (int i = 0; i < 6; ++i) {
            appendTorus(m, {0, 0.85f + i * 0.28f, 0}, 0.34f - i * 0.015f, 0.06f, 18, 8);
        }
        appendTorus(m, {0, 2.75f, 0}, 0.44f, 0.13f, 20, 10);
        appendSphere(m, {0, 2.86f, 0}, {0.22f, 0.22f, 0.22f}, 10, 12);
    }

    // 16. Candelabra
    {
        MeshData& m = set.meshes[MESH_CANDELABRA];
        appendCylinder(m, {0, 0.0f, 0}, 0.32f, 0.12f, 0.22f, 10);
        appendCylinder(m, {0, 0.22f, 0}, 0.055f, 0.045f, 1.45f, 8);
        appendBox(m, {0, 1.62f, 0}, {0.66f, 0.05f, 0.05f});
        appendCylinder(m, {-0.30f, 1.64f, 0}, 0.04f, 0.035f, 0.28f, 7);
        appendCylinder(m, { 0.00f, 1.64f, 0}, 0.04f, 0.035f, 0.36f, 7);
        appendCylinder(m, { 0.30f, 1.64f, 0}, 0.04f, 0.035f, 0.28f, 7);
    }

    // 17. Wall Torch Sconce
    {
        MeshData& m = set.meshes[MESH_TORCH];
        appendBox(m, {0, 0.0f, 0}, {0.22f, 0.44f, 0.08f});
        glm::mat4 tilt = glm::rotate(glm::translate(glm::mat4(1.0f), {0, -0.05f, 0.22f}), 0.45f, {1,0,0});
        appendCylinder(m, {0,0,0}, 0.04f, 0.075f, 0.56f, 8, true, tilt);
    }

    // 18. Gothic Crate / Lectern
    {
        MeshData& m = set.meshes[MESH_CRATE];
        appendBox(m, {0, 0.42f, 0}, {0.86f, 0.84f, 0.86f});
        appendBox(m, {0, 0.07f, 0}, {0.92f, 0.14f, 0.92f});
        appendBox(m, {0, 0.77f, 0}, {0.92f, 0.14f, 0.92f});
    }

    // 19. Prison Cell Bars
    {
        MeshData& m = set.meshes[MESH_CELL_BARS];
        appendBox(m, {0, 0.12f, 0.85f}, {2.4f, 0.16f, 0.16f});
        appendBox(m, {0, 2.30f, 0.85f}, {2.4f, 0.16f, 0.16f});
        for (int i = -4; i <= 4; ++i) {
            appendCylinder(m, {i * 0.26f, 0.0f, 0.85f}, 0.045f, 0.045f, 2.4f, 6);
        }
        // Side bars
        appendCylinder(m, {-1.15f, 0.0f, -0.1f}, 0.045f, 0.045f, 2.4f, 6);
        appendCylinder(m, { 1.15f, 0.0f, -0.1f}, 0.045f, 0.045f, 2.4f, 6);
        appendBox(m, {-1.15f, 2.30f, 0.0f}, {0.14f, 0.14f, 1.8f});
        appendBox(m, { 1.15f, 2.30f, 0.0f}, {0.14f, 0.14f, 1.8f});
    }

    // 20. Electrical Switch Console
    {
        MeshData& m = set.meshes[MESH_SWITCH_CONSOLE];
        appendBox(m, {0, 0.58f, 0}, {1.05f, 1.16f, 0.72f});
        appendBox(m, {0, 1.24f, -0.18f}, {0.96f, 0.44f, 0.28f});
        // Knife switch lever
        glm::mat4 lever = glm::rotate(glm::translate(glm::mat4(1.0f), {0, 1.20f, 0.24f}), 0.6f, {1,0,0});
        appendCylinder(m, {0,0,0}, 0.035f, 0.035f, 0.58f, 6, true, lever);
        appendSphere(m, {0, 1.65f, 0.54f}, {0.09f, 0.09f, 0.09f}, 6, 8);
    }

    // 21. Wet Puddle Disc
    {
        MeshData& m = set.meshes[MESH_PUDDLE];
        appendDisc(m, {0, 0, 0}, 0.5f, 0.5f, 24);
    }

    // 22. Moonbeam Shaft (open tapered cone)
    {
        MeshData& m = set.meshes[MESH_MOONBEAM];
        appendCylinder(m, {0, 0.0f, 0}, 2.4f, 0.9f, 6.2f, 16, false);
    }

    // 23-27. Articulated Bride of Frankenstein!
    {
        MeshData& m = set.meshes[MESH_BRIDE_DRESS];
        appendCylinder(m, {0, 0.0f, 0}, 0.46f, 0.22f, 1.02f, 16);
    }
    {
        MeshData& m = set.meshes[MESH_BRIDE_TORSO];
        appendCylinder(m, {0, 0.96f, 0}, 0.19f, 0.23f, 0.42f, 12);
        appendSphere(m, {-0.23f, 1.32f, 0}, {0.09f, 0.09f, 0.09f}, 6, 8);
        appendSphere(m, { 0.23f, 1.32f, 0}, {0.09f, 0.09f, 0.09f}, 6, 8);
        appendCylinder(m, {-0.24f, 0.88f, 0.04f}, 0.055f, 0.07f, 0.44f, 8);
        appendCylinder(m, { 0.24f, 0.88f, 0.04f}, 0.055f, 0.07f, 0.44f, 8);
    }
    {
        MeshData& m = set.meshes[MESH_BRIDE_HEAD];
        appendCylinder(m, {0, 1.36f, 0}, 0.08f, 0.08f, 0.14f, 8);
        appendSphere(m, {0, 1.60f, 0}, {0.16f, 0.19f, 0.17f}, 10, 14);
    }
    {
        MeshData& m = set.meshes[MESH_BRIDE_HAIR];
        // Iconic tall beehive cone swept slightly back
        glm::mat4 tilt = glm::rotate(glm::translate(glm::mat4(1.0f), {0, 1.62f, -0.05f}), -0.22f, {1,0,0});
        appendCylinder(m, {0,0,0}, 0.21f, 0.14f, 0.44f, 14, true, tilt);
        appendSphere(m, {0, 2.02f, -0.14f}, {0.15f, 0.16f, 0.16f}, 8, 12);
    }
    {
        MeshData& m = set.meshes[MESH_BRIDE_STREAK];
        // Iconic white lightning streaks sweeping along both sides of the hair
        glm::mat4 sl = glm::rotate(glm::rotate(glm::translate(glm::mat4(1.0f), {-0.17f, 1.65f, -0.02f}), -0.22f, {1,0,0}), -0.16f, {0,0,1});
        glm::mat4 sr = glm::rotate(glm::rotate(glm::translate(glm::mat4(1.0f), { 0.17f, 1.65f, -0.02f}), -0.22f, {1,0,0}),  0.16f, {0,0,1});
        appendBox(m, {0, 0.18f, 0}, {0.06f, 0.42f, 0.09f}, {1,1}, sl);
        appendBox(m, {0, 0.18f, 0}, {0.06f, 0.42f, 0.09f}, {1,1}, sr);
    }

    // 28-29. Frankie (lying on operating slab — built along Z!)
    {
        MeshData& m = set.meshes[MESH_FRANKIE_BODY];
        appendBox(m, {0, 0.18f, -0.10f}, {0.66f, 0.32f, 0.88f}); // torso
        appendBox(m, {-0.18f, 0.14f, 0.65f}, {0.22f, 0.24f, 0.80f}); // left leg
        appendBox(m, { 0.18f, 0.14f, 0.65f}, {0.22f, 0.24f, 0.80f}); // right leg
        appendBox(m, {-0.44f, 0.14f, -0.02f}, {0.17f, 0.19f, 0.78f}); // left arm
        appendBox(m, { 0.44f, 0.14f, -0.02f}, {0.17f, 0.19f, 0.78f}); // right arm
    }
    {
        MeshData& m = set.meshes[MESH_FRANKIE_HEAD];
        appendBox(m, {0, 0.20f, -0.76f}, {0.32f, 0.34f, 0.38f}); // iconic flat-top head
        // Neck electrodes/bolts!
        glm::mat4 bolt = glm::rotate(glm::translate(glm::mat4(1.0f), {-0.24f, 0.18f, -0.60f}), PI * 0.5f, {0,0,1});
        appendCylinder(m, {0,0,0}, 0.04f, 0.04f, 0.48f, 8, true, bolt);
    }

    // 30. Ghost (billowing shroud + hollow glowing eyes)
    {
        MeshData& m = set.meshes[MESH_GHOST];
        appendCylinder(m, {0, 0.15f, 0}, 0.44f, 0.24f, 1.25f, 14, false);
        appendSphere(m, {0, 1.50f, 0}, {0.27f, 0.30f, 0.27f}, 10, 14);
        appendCylinder(m, {-0.32f, 0.85f, 0.12f}, 0.07f, 0.10f, 0.50f, 8);
        appendCylinder(m, { 0.32f, 0.85f, 0.12f}, 0.07f, 0.10f, 0.50f, 8);
    }

    // 31. Skeleton
    {
        MeshData& m = set.meshes[MESH_SKELETON];
        // Legs
        appendCylinder(m, {-0.14f, 0.0f, 0}, 0.05f, 0.05f, 0.82f, 6);
        appendCylinder(m, { 0.14f, 0.0f, 0}, 0.05f, 0.05f, 0.82f, 6);
        // Pelvis & Spine & Ribcage
        appendBox(m, {0, 0.86f, 0}, {0.36f, 0.14f, 0.18f});
        appendCylinder(m, {0, 0.90f, 0}, 0.05f, 0.05f, 0.58f, 6);
        for (int i = 0; i < 4; ++i) {
            appendTorus(m, {0, 1.05f + i * 0.10f, 0}, 0.18f, 0.032f, 12, 6);
        }
        // Arms & Skull
        appendCylinder(m, {-0.26f, 0.88f, 0.06f}, 0.04f, 0.045f, 0.52f, 6);
        appendCylinder(m, { 0.26f, 0.88f, 0.06f}, 0.04f, 0.045f, 0.52f, 6);
        appendSphere(m, {0, 1.62f, 0.02f}, {0.16f, 0.18f, 0.17f}, 8, 12);
    }

    // 32. Ghoul / Zombie (broad hunched menacing silhouette)
    {
        MeshData& m = set.meshes[MESH_GHOUL];
        appendCylinder(m, {-0.18f, 0.0f, 0}, 0.10f, 0.09f, 0.72f, 8);
        appendCylinder(m, { 0.18f, 0.0f, 0}, 0.10f, 0.09f, 0.72f, 8);
        glm::mat4 hunch = glm::rotate(glm::translate(glm::mat4(1.0f), {0, 0.72f, 0.06f}), 0.22f, {1,0,0});
        appendBox(m, {0, 0.36f, 0}, {0.62f, 0.72f, 0.38f}, {1,1}, hunch);
        appendSphere(m, {0, 1.54f, 0.20f}, {0.20f, 0.21f, 0.21f}, 8, 12);
        // Reaching arms
        glm::mat4 reach = glm::rotate(glm::translate(glm::mat4(1.0f), {0, 1.24f, 0.18f}), 1.15f, {1,0,0});
        appendCylinder(m, {-0.38f, 0.0f, 0}, 0.075f, 0.09f, 0.72f, 8, true, reach);
        appendCylinder(m, { 0.38f, 0.0f, 0}, 0.075f, 0.09f, 0.72f, 8, true, reach);
    }

    // 33. Prisoner
    {
        MeshData& m = set.meshes[MESH_PRISONER];
        appendCylinder(m, {0, 0.0f, 0}, 0.34f, 0.20f, 0.92f, 10);
        appendSphere(m, {0, 1.08f, 0.04f}, {0.16f, 0.18f, 0.16f}, 8, 10);
    }

    // 34. Organ Glass Jar
    {
        MeshData& m = set.meshes[MESH_ORGAN_JAR];
        appendCylinder(m, {0, 0.0f, 0}, 0.26f, 0.26f, 0.09f, 16);
        appendCylinder(m, {0, 0.09f, 0}, 0.23f, 0.23f, 0.54f, 16, false);
        appendCylinder(m, {0, 0.63f, 0}, 0.26f, 0.24f, 0.10f, 16);
    }

    // 35-39. 5 Detailed Organs
    {
        MeshData& m = set.meshes[MESH_ORGAN_HEART];
        appendSphere(m, {0, 0.34f, 0}, {0.14f, 0.19f, 0.13f}, 10, 12);
        appendCylinder(m, {0.03f, 0.48f, 0}, 0.045f, 0.04f, 0.14f, 8);
    }
    {
        MeshData& m = set.meshes[MESH_ORGAN_BRAIN];
        appendSphere(m, {-0.07f, 0.35f, 0}, {0.11f, 0.14f, 0.16f}, 8, 10);
        appendSphere(m, { 0.07f, 0.35f, 0}, {0.11f, 0.14f, 0.16f}, 8, 10);
    }
    {
        MeshData& m = set.meshes[MESH_ORGAN_LUNGS];
        appendSphere(m, {-0.10f, 0.34f, 0}, {0.09f, 0.18f, 0.10f}, 8, 10);
        appendSphere(m, { 0.10f, 0.34f, 0}, {0.09f, 0.18f, 0.10f}, 8, 10);
        appendCylinder(m, {0, 0.44f, 0}, 0.035f, 0.035f, 0.16f, 6);
    }
    {
        MeshData& m = set.meshes[MESH_ORGAN_KIDNEYS];
        appendSphere(m, {-0.10f, 0.34f, 0}, {0.08f, 0.13f, 0.07f}, 8, 10);
        appendSphere(m, { 0.10f, 0.36f, 0}, {0.08f, 0.13f, 0.07f}, 8, 10);
    }
    {
        MeshData& m = set.meshes[MESH_ORGAN_LIVER];
        appendSphere(m, {0.02f, 0.34f, 0}, {0.17f, 0.11f, 0.11f}, 8, 10);
        appendSphere(m, {-0.10f, 0.38f, 0.02f}, {0.10f, 0.08f, 0.09f}, 8, 10);
    }

    // 40. Skeleton Key
    {
        MeshData& m = set.meshes[MESH_KEY];
        appendTorus(m, {-0.22f, 0.36f, 0}, 0.14f, 0.035f, 16, 8,
            glm::rotate(glm::mat4(1.0f), PI * 0.5f, {1,0,0}));
        appendCylinder(m, {-0.08f, 0.36f, 0}, 0.03f, 0.03f, 0.48f, 8, true,
            glm::rotate(glm::mat4(1.0f), -PI * 0.5f, {0,0,1}));
        appendBox(m, {0.28f, 0.28f, 0}, {0.06f, 0.14f, 0.05f});
        appendBox(m, {0.36f, 0.29f, 0}, {0.05f, 0.11f, 0.05f});
    }

    // 41. Spade
    {
        MeshData& m = set.meshes[MESH_SPADE];
        appendCylinder(m, {0, 0.18f, 0}, 0.03f, 0.03f, 0.85f, 8);
        appendBox(m, {0, 1.04f, 0}, {0.22f, 0.05f, 0.05f});
        appendBox(m, {0, 0.08f, 0}, {0.28f, 0.30f, 0.04f});
    }

    // 42. Pickaxe
    {
        MeshData& m = set.meshes[MESH_PICKAXE];
        appendCylinder(m, {0, 0.0f, 0}, 0.032f, 0.032f, 0.85f, 8);
        glm::mat4 l = glm::rotate(glm::translate(glm::mat4(1.0f), {-0.22f, 0.78f, 0}),  0.32f, {0,0,1});
        glm::mat4 r = glm::rotate(glm::translate(glm::mat4(1.0f), { 0.22f, 0.78f, 0}), -0.32f, {0,0,1});
        appendBox(m, {0,0,0}, {0.42f, 0.09f, 0.09f}, {1,1}, l);
        appendBox(m, {0,0,0}, {0.42f, 0.09f, 0.09f}, {1,1}, r);
    }

    // 43. Storm Lamp
    {
        MeshData& m = set.meshes[MESH_LAMP];
        appendCylinder(m, {0, 0.0f, 0}, 0.18f, 0.15f, 0.10f, 12);
        appendCylinder(m, {0, 0.10f, 0}, 0.13f, 0.13f, 0.28f, 12);
        appendCylinder(m, {0, 0.38f, 0}, 0.19f, 0.07f, 0.12f, 12);
        appendTorus(m, {0, 0.56f, 0}, 0.09f, 0.02f, 12, 6,
            glm::rotate(glm::mat4(1.0f), PI * 0.5f, {1,0,0}));
    }

    // 44. Calming Elixir Flask
    {
        MeshData& m = set.meshes[MESH_ELIXIR];
        appendSphere(m, {0, 0.20f, 0}, {0.18f, 0.18f, 0.18f}, 10, 12);
        appendCylinder(m, {0, 0.34f, 0}, 0.06f, 0.06f, 0.20f, 10);
        appendCylinder(m, {0, 0.54f, 0}, 0.08f, 0.07f, 0.06f, 10);
    }

    // 45. Tesla Fuse Cartridge
    {
        MeshData& m = set.meshes[MESH_FUSE];
        appendCylinder(m, {0, 0.0f, 0}, 0.11f, 0.11f, 0.14f, 12);
        appendCylinder(m, {0, 0.14f, 0}, 0.09f, 0.09f, 0.38f, 12);
        appendCylinder(m, {0, 0.52f, 0}, 0.11f, 0.11f, 0.14f, 12);
    }

    // 46. Unit Cube (utility)
    {
        MeshData& m = set.meshes[MESH_UNIT_CUBE];
        appendBox(m, {0, 0.5f, 0}, {1.0f, 1.0f, 1.0f});
    }

    for (auto& mesh : set.meshes) {
        finalizeTangents(mesh);
    }

    return set;
}

} // namespace fk
