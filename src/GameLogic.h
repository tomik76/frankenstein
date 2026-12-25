#pragma once

#include "GameTypes.h"
#include "WorldData.h"
#include <array>
#include <vector>
#include <string>

namespace fk {

struct InputState {
    bool up = false; bool down = false; bool left = false; bool right = false;
    bool interactPressed = false; bool jumpPressed = false; bool cyclePressed = false;
    bool startPressed = false; bool pausePressed = false; bool restartPressed = false;
    bool debugWarpPressed = false;
};

struct Particle {
    glm::vec3 pos{0.0f}; glm::vec3 vel{0.0f}; glm::vec4 color{1.0f};
    float size = 0.08f; float life = 0.0f; float maxLife = 1.0f; uint32_t kind = 0;
};

struct GameState {
    WorldData world;
    GamePhase phase = GamePhase::Title;

    int currentRoom = WorldData::roomId(1, 5);
    std::array<bool, ROOM_COUNT> visited{};
    float roomBannerTimer = 0.0f;
    float roomTransitionFade = 0.0f;
    int transitionState = 0;
    int pendingRoomId = -1;
    glm::vec3 pendingSpawnPos{0.0f};
    Direction pendingEntryDir = Direction::South;
    glm::vec2 roomSlideOffset{0.0f};

    // Player, Spiral Stair Elevation & Platforming
    glm::vec3 playerPos{0.0f, 0.0f, 1.8f};
    glm::vec3 safeCheckpoint{0.0f, 0.0f, 1.8f};
    float playerBaseY = 0.0f; // height on spiral tower stairs!
    float playerYaw = 0.0f;
    float playerWalkPhase = 0.0f;
    bool playerMoving = false;
    float playerJumpY = 0.0f;
    float playerJumpVel = 0.0f;
    bool playerGrounded = true;
    float landSquashTimer = 0.0f;
    bool combatReady = false;
    float invulnTimer = 0.0f;
    PlayerAnim playerAnim = PlayerAnim::Idle;
    float playerAnimTimer = 0.0f;
    float playerAnimDuration = 0.50f;
    ItemType animItem = ItemType::None;
    bool swingImpactDone = false;
    int bashTargetIdx = -1;
    int digTargetPropIdx = -1;

    // Tower Lab Finale Puzzle & Cutscene!
    bool organsPlaced = false;
    bool fusePlaced = false;
    std::array<int, 3> coilLevels = { 1, 1, 2 }; // Goal: { 2, 3, 1 }!
    bool puzzleSolved = false;
    float cameraZoomMul = 1.0f;

    // Feedback juice
    float cameraShakeTimer = 0.0f;
    float cameraShakeAmp = 0.0f;
    glm::vec3 bonkWorldPos{0.0f};
    float bonkTimer = 0.0f;
    std::string bonkText;
    float slashTimer = 0.0f;
    glm::vec3 slashCenter{0.0f};

    // Heartbeat / Cardiac Arrest
    float bpm = BPM_BASE;
    float ecgPhase = 0.0f;
    float heartbeatPulse = 0.0f;
    std::array<float, 128> ecgHistory{};
    size_t ecgWriteIdx = 0;
    float ecgSampleAccum = 0.0f;
    bool inSanctuary = false;

    std::vector<ItemType> inventory;
    int selectedSlot = 0;
    std::array<bool, static_cast<size_t>(OrganType::Count)> organsCollected{};
    bool hasLamp = false; bool hasSpade = false; bool hasPickaxe = false; bool hasFuse = false;

    std::vector<EnemyEntity> enemies;
    std::string actionPrompt, objectiveText, toastText;
    float toastTimer = 0.0f;

    float totalTime = 0.0f;
    float stormTimer = 6.5f;
    float lightningFlash = 0.0f;
    float victoryTimer = 0.0f;
    float gameOverFade = 0.0f;
    int stepCount = 0;
    int prisonersFreed = 0;

    std::vector<Particle> particles;
    std::vector<ParticleVertex> particleGPUVerts;
    std::vector<LightningVertex> lightningVerts;
    float sparkArcTimer = 0.0f;
    uint32_t rngState = 0xC0FFEE17u;
};

class GameLogic {
public:
    void init(GameState& s);
    void restart(GameState& s);
    void update(GameState& s, const InputState& in, float dt);

    int organCount(const GameState& s) const;
    bool hasItem(const GameState& s, ItemType item) const;
    void addItem(GameState& s, ItemType item);
    bool consumeItem(GameState& s, ItemType item);
    ItemType activeHeldItem(const GameState& s) const;
    const RoomData& activeRoom(const GameState& s) const;
    static constexpr std::array<int, 3> puzzleTarget() { return { 2, 3, 1 }; }

private:
    float randFloat(GameState& s);
    void startAnim(GameState& s, PlayerAnim anim, float duration, ItemType item);
    void beginRoomTransition(GameState& s, int targetRoom, Direction entryFromDoor);
    void enterRoom(GameState& s, int roomId, glm::vec3 spawnPos);
    void updateMovement(GameState& s, const InputState& in, float dt);
    void updateCrumblePillars(GameState& s, float dt);
    void updateAutoPickup(GameState& s);
    void updateActionAnim(GameState& s, float dt);
    void resolveCollisions(GameState& s, glm::vec3& pos, float radius, bool airborne);
    bool isOverAbyss(const GameState& s, const glm::vec3& pos, bool& onSafePillar);
    float spiralStairHeight(const RoomData& r, const glm::vec3& pos) const;
    void updatePrompt(GameState& s);
    void updateObjective(GameState& s);
    void handleInteract(GameState& s);
    void updateEnemies(GameState& s, float dt);
    void updateHeartbeat(GameState& s, float dt);
    void updateStormAndVFX(GameState& s, float dt);
    void spawnBurst(GameState& s, glm::vec3 center, glm::vec4 color, int count, uint32_t kind, float speed);
    void addLightningBolt(GameState& s, glm::vec3 a, glm::vec3 b, glm::vec4 color, int segments, float jitter);
    void pushToast(GameState& s, const std::string& msg, float dur = 3.2f);
};

} // namespace fk
