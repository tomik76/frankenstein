#pragma once

#include "GameTypes.h"
#include "ProceduralMeshes.h"
#include <fstream>
#include <vector>
#include <unordered_map>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace fk {

struct CastleBatchHeader {
    uint32_t texLayer;
    uint32_t isRoof;
    uint32_t isWater;
    uint32_t flags;
    float tint[4];
    float rough, metal, emissive, pad0;
    uint32_t vertexCount;
    uint32_t indexCount;
    uint32_t pad1, pad2;
};
static_assert(sizeof(CastleBatchHeader) == 64, "CastleBatchHeader must be 64 bytes");
static_assert(sizeof(Vertex) == 48, "Vertex must be 48 bytes");

struct CastleBatch {
    CastleBatchHeader header{};
    MeshData mesh;
};

inline void computeBatchTangents(MeshData& m) {
    std::vector<glm::vec3> t1(m.vertices.size(), glm::vec3(0.0f));
    std::vector<glm::vec3> t2(m.vertices.size(), glm::vec3(0.0f));
    for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
        uint32_t i0 = m.indices[i], i1 = m.indices[i + 1], i2 = m.indices[i + 2];
        const auto &v0 = m.vertices[i0], &v1 = m.vertices[i1], &v2 = m.vertices[i2];
        glm::vec3 e1 = v1.pos - v0.pos, e2 = v2.pos - v0.pos;
        glm::vec2 d1 = v1.uv - v0.uv, d2 = v2.uv - v0.uv;
        float den = d1.x * d2.y - d2.x * d1.y;
        float r = (std::abs(den) > 1e-7f) ? (1.0f / den) : 0.0f;
        glm::vec3 s = (e1 * d2.y - e2 * d1.y) * r;
        glm::vec3 t = (e2 * d1.x - e1 * d2.x) * r;
        t1[i0] += s; t1[i1] += s; t1[i2] += s;
        t2[i0] += t; t2[i1] += t; t2[i2] += t;
    }
    for (size_t i = 0; i < m.vertices.size(); ++i) {
        glm::vec3 n = glm::normalize(m.vertices[i].normal);
        glm::vec3 t = t1[i] - n * glm::dot(n, t1[i]);
        if (glm::length(t) < 1e-5f) {
            glm::vec3 up = std::abs(n.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
            t = glm::cross(up, n);
        }
        t = glm::normalize(t);
        m.vertices[i].normal = n;
        m.vertices[i].tangent = glm::vec4(t, glm::dot(glm::cross(n, t), t2[i]) < 0.0f ? -1.0f : 1.0f);
    }
}

inline bool loadCastleFKMesh(const std::string& path, std::vector<CastleBatch>& outBatches, bool genTangents = true) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    char magic[4]{};
    uint32_t version = 0, count = 0;
    in.read(magic, 4);
    in.read(reinterpret_cast<char*>(&version), 4);
    in.read(reinterpret_cast<char*>(&count), 4);
    if (!in || std::memcmp(magic, "FKMC", 4) != 0 || version != 1) return false;

    outBatches.clear();
    outBatches.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        CastleBatch b{};
        in.read(reinterpret_cast<char*>(&b.header), sizeof(CastleBatchHeader));
        b.mesh.vertices.resize(b.header.vertexCount);
        b.mesh.indices.resize(b.header.indexCount);
        if (b.header.vertexCount)
            in.read(reinterpret_cast<char*>(b.mesh.vertices.data()), b.header.vertexCount * sizeof(Vertex));
        if (b.header.indexCount)
            in.read(reinterpret_cast<char*>(b.mesh.indices.data()), b.header.indexCount * sizeof(uint32_t));
        if (!in) return false;
        if (genTangents) computeBatchTangents(b.mesh);
        outBatches.push_back(std::move(b));
    }
    return true;
}

class CastleCollider {
public:
    struct Tri { glm::vec3 a, b, c, n; };
    static constexpr float CELL = 4.0f;

    void build(const std::vector<CastleBatch>& colBatches) {
        tris.clear();
        grid.clear();
        for (const auto& bt : colBatches) {
            const auto& v = bt.mesh.vertices;
            const auto& idx = bt.mesh.indices;
            for (size_t i = 0; i + 2 < idx.size(); i += 3) {
                glm::vec3 a = v[idx[i]].pos, b = v[idx[i+1]].pos, c = v[idx[i+2]].pos;
                glm::vec3 cr = glm::cross(b - a, c - a);
                float len = glm::length(cr);
                if (len < 1e-5f) continue;
                uint32_t tid = static_cast<uint32_t>(tris.size());
                tris.push_back({ a, b, c, cr / len });
                int x0 = cellOf(std::min({a.x, b.x, c.x})), x1 = cellOf(std::max({a.x, b.x, c.x}));
                int z0 = cellOf(std::min({a.z, b.z, c.z})), z1 = cellOf(std::max({a.z, b.z, c.z}));
                for (int cx = x0; cx <= x1; ++cx)
                    for (int cz = z0; cz <= z1; ++cz)
                        grid[key(cx, cz)].push_back(tid);
            }
        }
    }

    float surfaceHeightAt(float x, float z, float currentY, float maxStepUp = 0.85f) const {
        auto it = grid.find(key(cellOf(x), cellOf(z)));
        if (it == grid.end()) return currentY;
        float bestY = -1e9f;
        for (uint32_t tid : it->second) {
            const Tri& t = tris[tid];
            if (std::abs(t.n.y) <= 0.55f) continue; // tylko podlogi/schody/mosty
            float y = 0.0f;
            if (baryHeightXZ(t.a, t.b, t.c, x, z, y) && y <= currentY + maxStepUp && y > bestY)
                bestY = y;
        }
        return (bestY > -1e8f) ? bestY : currentY;
    }

    void resolveWalls(glm::vec3& pos, float radius, float baseY, float chestOffset = 1.0f) const {
        float yh = baseY + chestOffset;
        int x0 = cellOf(pos.x - radius), x1 = cellOf(pos.x + radius);
        int z0 = cellOf(pos.z - radius), z1 = cellOf(pos.z + radius);
        for (int pass = 0; pass < 2; ++pass) {
            for (int cx = x0; cx <= x1; ++cx) for (int cz = z0; cz <= z1; ++cz) {
                auto it = grid.find(key(cx, cz));
                if (it == grid.end()) continue;
                for (uint32_t tid : it->second) {
                    const Tri& t = tris[tid];
                    if (std::abs(t.n.y) > 0.55f) continue;
                    glm::vec2 s0, s1;
                    if (!sliceTriangleY(t, yh, s0, s1)) continue;
                    glm::vec2 p(pos.x, pos.z), ab = s1 - s0;
                    float l2 = glm::dot(ab, ab);
                    float u = (l2 > 1e-6f) ? glm::clamp(glm::dot(p - s0, ab) / l2, 0.0f, 1.0f) : 0.0f;
                    glm::vec2 q = s0 + ab * u;
                    glm::vec2 d = p - q;
                    float dist = glm::length(d);
                    if (dist < radius) {
                        glm::vec2 n = (dist > 1e-5f) ? (d / dist) : glm::normalize(glm::vec2(t.n.x, t.n.z) + glm::vec2(1e-4f, 0.0f));
                        pos.x = q.x + n.x * radius;
                        pos.z = q.y + n.y * radius;
                    }
                }
            }
        }
    }

private:
    std::vector<Tri> tris;
    std::unordered_map<uint64_t, std::vector<uint32_t>> grid;
    static int cellOf(float v) { return static_cast<int>(std::floor(v / CELL)); }
    static uint64_t key(int x, int z) { return (uint64_t(uint32_t(x)) << 32) | uint32_t(z); }

    static bool baryHeightXZ(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, float x, float z, float& outY) {
        float det = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
        if (std::abs(det) < 1e-6f) return false;
        float u = ((b.z - c.z) * (x - c.x) + (c.x - b.x) * (z - c.z)) / det;
        float v = ((c.z - a.z) * (x - c.x) + (a.x - c.x) * (z - c.z)) / det;
        float w = 1.0f - u - v;
        if (u < -0.02f || v < -0.02f || w < -0.02f) return false;
        outY = u * a.y + v * b.y + w * c.y;
        return true;
    }

    static bool sliceTriangleY(const Tri& t, float yh, glm::vec2& p0, glm::vec2& p1) {
        const glm::vec3 v[3] = { t.a, t.b, t.c };
        glm::vec2 hits[3];
        int nh = 0;
        for (int i = 0; i < 3; ++i) {
            const auto& a = v[i];
            const auto& b = v[(i + 1) % 3];
            if ((a.y <= yh && b.y > yh) || (b.y <= yh && a.y > yh)) {
                float f = (yh - a.y) / (b.y - a.y);
                hits[nh++] = { a.x + f * (b.x - a.x), a.z + f * (b.z - a.z) };
            }
        }
        if (nh < 2) return false;
        p0 = hits[0]; p1 = hits[1];
        return true;
    }
};

} // namespace fk
