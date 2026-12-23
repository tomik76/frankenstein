#pragma once

#include "GameTypes.h"
#include <array>
#include <vector>

namespace fk {

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};

struct ProceduralMeshSet {
    std::array<MeshData, MESH_COUNT> meshes;
};

ProceduralMeshSet generateProceduralMeshes();

} // namespace fk
