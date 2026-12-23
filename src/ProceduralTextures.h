#pragma once

#include "GameTypes.h"
#include <cstdint>
#include <vector>

namespace fk {

struct ProceduralTextureSet {
    uint32_t width = 512;
    uint32_t height = 512;
    uint32_t layers = TEX_LAYER_COUNT;
    // Contiguous layer-major RGBA8 buffers (size = width * height * 4 * layers)
    std::vector<uint8_t> albedo; // sRGB
    std::vector<uint8_t> normal; // Tangent-space linear
    std::vector<uint8_t> orm;    // R=AO, G=Roughness, B=Metallic, A=Height (for POM)
};

ProceduralTextureSet generateProceduralTextures(uint32_t resolution = 512);

} // namespace fk
