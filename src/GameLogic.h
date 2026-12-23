#pragma once

#include "GameTypes.h"
#include "WorldData.h"
#include <array>
#include <vector>
#include <string>

namespace fk {

struct InputState {
    bool up = false;
    bool down = false;
    bool left = false;
    bool right = false;
    bool interactPressed = false;
    bool cyclePressed = false;
    bool startPressed = false;
    bool pausePressed = false;
    bool restartPressed = false;
};

struct Particle {
    glm::vec3 pos{0.0f};
    glm::vec3 vel{0.0f};
    glm::vec4 color{1.0f};
    float size = 0.08f;
    float life = 0.0f;
    float maxLife = 1.0f;
    uint32_t kind = 0; // 0=rain, 1=ember, 2=dust, 3=ectoplasm, 4=spark
};

struct GameState {
    WorldData world;
    GamePhase phase = GamePhase::Title;

    // Room & transition
    int currentRoom = WorldData::roomId(1, 5);
    std::array<bool, ROOM_COUNT> visited{};
    float roomBannerTimer = 0.0f;
    float roomTransitionFade = 0.0f;

    // Player (Bride of Frankenstein)
    glm::vec3 playerPos{0.0f, 0.0f, 1.8f};
    float playerYaw = 0.0f;
    float playerWalkPhase = 0.0f;
    bool playerMoving = false;
    float invulnTimer = 0.0f;

    // Heartbeat / Cardiac Arrest
    float bpm = BPM_BASE;
    float ecgPhase = 0.0f;
    float heartbeatPulse = 0.0f; // 0..1 spike per beat
    std::array<float, 128> ecgHistory{};
    size_t ecgWriteIdx = 0;
    float ecgSampleAccum = 0.0f;
    bool inSanctuary = false;

    // Inventory & Organs
    std::vector<ItemType> inventory;
    int selectedSlot = 0;
    std::array<bool, static_cast<size_t>(OrganType::Count)> organsCollected{};
    bool hasLamp = false;
    bool hasSpade = false;
    bool hasPickaxe = false;
    bool hasFuse = false;

    // Entities in active room
    std::vector<EnemyEntity> enemies;

    // Contextual prompt & toast message
    std::string actionPrompt;
    std::string toastText;
    float toastTimer = 0.0f;

    // Storm & Victory
    float totalTime = 0.0f;
    float stormTimer = 6.5f;
    float lightningFlash = 0.0f;
    float victoryTimer = 0.0f;
    float gameOverFade = 0.0f;
    int stepCount = 0;
    int prisonersFreed = 0;

    // Dynamic VFX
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
    const RoomData& activeRoom(const GameState& s) const;

private:
    float randFloat(GameState& s);
    void enterRoom(GameState& s, int roomId, glm::vec3 spawnPos);
    void updateMovement(GameState& s, const InputState& in, float dt);
    void resolveCollisions(GameState& s, glm::vec3& pos, float radius);
    void updatePrompt(GameState& s);
    void handleInteract(GameState& s);
    void updateEnemies(GameState& s, float dt);
    void updateHeartbeat(GameState& s, float dt);
    void updateStormAndVFX(GameState& s, float dt);
    void addLightningBolt(GameState& s, glm::vec3 a, glm::vec3 b, glm::vec4 color, int segments, float jitter);
    void pushToast(GameState& s, const std::string& msg, float dur = 3.2f);
};

} // namespace fk
