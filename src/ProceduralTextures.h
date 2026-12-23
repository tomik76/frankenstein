#pragma once

#include "GameTypes.h"
#include <cstdint>
#include <vector>

namespace fk {

struct ProceduralTextureSet {
    uint32_t width = 256;
    uint32_t height = 256;
    uint32_t layers = TEX_LAYER_COUNT;
    // Contiguous layer-major RGBA8 buffers (size = width * height * 4 * layers)
    std::vector<uint8_t> albedo;
    std::vector<uint8_t> normal;
    std::vector<uint8_t> orm; // R=AO, G=Roughness, B=Metallic, A=EmissiveMask
};

ProceduralTextureSet generateProceduralTextures(uint32_t resolution = 256);

} // namespace fk
