#pragma once
#include <atomic>
#include <cstdint>

namespace fk {

enum class AudioEventType {
    None = 0,
    Thunder,
    CoilZap,
    DialClick,
    Pickup,
    DoorUnlock,
    PuzzleSolved,

    ShovelDig,
    PickaxeBreak,
    KeyUnlock,
    EnemyHit,
    EnemyKill,
    PlayerHurt,
    PlayerDeath,
    CalmPotion,

    Count
};

struct AudioEvent {
    AudioEventType type = AudioEventType::None;
    float intensity = 1.0f;
    float delay     = 0.0f;
};

struct AudioFrameInput {
    float targetBpm   = 65.0f;
    float coilHum     = 0.0f;
    float ghostThreat = 0.0f;
    bool  muted       = false;
};

class AudioSystem {
public:
    bool init();
    void shutdown();

    void submitFrame(const AudioFrameInput& input,
                     const AudioEvent* events,
                     int eventCount);

private:
    struct Impl;
    Impl* impl = nullptr;
    std::atomic<bool> ready{false};
};

} // namespace fk
