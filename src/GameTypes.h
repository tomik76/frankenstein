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

constexpr int ROOM_W = 14;
constexpr int ROOM_D = 12;
constexpr float TILE_SIZE = 1.0f;
constexpr float WALL_HEIGHT = 3.5f;
constexpr float CUTAWAY_HEIGHT = 0.48f;
constexpr float DOOR_HALF_W = 1.25f;

constexpr float WORLD_MIN_X = -110.0f;
constexpr float WORLD_MAX_X =  110.0f;
constexpr float WORLD_MIN_Z =  -90.0f;
constexpr float WORLD_MAX_Z =   90.0f;

constexpr uint32_t MAX_GPU_LIGHTS = 16;
constexpr uint32_t MAX_PARTICLES = 2048;
constexpr uint32_t MAX_LIGHTNING_VERTS = 1024;
constexpr uint32_t MAX_FIRE_FLAMES = 64;
constexpr uint32_t SHADOW_MAP_SIZE = 2048;
constexpr uint32_t POINT_SHADOW_SIZE = 256;
constexpr uint32_t BLOOM_MIP_COUNT = 5;

constexpr float BPM_BASE = 70.0f;
constexpr float BPM_FATAL = 200.0f;

enum class Direction : uint8_t { North = 0, East = 1, South = 2, West = 3 };
enum class ZoneType : uint8_t { Graveyard = 0, Castle = 1, Crypt = 2, Sanctuary = 3, TowerLab = 4 };
enum class RoomShape : uint8_t { Standard = 0, TunnelH = 1, TunnelV = 2, CircularTower = 3 };
enum class DoorState : uint8_t { Solid = 0, Open = 1, Locked = 2, Cracked = 3 };

enum class KeyColor : uint8_t {
    None = 0, Iron, Amber, Emerald, Sapphire, Ruby, Amethyst, Gold, Count
};

enum class ItemType : uint8_t {
    None = 0,
    KeyIron, KeyAmber, KeyEmerald, KeySapphire, KeyRuby, KeyAmethyst, KeyGold,
    Spade, Pickaxe, Lamp, Elixir, Fuse,
    OrganHeart, OrganBrain, OrganLungs, OrganKidneys, OrganLiver,
    Count
};

enum class OrganType : uint8_t { Heart = 0, Brain, Lungs, Kidneys, Liver, Count };
enum class EnemyType : uint8_t { Ghost = 0, Skeleton, Ghoul };

enum class PropType : uint8_t {
    Gravestone, GraveMound, DeadTree, Pillar, Buttress, Candelabra, Torch,
    Crate, TeslaCoil, OperatingSlab, SanctuaryArch, PrisonCell, SwitchConsole,
    Puddle, IronGate, Moonbeam, Brazier, Sarcophagus, Rubble, SkullPile,
    Bookshelf, ChainHang, CrossBroken, Ditch, WallMoss, FloorMoss,
    CrumblePillar,
    AbyssGap,
    Fountain,
    MoatBridge,
    Mausoleum,
    BanquetTable,
    Watchtower,
    Stairs
};

enum class GamePhase : uint8_t { Title = 0, Playing, Paused, Victory, GameOver };
enum class PlayerAnim : uint8_t { Idle = 0, Walk, Swing, Bash, Pickup, Unlock, Drink };
enum class QualityLevel : uint8_t { Ultra = 0, Balanced = 1, Fast = 2 };

enum TextureLayer : uint32_t {
    TEX_FLAGSTONE = 0, TEX_GRAVEYARD_DIRT, TEX_GOTHIC_BRICK, TEX_WOOD_PLANKS,
    TEX_WROUGHT_IRON, TEX_CRYPT_STONE, TEX_PLASTER, TEX_MARBLE, TEX_BRASS,
    TEX_BONE_FLESH, TEX_FABRIC, TEX_EMISSIVE_GLASS, TEX_BARK, TEX_WAX,
    TEX_LAYER_COUNT
};

enum MeshId : uint32_t {
    MESH_FLOOR_TILE = 0,
    MESH_WALL_FULL, MESH_WALL_CUTAWAY, MESH_WALL_ARCH, MESH_WALL_CRACKED,
    MESH_BUTTRESS, MESH_PILLAR, MESH_GRAVESTONE, MESH_GRAVE_MOUND, MESH_DEAD_TREE,
    MESH_IRON_GATE, MESH_DOOR, MESH_SANCTUARY_ARCH, MESH_OPERATING_SLAB,
    MESH_TESLA_COIL, MESH_CANDELABRA_STAND, MESH_CANDELABRA_WAX, MESH_TORCH_STAND,
    MESH_CRATE, MESH_CELL_BARS, MESH_SWITCH_CONSOLE, MESH_PUDDLE, MESH_MOONBEAM,
    MESH_BRIDE_TORSO, MESH_BRIDE_DRESS, MESH_BRIDE_HEAD, MESH_BRIDE_HAIR, MESH_BRIDE_STREAK,
    MESH_FRANKIE_BODY, MESH_FRANKIE_HEAD,
    MESH_GHOST, MESH_SKELETON, MESH_GHOUL, MESH_PRISONER,
    MESH_ORGAN_JAR, MESH_ORGAN_HEART, MESH_ORGAN_BRAIN, MESH_ORGAN_LUNGS, MESH_ORGAN_KIDNEYS, MESH_ORGAN_LIVER,
    MESH_KEY, MESH_SPADE, MESH_PICKAXE, MESH_LAMP, MESH_ELIXIR, MESH_FUSE, MESH_UNIT_CUBE,
    MESH_BRAZIER, MESH_SARCOPHAGUS, MESH_RUBBLE, MESH_SKULL_PILE, MESH_BOOKSHELF,
    MESH_CHAIN_HANG, MESH_CROSS_BROKEN, MESH_THRESHOLD_STEP, MESH_FENCE_SPIKES,
    MESH_DIORAMA_SKIRT, MESH_DITCH, MESH_WALL_MOSS, MESH_FLOOR_MOSS,
    MESH_CRUMBLE_PILLAR, MESH_TOWER_WALL, MESH_SPIRAL_STAIRCASE, MESH_ABYSS_GAP, MESH_FRANKIE_HAIR,
    MESH_FRANKIE_THIGHS,
    MESH_FRANKIE_SHINS,
    MESH_FRANKIE_ARMS,
    MESH_FRANKIE_HANDS,
    MESH_SKEL_PELVIS,
    MESH_SKEL_SPINE,
    MESH_SKEL_SKULL,
    MESH_SKEL_JAW,
    MESH_SKEL_UPPERARM_L,
    MESH_SKEL_FOREARM_L,
    MESH_SKEL_UPPERARM_R,
    MESH_SKEL_FOREARM_R,
    MESH_SKEL_THIGH_L,
    MESH_SKEL_SHIN_L,
    MESH_SKEL_THIGH_R,
    MESH_SKEL_SHIN_R,
    MESH_DITCH_WATER,
    MESH_FOUNTAIN,
    MESH_MOAT_BRIDGE,
    MESH_MAUSOLEUM,
    MESH_BANQUET_TABLE,
    MESH_WATCHTOWER,
    MESH_STAIRS,
    MESH_COUNT
};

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

inline bool isOrganItem(ItemType t) { return t >= ItemType::OrganHeart && t <= ItemType::OrganLiver; }
inline OrganType itemToOrgan(ItemType t) { return static_cast<OrganType>(static_cast<uint8_t>(t) - static_cast<uint8_t>(ItemType::OrganHeart)); }

inline const char* itemName(ItemType t) {
    switch (t) {
        case ItemType::KeyIron: return "Iron Key"; case ItemType::KeyAmber: return "Amber Key";
        case ItemType::KeyEmerald: return "Emerald Key"; case ItemType::KeySapphire: return "Sapphire Key";
        case ItemType::KeyRuby: return "Ruby Key"; case ItemType::KeyAmethyst: return "Amethyst Key";
        case ItemType::KeyGold: return "Gold Key"; case ItemType::Spade: return "Gravedigger Spade";
        case ItemType::Pickaxe: return "Iron Pickaxe"; case ItemType::Lamp: return "Storm Lamp";
        case ItemType::Elixir: return "Calming Elixir"; case ItemType::Fuse: return "Tesla Fuse";
        case ItemType::OrganHeart: return "Heart"; case ItemType::OrganBrain: return "Brain";
        case ItemType::OrganLungs: return "Lungs"; case ItemType::OrganKidneys: return "Kidneys";
        case ItemType::OrganLiver: return "Liver"; default: return "Empty";
    }
}

inline const char* itemShortName(ItemType t) {
    switch (t) {
        case ItemType::KeyIron: return "IRON"; case ItemType::KeyAmber: return "AMBER";
        case ItemType::KeyEmerald: return "EMER."; case ItemType::KeySapphire: return "SAPPH.";
        case ItemType::KeyRuby: return "RUBY"; case ItemType::KeyAmethyst: return "AMETH.";
        case ItemType::KeyGold: return "GOLD"; case ItemType::Spade: return "SPADE";
        case ItemType::Pickaxe: return "PICK"; case ItemType::Lamp: return "LAMP";
        case ItemType::Elixir: return "ELIXIR"; case ItemType::Fuse: return "FUSE";
        default: return "";
    }
}

inline const char* organName(OrganType o) {
    switch (o) {
        case OrganType::Heart: return "Heart"; case OrganType::Brain: return "Brain";
        case OrganType::Lungs: return "Lungs"; case OrganType::Kidneys: return "Kidneys";
        case OrganType::Liver: return "Liver"; default: return "?";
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
        case QualityLevel::Ultra: return "ULTRA";
        case QualityLevel::Balanced: return "BALANCED";
        case QualityLevel::Fast: return "FAST";
        default: return "ULTRA";
    }
}

inline Direction oppositeDir(Direction d) { return static_cast<Direction>((static_cast<uint8_t>(d) + 2) & 3); }

struct WorldPickup { ItemType item = ItemType::None; glm::vec3 pos{0.0f}; bool collected = false; bool hiddenInGrave = false; };

struct PropInstance {
    PropType type = PropType::Pillar;
    glm::vec3 pos{0.0f};
    float yaw = 0.0f;
    glm::vec3 scale{1.0f};
    bool collides = true;
    float radius = 0.45f;
    bool isMarkedGrave = false;
    bool dug = false;
    float digProgress = 0.0f;
    ItemType graveLoot = ItemType::None;
    int crumbleState = 0;   // 0=solid, 1=shaking, 2=collapsed
    float crumbleTimer = 0.0f;
    int dialIndex = -1;     // 0, 1, 2 for Tower Lab Tesla puzzle coils!
    bool isWallProp = false;
    bool alwaysCutaway = false;
    float cutFactor = 0.0f;
};

struct FloorRect {
    float minX = 0.0f, maxX = 0.0f;
    float minZ = 0.0f, maxZ = 0.0f;
    float y = 0.0f;
    uint32_t texLayer = TEX_FLAGSTONE;
    glm::vec3 tint{1.0f};
    float rough = 0.95f;
    float metal = 0.0f;
    bool isWater = false;
    bool isMoat = false;
    bool isAbyss = false;
    bool walkable = true;
};

struct WallSegment {
    glm::vec3 pos{0.0f};
    float length = 1.0f;
    float thickness = 0.54f;
    float yaw = 0.0f;
    bool isHorizontal = true;
    uint32_t texLayer = TEX_GOTHIC_BRICK;
    glm::vec3 tint{0.92f};
    bool alwaysCutaway = false;
    bool neverCutaway = false;
    bool hasFenceSpikes = false;
    bool isIronFence = false;
    float cutFactor = 0.0f;
    float baseY = 0.0f;
    float height = WALL_HEIGHT;
};

struct WorldDoor {
    glm::vec3 pos{0.0f};
    float yaw = 0.0f;
    bool isHorizontal = true;
    DoorState state = DoorState::Open;
    KeyColor lockColor = KeyColor::None;
    bool alwaysCutaway = false;
    bool neverCutaway = false;
    float cutFactor = 0.0f;
};

struct WorldZone {
    int id = 0;
    std::string name;
    ZoneType zone = ZoneType::Graveyard;
    RoomShape shape = RoomShape::Standard;
    float minX = 0.0f, maxX = 0.0f;
    float minZ = 0.0f, maxZ = 0.0f;
    float radius = 0.0f;
    glm::vec2 center{0.0f};
    bool outdoor = false;
    bool dark = false;
    bool visited = false;
};

struct EnemySpawn { EnemyType type = EnemyType::Ghost; glm::vec3 pos{0.0f}; glm::vec3 patrolA{0.0f}; glm::vec3 patrolB{0.0f}; };
struct PrisonerInfo { bool present = false; glm::vec3 pos{0.0f}; bool freed = false; ItemType rewardItem = ItemType::Elixir; std::string message; };
struct LightDef { glm::vec3 pos{0.0f}; glm::vec3 color{1.0f}; float intensity = 1.0f; float radius = 6.0f; float flicker = 0.0f; };

struct EnemyEntity {
    EnemyType type = EnemyType::Ghost;
    glm::vec3 pos{0.0f}; glm::vec3 vel{0.0f}; glm::vec3 homePos{0.0f};
    glm::vec3 patrolA{0.0f}; glm::vec3 patrolB{0.0f};
    float yaw = 0.0f; float animPhase = 0.0f; bool goingToB = true; bool alert = false;
    float attackCooldown = 0.0f; float stunTimer = 0.0f; float hitReactTimer = 0.0f; float hitReactYaw = 0.0f;
    int hp = 3;
};

struct Vertex { glm::vec3 pos; glm::vec3 normal; glm::vec2 uv; glm::vec4 tangent; };

struct ParticleVertex { glm::vec3 pos; float size; glm::vec4 color; uint32_t kind; float pad0, pad1, pad2; };
static_assert(sizeof(ParticleVertex) == 48, "ParticleVertex must be 48 bytes");

struct FireInstance { glm::vec3 pos; float width; float height; float seed; float intensity; float smokeAmt; };
static_assert(sizeof(FireInstance) == 32, "FireInstance must be 32 bytes");

struct LightningVertex { glm::vec3 pos; float alpha; glm::vec4 color; };
static_assert(sizeof(LightningVertex) == 32, "LightningVertex must be 32 bytes");

struct GPULight { glm::vec4 posRadius; glm::vec4 colorIntensity; };
static_assert(sizeof(GPULight) == 32, "GPULight must be 32 bytes");

struct FrameUBO {
    glm::mat4 view, proj, invProj, viewProj, lightViewProj, reflectViewProj;
    glm::vec4 camPosTime, screenParams, moonDirIntensity, moonColorFlash, ambientFogDensity, fogColorDarkness, playerPosLamp, pointShadowPosRad;
    glm::ivec4 counts;
    GPULight lights[MAX_GPU_LIGHTS];
};
static_assert(sizeof(FrameUBO) == 528 + 512, "FrameUBO std140 size mismatch");

struct ObjectPushConstants { glm::mat4 model; glm::vec4 baseColor, emissiveLayer, matParams, extra; };
static_assert(sizeof(ObjectPushConstants) == 128, "ObjectPushConstants must be 128 bytes");

constexpr float MAT_FLAG_GHOST = 1.0f, MAT_FLAG_PUDDLE = 4.0f, MAT_FLAG_CUTAWAY = 8.0f, MAT_FLAG_UNLIT = 16.0f;
constexpr float MAT_FLAG_WORLD_UV = 32.0f, MAT_FLAG_SSS = 64.0f, MAT_FLAG_VELVET = 128.0f, MAT_FLAG_CLIP_Y0 = 256.0f;

struct PointShadowPushConstants { glm::mat4 faceViewProj; glm::vec4 lightPosRadius; };
static_assert(sizeof(PointShadowPushConstants) == 80, "PointShadowPushConstants must be 80 bytes");

struct PostPushConstants { glm::vec4 params0, params1, params2; };
static_assert(sizeof(PostPushConstants) == 48, "PostPushConstants must be 48 bytes");

struct BloomPushConstants { glm::vec2 texelSize; float filterRadius, isFirstPass; };
static_assert(sizeof(BloomPushConstants) == 16, "BloomPushConstants must be 16 bytes");

struct BlurPushConstants { glm::vec2 texelStep; float radius, pad; };
static_assert(sizeof(BlurPushConstants) == 16, "BlurPushConstants must be 16 bytes");

struct SkyPushConstants { glm::vec4 params0, params1; };
static_assert(sizeof(SkyPushConstants) == 32, "SkyPushConstants must be 32 bytes");

struct BillboardsPushConstants { glm::mat4 viewProj; };
static_assert(sizeof(BillboardsPushConstants) == 64, "BillboardsPushConstants must be 64 bytes");

struct VolumetricPushConstants { glm::vec4 posRadius, colorMode; };
static_assert(sizeof(VolumetricPushConstants) == 32, "VolumetricPushConstants must be 32 bytes");

} // namespace fk
