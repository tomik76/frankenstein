#include "ProceduralTextures.h"
#include <algorithm>
#include <cmath>

namespace fk {

namespace {

inline float clamp01(float v) { return std::max(0.0f, std::min(1.0f, v)); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth(float t) { return t * t * (3.0f - 2.0f * t); }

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
    int ix0 = wrap(x0), ix1 = wrap(x0 + 1);
    int iy0 = wrap(y0), iy1 = wrap(y0 + 1);

    float a = rand01(ix0, iy0, seed);
    float b = rand01(ix1, iy0, seed);
    float c = rand01(ix0, iy1, seed);
    float d = rand01(ix1, iy1, seed);
    return lerp(lerp(a, b, fx), lerp(c, d, fx), fy);
}

float tileFbm(float u, float v, int basePeriod, int octaves, uint32_t seed) {
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    int period = basePeriod;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * tileNoise(u, v, period, seed + static_cast<uint32_t>(i * 37));
        norm += amp;
        amp *= 0.5f;
        period *= 2;
    }
    return sum / norm;
}

float tileVoronoi(float u, float v, int period, uint32_t seed, float& cellId, float& edgeDist) {
    float x = u * static_cast<float>(period);
    float y = v * static_cast<float>(period);
    int xi = static_cast<int>(std::floor(x));
    int yi = static_cast<int>(std::floor(y));
    float fx = x - static_cast<float>(xi);
    float fy = y - static_cast<float>(yi);

    float d1 = 99.0f, d2 = 99.0f, bestId = 0.0f;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            int cx = ((xi + dx) % period + period) % period;
            int cy = ((yi + dy) % period + period) % period;
            float px = static_cast<float>(dx) + rand01(cx, cy, seed) - fx;
            float py = static_cast<float>(dy) + rand01(cx, cy, seed + 17) - fy;
            float d = std::sqrt(px * px + py * py);
            if (d < d1) {
                d2 = d1;
                d1 = d;
                bestId = rand01(cx, cy, seed + 91);
            } else if (d < d2) {
                d2 = d;
            }
        }
    }
    cellId = bestId;
    edgeDist = d2 - d1;
    return d1;
}

inline void writePixel(std::vector<uint8_t>& buf, size_t idx, float r, float g, float b, float a) {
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
            int ix = static_cast<int>(x), iy = static_cast<int>(y);
            float tl = sampleH(ix - 1, iy - 1), l = sampleH(ix - 1, iy), bl = sampleH(ix - 1, iy + 1);
            float t  = sampleH(ix, iy - 1),                             b  = sampleH(ix, iy + 1);
            float tr = sampleH(ix + 1, iy - 1), r = sampleH(ix + 1, iy), br = sampleH(ix + 1, iy + 1);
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
        float normalStrength = 3.6f;

        for (uint32_t y = 0; y < res; ++y) {
            float v = static_cast<float>(y) / static_cast<float>(res);
            for (uint32_t x = 0; x < res; ++x) {
                float u = static_cast<float>(x) / static_cast<float>(res);
                size_t p = static_cast<size_t>(y) * res + x;
                size_t idx = layerOff + p * 4;

                float f1 = tileFbm(u, v, 4, 4, 101 + layer * 13);
                float f2 = tileFbm(u, v, 12, 3, 503 + layer * 19);
                float micro = tileNoise(u, v, 48, 907 + layer * 29);

                float r = 0.5f, g = 0.5f, b = 0.5f;
                float ao = 1.0f, rough = 0.7f, metal = 0.0f, h = 0.5f;

                switch (layer) {
                    case TEX_FLAGSTONE: {
                        // Deep carved cobblestone flagstones with wet moss mortar & damp sheen
                        int rows = 4, cols = 4;
                        float rv = v * rows;
                        int ri = static_cast<int>(std::floor(rv));
                        float stagger = (ri % 2 == 1) ? 0.5f : 0.0f;
                        float cu = u * cols + stagger;
                        int ci = static_cast<int>(std::floor(cu)) % cols;
                        float fu = cu - std::floor(cu);
                        float fv = rv - std::floor(rv);
                        float warp = (f2 - 0.5f) * 0.055f;
                        float edge = std::min({fu + warp, 1.0f - fu - warp, fv + warp, 1.0f - fv - warp});
                        float stone = smooth(clamp01((edge - 0.042f) / 0.065f));
                        float bevel = smooth(clamp01((edge - 0.042f) / 0.14f));
                        float shade = 0.62f + 0.38f * rand01(ci, ri, 42);
                        float tintVar = (rand01(ci, ri, 99) - 0.5f) * 0.06f;
                        float moss = clamp01((f1 - 0.52f) * 2.8f) * (1.0f - stone * 0.75f);
                        float wetness = clamp01((f1 - 0.48f) * 2.6f);

                        r = lerp(0.07f, (0.23f + 0.10f * f1 + tintVar) * shade, stone);
                        g = lerp(0.08f, (0.24f + 0.10f * f1) * shade, stone);
                        b = lerp(0.10f, (0.28f + 0.11f * f2 - tintVar * 0.5f) * shade, stone);
                        r = lerp(r, 0.09f, moss * 0.72f);
                        g = lerp(g, 0.18f, moss * 0.72f);
                        b = lerp(b, 0.08f, moss * 0.72f);

                        h = stone * (0.58f + 0.24f * bevel + 0.14f * f2 + 0.04f * micro) + (1.0f - stone) * (0.06f + 0.08f * micro);
                        ao = lerp(0.28f, 0.85f + 0.15f * bevel, stone);
                        rough = lerp(0.92f, lerp(0.62f, 0.20f, wetness), stone);
                        normalStrength = 5.4f;
                        break;
                    }
                    case TEX_GRAVEYARD_DIRT: {
                        float cellId = 0.0f, edgeD = 0.0f;
                        float pebbles = 1.0f - clamp01(tileVoronoi(u, v, 16, 71, cellId, edgeD) * 2.4f);
                        float moss = clamp01((f1 - 0.44f) * 2.8f);
                        float damp = clamp01((f2 - 0.55f) * 2.5f);
                        r = lerp(0.11f + 0.06f * f2, 0.08f + 0.05f * f1, moss) + pebbles * 0.07f;
                        g = lerp(0.09f + 0.05f * f2, 0.15f + 0.07f * f1, moss) + pebbles * 0.06f;
                        b = lerp(0.08f + 0.04f * f2, 0.07f + 0.04f * f1, moss) + pebbles * 0.05f;
                        h = 0.30f * f1 + 0.30f * f2 + 0.30f * pebbles + 0.10f * micro;
                        ao = 0.55f + 0.45f * h;
                        rough = lerp(lerp(0.68f, 0.94f, moss), 0.26f, damp * 0.7f);
                        normalStrength = 4.6f;
                        break;
                    }
                    case TEX_GOTHIC_BRICK: {
                        // Heavy medieval ashlar masonry with recessed mortar, soot & damp streaks
                        int rows = 6, cols = 3;
                        float rv = v * rows;
                        int ri = static_cast<int>(std::floor(rv));
                        float stagger = (ri % 2 == 1) ? 0.5f : 0.0f;
                        float cu = u * cols + stagger;
                        int ci = static_cast<int>(std::floor(cu)) % cols;
                        float fu = cu - std::floor(cu);
                        float fv = rv - std::floor(rv);
                        float chip = (f2 - 0.5f) * 0.045f;
                        float edge = std::min({fu + chip, 1.0f - fu - chip, (fv + chip) * 0.75f, (1.0f - fv - chip) * 0.75f});
                        float brick = smooth(clamp01((edge - 0.036f) / 0.058f));
                        float tone = 0.58f + 0.42f * rand01(ci, ri, 303);
                        float grime = clamp01(1.0f - tileFbm(u * 2.0f, v * 0.5f, 4, 3, 211) * 1.4f);
                        float damp = clamp01((0.35f - v) * 2.5f) * 0.35f;

                        r = lerp(0.06f, (0.24f + 0.10f * f1 + 0.04f * micro) * tone, brick);
                        g = lerp(0.06f, (0.22f + 0.09f * f1 + 0.03f * micro) * tone, brick);
                        b = lerp(0.08f, (0.26f + 0.10f * f2 + 0.04f * micro) * tone, brick);
                        r *= (1.0f - grime * 0.28f - damp);
                        g *= (1.0f - grime * 0.24f - damp * 0.7f);
                        b *= (1.0f - grime * 0.20f - damp * 0.5f);

                        h = brick * (0.62f + 0.26f * f2 + 0.12f * micro) + (1.0f - brick) * (0.05f + 0.06f * micro);
                        ao = lerp(0.25f, 0.88f + 0.12f * f2, brick);
                        rough = lerp(0.95f, lerp(0.76f, 0.38f, damp), brick);
                        normalStrength = 6.2f;
                        break;
                    }
                    case TEX_WOOD_PLANKS: {
                        int planks = 6;
                        float pu = u * planks;
                        int pi = static_cast<int>(std::floor(pu));
                        float fu = pu - std::floor(pu);
                        float seam = smooth(clamp01(std::min(fu, 1.0f - fu) / 0.06f));
                        float grain = 0.5f + 0.5f * std::sin((u * 36.0f + f1 * 6.5f + rand01(pi, 0, 55) * 6.28f) * 3.14159f);
                        float shade = 0.65f + 0.35f * rand01(pi, 1, 88);
                        r = lerp(0.05f, (0.22f + 0.12f * grain) * shade, seam);
                        g = lerp(0.04f, (0.14f + 0.08f * grain) * shade, seam);
                        b = lerp(0.03f, (0.09f + 0.05f * grain) * shade, seam);
                        h = seam * (0.48f + 0.32f * grain + 0.16f * f2 + 0.04f * micro);
                        ao = lerp(0.32f, 1.0f, seam);
                        rough = lerp(0.90f, 0.54f + 0.26f * grain, seam);
                        normalStrength = 3.4f;
                        break;
                    }
                    case TEX_WROUGHT_IRON: {
                        float pits = tileFbm(u, v, 18, 3, 911);
                        float rust = clamp01((f1 - 0.60f) * 3.2f);
                        r = lerp(0.09f + 0.06f * pits, 0.28f, rust * 0.55f);
                        g = lerp(0.10f + 0.06f * pits, 0.14f, rust * 0.55f);
                        b = lerp(0.12f + 0.07f * pits, 0.08f, rust * 0.55f);
                        h = 0.35f + 0.45f * pits + 0.20f * micro;
                        ao = 0.72f + 0.28f * pits;
                        rough = lerp(0.28f + 0.24f * f2, 0.86f, rust);
                        metal = lerp(0.94f, 0.20f, rust);
                        normalStrength = 3.0f;
                        break;
                    }
                    case TEX_CRYPT_STONE: {
                        float cellId = 0.0f, edgeD = 0.0f;
                        tileVoronoi(u, v, 6, 404, cellId, edgeD);
                        float crack = smooth(clamp01((edgeD - 0.035f) / 0.07f));
                        float slime = clamp01((f1 - 0.50f) * 2.8f);
                        r = lerp(0.05f, 0.14f + 0.08f * cellId + 0.04f * f2, crack);
                        g = lerp(0.06f, 0.17f + 0.09f * cellId + 0.07f * slime, crack);
                        b = lerp(0.07f, 0.18f + 0.08f * cellId + 0.05f * f2, crack);
                        h = crack * (0.52f + 0.34f * f2 + 0.14f * micro);
                        ao = lerp(0.26f, 1.0f, crack);
                        rough = lerp(0.88f, lerp(0.58f, 0.22f, slime), crack);
                        normalStrength = 5.4f;
                        break;
                    }
                    case TEX_PLASTER: {
                        float stain = clamp01((f1 - 0.46f) * 2.2f);
                        r = lerp(0.50f, 0.24f, stain) - 0.06f * f2;
                        g = lerp(0.47f, 0.25f, stain) - 0.06f * f2;
                        b = lerp(0.44f, 0.24f, stain) - 0.06f * f2;
                        h = 0.45f + 0.35f * f2 + 0.20f * micro;
                        ao = 0.78f + 0.22f * f1;
                        rough = 0.84f + 0.12f * micro;
                        normalStrength = 2.0f;
                        break;
                    }
                    case TEX_MARBLE: {
                        // High-contrast dark gothic veined marble tiles
                        int tiles = 2;
                        float tu = u * tiles, tv = v * tiles;
                        int ti = static_cast<int>(std::floor(tu)) + static_cast<int>(std::floor(tv));
                        float fu = tu - std::floor(tu), fv = tv - std::floor(tv);
                        float seam = smooth(clamp01(std::min({fu, 1.0f - fu, fv, 1.0f - fv}) / 0.025f));
                        float vein = std::pow(std::abs(std::sin((u * 3.0f + v * 2.0f + f1 * 2.8f) * 3.14159f)), 0.32f);
                        float darkTile = (ti & 1) ? 0.34f : 0.76f;
                        r = lerp(0.05f, lerp(0.12f, 0.62f * darkTile, vein), seam);
                        g = lerp(0.05f, lerp(0.14f, 0.65f * darkTile, vein), seam);
                        b = lerp(0.07f, lerp(0.18f, 0.72f * darkTile, vein), seam);
                        h = seam * (0.78f + 0.12f * vein + 0.10f * f2);
                        ao = lerp(0.45f, 1.0f, seam);
                        rough = lerp(0.75f, 0.12f + 0.14f * (1.0f - vein), seam);
                        normalStrength = 1.6f;
                        break;
                    }
                    case TEX_BRASS: {
                        float patina = clamp01((f1 - 0.66f) * 3.2f);
                        float brush = tileNoise(u * 4.0f, v * 0.5f, 24, 821);
                        r = lerp(0.72f + 0.10f * brush, 0.22f, patina * 0.7f);
                        g = lerp(0.50f + 0.08f * brush, 0.42f, patina * 0.7f);
                        b = lerp(0.19f + 0.04f * brush, 0.36f, patina * 0.7f);
                        h = 0.45f + 0.35f * brush + 0.20f * f2;
                        ao = 0.78f + 0.22f * f2;
                        rough = lerp(0.22f + 0.18f * brush, 0.78f, patina);
                        metal = lerp(0.96f, 0.18f, patina);
                        normalStrength = 1.8f;
                        break;
                    }
                    case TEX_BONE_FLESH: {
                        float pores = tileFbm(u, v, 24, 3, 616);
                        r = 0.78f + 0.08f * f1 - 0.07f * pores;
                        g = 0.71f + 0.07f * f1 - 0.09f * pores;
                        b = 0.64f + 0.07f * f1 - 0.10f * pores;
                        h = 0.45f + 0.35f * f2 + 0.20f * pores;
                        ao = 0.85f + 0.15f * f1;
                        rough = 0.44f + 0.24f * pores;
                        normalStrength = 1.4f;
                        break;
                    }
                    case TEX_FABRIC: {
                        float weaveX = 0.5f + 0.5f * std::sin(u * 80.0f * 3.14159f);
                        float weaveY = 0.5f + 0.5f * std::sin(v * 80.0f * 3.14159f);
                        float weave = 0.5f * (weaveX + weaveY);
                        r = 0.54f + 0.16f * f1 + 0.07f * weave;
                        g = 0.50f + 0.14f * f1 + 0.07f * weave;
                        b = 0.58f + 0.16f * f1 + 0.07f * weave;
                        h = 0.35f + 0.40f * weave + 0.25f * f2;
                        ao = 0.75f + 0.25f * weave;
                        rough = 0.88f + 0.08f * (1.0f - weave);
                        normalStrength = 1.9f;
                        break;
                    }
                    case TEX_EMISSIVE_GLASS: {
                        float glow = 0.65f + 0.35f * f1;
                        r = 0.52f * glow; g = 0.86f * glow; b = 0.96f * glow;
                        h = 0.5f + 0.15f * f2;
                        ao = 1.0f;
                        rough = 0.08f;
                        normalStrength = 0.8f;
                        break;
                    }
                    case TEX_BARK: {
                        // Deep gnarled organic dead-tree bark with vertical ridges & lichen (NO zebra stripes!)
                        float furrow = tileFbm(u * 2.5f + (f1 - 0.5f) * 0.25f, v * 0.65f, 8, 4, 733);
                        float ridge = smooth(clamp01((furrow - 0.32f) / 0.48f));
                        float lichen = clamp01((f1 - 0.62f) * 3.4f) * (1.0f - ridge * 0.5f);
                        r = lerp(0.08f, 0.20f + 0.08f * f2, ridge);
                        g = lerp(0.07f, 0.16f + 0.06f * f2, ridge);
                        b = lerp(0.06f, 0.13f + 0.05f * f2, ridge);
                        r = lerp(r, 0.14f, lichen * 0.55f);
                        g = lerp(g, 0.22f, lichen * 0.55f);
                        b = lerp(b, 0.14f, lichen * 0.55f);
                        h = 0.15f + 0.68f * ridge + 0.17f * micro;
                        ao = lerp(0.30f, 0.95f, ridge);
                        rough = 0.86f + 0.12f * (1.0f - ridge);
                        normalStrength = 6.0f;
                        break;
                    }
                    case TEX_WAX: {
                        // Smooth ivory candle wax with subtle vertical melt drips
                        float drip = tileFbm(u * 2.0f, v * 0.5f, 6, 3, 557);
                        r = 0.92f - 0.08f * drip;
                        g = 0.84f - 0.10f * drip;
                        b = 0.66f - 0.12f * drip;
                        h = 0.5f + 0.35f * drip + 0.15f * f2;
                        ao = 0.92f + 0.08f * drip;
                        rough = 0.34f + 0.18f * drip;
                        normalStrength = 1.4f;
                        break;
                    }
                }

                heightMap[p] = clamp01(h);
                writePixel(set.albedo, idx, r, g, b, 1.0f);
                // orm.a = REAL height map for Parallax Occlusion Mapping!
                writePixel(set.orm, idx, ao, rough, metal, h);
            }
        }

        computeNormalsFromHeight(heightMap, res, res, normalStrength, set.normal, layerOff);
    }

    return set;
}

} // namespace fk
