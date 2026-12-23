#include "ProceduralTextures.h"
#include <algorithm>
#include <cmath>

namespace fk {

namespace {

inline float clamp01(float v) {
    return std::max(0.0f, std::min(1.0f, v));
}

inline float lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

inline float smooth(float t) {
    return t * t * (3.0f - 2.0f * t);
}

inline uint32_t hash2(int x, int y, uint32_t seed) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u
               + static_cast<uint32_t>(y) * 668265263u
               + seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline float rand01(int x, int y, uint32_t seed) {
    return static_cast<float>(hash2(x, y, seed) & 0xFFFFu) / 65535.0f;
}

// Periodic value noise with integer period P
float tileNoise(float u, float v, int period, uint32_t seed) {
    float x = u * static_cast<float>(period);
    float y = v * static_cast<float>(period);
    int x0 = static_cast<int>(std::floor(x));
    int y0 = static_cast<int>(std::floor(y));
    float fx = smooth(x - static_cast<float>(x0));
    float fy = smooth(y - static_cast<float>(y0));

    auto wrap = [&](int a) {
        int m = a % period;
        return m < 0 ? m + period : m;
    };
    int ix0 = wrap(x0);
    int ix1 = wrap(x0 + 1);
    int iy0 = wrap(y0);
    int iy1 = wrap(y0 + 1);

    float a = rand01(ix0, iy0, seed);
    float b = rand01(ix1, iy0, seed);
    float c = rand01(ix0, iy1, seed);
    float d = rand01(ix1, iy1, seed);
    return lerp(lerp(a, b, fx), lerp(c, d, fx), fy);
}

float tileFbm(float u, float v, int basePeriod, int octaves, uint32_t seed) {
    float sum = 0.0f;
    float amp = 0.5f;
    float norm = 0.0f;
    int period = basePeriod;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * tileNoise(u, v, period, seed + static_cast<uint32_t>(i * 31));
        norm += amp;
        amp *= 0.5f;
        period *= 2;
    }
    return sum / norm;
}

// Returns min distance & cell id from periodic Worley noise
float tileVoronoi(float u, float v, int period, uint32_t seed, float& cellId) {
    float x = u * static_cast<float>(period);
    float y = v * static_cast<float>(period);
    int xi = static_cast<int>(std::floor(x));
    int yi = static_cast<int>(std::floor(y));
    float fx = x - static_cast<float>(xi);
    float fy = y - static_cast<float>(yi);

    float minD = 99.0f;
    float bestId = 0.0f;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            int cx = ((xi + dx) % period + period) % period;
            int cy = ((yi + dy) % period + period) % period;
            float ox = rand01(cx, cy, seed);
            float oy = rand01(cx, cy, seed + 17);
            float px = static_cast<float>(dx) + ox - fx;
            float py = static_cast<float>(dy) + oy - fy;
            float d = std::sqrt(px * px + py * py);
            if (d < minD) {
                minD = d;
                bestId = rand01(cx, cy, seed + 91);
            }
        }
    }
    cellId = bestId;
    return minD;
}

void writePixel(std::vector<uint8_t>& buf, size_t idx, float r, float g, float b, float a = 1.0f) {
    buf[idx + 0] = static_cast<uint8_t>(std::round(clamp01(r) * 255.0f));
    buf[idx + 1] = static_cast<uint8_t>(std::round(clamp01(g) * 255.0f));
    buf[idx + 2] = static_cast<uint8_t>(std::round(clamp01(b) * 255.0f));
    buf[idx + 3] = static_cast<uint8_t>(std::round(clamp01(a) * 255.0f));
}

void computeNormalsFromHeight(
    const std::vector<float>& h,
    uint32_t w, uint32_t hh,
    float strength,
    std::vector<uint8_t>& outNormal,
    size_t layerByteOffset)
{
    auto sampleH = [&](int x, int y) -> float {
        int wx = (x % static_cast<int>(w) + static_cast<int>(w)) % static_cast<int>(w);
        int wy = (y % static_cast<int>(hh) + static_cast<int>(hh)) % static_cast<int>(hh);
        return h[static_cast<size_t>(wy) * w + static_cast<size_t>(wx)];
    };

    for (uint32_t y = 0; y < hh; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            int ix = static_cast<int>(x);
            int iy = static_cast<int>(y);
            float tl = sampleH(ix - 1, iy - 1);
            float l  = sampleH(ix - 1, iy);
            float bl = sampleH(ix - 1, iy + 1);
            float t  = sampleH(ix, iy - 1);
            float b  = sampleH(ix, iy + 1);
            float tr = sampleH(ix + 1, iy - 1);
            float r  = sampleH(ix + 1, iy);
            float br = sampleH(ix + 1, iy + 1);

            float dX = (tr + 2.0f * r + br) - (tl + 2.0f * l + bl);
            float dY = (bl + 2.0f * b + br) - (tl + 2.0f * t + tr);
            glm::vec3 n = glm::normalize(glm::vec3(-dX * strength, -dY * strength, 1.0f));
            size_t idx = layerByteOffset + (static_cast<size_t>(y) * w + x) * 4;
            writePixel(outNormal, idx, n.x * 0.5f + 0.5f, n.y * 0.5f + 0.5f, n.z * 0.5f + 0.5f, 1.0f);
        }
    }
}

} // namespace

ProceduralTextureSet generateProceduralTextures(uint32_t res) {
    ProceduralTextureSet set;
    set.width = res;
    set.height = res;
    set.layers = TEX_LAYER_COUNT;
    const size_t pixelsPerLayer = static_cast<size_t>(res) * res;
    const size_t bytesPerLayer = pixelsPerLayer * 4;
    set.albedo.resize(bytesPerLayer * set.layers, 255);
    set.normal.resize(bytesPerLayer * set.layers, 128);
    set.orm.resize(bytesPerLayer * set.layers, 255);

    std::vector<float> heightMap(pixelsPerLayer, 0.5f);

    for (uint32_t layer = 0; layer < TEX_LAYER_COUNT; ++layer) {
        const size_t layerOff = static_cast<size_t>(layer) * bytesPerLayer;
        float normalStrength = 2.6f;

        for (uint32_t y = 0; y < res; ++y) {
            float v = static_cast<float>(y) / static_cast<float>(res);
            for (uint32_t x = 0; x < res; ++x) {
                float u = static_cast<float>(x) / static_cast<float>(res);
                size_t p = static_cast<size_t>(y) * res + x;
                size_t idx = layerOff + p * 4;

                float f1 = tileFbm(u, v, 4, 4, 100 + layer * 13);
                float f2 = tileFbm(u, v, 12, 3, 500 + layer * 19);
                float r = 0.5f, g = 0.5f, b = 0.5f;
                float ao = 1.0f, rough = 0.7f, metal = 0.0f, emissive = 0.0f;
                float h = 0.5f;

                switch (layer) {
                    case TEX_FLAGSTONE: {
                        // Staggered stone slabs with damp mortar + subtle moss
                        int rows = 4, cols = 4;
                        float rv = v * rows;
                        int ri = static_cast<int>(std::floor(rv));
                        float stagger = (ri % 2 == 1) ? 0.5f : 0.0f;
                        float cu = u * cols + stagger;
                        int ci = static_cast<int>(std::floor(cu)) % cols;
                        float fu = cu - std::floor(cu);
                        float fv = rv - std::floor(rv);
                        float warp = (f2 - 0.5f) * 0.04f;
                        float edge = std::min({fu + warp, 1.0f - fu - warp, fv + warp, 1.0f - fv - warp});
                        float mortar = smooth(clamp01((edge - 0.035f) / 0.045f));
                        float shade = 0.72f + 0.28f * rand01(ci, ri, 42);
                        float moss = clamp01((f1 - 0.56f) * 3.0f) * (1.0f - mortar * 0.65f);

                        r = lerp(0.11f, (0.28f + 0.10f * f1) * shade, mortar);
                        g = lerp(0.12f, (0.30f + 0.10f * f1) * shade, mortar);
                        b = lerp(0.15f, (0.35f + 0.10f * f2) * shade, mortar);
                        r = lerp(r, 0.14f, moss * 0.6f);
                        g = lerp(g, 0.24f, moss * 0.6f);
                        b = lerp(b, 0.13f, moss * 0.6f);

                        h = mortar * (0.65f + 0.25f * f2) + (1.0f - mortar) * 0.12f;
                        ao = lerp(0.45f, 1.0f, mortar);
                        // Wet sheen in dark crevices
                        rough = lerp(0.88f, 0.44f + 0.26f * f1, mortar);
                        normalStrength = 3.2f;
                        break;
                    }
                    case TEX_GRAVEYARD_DIRT: {
                        float cellId = 0.0f;
                        float pebbles = 1.0f - clamp01(tileVoronoi(u, v, 14, 71, cellId) * 2.2f);
                        float moss = clamp01((f1 - 0.42f) * 2.4f);
                        r = lerp(0.16f + 0.08f * f2, 0.12f + 0.06f * f1, moss) + pebbles * 0.06f;
                        g = lerp(0.14f + 0.07f * f2, 0.21f + 0.09f * f1, moss) + pebbles * 0.05f;
                        b = lerp(0.12f + 0.06f * f2, 0.11f + 0.05f * f1, moss) + pebbles * 0.05f;
                        h = 0.35f * f1 + 0.35f * f2 + 0.30f * pebbles;
                        ao = 0.72f + 0.28f * h;
                        rough = lerp(0.62f, 0.90f, moss);
                        normalStrength = 3.0f;
                        break;
                    }
                    case TEX_GOTHIC_BRICK: {
                        int rows = 8, cols = 4;
                        float rv = v * rows;
                        int ri = static_cast<int>(std::floor(rv));
                        float stagger = (ri % 2 == 1) ? 0.5f : 0.0f;
                        float cu = u * cols + stagger;
                        int ci = static_cast<int>(std::floor(cu)) % cols;
                        float fu = cu - std::floor(cu);
                        float fv = rv - std::floor(rv);
                        float edge = std::min({fu, 1.0f - fu, fv * 0.8f, (1.0f - fv) * 0.8f});
                        float brick = smooth(clamp01((edge - 0.04f) / 0.05f));
                        float tone = 0.65f + 0.35f * rand01(ci, ri, 303);
                        float damp = clamp01(1.0f - v * 1.3f) * 0.25f;

                        r = lerp(0.10f, (0.27f + 0.09f * f1) * tone, brick);
                        g = lerp(0.10f, (0.26f + 0.08f * f1) * tone, brick);
                        b = lerp(0.13f, (0.31f + 0.09f * f2) * tone, brick);
                        r *= (1.0f - damp); g *= (1.0f - damp * 0.7f); b *= (1.0f - damp * 0.4f);

                        h = brick * (0.65f + 0.25f * f2) + (1.0f - brick) * 0.1f;
                        ao = lerp(0.42f, 1.0f, brick);
                        rough = lerp(0.92f, 0.68f + 0.22f * f2, brick);
                        normalStrength = 3.8f;
                        break;
                    }
                    case TEX_WOOD_PLANKS: {
                        int planks = 6;
                        float pu = u * planks;
                        int pi = static_cast<int>(std::floor(pu));
                        float fu = pu - std::floor(pu);
                        float seam = smooth(clamp01(std::min(fu, 1.0f - fu) / 0.06f));
                        float grain = 0.5f + 0.5f * std::sin((u * 38.0f + f1 * 6.0f + rand01(pi, 0, 55) * 6.28f) * 3.14159f);
                        float shade = 0.72f + 0.28f * rand01(pi, 1, 88);
                        r = lerp(0.08f, (0.26f + 0.13f * grain) * shade, seam);
                        g = lerp(0.06f, (0.17f + 0.09f * grain) * shade, seam);
                        b = lerp(0.04f, (0.11f + 0.05f * grain) * shade, seam);
                        h = seam * (0.5f + 0.35f * grain + 0.15f * f2);
                        ao = lerp(0.4f, 1.0f, seam);
                        rough = lerp(0.88f, 0.58f + 0.24f * grain, seam);
                        normalStrength = 2.5f;
                        break;
                    }
                    case TEX_WROUGHT_IRON: {
                        float pits = tileFbm(u, v, 16, 3, 911);
                        float rust = clamp01((f1 - 0.62f) * 3.5f);
                        r = lerp(0.14f + 0.08f * pits, 0.34f, rust * 0.55f);
                        g = lerp(0.15f + 0.08f * pits, 0.18f, rust * 0.55f);
                        b = lerp(0.18f + 0.09f * pits, 0.10f, rust * 0.55f);
                        h = 0.4f + 0.5f * pits;
                        ao = 0.80f + 0.20f * pits;
                        rough = lerp(0.32f + 0.22f * f2, 0.85f, rust);
                        metal = lerp(0.92f, 0.25f, rust);
                        normalStrength = 2.2f;
                        break;
                    }
                    case TEX_CRYPT_STONE: {
                        float cellId = 0.0f;
                        float d = tileVoronoi(u, v, 6, 404, cellId);
                        float crack = smooth(clamp01((d - 0.04f) / 0.08f));
                        float slimy = clamp01((f1 - 0.52f) * 2.8f);
                        r = lerp(0.08f, 0.17f + 0.08f * cellId + 0.05f * f2, crack);
                        g = lerp(0.10f, 0.20f + 0.09f * cellId + 0.07f * slimy, crack);
                        b = lerp(0.11f, 0.21f + 0.08f * cellId + 0.05f * f2, crack);
                        h = crack * (0.45f + 0.45f * f2);
                        ao = lerp(0.38f, 1.0f, crack);
                        rough = lerp(0.85f, 0.36f + 0.30f * f1, slimy);
                        normalStrength = 3.6f;
                        break;
                    }
                    case TEX_PLASTER: {
                        float stain = clamp01((f1 - 0.48f) * 2.2f);
                        float fine = tileFbm(u, v, 24, 2, 712);
                        r = lerp(0.58f, 0.34f, stain) - 0.07f * fine;
                        g = lerp(0.55f, 0.35f, stain) - 0.07f * fine;
                        b = lerp(0.52f, 0.33f, stain) - 0.07f * fine;
                        h = 0.4f + 0.4f * f2 + 0.2f * fine;
                        ao = 0.85f + 0.15f * f1;
                        rough = 0.82f + 0.14f * fine;
                        normalStrength = 1.6f;
                        break;
                    }
                    case TEX_MARBLE: {
                        float vein = std::pow(std::abs(std::sin((u * 3.0f + v * 2.0f + f1 * 2.6f) * 3.14159f)), 0.35f);
                        float checker = ((static_cast<int>(u * 2.0f) + static_cast<int>(v * 2.0f)) & 1) ? 0.55f : 0.92f;
                        r = lerp(0.18f, 0.72f * checker, vein);
                        g = lerp(0.21f, 0.75f * checker, vein);
                        b = lerp(0.27f, 0.80f * checker, vein);
                        h = 0.5f + 0.12f * vein + 0.08f * f2;
                        ao = 0.92f + 0.08f * vein;
                        rough = 0.18f + 0.16f * (1.0f - vein);
                        normalStrength = 0.9f;
                        break;
                    }
                    case TEX_BRASS: {
                        float patina = clamp01((f1 - 0.68f) * 3.0f);
                        float brush = tileNoise(u * 4.0f, v * 0.5f, 16, 821);
                        r = lerp(0.80f + 0.10f * brush, 0.28f, patina * 0.7f);
                        g = lerp(0.59f + 0.09f * brush, 0.48f, patina * 0.7f);
                        b = lerp(0.24f + 0.05f * brush, 0.42f, patina * 0.7f);
                        h = 0.5f + 0.2f * brush + 0.2f * f2;
                        ao = 0.85f + 0.15f * f2;
                        rough = lerp(0.24f + 0.18f * brush, 0.78f, patina);
                        metal = lerp(0.95f, 0.20f, patina);
                        normalStrength = 1.4f;
                        break;
                    }
                    case TEX_BONE_FLESH: {
                        float pores = tileFbm(u, v, 20, 3, 616);
                        r = 0.72f + 0.10f * f1 - 0.08f * pores;
                        g = 0.66f + 0.09f * f1 - 0.10f * pores;
                        b = 0.58f + 0.08f * f1 - 0.12f * pores;
                        h = 0.45f + 0.35f * f2 + 0.20f * pores;
                        ao = 0.82f + 0.18f * f1;
                        rough = 0.52f + 0.25f * pores;
                        normalStrength = 1.8f;
                        break;
                    }
                    case TEX_FABRIC: {
                        float weaveX = 0.5f + 0.5f * std::sin(u * 64.0f * 3.14159f);
                        float weaveY = 0.5f + 0.5f * std::sin(v * 64.0f * 3.14159f);
                        float weave = 0.5f * (weaveX + weaveY);
                        r = 0.52f + 0.18f * f1 + 0.08f * weave;
                        g = 0.50f + 0.16f * f1 + 0.08f * weave;
                        b = 0.56f + 0.18f * f1 + 0.08f * weave;
                        h = 0.35f + 0.45f * weave + 0.20f * f2;
                        ao = 0.80f + 0.20f * weave;
                        rough = 0.86f + 0.10f * (1.0f - weave);
                        normalStrength = 1.6f;
                        break;
                    }
                    case TEX_EMISSIVE_GLASS: {
                        float glow = 0.65f + 0.35f * f1;
                        r = 0.55f * glow;
                        g = 0.88f * glow;
                        b = 0.96f * glow;
                        h = 0.5f + 0.15f * f2;
                        ao = 1.0f;
                        rough = 0.10f;
                        emissive = glow;
                        normalStrength = 0.8f;
                        break;
                    }
                }

                heightMap[p] = h;
                writePixel(set.albedo, idx, r, g, b, 1.0f);
                writePixel(set.orm, idx, ao, rough, metal, emissive);
            }
        }

        computeNormalsFromHeight(heightMap, res, res, normalStrength, set.normal, layerOff);
    }

    return set;
}

} // namespace fk
