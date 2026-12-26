#include "GameLogic.h"
#include <algorithm>
#include <cmath>

namespace fk {

namespace {

glm::vec3 doorPosInRoom(const RoomData& r, Direction d) {
    if (r.shape == RoomShape::CircularTower) {
        switch (d) {
            case Direction::North: return {0.0f, 0.0f, -r.towerRadius};
            case Direction::South: return {0.0f, 0.0f,  r.towerRadius};
            case Direction::East:  return { r.towerRadius, 0.0f, 0.0f};
            case Direction::West:  return {-r.towerRadius, 0.0f, 0.0f};
        }
    }
    switch (d) {
        case Direction::North: return {0.0f, 0.0f, r.minZ};
        case Direction::South: return {0.0f, 0.0f, r.maxZ};
        case Direction::East:  return {r.maxX, 0.0f, 0.0f};
        case Direction::West:  return {r.minX, 0.0f, 0.0f};
    }
    return {0.0f, 0.0f, 0.0f};
}

glm::vec3 spawnPosInRoom(const RoomData& r, Direction fromDoor) {
    if (r.shape == RoomShape::CircularTower) {
        float sr = r.towerRadius - 1.35f;
        switch (fromDoor) {
            case Direction::North: return {0.0f, 0.0f, -sr};
            case Direction::South: return {0.0f, 0.0f,  sr};
            case Direction::East:  return { sr, 0.0f, 0.0f};
            case Direction::West:  return {-sr, 0.0f, 0.0f};
        }
    }
    switch (fromDoor) {
        case Direction::North: return {0.0f, 0.0f, r.minZ + 1.45f};
        case Direction::South: return {0.0f, 0.0f, r.maxZ - 1.45f};
        case Direction::East:  return {r.maxX - 1.45f, 0.0f, 0.0f};
        case Direction::West:  return {r.minX + 1.45f, 0.0f, 0.0f};
    }
    return {0.0f, 0.0f, 0.0f};
}

const char* romanNum(int v) {
    return (v == 1) ? "I" : (v == 2 ? "II" : "III");
}

} // namespace

float GameLogic::randFloat(GameState& s) {
    uint32_t x = s.rngState; x ^= x << 13; x ^= x >> 17; x ^= x << 5; s.rngState = x;
    return static_cast<float>(x & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

const RoomData& GameLogic::activeRoom(const GameState& s) const { return s.world.getRoom(s.currentRoom); }

int GameLogic::organCount(const GameState& s) const {
    int c = 0; for (bool b : s.organsCollected) if (b) ++c; return c;
}

bool GameLogic::hasItem(const GameState& s, ItemType item) const {
    return std::find(s.inventory.begin(), s.inventory.end(), item) != s.inventory.end();
}

ItemType GameLogic::activeHeldItem(const GameState& s) const {
    if (!s.inventory.empty() && s.selectedSlot >= 0 && s.selectedSlot < static_cast<int>(s.inventory.size()))
        return s.inventory[s.selectedSlot];
    if (s.hasSpade) return ItemType::Spade;
    if (s.hasPickaxe) return ItemType::Pickaxe;
    return ItemType::None;
}

void GameLogic::addItem(GameState& s, ItemType item) {
    if (item == ItemType::None) return;
    if (isOrganItem(item)) { s.organsCollected[static_cast<size_t>(itemToOrgan(item))] = true; return; }
    if (item == ItemType::Lamp) s.hasLamp = true;
    if (item == ItemType::Spade) s.hasSpade = true;
    if (item == ItemType::Pickaxe) s.hasPickaxe = true;
    if (item == ItemType::Fuse) s.hasFuse = true;
    s.inventory.push_back(item);
    if (item != ItemType::Lamp) s.selectedSlot = static_cast<int>(s.inventory.size()) - 1;
    else if (s.inventory.size() == 1) s.selectedSlot = 0;
}

bool GameLogic::consumeItem(GameState& s, ItemType item) {
    auto it = std::find(s.inventory.begin(), s.inventory.end(), item);
    if (it == s.inventory.end()) return false;
    s.inventory.erase(it);
    if (s.selectedSlot >= static_cast<int>(s.inventory.size()))
        s.selectedSlot = std::max(0, static_cast<int>(s.inventory.size()) - 1);
    return true;
}

void GameLogic::startAnim(GameState& s, PlayerAnim anim, float duration, ItemType item) {
    s.playerAnim = anim; s.playerAnimTimer = duration; s.playerAnimDuration = std::max(0.05f, duration);
    s.animItem = item; s.swingImpactDone = false;
}

void GameLogic::pushToast(GameState& s, const std::string& msg, float dur) { s.toastText = msg; s.toastTimer = dur; }

void GameLogic::spawnBurst(GameState& s, glm::vec3 center, glm::vec4 color, int count, uint32_t kind, float speed) {
    for (int i = 0; i < count; ++i) {
        if (s.particles.size() >= MAX_PARTICLES) break;
        Particle p{};
        p.pos = center + glm::vec3((randFloat(s) - 0.5f) * 0.45f, randFloat(s) * 0.30f, (randFloat(s) - 0.5f) * 0.45f);
        p.vel = glm::vec3((randFloat(s) - 0.5f) * speed * 1.4f, speed * (0.45f + randFloat(s) * 0.85f), (randFloat(s) - 0.5f) * speed * 1.4f);
        p.color = color; p.size = (kind == 1 || kind == 3 || kind == 4) ? 0.068f : 0.115f;
        p.maxLife = 0.42f + randFloat(s) * 0.38f; p.kind = kind;
        s.particles.push_back(p);
    }
}

float GameLogic::spiralStairHeight(const RoomData& r, const glm::vec3& pos) const {
    if (r.shape != RoomShape::CircularTower) return 0.0f;
    float d = glm::length(glm::vec2(pos.x, pos.z));
    if (d < 0.8f || d > 4.9f) return 0.0f;
    if (pos.z > 3.6f && std::abs(pos.x) < 1.3f) return 0.0f;
    float diff = glm::half_pi<float>() - std::atan2(pos.z, pos.x);
    while (diff < 0.0f) diff += glm::two_pi<float>();
    while (diff >= glm::two_pi<float>()) diff -= glm::two_pi<float>();
    if (diff > glm::pi<float>() * 1.55f && diff < glm::pi<float>() * 1.90f) return 1.92f;
    if (diff >= glm::pi<float>() * 1.90f) return 0.0f;
    return 0.10f + (diff / (glm::pi<float>() * 1.55f)) * 1.95f;
}

bool GameLogic::isOverAbyss(const GameState& s, const glm::vec3& pos, bool& onSafePillar) {
    const RoomData& r = s.world.getRoom(s.currentRoom);
    onSafePillar = false;
    bool inGap = false;
    for (const auto& pr : r.props) {
        if (pr.type == PropType::AbyssGap) {
            if (std::abs(pos.x - pr.pos.x) < pr.scale.x * 0.48f &&
                std::abs(pos.z - pr.pos.z) < pr.scale.z * 0.48f) {
                inGap = true;
            }
        }
    }
    if (!inGap) return false;
    for (const auto& pr : r.props) {
        if (pr.type == PropType::CrumblePillar && pr.crumbleState != 2) {
            if (glm::distance(glm::vec2(pos.x, pos.z), glm::vec2(pr.pos.x, pr.pos.z)) < 1.05f) {
                onSafePillar = true;
                return false;
            }
        }
    }
    return true;
}

void GameLogic::init(GameState& s) {
    s.world.build();
    s.phase = GamePhase::Title;
    s.visited.fill(false); s.organsCollected.fill(false); s.inventory.clear(); s.selectedSlot = 0;
    s.hasLamp = s.hasSpade = s.hasPickaxe = s.hasFuse = false;
    s.organsPlaced = s.fusePlaced = s.puzzleSolved = false;
    s.coilLevels = { 1, 1, 2 };
    s.cameraZoomMul = 1.0f;
    s.bpm = BPM_BASE; s.ecgPhase = 0.0f; s.heartbeatPulse = 0.0f; s.ecgHistory.fill(0.0f);
    s.ecgWriteIdx = 0; s.ecgSampleAccum = 0.0f; s.inSanctuary = false; s.invulnTimer = 0.0f;
    s.stormTimer = 5.5f; s.lightningFlash = 0.0f; s.victoryTimer = 0.0f; s.gameOverFade = 0.0f;
    s.stepCount = 0; s.prisonersFreed = 0; s.toastTimer = 0.0f; s.toastText.clear(); s.actionPrompt.clear();
    s.playerAnim = PlayerAnim::Idle; s.playerAnimTimer = 0.0f; s.playerAnimDuration = 0.50f;
    s.playerJumpY = s.playerJumpVel = s.playerBaseY = 0.0f; s.playerGrounded = true; s.landSquashTimer = 0.0f;
    s.swingImpactDone = false; s.combatReady = false; s.bashTargetIdx = -1; s.digTargetPropIdx = -1;
    s.cameraShakeTimer = s.cameraShakeAmp = s.bonkTimer = s.slashTimer = 0.0f; s.bonkText.clear();
    s.transitionState = 0; s.roomTransitionFade = 0.0f; s.pendingRoomId = -1; s.roomSlideOffset = {0.0f, 0.0f};
    s.particles.clear(); s.particles.reserve(MAX_PARTICLES);
    s.particleGPUVerts.reserve(MAX_PARTICLES); s.lightningVerts.reserve(MAX_LIGHTNING_VERTS);

    enterRoom(s, WorldData::roomId(1, 5), {-0.6f, 0.0f, 1.8f});
    s.playerYaw = 3.14f;
    updateObjective(s);
}

void GameLogic::restart(GameState& s) {
    init(s); s.phase = GamePhase::Playing;
    pushToast(s, "WASD: Move | E: Action | SPACE: Jump | F2: Preview Stages!");
}

void GameLogic::beginRoomTransition(GameState& s, int targetRoom, Direction entryFromDoor) {
    if (s.transitionState != 0 || targetRoom < 0) return;
    s.pendingRoomId = targetRoom;
    s.pendingEntryDir = entryFromDoor;
    s.pendingSpawnPos = spawnPosInRoom(s.world.getRoom(targetRoom), entryFromDoor);
    s.transitionState = 1; s.playerMoving = false;
}

void GameLogic::enterRoom(GameState& s, int roomId, glm::vec3 spawnPos) {
    s.currentRoom = roomId; s.visited[roomId] = true;
    s.playerPos = spawnPos; s.safeCheckpoint = spawnPos;
    s.playerJumpY = s.playerJumpVel = 0.0f; s.playerGrounded = true;
    const RoomData& r = s.world.getRoom(roomId);
    s.playerBaseY = spiralStairHeight(r, spawnPos);
    s.roomBannerTimer = 2.8f; s.enemies.clear();
    s.bashTargetIdx = -1; s.digTargetPropIdx = -1; s.combatReady = false;

    for (size_t i = 0; i < r.enemySpawns.size(); ++i) {
        const EnemySpawn& sp = r.enemySpawns[i];
        EnemyEntity e; e.type = sp.type; e.pos = sp.pos; e.patrolA = sp.patrolA; e.patrolB = sp.patrolB;
        e.animPhase = static_cast<float>(i) * 1.73f; e.goingToB = true; e.hp = 3;
        s.enemies.push_back(e);
    }

    // Reset crumbling pillars when entering a room!
    for (auto& pr : s.world.getRoomMut(roomId).props) {
        if (pr.type == PropType::CrumblePillar) { pr.crumbleState = 0; pr.crumbleTimer = 0.0f; }
    }

    s.particles.clear();
    int count = r.outdoor ? 180 : 65;
    for (int i = 0; i < count; ++i) {
        Particle p{};
        p.pos = { r.minX + randFloat(s) * (r.maxX - r.minX), randFloat(s) * 6.5f, r.minZ + randFloat(s) * (r.maxZ - r.minZ) };
        if (r.outdoor) { p.vel = {-0.6f, -11.5f - randFloat(s) * 2.5f, 0.4f}; p.color = {0.62f,0.72f,0.96f,0.36f}; p.size = 0.13f; p.kind = 0; }
        else { p.vel = {(randFloat(s)-0.5f)*0.25f, 0.12f+randFloat(s)*0.15f, (randFloat(s)-0.5f)*0.25f}; p.color = {0.75f,0.72f,0.65f,0.22f}; p.size = 0.042f; p.kind = 2; }
        p.maxLife = 1.0f + randFloat(s) * 2.5f; p.life = randFloat(s) * p.maxLife;
        s.particles.push_back(p);
    }
    updateObjective(s);
}

void GameLogic::resolveCollisions(GameState& s, glm::vec3& pos, float radius, bool airborne) {
    const RoomData& r = s.world.getRoom(s.currentRoom);
    auto allowOpen = [&](Direction d) { return r.doors[static_cast<int>(d)].state == DoorState::Open; };

    if (r.shape == RoomShape::CircularTower) {
        float d = glm::length(glm::vec2(pos.x, pos.z));
        // Central spiral pillar
        if (d < 1.32f + radius) {
            glm::vec2 dir = (d > 1e-4f) ? (glm::vec2(pos.x, pos.z) / d) : glm::vec2(0, 1);
            pos.x = dir.x * (1.32f + radius); pos.z = dir.y * (1.32f + radius);
        }
        float maxR = r.towerRadius - 0.55f - radius;
        if (d > maxR) {
            bool inExit = (allowOpen(Direction::South) && pos.z > 0.0f && std::abs(pos.x) < 1.25f) ||
                          (allowOpen(Direction::West)  && pos.x < 0.0f && std::abs(pos.z) < 1.25f) ||
                          (allowOpen(Direction::East)  && pos.x > 0.0f && std::abs(pos.z) < 1.25f);
            if (!inExit) {
                glm::vec2 dir = glm::vec2(pos.x, pos.z) / d;
                pos.x = dir.x * maxR; pos.z = dir.y * maxR;
            }
        }
    } else {
        float minX = r.minX + 0.55f + radius, maxX = r.maxX - 0.55f - radius;
        float minZ = r.minZ + 0.55f + radius, maxZ = r.maxZ - 0.55f - radius;
        if (pos.x < minX && !(allowOpen(Direction::West)  && std::abs(pos.z) < DOOR_HALF_W - 0.25f)) pos.x = minX;
        if (pos.x > maxX && !(allowOpen(Direction::East)  && std::abs(pos.z) < DOOR_HALF_W - 0.25f)) pos.x = maxX;
        if (pos.z < minZ && !(allowOpen(Direction::North) && std::abs(pos.x) < DOOR_HALF_W - 0.25f)) pos.z = minZ;
        if (pos.z > maxZ && !(allowOpen(Direction::South) && std::abs(pos.x) < DOOR_HALF_W - 0.25f)) pos.z = maxZ;
    }

    for (const auto& p : r.props) {
        if (p.type == PropType::Ditch) {
            if (airborne) continue;
            float ca = std::cos(-p.yaw), sa = std::sin(-p.yaw);
            float dx = pos.x - p.pos.x, dz = pos.z - p.pos.z;
            float lx = dx * ca - dz * sa, lz = dx * sa + dz * ca;
            float hx = 0.94f * p.scale.x + radius, hz = 0.52f * p.scale.z + radius;
            if (std::abs(lx) < hx && std::abs(lz) < hz) {
                if ((hx - std::abs(lx)) < (hz - std::abs(lz))) lx = (lx >= 0.0f) ? hx : -hx;
                else lz = (lz >= 0.0f) ? hz : -hz;
                float c2 = std::cos(p.yaw), s2 = std::sin(p.yaw);
                pos.x = p.pos.x + lx * c2 - lz * s2; pos.z = p.pos.z + lx * s2 + lz * c2;
            }
            continue;
        }
        if (!p.collides || p.radius <= 0.0f) continue;
        glm::vec2 d(pos.x - p.pos.x, pos.z - p.pos.z);
        float dist = glm::length(d), minD = p.radius + radius;
        if (dist < minD) {
            d = (dist < 1e-4f) ? glm::vec2(0, 1) : (d / dist);
            pos.x = p.pos.x + d.x * minD; pos.z = p.pos.z + d.y * minD;
        }
    }
}

void GameLogic::updateCrumblePillars(GameState& s, float dt) {
    RoomData& r = s.world.getRoomMut(s.currentRoom);
    for (auto& pr : r.props) {
        if (pr.type != PropType::CrumblePillar) continue;
        if (pr.crumbleState == 0 && s.playerGrounded) {
            if (glm::distance(glm::vec2(s.playerPos.x, s.playerPos.z), glm::vec2(pr.pos.x, pr.pos.z)) < 1.05f) {
                pr.crumbleState = 1; pr.crumbleTimer = 1.15f;
                spawnBurst(s, pr.pos + glm::vec3(0, 0.05f, 0), {0.62f,0.58f,0.52f,0.75f}, 10, 2, 1.4f);
            }
        } else if (pr.crumbleState == 1) {
            pr.crumbleTimer -= dt;
            if (randFloat(s) < dt * 18.0f) spawnBurst(s, pr.pos + glm::vec3(0, -0.1f, 0), {0.58f,0.54f,0.48f,0.65f}, 2, 2, 1.1f);
            if (pr.crumbleTimer <= 0.0f) {
                pr.crumbleState = 2; pr.crumbleTimer = 3.2f; // collapses, respawns after 3.2s!
                s.cameraShakeTimer = 0.14f; s.cameraShakeAmp = 0.18f;
                spawnBurst(s, pr.pos + glm::vec3(0, -0.2f, 0), {0.48f,0.44f,0.40f,0.85f}, 22, 2, 2.2f);
            }
        } else if (pr.crumbleState == 2) {
            pr.crumbleTimer -= dt;
            if (pr.crumbleTimer <= 0.0f) { pr.crumbleState = 0; pr.crumbleTimer = 0.0f; }
        }
    }
}

void GameLogic::updateMovement(GameState& s, const InputState& in, float dt) {
const glm::vec3 scrUp    = glm::vec3(0.0f, 0.0f, -1.0f); // Północ (góra mapy / skos góra-prawo)
    const glm::vec3 scrRight = glm::vec3(1.0f, 0.0f,  0.0f); // Wschód (prawo mapy / skos dół-prawo)

    if (in.jumpPressed && s.playerGrounded) {
        s.playerJumpVel = 6.9f; s.playerGrounded = false; s.landSquashTimer = 0.0f;
        spawnBurst(s, s.playerPos + glm::vec3(0, s.playerBaseY + 0.05f, 0), {0.58f,0.56f,0.50f,0.55f}, 6, 2, 1.1f);
    }

    if (!s.playerGrounded) {
        s.playerJumpY += s.playerJumpVel * dt;
        s.playerJumpVel -= 24.0f * dt;
        if (s.playerJumpY <= 0.0f) {
            s.playerJumpY = 0.0f; s.playerJumpVel = 0.0f; s.playerGrounded = true; s.landSquashTimer = 0.18f;
            spawnBurst(s, s.playerPos + glm::vec3(0, s.playerBaseY + 0.05f, 0), {0.58f,0.54f,0.46f,0.65f}, 8, 2, 1.3f);
            resolveCollisions(s, s.playerPos, 0.36f, false);
        }
    }

    glm::vec3 move(0.0f);
    if (in.up) move += scrUp; if (in.down) move -= scrUp;
    if (in.right) move += scrRight; if (in.left) move -= scrRight;

    float speedMul = (s.playerAnim == PlayerAnim::Pickup) ? 0.38f
                   : ((s.playerAnim == PlayerAnim::Swing || s.playerAnim == PlayerAnim::Bash) ? 0.52f : 1.0f);
    if (!s.playerGrounded) speedMul = 1.25f;
    if (glm::length(move) > 0.01f) {
        move = glm::normalize(move); s.playerPos += move * (5.4f * speedMul) * dt;
        if (s.playerAnim != PlayerAnim::Bash && s.playerAnim != PlayerAnim::Swing) s.playerYaw = std::atan2(move.x, move.z);
        s.playerWalkPhase += dt * 12.5f; s.playerMoving = true;
    } else s.playerMoving = false;

    resolveCollisions(s, s.playerPos, 0.36f, s.playerJumpY >= 0.08f);

    const RoomData& r = s.world.getRoom(s.currentRoom);
    // Smooth spiral tower elevation tracking!
    float tgtBaseY = spiralStairHeight(r, s.playerPos);
    s.playerBaseY += (tgtBaseY - s.playerBaseY) * std::min(1.0f, dt * 12.0f);

    // Check chasm fall / safe ledge checkpoint!
    if (s.playerGrounded) {
        bool onPillar = false;
        if (isOverAbyss(s, s.playerPos, onPillar)) {
            s.bpm = std::min(BPM_FATAL - 8.0f, s.bpm + 18.0f);
            s.cameraShakeTimer = 0.24f; s.cameraShakeAmp = 0.32f;
            s.playerPos = s.safeCheckpoint;
            spawnBurst(s, s.playerPos + glm::vec3(0, 0.3f, 0), {0.55f,0.48f,0.42f,0.85f}, 14, 2, 1.8f);
            pushToast(s, "Fell in chasm! Jump [SPACE] onto stone pillars!", 2.4f);
        } else if (!onPillar) {
            // Check not over abyss at all -> safe checkpoint
            bool dummy = false;
            bool inAnyGap = false;
            for (const auto& pr : r.props) if (pr.type == PropType::AbyssGap && std::abs(s.playerPos.x - pr.pos.x) < pr.scale.x * 0.52f && std::abs(s.playerPos.z - pr.pos.z) < pr.scale.z * 0.52f) inAnyGap = true;
            if (!inAnyGap && !dummy) s.safeCheckpoint = s.playerPos;
        }
    }

    auto tryExit = [&](Direction d) {
        const DoorInfo& di = r.doors[static_cast<int>(d)];
        if (di.state == DoorState::Open && di.targetRoom >= 0) { s.stepCount++; beginRoomTransition(s, di.targetRoom, oppositeDir(d)); }
    };
    if (r.shape == RoomShape::CircularTower) {
        if (s.playerPos.z > r.towerRadius - 0.1f && std::abs(s.playerPos.x) < 1.3f) tryExit(Direction::South);
        else if (s.playerPos.x < -r.towerRadius + 0.1f && std::abs(s.playerPos.z) < 1.3f) tryExit(Direction::West);
        else if (s.playerPos.x >  r.towerRadius - 0.1f && std::abs(s.playerPos.z) < 1.3f) tryExit(Direction::East);
    } else {
        if (s.playerPos.z < r.minZ - 0.12f && std::abs(s.playerPos.x) < DOOR_HALF_W) tryExit(Direction::North);
        else if (s.playerPos.z > r.maxZ + 0.12f && std::abs(s.playerPos.x) < DOOR_HALF_W) tryExit(Direction::South);
        else if (s.playerPos.x > r.maxX + 0.12f && std::abs(s.playerPos.z) < DOOR_HALF_W) tryExit(Direction::East);
        else if (s.playerPos.x < r.minX - 0.12f && std::abs(s.playerPos.z) < DOOR_HALF_W) tryExit(Direction::West);
    }
}

void GameLogic::updateAutoPickup(GameState& s) {
    RoomData& r = s.world.getRoomMut(s.currentRoom);
    for (auto& pk : r.pickups) {
        if (pk.collected) continue;
        if (glm::distance(glm::vec2(s.playerPos.x, s.playerPos.z), glm::vec2(pk.pos.x, pk.pos.z)) < 1.15f) {
            pk.collected = true; addItem(s, pk.item); startAnim(s, PlayerAnim::Pickup, 0.46f, pk.item);
            spawnBurst(s, pk.pos + glm::vec3(0, 0.3f, 0), isOrganItem(pk.item) ? glm::vec4(0.42f,1,0.72f,0.95f) : glm::vec4(1,0.86f,0.42f,0.95f), 18, 3, 1.8f);
            if (isOrganItem(pk.item)) { pushToast(s, std::string("Organ: ") + itemName(pk.item) + " (" + std::to_string(organCount(s)) + "/5)!"); s.bpm = std::max(BPM_BASE, s.bpm - 12.0f); }
            else pushToast(s, std::string("Picked up ") + itemName(pk.item));
            updateObjective(s); return;
        }
    }
}

void GameLogic::updateActionAnim(GameState& s, float dt) {
    if (s.playerAnimTimer <= 0.0f) { s.playerAnim = s.playerMoving ? PlayerAnim::Walk : PlayerAnim::Idle; return; }
    s.playerAnimTimer = std::max(0.0f, s.playerAnimTimer - dt);
    float progress = 1.0f - (s.playerAnimTimer / std::max(s.playerAnimDuration, 0.05f));

    if (s.playerAnim == PlayerAnim::Bash && !s.swingImpactDone && progress >= 0.40f) {
        s.swingImpactDone = true;
        glm::vec3 fwd(std::sin(s.playerYaw), 0.0f, std::cos(s.playerYaw));
        s.slashTimer = 0.28f; s.slashCenter = s.playerPos + fwd * 1.10f + glm::vec3(0.0f, 1.25f + s.playerBaseY, 0.0f);
        bool hitAny = false, isHeavy = (s.animItem == ItemType::Spade || s.animItem == ItemType::Pickaxe);
        for (size_t i = 0; i < s.enemies.size(); ) {
            EnemyEntity& e = s.enemies[i];
            glm::vec3 d = e.pos - s.playerPos; d.y = 0.0f; float dist = glm::length(d);
            if (dist < 2.65f) {
                hitAny = true; glm::vec3 push = (dist > 0.01f) ? (d / dist) : fwd;
                e.pos += push * (isHeavy ? 1.50f : 0.95f);
                if (e.type != EnemyType::Ghost) resolveCollisions(s, e.pos, 0.38f, false);
                e.hitReactTimer = 0.90f; e.hitReactYaw = std::atan2(-push.x, -push.z); e.stunTimer = isHeavy ? 1.65f : 0.95f;
                if (isHeavy) e.hp--;
                glm::vec3 headPos = e.pos + glm::vec3(0.0f, 1.48f, 0.0f);
                spawnBurst(s, headPos, e.type == EnemyType::Ghost ? glm::vec4(0.32f,0.96f,0.80f,0.95f) : glm::vec4(1,0.82f,0.28f,0.95f), 16, 4, 2.8f);
                s.cameraShakeTimer = 0.14f; s.cameraShakeAmp = isHeavy ? 0.22f : 0.12f;
                s.bonkWorldPos = headPos + glm::vec3(0, 0.35f, 0); s.bonkTimer = 0.72f; s.bpm = std::max(BPM_BASE, s.bpm - 6.0f);
                if (e.hp <= 0) {
                    s.bonkText = (e.type == EnemyType::Ghost) ? "BANISHED!" : "SMASHED!";
                    spawnBurst(s, e.pos + glm::vec3(0,0.85f,0), e.type == EnemyType::Ghost ? glm::vec4(0.30f,0.95f,0.78f,0.85f) : glm::vec4(0.75f,0.68f,0.56f,0.9f), 26, (e.type == EnemyType::Ghost ? 3u : 6u), 2.4f);
                    s.bpm = std::max(BPM_BASE, s.bpm - 10.0f); pushToast(s, e.type == EnemyType::Ghost ? "Ghost banished!" : "Enemy defeated!", 1.8f);
                    s.enemies.erase(s.enemies.begin() + static_cast<std::ptrdiff_t>(i)); continue;
                } else s.bonkText = isHeavy ? "BONK!" : "THWACK!";
            }
            ++i;
        }
        if (!hitAny) spawnBurst(s, s.playerPos + fwd * 0.95f + glm::vec3(0, 0.12f, 0), {0.55f,0.48f,0.38f,0.65f}, 6, 2, 1.2f);
    }

    if (s.playerAnim == PlayerAnim::Swing && !s.swingImpactDone && progress >= 0.48f) {
        s.swingImpactDone = true;
        glm::vec3 fwd(std::sin(s.playerYaw), 0.0f, std::cos(s.playerYaw));
        glm::vec3 side(std::cos(s.playerYaw), 0.0f, -std::sin(s.playerYaw));
        glm::vec3 scoopPos = s.playerPos + fwd * 0.85f + glm::vec3(0, 0.14f, 0);
        if (s.animItem == ItemType::Spade || s.animItem == ItemType::Pickaxe) {
            for (int k = 0; k < 14; ++k) {
                if (s.particles.size() >= MAX_PARTICLES) break;
                Particle clod{}; clod.pos = scoopPos + glm::vec3((randFloat(s)-0.5f)*0.3f, 0.05f, (randFloat(s)-0.5f)*0.3f);
                clod.vel = side * (1.2f + randFloat(s)*1.4f) - fwd * (0.4f + randFloat(s)*0.7f) + glm::vec3(0, 2.0f + randFloat(s)*1.5f, 0);
                clod.color = {0.36f+randFloat(s)*0.12f, 0.27f+randFloat(s)*0.08f, 0.17f, 0.92f}; clod.size = 0.095f + randFloat(s)*0.045f;
                clod.maxLife = 0.48f + randFloat(s)*0.22f; clod.kind = 2; s.particles.push_back(clod);
            }
        }
        if (s.digTargetPropIdx >= 0) {
            RoomData& r = s.world.getRoomMut(s.currentRoom);
            if (s.digTargetPropIdx < static_cast<int>(r.props.size())) {
                PropInstance& pr = r.props[s.digTargetPropIdx];
                if (pr.type == PropType::GraveMound && pr.isMarkedGrave && !pr.dug) {
                    pr.digProgress = std::min(1.0f, pr.digProgress + 0.34f); s.cameraShakeTimer = 0.09f; s.cameraShakeAmp = 0.09f;
                    if (pr.digProgress >= 0.99f) {
                        pr.dug = true; pr.digProgress = 1.0f;
                        spawnBurst(s, pr.pos + glm::vec3(0, 0.25f, 0), {1,0.86f,0.34f,0.95f}, 24, 3, 2.2f);
                        if (pr.graveLoot != ItemType::None) { addItem(s, pr.graveLoot); pushToast(s, std::string("Unearthed ") + itemName(pr.graveLoot) + "!"); }
                        else pushToast(s, "Nothing buried here...");
                        s.bpm = std::min(BPM_FATAL - 5.0f, s.bpm + 6.0f); updateObjective(s);
                    } else pushToast(s, "Scooped soil! (" + std::to_string(static_cast<int>(std::round(pr.digProgress * 3.0f))) + "/3) Press [E]!", 1.6f);
                }
            }
            s.digTargetPropIdx = -1;
        }
    }

    if (s.playerAnimTimer <= 0.0f) { s.bashTargetIdx = -1; s.digTargetPropIdx = -1; s.playerAnim = s.playerMoving ? PlayerAnim::Walk : PlayerAnim::Idle; }
}

void GameLogic::updatePrompt(GameState& s) {
    s.actionPrompt.clear();
    const RoomData& r = s.world.getRoom(s.currentRoom);
    const glm::vec3 pp = s.playerPos;

    if (!s.inSanctuary) for (const auto& e : s.enemies) {
        if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(e.pos.x, e.pos.z)) < 2.65f) {
            ItemType held = activeHeldItem(s);
            s.actionPrompt = (held == ItemType::Spade || held == ItemType::Pickaxe) ? (std::string("[E] BASH HEAD with ") + itemName(held) + "!") : "[E] Repel enemy!";
            return;
        }
    }

    for (int d = 0; d < 4; ++d) {
        const DoorInfo& di = r.doors[d];
        if (di.state == DoorState::Locked || di.state == DoorState::Cracked) {
            glm::vec3 dp = doorPosInRoom(r, static_cast<Direction>(d));
            if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(dp.x, dp.z)) < 2.35f) {
                if (di.state == DoorState::Locked) {
                    ItemType needed = keyColorToItem(di.lockColor);
                    s.actionPrompt = hasItem(s, needed) ? (std::string("[E] Unlock with ") + itemName(needed)) : (std::string("Locked - find ") + itemName(needed));
                } else s.actionPrompt = s.hasPickaxe ? "[E] Smash cracked wall (Pickaxe)" : "Cracked wall - find Iron Pickaxe";
                return;
            }
        }
    }

    // Tower Lab Finale Puzzle prompts!
    if (r.hasFrankieSlab) {
        for (const auto& pr : r.props) {
            if (pr.type == PropType::TeslaCoil && pr.dialIndex >= 0) {
                if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(pr.pos.x, pr.pos.z)) < 2.3f) {
                    s.actionPrompt = std::string("[E] Tune Coil ") + char('A' + pr.dialIndex) + " (Now " + romanNum(s.coilLevels[pr.dialIndex]) + ", Goal: II-III-I)";
                    return;
                }
            }
        }
        if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(r.slabPos.x, r.slabPos.z)) < 2.7f) {
            if (!s.organsPlaced) s.actionPrompt = (organCount(s) == 5) ? "[E] Install all 5 Organs into Frankie!" : ("Need " + std::to_string(5 - organCount(s)) + " more organ(s)");
            else s.actionPrompt = "All 5 organs ready! Now tune coils & pull Switch.";
            return;
        }
        if (r.hasSwitchConsole && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(r.switchPos.x, r.switchPos.z)) < 2.5f) {
            if (!s.fusePlaced) s.actionPrompt = s.hasFuse ? "[E] Insert Tesla Fuse!" : "Missing Tesla Fuse (Dynamo Workshop)";
            else if (!s.organsPlaced) s.actionPrompt = "Install 5 organs at the slab first!";
            else if (!s.puzzleSolved) s.actionPrompt = "Tune the 3 coils to II - III - I first!";
            else s.actionPrompt = "[E] PULL MAIN LEVER - AWAKEN HIM!";
            return;
        }
    }

    for (const auto& pr : r.props) {
        if ((pr.type == PropType::Ditch || pr.type == PropType::AbyssGap) && s.playerGrounded) {
            if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(pr.pos.x, pr.pos.z)) < 3.2f) {
                s.actionPrompt = (pr.type == PropType::AbyssGap) ? "[SPACE] Jump across crumbling pillars!" : "[SPACE] Jump over pit / open grave!";
                return;
            }
        }
        if (pr.type == PropType::GraveMound && !pr.dug && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(pr.pos.x, pr.pos.z)) < 2.15f) {
            if (pr.isMarkedGrave) s.actionPrompt = s.hasSpade ? ("[E] Dig grave (" + std::to_string(static_cast<int>(std::round(pr.digProgress * 3.0f))) + "/3)") : "Marked grave - get Gravedigger Spade";
            else s.actionPrompt = "Empty stone grave (look for golden DIG marker)";
            return;
        }
    }
    if (r.prisoner.present && !r.prisoner.freed && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(r.prisoner.pos.x, r.prisoner.pos.z)) < 2.5f) { s.actionPrompt = "[E] Speak to Prisoner"; return; }
    if (activeHeldItem(s) == ItemType::Elixir && s.bpm > BPM_BASE + 15.0f) s.actionPrompt = "[E] Drink Calming Elixir (-75 BPM)";
}

void GameLogic::updateObjective(GameState& s) {
    const RoomData& r = s.world.getRoom(s.currentRoom);
    if (r.hasFrankieSlab) {
        if (!s.organsPlaced) s.objectiveText = "FINALE: Press [E] at slab to install 5 organs";
        else if (!s.fusePlaced) s.objectiveText = "FINALE: Press [E] at console to insert Tesla Fuse";
        else if (!s.puzzleSolved) s.objectiveText = "FINALE: Tune coils A-B-C to II - III - I [E]";
        else s.objectiveText = "FINALE: PULL MAIN LEVER at console [E]!";
        return;
    }
    int oc = organCount(s);
    if (!s.hasSpade) s.objectiveText = "GOAL: Grab the Spade here | F2: Stage Warp";
    else if (!hasItem(s, ItemType::KeyIron) && s.world.getRoom(WorldData::roomId(2, 4)).doors[static_cast<int>(Direction::North)].state == DoorState::Locked)
        s.objectiveText = "GOAL: East Tomb Row - Dig [E x3] for Iron Key";
    else if (!s.hasLamp) s.objectiveText = "GOAL: Grab Storm Lamp (Misty Courtyard)";
    else if (!s.hasPickaxe) s.objectiveText = "GOAL: Grab Pickaxe (Old Sexton's Shed)";
    else if (oc < 5 || !s.hasFuse) s.objectiveText = "GOAL: Organs " + std::to_string(oc) + "/5 | " + (s.hasFuse ? "Fuse OK" : "Find Fuse") + " - Go North!";
    else s.objectiveText = "GOAL: Tower Lab (top-right) - Prepare Revival!";
}

void GameLogic::handleInteract(GameState& s) {
    if (s.playerAnimTimer > s.playerAnimDuration * 0.45f) return;
    RoomData& r = s.world.getRoomMut(s.currentRoom);
    const glm::vec3 pp = s.playerPos;
    ItemType held = activeHeldItem(s);

    if (!s.inSanctuary) {
        int bestIdx = -1; float bestDist = 2.65f;
        for (size_t i = 0; i < s.enemies.size(); ++i) {
            float d = glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(s.enemies[i].pos.x, s.enemies[i].pos.z));
            if (d < bestDist) { bestDist = d; bestIdx = static_cast<int>(i); }
        }
        if (bestIdx >= 0) {
            glm::vec3 toE = s.enemies[bestIdx].pos - pp; s.playerYaw = std::atan2(toE.x, toE.z);
            s.bashTargetIdx = bestIdx; startAnim(s, PlayerAnim::Bash, 0.52f, held); return;
        }
    }

    for (int d = 0; d < 4; ++d) {
        DoorInfo& di = r.doors[d];
        glm::vec3 dp = doorPosInRoom(r, static_cast<Direction>(d));
        if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(dp.x, dp.z)) >= 2.4f) continue;
        if (di.state == DoorState::Locked) {
            ItemType needed = keyColorToItem(di.lockColor);
            if (hasItem(s, needed)) {
                startAnim(s, PlayerAnim::Unlock, 0.48f, needed); consumeItem(s, needed); di.state = DoorState::Open;
                if (di.targetRoom >= 0) s.world.getRoomMut(di.targetRoom).doors[static_cast<int>(oppositeDir(static_cast<Direction>(d)))].state = DoorState::Open;
                spawnBurst(s, dp + glm::vec3(0,1.2f,0), glm::vec4(keyColorRGB(di.lockColor),1), 18, 4, 2.2f);
                pushToast(s, std::string("Unlocked door with ") + itemName(needed) + "!"); updateObjective(s); return;
            } else { startAnim(s, PlayerAnim::Unlock, 0.34f, held); pushToast(s, std::string("Locked! Requires ") + itemName(needed)); return; }
        }
        if (di.state == DoorState::Cracked) {
            if (s.hasPickaxe) {
                startAnim(s, PlayerAnim::Bash, 0.52f, ItemType::Pickaxe); di.state = DoorState::Open;
                if (di.targetRoom >= 0) s.world.getRoomMut(di.targetRoom).doors[static_cast<int>(oppositeDir(static_cast<Direction>(d)))].state = DoorState::Open;
                s.lightningFlash = 0.25f; s.cameraShakeTimer = 0.16f; s.cameraShakeAmp = 0.22f;
                pushToast(s, "Cracked wall shattered!"); spawnBurst(s, dp + glm::vec3(0,1,0), {0.55f,0.52f,0.48f,0.85f}, 28, 2, 2.8f); return;
            } else { startAnim(s, PlayerAnim::Swing, 0.46f, held); pushToast(s, "Cracked wall - find the Iron Pickaxe!"); return; }
        }
    }

    // Tower Lab Finale Puzzle Interactions!
    if (r.hasFrankieSlab) {
        // 1. Tune Tesla Puzzle Coils (I -> II -> III -> I)
        for (const auto& pr : r.props) {
            if (pr.type == PropType::TeslaCoil && pr.dialIndex >= 0 &&
                glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(pr.pos.x, pr.pos.z)) < 2.4f) {
                startAnim(s, PlayerAnim::Unlock, 0.38f, ItemType::Fuse);
                int idx = pr.dialIndex;
                s.coilLevels[idx] = (s.coilLevels[idx] % 3) + 1;
                auto target = puzzleTarget();
                bool ok = (s.coilLevels[idx] == target[idx]);
                spawnBurst(s, pr.pos + glm::vec3(0, 2.8f, 0), ok ? glm::vec4(0.35f,1,0.55f,1) : glm::vec4(0.65f,0.50f,1,1), 16, 4, 2.4f);
                s.cameraShakeTimer = 0.08f; s.cameraShakeAmp = ok ? 0.14f : 0.08f;
                s.puzzleSolved = (s.coilLevels == target);
                if (s.puzzleSolved) pushToast(s, "HARMONY LOCKED (II-III-I)! Pull the Main Lever!", 4.0f);
                else pushToast(s, std::string("Coil ") + char('A' + idx) + " -> " + romanNum(s.coilLevels[idx]) + (ok ? " (RESONANT!)" : ""), 1.8f);
                updateObjective(s); return;
            }
        }
        // 2. Install 5 organs at Frankie slab
        if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(r.slabPos.x, r.slabPos.z)) < 2.8f) {
            if (!s.organsPlaced && organCount(s) == 5) {
                startAnim(s, PlayerAnim::Pickup, 0.50f, ItemType::None);
                s.organsPlaced = true;
                spawnBurst(s, r.slabPos + glm::vec3(0, 1.3f, 0), {0.35f,1,0.65f,1}, 28, 3, 2.4f);
                s.lightningFlash = 0.45f; pushToast(s, "All 5 organs installed! Insert Fuse & tune coils.", 3.5f);
                updateObjective(s); return;
            }
            pushToast(s, s.organsPlaced ? "Organs installed! Insert Fuse & tune coils." : "Gather all 5 organs first!"); return;
        }
        // 3. Insert Fuse / Pull Main Lever at Switch Console
        if (r.hasSwitchConsole && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(r.switchPos.x, r.switchPos.z)) < 2.6f) {
            startAnim(s, PlayerAnim::Unlock, 0.48f, ItemType::Fuse);
            if (!s.fusePlaced) {
                if (s.hasFuse) {
                    s.fusePlaced = true; spawnBurst(s, r.switchPos + glm::vec3(0, 1.3f, 0), {0.72f,0.55f,1,1}, 20, 4, 2.4f);
                    pushToast(s, "Tesla Fuse inserted! Tune coils A-B-C to II-III-I!", 3.5f);
                    updateObjective(s);
                } else pushToast(s, "Missing Tesla Fuse from Dynamo Workshop!");
                return;
            }
            if (s.organsPlaced && s.fusePlaced && s.puzzleSolved) {
                s.phase = GamePhase::Victory; s.victoryTimer = 0.0f; s.lightningFlash = 1.0f; s.bpm = BPM_BASE;
                pushToast(s, "POWER SURGE! STAND BACK!", 5.0f);
            } else {
                pushToast(s, !s.organsPlaced ? "Install 5 organs at the slab first!" : "Tune coils A-B-C to II - III - I first!");
            }
            return;
        }
    }

    for (size_t i = 0; i < r.props.size(); ++i) {
        const PropInstance& pr = r.props[i];
        if (pr.type == PropType::GraveMound && !pr.dug && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(pr.pos.x, pr.pos.z)) < 2.25f) {
            glm::vec3 toG = pr.pos - pp; s.playerYaw = std::atan2(toG.x, toG.z);
            if (!pr.isMarkedGrave) { startAnim(s, PlayerAnim::Swing, 0.50f, held); pushToast(s, "Solid stone - look for golden DIG marker!", 2.2f); return; }
            if (s.hasSpade) { s.digTargetPropIdx = static_cast<int>(i); startAnim(s, PlayerAnim::Swing, 0.56f, ItemType::Spade); return; }
            else { startAnim(s, PlayerAnim::Pickup, 0.38f, ItemType::None); pushToast(s, "Grab the Gravedigger Spade first!"); return; }
        }
    }

    if (r.prisoner.present && !r.prisoner.freed && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(r.prisoner.pos.x, r.prisoner.pos.z)) < 2.6f) {
        startAnim(s, PlayerAnim::Unlock, 0.44f, held); r.prisoner.freed = true; s.prisonersFreed++;
        addItem(s, r.prisoner.rewardItem); pushToast(s, r.prisoner.message, 5.0f); updateObjective(s); return;
    }

    if (held == ItemType::Elixir) {
        startAnim(s, PlayerAnim::Drink, 0.52f, ItemType::Elixir); consumeItem(s, ItemType::Elixir);
        s.bpm = std::max(BPM_BASE, s.bpm - 75.0f); spawnBurst(s, pp + glm::vec3(0,1.2f,0), {0.32f,0.98f,0.85f,0.9f}, 14, 3, 1.5f);
        pushToast(s, "Drank Calming Elixir! Heart rate steadied."); return;
    }

    if (itemToKeyColor(held) != KeyColor::None) startAnim(s, PlayerAnim::Unlock, 0.40f, held);
    else startAnim(s, PlayerAnim::Swing, 0.52f, held);
}

void GameLogic::updateEnemies(GameState& s, float dt) {
    const RoomData& r = s.world.getRoom(s.currentRoom);
    const bool calmSafe = s.inSanctuary;
    bool enemyNear = false;
    for (auto& e : s.enemies) {
        if (e.hitReactTimer > 0.0f) e.hitReactTimer = std::max(0.0f, e.hitReactTimer - dt);
        if (e.stunTimer > 0.0f) { e.stunTimer = std::max(0.0f, e.stunTimer - dt); continue; }
        e.animPhase += dt * (e.type == EnemyType::Ghost ? 2.6f : 5.5f);
        if (e.attackCooldown > 0.0f) e.attackCooldown -= dt;

        glm::vec3 toP = s.playerPos - e.pos; toP.y = 0.0f; float dist = glm::length(toP);
        if (!calmSafe && dist < 3.6f) enemyNear = true;
        if (!calmSafe && dist < 4.2f) s.bpm += (1.0f - dist / 4.2f) * (e.type == EnemyType::Ghoul ? 11.0f : 7.5f) * dt;

        if (e.type == EnemyType::Ghost) {
            glm::vec3 tgt = (dist < 4.5f && !calmSafe) ? s.playerPos : (e.goingToB ? e.patrolB : e.patrolA);
            glm::vec3 d = tgt - e.pos; d.y = 0.0f; float dl = glm::length(d);
            if (dl > 0.1f) { e.pos += (d / dl) * 1.45f * dt; e.yaw = std::atan2(d.x, d.z); }
            else if (dist >= 4.5f) e.goingToB = !e.goingToB;
            e.pos.y = 0.28f + 0.16f * std::sin(e.animPhase);
        } else if (e.type == EnemyType::Skeleton) {
            glm::vec3 tgt = e.goingToB ? e.patrolB : e.patrolA;
            glm::vec3 d = tgt - e.pos; d.y = 0.0f; float dl = glm::length(d);
            if (dl > 0.15f) { e.pos += (d / dl) * 1.9f * dt; e.yaw = std::atan2(d.x, d.z); } else e.goingToB = !e.goingToB;
            e.pos.y = 0.0f;
        } else {
            float sight = (r.dark && !s.hasLamp) ? 4.0f : 6.2f;
            if (dist < sight && !calmSafe) { e.alert = true; glm::vec3 dir = (dist > 0.01f) ? (toP / dist) : glm::vec3(0,0,1); e.pos += dir * 2.25f * dt; e.yaw = std::atan2(dir.x, dir.z); }
            else e.alert = false;
            e.pos.y = 0.0f; resolveCollisions(s, e.pos, 0.38f, false);
        }

        if (!calmSafe && s.playerJumpY < 0.45f && dist < 0.88f && s.invulnTimer <= 0.0f && e.attackCooldown <= 0.0f) {
            s.bpm += (e.type == EnemyType::Ghoul) ? 34.0f : (e.type == EnemyType::Skeleton ? 26.0f : 22.0f);
            s.invulnTimer = 1.15f; e.attackCooldown = 1.4f;
            glm::vec3 push = (dist > 0.01f) ? (toP / dist) : glm::vec3(0,0,1);
            s.playerPos += push * 0.95f; resolveCollisions(s, s.playerPos, 0.36f, false);
            s.cameraShakeTimer = 0.16f; s.cameraShakeAmp = 0.24f;
            pushToast(s, "Press [E] to bash enemies!");
        }
    }
    s.combatReady = enemyNear;
}

void GameLogic::updateHeartbeat(GameState& s, float dt) {
    const RoomData& r = s.world.getRoom(s.currentRoom);
    s.inSanctuary = r.hasSanctuary && glm::distance(glm::vec2(s.playerPos.x, s.playerPos.z), glm::vec2(r.sanctuaryPos.x, r.sanctuaryPos.z)) < 2.25f;
    if (s.inSanctuary) s.bpm = std::max(BPM_BASE, s.bpm - 28.0f * dt);
    else if (r.dark && !s.hasLamp) s.bpm += 2.6f * dt;
    else s.bpm = std::max(BPM_BASE, s.bpm - 1.4f * dt);
    if (s.bpm >= BPM_FATAL) { s.bpm = BPM_FATAL; s.phase = GamePhase::GameOver; s.gameOverFade = 0.0f; return; }
    s.ecgPhase += (s.bpm / 60.0f) * dt;
    if (s.ecgPhase >= 1.0f) { s.ecgPhase -= std::floor(s.ecgPhase); s.heartbeatPulse = 1.0f; }
    s.heartbeatPulse = std::max(0.0f, s.heartbeatPulse - dt * 4.2f);
    s.ecgSampleAccum += dt;
    while (s.ecgSampleAccum >= (1.0f / 60.0f)) {
        s.ecgSampleAccum -= (1.0f / 60.0f);
        float t = s.ecgPhase;
        auto gauss = [](float x, float c, float w) { float d = (x - c) / w; return std::exp(-d * d); };
        s.ecgHistory[s.ecgWriteIdx] = 0.16f*gauss(t,0.16f,0.045f) - 0.18f*gauss(t,0.28f,0.015f) + gauss(t,0.31f,0.016f) - 0.32f*gauss(t,0.35f,0.016f) + 0.26f*gauss(t,0.56f,0.065f);
        s.ecgWriteIdx = (s.ecgWriteIdx + 1) % s.ecgHistory.size();
    }
}

void GameLogic::addLightningBolt(GameState& s, glm::vec3 a, glm::vec3 b, glm::vec4 color, int segments, float jitter) {
    glm::vec3 prev = a, diff = b - a, perp = glm::normalize(glm::cross(diff, {0,0,1}));
    if (glm::length(perp) < 0.01f) perp = {1,0,0};
    for (int i = 1; i <= segments; ++i) {
        float t = static_cast<float>(i) / segments;
        glm::vec3 next = a + diff * t;
        if (i < segments) { float amp = jitter * (1.0f - std::abs(t - 0.5f) * 1.4f); next += perp * ((randFloat(s) - 0.5f) * 2.0f * amp); next.y += (randFloat(s) - 0.5f) * amp * 0.6f; }
        if (s.lightningVerts.size() + 2 <= MAX_LIGHTNING_VERTS) { s.lightningVerts.push_back({prev, color.a, color}); s.lightningVerts.push_back({next, color.a, color}); }
        prev = next;
    }
}

void GameLogic::updateStormAndVFX(GameState& s, float dt) {
    const RoomData& r = s.world.getRoom(s.currentRoom);
    s.lightningVerts.clear();
    s.stormTimer -= dt;
    if (s.stormTimer <= 0.0f) {
        s.lightningFlash = (r.outdoor || r.hasFrankieSlab) ? (0.85f + randFloat(s) * 0.15f) : 0.35f;
        s.stormTimer = (s.phase == GamePhase::Victory) ? (0.18f + randFloat(s) * 0.18f) : (6.0f + randFloat(s) * 8.0f);
    }
    s.lightningFlash = std::max(0.0f, s.lightningFlash - dt * (s.phase == GamePhase::Victory ? 2.0f : 3.2f));

    auto target = puzzleTarget();
    std::vector<glm::vec3> coilTops;
    for (const auto& pr : r.props) {
        if (pr.type == PropType::TeslaCoil) {
            glm::vec3 top = pr.pos + glm::vec3(0.0f, 2.88f * pr.scale.y, 0.0f);
            coilTops.push_back(top);
            // Continuous emerald arc beam from tuned coils into Frankie's slab!
            if (r.hasFrankieSlab && pr.dialIndex >= 0 && s.coilLevels[pr.dialIndex] == target[pr.dialIndex]) {
                addLightningBolt(s, top, r.slabPos + glm::vec3(0.0f, 1.35f, 0.0f), {0.32f, 1.0f, 0.62f, 0.95f}, 10, 0.25f);
            }
        }
    }
    for (size_t i = 0; i < coilTops.size(); ++i) {
        if (i + 1 < coilTops.size() && (randFloat(s) > 0.35f || s.phase == GamePhase::Victory))
            addLightningBolt(s, coilTops[i], coilTops[i + 1], {0.68f,0.56f,1.0f,0.95f}, 10, 0.55f);
        if (r.hasFrankieSlab && s.phase == GamePhase::Victory) {
            addLightningBolt(s, coilTops[i], r.slabPos + glm::vec3(0, 1.55f, 0), {0.45f,0.95f,1.0f,1.0f}, 12, 0.45f);
        }
    }
    if (s.phase == GamePhase::Victory && r.hasFrankieSlab && s.victoryTimer > 1.2f && s.victoryTimer < 5.5f) {
        addLightningBolt(s, r.slabPos + glm::vec3(0, 9.5f, 0), r.slabPos + glm::vec3(0, 1.5f, 0), {0.92f,0.96f,1.0f,1.0f}, 18, 0.72f);
        addLightningBolt(s, r.slabPos + glm::vec3(0.5f, 9.5f, -0.4f), r.slabPos + glm::vec3(0, 1.6f, 0), {0.48f,1.0f,0.72f,1.0f}, 16, 0.65f);
    }

    auto spawn = [&](Particle p) { if (s.particles.size() < MAX_PARTICLES) s.particles.push_back(p); };
    for (size_t i = 0; i < s.particles.size(); ) {
        Particle& p = s.particles[i]; p.life += dt;
        if (p.kind == 2 && p.maxLife < 0.85f) p.vel.y -= 9.8f * dt;
        p.pos += p.vel * dt;
        if (p.kind == 0 && p.pos.y < 0.0f) {
            if (randFloat(s) < 0.14f) { Particle sp{}; sp.pos = {p.pos.x,0.025f,p.pos.z}; sp.color = {0.55f,0.66f,0.92f,0.28f}; sp.size = 0.05f; sp.maxLife = 0.36f; sp.kind = 5; spawn(sp); }
            p.pos = {r.minX + randFloat(s) * (r.maxX - r.minX), 6.5f + randFloat(s) * 1.5f, r.minZ + randFloat(s) * (r.maxZ - r.minZ)}; p.life = 0.0f; ++i; continue;
        }
        if (p.kind == 5) p.size = 0.05f + (p.life / p.maxLife) * 0.28f;
        if (p.kind == 6) p.size += dt * 0.22f;
        if (p.life >= p.maxLife) { s.particles[i] = s.particles.back(); s.particles.pop_back(); continue; }
        ++i;
    }

    for (const auto& pr : r.props) {
        if (pr.type == PropType::GraveMound && pr.isMarkedGrave && !pr.dug && randFloat(s) < dt * 11.0f) {
            Particle sp{}; sp.pos = pr.pos + glm::vec3((randFloat(s)-0.5f)*0.85f, 0.14f, (randFloat(s)-0.5f)*1.3f);
            sp.vel = {0,0.62f+randFloat(s)*0.52f,0}; sp.color = {1,0.86f,0.32f,0.95f}; sp.size = 0.058f; sp.maxLife = 1.05f; sp.kind = 1; spawn(sp);
        }
        if (pr.type == PropType::Torch || pr.type == PropType::Candelabra || pr.type == PropType::Brazier) {
            float fy = (pr.type == PropType::Torch) ? 0.56f : (pr.type == PropType::Brazier ? 1.28f : 2.08f);
            float fz = (pr.type == PropType::Torch) ? 0.42f : 0.0f;
            if (randFloat(s) < dt * (pr.type == PropType::Brazier ? 16.0f : 8.0f)) {
                Particle p{}; p.pos = pr.pos + glm::vec3((randFloat(s)-0.5f)*0.3f, fy, fz + (randFloat(s)-0.5f)*0.3f);
                p.vel = {(randFloat(s)-0.5f)*0.5f, 1.0f+randFloat(s)*1.1f, (randFloat(s)-0.5f)*0.5f}; p.color = {1,0.52f+randFloat(s)*0.32f,0.12f,0.95f};
                p.size = 0.045f+randFloat(s)*0.02f; p.maxLife = 0.6f+randFloat(s)*0.5f; p.kind = 1; spawn(p);
            }
        }
        if (pr.type == PropType::TeslaCoil && randFloat(s) < dt * (s.phase == GamePhase::Victory ? 28.0f : 10.0f)) {
            Particle p{}; p.pos = pr.pos + glm::vec3(0, 2.85f * pr.scale.y, 0);
            p.vel = {(randFloat(s)-0.5f)*4.2f, (randFloat(s)-0.2f)*3.2f, (randFloat(s)-0.5f)*4.2f};
            p.color = {0.65f,0.52f,1,1}; p.size = 0.07f; p.maxLife = 0.32f+randFloat(s)*0.22f; p.kind = 4; spawn(p);
        }
    }
    if (r.hasSanctuary && randFloat(s) < dt * 14.0f) {
        float a = randFloat(s) * glm::two_pi<float>();
        Particle p{}; p.pos = r.sanctuaryPos + glm::vec3(std::cos(a)*1.15f, 0.15f+randFloat(s)*0.4f, std::sin(a)*1.15f);
        p.vel = {0,0.62f+randFloat(s)*0.45f,0}; p.color = {0.45f,0.95f,1,0.8f}; p.size = 0.06f; p.maxLife = 1.5f; p.kind = 3; spawn(p);
    }

    s.particleGPUVerts.clear();
    for (const auto& p : s.particles) {
        float fade = (p.kind == 0) ? 1.0f : (1.0f - p.life / p.maxLife);
        glm::vec4 col = p.color; col.a *= fade;
        s.particleGPUVerts.push_back({ p.pos, p.size, col, p.kind, 0, 0, 0 });
    }
}

void GameLogic::update(GameState& s, const InputState& in, float dt) {
    dt = std::min(dt, 0.10f);
    s.totalTime += dt;

    // F2 DEBUG SHOWCASE WARP — cycles through every unique room & ready-to-solve Finale!
    if (in.debugWarpPressed) {
        static int warpIdx = 0;
        const int targets[6][2] = { {3,5}, {2,1}, {2,0}, {3,0}, {4,0}, {5,0} };
        const char* names[6] = {
            "WARP 1/6: East Tomb Row (Dig x3 + Pit)",
            "WARP 2/6: Narrow Chasm Tunnel (2 pillars)",
            "WARP 3/6: Spiral Bell Tower (Round Stairs!)",
            "WARP 4/6: Lightning Bridge (Narrow Tunnel)",
            "WARP 5/6: Tower Chasm Tunnel (3 Zigzag Pillars)",
            "WARP 6/6: Tower Lab Finale (All Items Granted!)"
        };
        if (!s.hasSpade) addItem(s, ItemType::Spade);
        if (!s.hasPickaxe) addItem(s, ItemType::Pickaxe);
        if (!s.hasLamp) addItem(s, ItemType::Lamp);
        int gx = targets[warpIdx][0], gy = targets[warpIdx][1];
        if (warpIdx == 5) {
            // Give all 5 organs + Fuse so player can test the II-III-I puzzle & 7s ending immediately!
            for (int o = 0; o < 5; ++o) s.organsCollected[o] = true;
            if (!s.hasFuse) addItem(s, ItemType::Fuse);
            s.organsPlaced = s.fusePlaced = s.puzzleSolved = false;
            s.coilLevels = { 1, 1, 2 };
            s.cameraZoomMul = 1.0f;
            s.victoryTimer = 0.0f;
        }
        s.phase = GamePhase::Playing;
        s.transitionState = 0; s.roomTransitionFade = 0.0f;
        glm::vec3 sp = (gx == 2 && gy == 1) ? glm::vec3(0, 0, 4.2f)
                     : (gx == 2 && gy == 0) ? glm::vec3(0, 0, 4.1f)
                     : (gx == 3 && gy == 0) ? glm::vec3(-5.2f, 0, 0)
                     : (gx == 4 && gy == 0) ? glm::vec3(-5.2f, 0, 0)
                     : (gx == 5 && gy == 0) ? glm::vec3(-2.5f, 0, 3.2f)
                     : glm::vec3(-4.2f, 0, -1.8f);
        enterRoom(s, WorldData::roomId(gx, gy), sp);
        pushToast(s, names[warpIdx], 3.4f);
        warpIdx = (warpIdx + 1) % 6;
        return;
    }

    if (s.roomBannerTimer > 0.0f) s.roomBannerTimer = std::max(0.0f, s.roomBannerTimer - dt);
    if (s.toastTimer > 0.0f) s.toastTimer = std::max(0.0f, s.toastTimer - dt);
    if (s.invulnTimer > 0.0f) s.invulnTimer = std::max(0.0f, s.invulnTimer - dt);
    if (s.cameraShakeTimer > 0.0f) s.cameraShakeTimer = std::max(0.0f, s.cameraShakeTimer - dt);
    if (s.bonkTimer > 0.0f) s.bonkTimer = std::max(0.0f, s.bonkTimer - dt);
    if (s.slashTimer > 0.0f) s.slashTimer = std::max(0.0f, s.slashTimer - dt);
    if (s.landSquashTimer > 0.0f) s.landSquashTimer = std::max(0.0f, s.landSquashTimer - dt);

    if (s.transitionState == 1) {
        s.roomTransitionFade = std::min(1.0f, s.roomTransitionFade + dt * 7.5f);
        if (s.roomTransitionFade >= 1.0f) {
            enterRoom(s, s.pendingRoomId, s.pendingSpawnPos);
            s.roomSlideOffset = (s.pendingEntryDir == Direction::South) ? glm::vec2(-2.2f,-2.2f)
                              : (s.pendingEntryDir == Direction::North) ? glm::vec2(2.2f,2.2f)
                              : (s.pendingEntryDir == Direction::West)  ? glm::vec2(2.2f,-2.2f) : glm::vec2(-2.2f,2.2f);
            s.transitionState = 2;
        }
        updateStormAndVFX(s, dt); return;
    } else if (s.transitionState == 2) {
        s.roomTransitionFade = std::max(0.0f, s.roomTransitionFade - dt * 4.2f);
        s.roomSlideOffset *= std::max(0.0f, 1.0f - dt * 9.5f);
        if (s.roomTransitionFade <= 0.005f) { s.roomTransitionFade = 0.0f; s.roomSlideOffset = {0,0}; s.transitionState = 0; }
    }

    if (s.phase == GamePhase::Title) {
        updateStormAndVFX(s, dt);
        if (in.startPressed || in.interactPressed) { s.phase = GamePhase::Playing; pushToast(s, "WASD: Move | E: Action | SPACE: Jump | F2: Preview Stages!"); }
        return;
    }
    if (in.restartPressed && (s.phase == GamePhase::GameOver || s.phase == GamePhase::Victory || s.phase == GamePhase::Paused)) { restart(s); return; }
    if (s.phase == GamePhase::Playing && in.pausePressed) { s.phase = GamePhase::Paused; return; }
    if (s.phase == GamePhase::Paused) { if (in.pausePressed || in.startPressed) s.phase = GamePhase::Playing; return; }
    if (s.phase == GamePhase::GameOver) { s.gameOverFade = std::min(1.0f, s.gameOverFade + dt * 1.4f); updateStormAndVFX(s, dt); return; }

    // 7-Second Cinematic Revival Sequence!
    if (s.phase == GamePhase::Victory) {
        s.victoryTimer += dt;
        // Dramatic camera zoom onto Frankie's operating slab!
        float tgtZoom = (s.victoryTimer < 6.8f) ? 0.62f : 0.72f;
        s.cameraZoomMul += (tgtZoom - s.cameraZoomMul) * std::min(1.0f, dt * 1.8f);
        if (s.victoryTimer > 1.2f && s.victoryTimer < 5.6f) {
            s.cameraShakeTimer = 0.12f; s.cameraShakeAmp = 0.22f;
            if (randFloat(s) < dt * 14.0f) spawnBurst(s, s.world.getRoom(s.currentRoom).slabPos + glm::vec3(0,1.4f,0), {0.42f,1.0f,0.72f,1.0f}, 8, 4, 2.8f);
        }
        if (s.victoryTimer >= 4.2f && s.victoryTimer - dt < 4.2f) pushToast(s, "IT'S ALIVE!  IT'S ALIVE!!", 4.5f);
        updateStormAndVFX(s, dt);
        return;
    }

    s.cameraZoomMul += (1.0f - s.cameraZoomMul) * std::min(1.0f, dt * 3.0f);
    if (in.cyclePressed && !s.inventory.empty()) s.selectedSlot = (s.selectedSlot + 1) % static_cast<int>(s.inventory.size());

    updateCrumblePillars(s, dt);
    updateMovement(s, in, dt);
    updateAutoPickup(s);
    if (in.interactPressed) handleInteract(s);
    updateActionAnim(s, dt);
    updatePrompt(s);
    updateEnemies(s, dt);
    updateHeartbeat(s, dt);
    updateStormAndVFX(s, dt);
}

} // namespace fk
