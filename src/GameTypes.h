#pragma once

#include <cstdint>
#include <array>
#include <string>
#include <vector>

#ifndef GLM_FORCE_RADIANS
#define GLM_FORCE_RADIANS
#endif
#ifndef GLM_FORCE_DEPTH_ZERO_TO_ONE
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#endif
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>

namespace fk {

// ============================================================================
// World & Grid Constants
// ============================================================================
constexpr int GRID_W = 6;
constexpr int GRID_H = 6;
constexpr int ROOM_COUNT = GRID_W * GRID_H; // 36 rooms

constexpr int ROOM_W = 14; // tiles along X (-7 .. +7)
constexpr int ROOM_D = 12; // tiles along Z (-6 .. +6)
constexpr float TILE_SIZE = 1.0f;
constexpr float WALL_HEIGHT = 3.5f;
constexpr float CUTAWAY_HEIGHT = 0.48f;
constexpr float DOOR_HALF_W = 1.25f;

constexpr float ROOM_MIN_X = -0.5f * ROOM_W * TILE_SIZE;
constexpr float ROOM_MAX_X =  0.5f * ROOM_W * TILE_SIZE;
constexpr float ROOM_MIN_Z = -0.5f * ROOM_D * TILE_SIZE;
constexpr float ROOM_MAX_Z =  0.5f * ROOM_D * TILE_SIZE;

constexpr uint32_t MAX_GPU_LIGHTS = 16;
constexpr uint32_t MAX_PARTICLES = 2048;
constexpr uint32_t MAX_LIGHTNING_VERTS = 1024;
constexpr uint32_t MAX_FIRE_FLAMES = 64;
constexpr uint32_t SHADOW_MAP_SIZE = 2048;
constexpr uint32_t POINT_SHADOW_SIZE = 512;
constexpr uint32_t BLOOM_MIP_COUNT = 5;

constexpr float BPM_BASE = 70.0f;
constexpr float BPM_FATAL = 200.0f;

// ============================================================================
// Enums
// ============================================================================
enum class Direction : uint8_t {
    North = 0, // -Z
    East  = 1, // +X
    South = 2, // +Z
    West  = 3  // -X
};

enum class ZoneType : uint8_t {
    Graveyard = 0,
    Castle    = 1,
    Crypt     = 2,
    Sanctuary = 3,
    TowerLab  = 4
};

enum class DoorState : uint8_t {
    Solid   = 0,
    Open    = 1,
    Locked  = 2,
    Cracked = 3
};

enum class KeyColor : uint8_t {
    None     = 0,
    Iron     = 1,
    Amber    = 2,
    Emerald  = 3,
    Sapphire = 4,
    Ruby     = 5,
    Amethyst = 6,
    Gold     = 7,
    Count    = 8
};

enum class ItemType : uint8_t {
    None = 0,
    KeyIron,
    KeyAmber,
    KeyEmerald,
    KeySapphire,
    KeyRuby,
    KeyAmethyst,
    KeyGold,
    Spade,
    Pickaxe,
    Lamp,
    Elixir,
    Fuse,
    OrganHeart,
    OrganBrain,
    OrganLungs,
    OrganKidneys,
    OrganLiver,
    Count
};

enum class OrganType : uint8_t {
    Heart   = 0,
    Brain   = 1,
    Lungs   = 2,
    Kidneys = 3,
    Liver   = 4,
    Count   = 5
};

enum class EnemyType : uint8_t {
    Ghost    = 0,
    Skeleton = 1,
    Ghoul    = 2
};

enum class PropType : uint8_t {
    Gravestone,
    GraveMound,
    DeadTree,
    Pillar,
    Buttress,
    Candelabra,
    Torch,
    Crate,
    TeslaCoil,
    OperatingSlab,
    SanctuaryArch,
    PrisonCell,
    SwitchConsole,
    Puddle,
    IronGate,
    Moonbeam,
    Brazier,
    Sarcophagus,
    Rubble,
    SkullPile,
    Bookshelf,
    ChainHang,
    CrossBroken
};

enum class GamePhase : uint8_t {
    Title    = 0,
    Playing  = 1,
    Paused   = 2,
    Victory  = 3,
    GameOver = 4
};

enum class PlayerAnim : uint8_t {
    Idle   = 0,
    Walk   = 1,
    Swing  = 2,
    Pickup = 3,
    Unlock = 4,
    Drink  = 5
};

enum class QualityLevel : uint8_t {
    Ultra    = 0,
    Balanced = 1,
    Fast     = 2
};

enum TextureLayer : uint32_t {
    TEX_FLAGSTONE      = 0,
    TEX_GRAVEYARD_DIRT = 1,
    TEX_GOTHIC_BRICK   = 2,
    TEX_WOOD_PLANKS    = 3,
    TEX_WROUGHT_IRON   = 4,
    TEX_CRYPT_STONE    = 5,
    TEX_PLASTER        = 6,
    TEX_MARBLE         = 7,
    TEX_BRASS          = 8,
    TEX_BONE_FLESH     = 9,
    TEX_FABRIC         = 10,
    TEX_EMISSIVE_GLASS = 11,
    TEX_BARK           = 12,
    TEX_WAX            = 13,
    TEX_LAYER_COUNT    = 14
};

enum MeshId : uint32_t {
    MESH_FLOOR_TILE = 0,
    MESH_WALL_FULL,
    MESH_WALL_CUTAWAY,
    MESH_WALL_ARCH,
    MESH_WALL_CRACKED,
    MESH_BUTTRESS,
    MESH_PILLAR,
    MESH_GRAVESTONE,
    MESH_GRAVE_MOUND,
    MESH_DEAD_TREE,
    MESH_IRON_GATE,
    MESH_DOOR,
    MESH_SANCTUARY_ARCH,
    MESH_OPERATING_SLAB,
    MESH_TESLA_COIL,
    MESH_CANDELABRA_STAND,
    MESH_CANDELABRA_WAX,
    MESH_TORCH_STAND,
    MESH_CRATE,
    MESH_CELL_BARS,
    MESH_SWITCH_CONSOLE,
    MESH_PUDDLE,
    MESH_MOONBEAM,
    MESH_BRIDE_TORSO,
    MESH_BRIDE_DRESS,
    MESH_BRIDE_HEAD,
    MESH_BRIDE_HAIR,
    MESH_BRIDE_STREAK,
    MESH_FRANKIE_BODY,
    MESH_FRANKIE_HEAD,
    MESH_GHOST,
    MESH_SKELETON,
    MESH_GHOUL,
    MESH_PRISONER,
    MESH_ORGAN_JAR,
    MESH_ORGAN_HEART,
    MESH_ORGAN_BRAIN,
    MESH_ORGAN_LUNGS,
    MESH_ORGAN_KIDNEYS,
    MESH_ORGAN_LIVER,
    MESH_KEY,
    MESH_SPADE,
    MESH_PICKAXE,
    MESH_LAMP,
    MESH_ELIXIR,
    MESH_FUSE,
    MESH_UNIT_CUBE,
    MESH_BRAZIER,
    MESH_SARCOPHAGUS,
    MESH_RUBBLE,
    MESH_SKULL_PILE,
    MESH_BOOKSHELF,
    MESH_CHAIN_HANG,
    MESH_CROSS_BROKEN,
    MESH_THRESHOLD_STEP,
    MESH_FENCE_SPIKES,
    MESH_DIORAMA_SKIRT,
    MESH_COUNT
};

// ============================================================================
// Helper Functions
// ============================================================================
inline glm::vec3 keyColorRGB(KeyColor c) {
    switch (c) {
        case KeyColor::Iron:     return glm::vec3(0.76f, 0.80f, 0.88f);
        case KeyColor::Amber:    return glm::vec3(0.98f, 0.66f, 0.20f);
        case KeyColor::Emerald:  return glm::vec3(0.20f, 0.88f, 0.45f);
        case KeyColor::Sapphire: return glm::vec3(0.28f, 0.58f, 1.00f);
        case KeyColor::Ruby:     return glm::vec3(0.94f, 0.20f, 0.28f);
        case KeyColor::Amethyst: return glm::vec3(0.76f, 0.34f, 1.00f);
        case KeyColor::Gold:     return glm::vec3(1.00f, 0.84f, 0.22f);
        default:                 return glm::vec3(0.80f);
    }
}

inline KeyColor itemToKeyColor(ItemType t) {
    switch (t) {
        case ItemType::KeyIron:     return KeyColor::Iron;
        case ItemType::KeyAmber:    return KeyColor::Amber;
        case ItemType::KeyEmerald:  return KeyColor::Emerald;
        case ItemType::KeySapphire: return KeyColor::Sapphire;
        case ItemType::KeyRuby:     return KeyColor::Ruby;
        case ItemType::KeyAmethyst: return KeyColor::Amethyst;
        case ItemType::KeyGold:     return KeyColor::Gold;
        default:                    return KeyColor::None;
    }
}

inline ItemType keyColorToItem(KeyColor c) {
    switch (c) {
        case KeyColor::Iron:     return ItemType::KeyIron;
        case KeyColor::Amber:    return ItemType::KeyAmber;
        case KeyColor::Emerald:  return ItemType::KeyEmerald;
        case KeyColor::Sapphire: return ItemType::KeySapphire;
        case KeyColor::Ruby:     return ItemType::KeyRuby;
        case KeyColor::Amethyst: return ItemType::KeyAmethyst;
        case KeyColor::Gold:     return ItemType::KeyGold;
        default:                 return ItemType::None;
    }
}

inline bool isOrganItem(ItemType t) {
    return t >= ItemType::OrganHeart && t <= ItemType::OrganLiver;
}

inline OrganType itemToOrgan(ItemType t) {
    return static_cast<OrganType>(static_cast<uint8_t>(t) - static_cast<uint8_t>(ItemType::OrganHeart));
}

inline const char* itemName(ItemType t) {
    switch (t) {
        case ItemType::KeyIron:      return "Iron Key";
        case ItemType::KeyAmber:     return "Amber Key";
        case ItemType::KeyEmerald:   return "Emerald Key";
        case ItemType::KeySapphire:  return "Sapphire Key";
        case ItemType::KeyRuby:      return "Ruby Key";
        case ItemType::KeyAmethyst:  return "Amethyst Key";
        case ItemType::KeyGold:      return "Gold Key";
        case ItemType::Spade:        return "Gravedigger Spade";
        case ItemType::Pickaxe:      return "Iron Pickaxe";
        case ItemType::Lamp:         return "Storm Lamp";
        case ItemType::Elixir:       return "Calming Elixir";
        case ItemType::Fuse:         return "Tesla Fuse";
        case ItemType::OrganHeart:   return "Heart";
        case ItemType::OrganBrain:   return "Brain";
        case ItemType::OrganLungs:   return "Lungs";
        case ItemType::OrganKidneys: return "Kidneys";
        case ItemType::OrganLiver:   return "Liver";
        default:                     return "Empty";
    }
}

inline const char* itemShortName(ItemType t) {
    switch (t) {
        case ItemType::KeyIron:      return "IRON";
        case ItemType::KeyAmber:     return "AMBER";
        case ItemType::KeyEmerald:   return "EMER.";
        case ItemType::KeySapphire:  return "SAPPH.";
        case ItemType::KeyRuby:      return "RUBY";
        case ItemType::KeyAmethyst:  return "AMETH.";
        case ItemType::KeyGold:      return "GOLD";
        case ItemType::Spade:        return "SPADE";
        case ItemType::Pickaxe:      return "PICK";
        case ItemType::Lamp:         return "LAMP";
        case ItemType::Elixir:       return "ELIXIR";
        case ItemType::Fuse:         return "FUSE";
        default:                     return "";
    }
}

inline const char* organName(OrganType o) {
    switch (o) {
        case OrganType::Heart:   return "Heart";
        case OrganType::Brain:   return "Brain";
        case OrganType::Lungs:   return "Lungs";
        case OrganType::Kidneys: return "Kidneys";
        case OrganType::Liver:   return "Liver";
        default:                 return "?";
    }
}

inline const char* zoneName(ZoneType z) {
    switch (z) {
        case ZoneType::Graveyard: return "Graveyard & Grounds";
        case ZoneType::Castle:    return "Main Castle Halls";
        case ZoneType::Crypt:     return "Dark Crypts & Dungeons";
        case ZoneType::Sanctuary: return "Sanctuary Cloister";
        case ZoneType::TowerLab:  return "Upper Tower Laboratory";
        default:                  return "Castle Frankenstein";
    }
}

inline const char* qualityName(QualityLevel q) {
    switch (q) {
        case QualityLevel::Ultra:    return "ULTRA";
        case QualityLevel::Balanced: return "BALANCED";
        case QualityLevel::Fast:     return "FAST";
        default:                     return "ULTRA";
    }
}

inline Direction oppositeDir(Direction d) {
    return static_cast<Direction>((static_cast<uint8_t>(d) + 2) & 3);
}

// ============================================================================
// World Data Structures
// ============================================================================
struct DoorInfo {
    DoorState state = DoorState::Solid;
    int targetRoom = -1;
    KeyColor lockColor = KeyColor::None;
};

struct WorldPickup {
    ItemType item = ItemType::None;
    glm::vec3 pos{0.0f};
    bool collected = false;
    bool hiddenInGrave = false;
};

struct PropInstance {
    PropType type = PropType::Pillar;
    glm::vec3 pos{0.0f};
    float yaw = 0.0f;
    glm::vec3 scale{1.0f};
    bool collides = true;
    float radius = 0.45f;
    bool isMarkedGrave = false;
    bool dug = false;
    ItemType graveLoot = ItemType::None;
};

struct EnemySpawn {
    EnemyType type = EnemyType::Ghost;
    glm::vec3 pos{0.0f};
    glm::vec3 patrolA{0.0f};
    glm::vec3 patrolB{0.0f};
};

struct PrisonerInfo {
    bool present = false;
    glm::vec3 pos{0.0f};
    bool freed = false;
    ItemType rewardItem = ItemType::Elixir;
    std::string message;
};

struct LightDef {
    glm::vec3 pos{0.0f};
    glm::vec3 color{1.0f};
    float intensity = 1.0f;
    float radius = 6.0f;
    float flicker = 0.0f;
};

struct RoomData {
    int id = 0;
    int gx = 0;
    int gy = 0;
    ZoneType zone = ZoneType::Graveyard;
    std::string name;
    bool dark = false;
    bool outdoor = false;
    bool hasSanctuary = false;
    glm::vec3 sanctuaryPos{0.0f};
    bool hasFrankieSlab = false;
    glm::vec3 slabPos{0.0f};
    bool hasSwitchConsole = false;
    glm::vec3 switchPos{0.0f};
    std::array<DoorInfo, 4> doors{};
    std::vector<PropInstance> props;
    std::vector<WorldPickup> pickups;
    std::vector<EnemySpawn> enemySpawns;
    std::vector<LightDef> lights;
    PrisonerInfo prisoner;
};

struct EnemyEntity {
    EnemyType type = EnemyType::Ghost;
    glm::vec3 pos{0.0f};
    glm::vec3 vel{0.0f};
    glm::vec3 patrolA{0.0f};
    glm::vec3 patrolB{0.0f};
    float yaw = 0.0f;
    float animPhase = 0.0f;
    bool goingToB = true;
    bool alert = false;
    float attackCooldown = 0.0f;
    float stunTimer = 0.0f;
};

// ============================================================================
// GPU Vertex & Uniform / Push Constant Structures (byte-for-byte GLSL match)
// ============================================================================
struct Vertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec2 uv;
    glm::vec4 tangent;
};

struct ParticleVertex {
    glm::vec3 pos;
    float size;
    glm::vec4 color;
    uint32_t kind; // 0=rain, 1=ember, 2=dust, 3=ectoplasm, 4=spark, 5=splash ring, 6=smoke wisp
    float pad0, pad1, pad2;
};
static_assert(sizeof(ParticleVertex) == 48, "ParticleVertex must be 48 bytes");

struct FireInstance {
    glm::vec3 pos;
    float width;
    float height;
    float seed;
    float intensity;
    float smokeAmt;
};
static_assert(sizeof(FireInstance) == 32, "FireInstance must be 32 bytes");

struct LightningVertex {
    glm::vec3 pos;
    float alpha;
    glm::vec4 color;
};
static_assert(sizeof(LightningVertex) == 32, "LightningVertex must be 32 bytes");

struct GPULight {
    glm::vec4 posRadius;
    glm::vec4 colorIntensity;
};
static_assert(sizeof(GPULight) == 32, "GPULight must be 32 bytes");

// std140 FrameUBO (1040 bytes exact)
struct FrameUBO {
    glm::mat4 view;               // offset 0
    glm::mat4 proj;               // offset 64
    glm::mat4 invProj;            // offset 128
    glm::mat4 viewProj;           // offset 192
    glm::mat4 lightViewProj;      // offset 256
    glm::mat4 reflectViewProj;    // offset 320
    glm::vec4 camPosTime;         // offset 384: xyz = camPos, w = totalTime
    glm::vec4 screenParams;       // offset 400: x = w, y = h, z = 1/w, w = 1/h
    glm::vec4 moonDirIntensity;   // offset 416: xyz = dir to moon, w = intensity
    glm::vec4 moonColorFlash;     // offset 432: xyz = color, w = lightningFlash
    glm::vec4 ambientFogDensity;  // offset 448: xyz = ambient, w = fogDensity
    glm::vec4 fogColorDarkness;   // offset 464: xyz = fogColor, w = darkness
    glm::vec4 playerPosLamp;      // offset 480: xyz = player pos, w = hasLamp?1:0
    glm::vec4 pointShadowPosRad;  // offset 496: xyz = point shadow light pos, w = radius
    glm::ivec4 counts;            // offset 512: x = lightCount, y = outdoor, z = sanctuary, w = victory | (quality << 1)
    GPULight lights[MAX_GPU_LIGHTS]; // offset 528 (16 * 32 = 512 bytes)
};
static_assert(sizeof(FrameUBO) == 528 + 512, "FrameUBO std140 size mismatch");

struct ObjectPushConstants {
    glm::mat4 model;
    glm::vec4 baseColor;
    glm::vec4 emissiveLayer;
    glm::vec4 matParams;
    glm::vec4 extra;
};
static_assert(sizeof(ObjectPushConstants) == 128, "ObjectPushConstants must be 128 bytes");

constexpr float MAT_FLAG_GHOST       = 1.0f;
constexpr float MAT_FLAG_PUDDLE      = 4.0f;
constexpr float MAT_FLAG_CUTAWAY     = 8.0f;
constexpr float MAT_FLAG_UNLIT       = 16.0f;
constexpr float MAT_FLAG_WORLD_UV    = 32.0f;
constexpr float MAT_FLAG_SSS         = 64.0f;
constexpr float MAT_FLAG_VELVET      = 128.0f;
constexpr float MAT_FLAG_CLIP_Y0     = 256.0f;

struct PointShadowPushConstants {
    glm::mat4 faceViewProj;
    glm::vec4 lightPosRadius;
};
static_assert(sizeof(PointShadowPushConstants) == 80, "PointShadowPushConstants must be 80 bytes");

// Push constant for Post-process composite (48 bytes)
struct PostPushConstants {
    glm::vec4 params0; // x = bpmNorm, y = heartbeatPulse, z = lightningFlash, w = time
    glm::vec4 params1; // x = exposure (neg = apply sRGB), y = bloomStrength, z = vignette, w = gameOverFade
    glm::vec4 params2; // x = roomTransitionFade [0..1], yzw = reserved
};
static_assert(sizeof(PostPushConstants) == 48, "PostPushConstants must be 48 bytes");

struct BloomPushConstants {
    glm::vec2 texelSize;
    float filterRadius;
    float isFirstPass;
};
static_assert(sizeof(BloomPushConstants) == 16, "BloomPushConstants must be 16 bytes");

struct BlurPushConstants {
    glm::vec2 texelStep;
    float radius;
    float pad;
};
static_assert(sizeof(BlurPushConstants) == 16, "BlurPushConstants must be 16 bytes");

struct SkyPushConstants {
    glm::vec4 params0;
    glm::vec4 params1;
};
static_assert(sizeof(SkyPushConstants) == 32, "SkyPushConstants must be 32 bytes");

struct BillboardsPushConstants {
    glm::mat4 viewProj;
};
static_assert(sizeof(BillboardsPushConstants) == 64, "BillboardsPushConstants must be 64 bytes");

struct VolumetricPushConstants {
    glm::vec4 posRadius;
    glm::vec4 colorMode;
};
static_assert(sizeof(VolumetricPushConstants) == 32, "VolumetricPushConstants must be 32 bytes");

} // namespace fk
