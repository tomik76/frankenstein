#include "GameLogic.h"
#include <algorithm>
#include <cmath>

namespace fk {

float GameLogic::randFloat(GameState& s) {
    uint32_t x = s.rngState;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s.rngState = x;
    return static_cast<float>(x & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

const RoomData& GameLogic::activeRoom(const GameState& s) const {
    return s.world.getRoom(s.currentRoom);
}

int GameLogic::organCount(const GameState& s) const {
    int c = 0;
    for (bool b : s.organsCollected) if (b) ++c;
    return c;
}

bool GameLogic::hasItem(const GameState& s, ItemType item) const {
    return std::find(s.inventory.begin(), s.inventory.end(), item) != s.inventory.end();
}

void GameLogic::addItem(GameState& s, ItemType item) {
    if (item == ItemType::None) return;
    if (isOrganItem(item)) {
        s.organsCollected[static_cast<size_t>(itemToOrgan(item))] = true;
        return;
    }
    if (item == ItemType::Lamp)    s.hasLamp = true;
    if (item == ItemType::Spade)   s.hasSpade = true;
    if (item == ItemType::Pickaxe) s.hasPickaxe = true;
    if (item == ItemType::Fuse)    s.hasFuse = true;

    s.inventory.push_back(item);
    if (s.inventory.size() == 1) s.selectedSlot = 0;
}

bool GameLogic::consumeItem(GameState& s, ItemType item) {
    auto it = std::find(s.inventory.begin(), s.inventory.end(), item);
    if (it == s.inventory.end()) return false;
    s.inventory.erase(it);
    if (s.selectedSlot >= static_cast<int>(s.inventory.size())) {
        s.selectedSlot = std::max(0, static_cast<int>(s.inventory.size()) - 1);
    }
    return true;
}

void GameLogic::pushToast(GameState& s, const std::string& msg, float dur) {
    s.toastText = msg;
    s.toastTimer = dur;
}

void GameLogic::init(GameState& s) {
    s.world.build();
    s.phase = GamePhase::Title;
    s.visited.fill(false);
    s.organsCollected.fill(false);
    s.inventory.clear();
    s.selectedSlot = 0;
    s.hasLamp = false;
    s.hasSpade = false;
    s.hasPickaxe = false;
    s.hasFuse = false;
    s.bpm = BPM_BASE;
    s.ecgPhase = 0.0f;
    s.heartbeatPulse = 0.0f;
    s.ecgHistory.fill(0.0f);
    s.ecgWriteIdx = 0;
    s.ecgSampleAccum = 0.0f;
    s.inSanctuary = false;
    s.invulnTimer = 0.0f;
    s.stormTimer = 5.5f;
    s.lightningFlash = 0.0f;
    s.victoryTimer = 0.0f;
    s.gameOverFade = 0.0f;
    s.stepCount = 0;
    s.prisonersFreed = 0;
    s.toastTimer = 0.0f;
    s.toastText.clear();
    s.actionPrompt.clear();
    s.particles.clear();
    s.particles.reserve(MAX_PARTICLES);
    s.particleGPUVerts.reserve(MAX_PARTICLES);
    s.lightningVerts.reserve(MAX_LIGHTNING_VERTS);

    enterRoom(s, WorldData::roomId(1, 5), glm::vec3(-0.6f, 0.0f, 1.8f));
    s.playerYaw = 3.14f;
}

void GameLogic::restart(GameState& s) {
    init(s);
    s.phase = GamePhase::Playing;
    pushToast(s, "Gather 5 organs & the Tesla Fuse. Seek Sanctuaries to calm your heart.");
}

void GameLogic::enterRoom(GameState& s, int roomId, glm::vec3 spawnPos) {
    s.currentRoom = roomId;
    s.visited[roomId] = true;
    s.playerPos = spawnPos;
    s.roomBannerTimer = 2.8f;
    s.roomTransitionFade = 0.55f;
    s.enemies.clear();

    const RoomData& r = s.world.getRoom(roomId);
    for (size_t i = 0; i < r.enemySpawns.size(); ++i) {
        const EnemySpawn& sp = r.enemySpawns[i];
        EnemyEntity e;
        e.type = sp.type;
        e.pos = sp.pos;
        e.patrolA = sp.patrolA;
        e.patrolB = sp.patrolB;
        e.animPhase = static_cast<float>(i) * 1.73f;
        e.goingToB = true;
        s.enemies.push_back(e);
    }

    // Clear rain/dust burst gently on indoor/outdoor switch
    s.particles.clear();
    for (int i = 0; i < (r.outdoor ? 260 : 90); ++i) {
        Particle p{};
        p.pos = glm::vec3(
            ROOM_MIN_X + randFloat(s) * ROOM_W,
            randFloat(s) * 6.5f,
            ROOM_MIN_Z + randFloat(s) * ROOM_D
        );
        if (r.outdoor) {
            p.vel = glm::vec3(-0.6f, -11.5f - randFloat(s) * 2.5f, 0.4f);
            p.color = glm::vec4(0.62f, 0.72f, 0.96f, 0.42f);
            p.size = 0.14f;
            p.kind = 0;
        } else {
            p.vel = glm::vec3((randFloat(s) - 0.5f) * 0.25f, 0.12f + randFloat(s) * 0.15f, (randFloat(s) - 0.5f) * 0.25f);
            p.color = glm::vec4(0.75f, 0.72f, 0.65f, 0.24f);
            p.size = 0.045f;
            p.kind = 2;
        }
        p.maxLife = 1.0f + randFloat(s) * 2.5f;
        p.life = randFloat(s) * p.maxLife;
        s.particles.push_back(p);
    }
}

void GameLogic::resolveCollisions(GameState& s, glm::vec3& pos, float radius) {
    const RoomData& r = s.world.getRoom(s.currentRoom);
    const float minX = ROOM_MIN_X + 0.55f + radius;
    const float maxX = ROOM_MAX_X - 0.55f - radius;
    const float minZ = ROOM_MIN_Z + 0.55f + radius;
    const float maxZ = ROOM_MAX_Z - 0.55f - radius;

    auto allowOpen = [&](Direction d) {
        return r.doors[static_cast<int>(d)].state == DoorState::Open;
    };

    if (pos.x < minX) {
        if (!(allowOpen(Direction::West) && std::abs(pos.z) < DOOR_HALF_W - 0.25f))
            pos.x = minX;
    }
    if (pos.x > maxX) {
        if (!(allowOpen(Direction::East) && std::abs(pos.z) < DOOR_HALF_W - 0.25f))
            pos.x = maxX;
    }
    if (pos.z < minZ) {
        if (!(allowOpen(Direction::North) && std::abs(pos.x) < DOOR_HALF_W - 0.25f))
            pos.z = minZ;
    }
    if (pos.z > maxZ) {
        if (!(allowOpen(Direction::South) && std::abs(pos.x) < DOOR_HALF_W - 0.25f))
            pos.z = maxZ;
    }

    // Solid props
    for (const auto& p : r.props) {
        if (!p.collides || p.radius <= 0.0f) continue;
        glm::vec2 d(pos.x - p.pos.x, pos.z - p.pos.z);
        float dist = glm::length(d);
        float minD = p.radius + radius;
        if (dist < minD) {
            if (dist < 1e-4f) d = glm::vec2(0.0f, 1.0f);
            else d /= dist;
            pos.x = p.pos.x + d.x * minD;
            pos.z = p.pos.z + d.y * minD;
        }
    }
}

void GameLogic::updateMovement(GameState& s, const InputState& in, float dt) {
    // Isometric camera looks from (+16, +14.5, +16) -> (0,0,0)
    // Screen Up    = normalize(-1, 0, -1)
    // Screen Right = normalize(+1, 0, -1)
    const glm::vec3 scrUp    = glm::normalize(glm::vec3(-1.0f, 0.0f, -1.0f));
    const glm::vec3 scrRight = glm::normalize(glm::vec3( 1.0f, 0.0f, -1.0f));

    glm::vec3 move(0.0f);
    if (in.up)    move += scrUp;
    if (in.down)  move -= scrUp;
    if (in.right) move += scrRight;
    if (in.left)  move -= scrRight;

    const float speed = 4.6f;
    if (glm::length(move) > 0.01f) {
        move = glm::normalize(move);
        s.playerPos += move * speed * dt;
        s.playerYaw = std::atan2(move.x, move.z);
        s.playerWalkPhase += dt * 11.5f;
        s.playerMoving = true;
    } else {
        s.playerMoving = false;
    }

    resolveCollisions(s, s.playerPos, 0.36f);

    // Check doorway transitions
    const RoomData& r = s.world.getRoom(s.currentRoom);
    auto tryExit = [&](Direction d) {
        const DoorInfo& di = r.doors[static_cast<int>(d)];
        if (di.state == DoorState::Open && di.targetRoom >= 0) {
            s.stepCount++;
            enterRoom(s, di.targetRoom, WorldData::spawnPosForEntry(oppositeDir(d)));
        }
    };

    if (s.playerPos.z < ROOM_MIN_Z - 0.15f && std::abs(s.playerPos.x) < DOOR_HALF_W) tryExit(Direction::North);
    else if (s.playerPos.z > ROOM_MAX_Z + 0.15f && std::abs(s.playerPos.x) < DOOR_HALF_W) tryExit(Direction::South);
    else if (s.playerPos.x > ROOM_MAX_X + 0.15f && std::abs(s.playerPos.z) < DOOR_HALF_W) tryExit(Direction::East);
    else if (s.playerPos.x < ROOM_MIN_X - 0.15f && std::abs(s.playerPos.z) < DOOR_HALF_W) tryExit(Direction::West);
}

void GameLogic::updatePrompt(GameState& s) {
    s.actionPrompt.clear();
    const RoomData& r = s.world.getRoom(s.currentRoom);
    const glm::vec3 pp = s.playerPos;

    // 1. Pickups
    for (const auto& pk : r.pickups) {
        if (!pk.collected && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(pk.pos.x, pk.pos.z)) < 1.5f) {
            s.actionPrompt = std::string("[E] Pick up ") + itemName(pk.item);
            return;
        }
    }

    // 2. Doors (locked / cracked)
    for (int d = 0; d < 4; ++d) {
        const DoorInfo& di = r.doors[d];
        if (di.state == DoorState::Locked || di.state == DoorState::Cracked) {
            glm::vec3 dp = WorldData::doorPosition(static_cast<Direction>(d));
            if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(dp.x, dp.z)) < 2.25f) {
                if (di.state == DoorState::Locked) {
                    ItemType needed = keyColorToItem(di.lockColor);
                    if (hasItem(s, needed))
                        s.actionPrompt = std::string("[E] Unlock with ") + itemName(needed);
                    else
                        s.actionPrompt = std::string("Locked — needs ") + itemName(needed);
                } else {
                    if (s.hasPickaxe)
                        s.actionPrompt = "[E] Break cracked wall (Pickaxe)";
                    else
                        s.actionPrompt = "Cracked wall — needs Iron Pickaxe";
                }
                return;
            }
        }
    }

    // 3. Marked graves
    for (const auto& pr : r.props) {
        if (pr.type == PropType::GraveMound && pr.isMarkedGrave && !pr.dug) {
            if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(pr.pos.x, pr.pos.z)) < 1.7f) {
                if (s.hasSpade) s.actionPrompt = "[E] Dig grave (Spade)";
                else s.actionPrompt = "Disturbed grave — needs Spade";
                return;
            }
        }
    }

    // 4. Prisoner
    if (r.prisoner.present && !r.prisoner.freed) {
        if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(r.prisoner.pos.x, r.prisoner.pos.z)) < 2.4f) {
            s.actionPrompt = "[E] Speak to Prisoner";
            return;
        }
    }

    // 5. Tower Switch / Frankie Slab
    if ((r.hasSwitchConsole && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(r.switchPos.x, r.switchPos.z)) < 2.2f) ||
        (r.hasFrankieSlab && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(r.slabPos.x, r.slabPos.z)) < 2.5f)) {
        int oc = organCount(s);
        if (oc == 5 && s.hasFuse) {
            s.actionPrompt = "[E] THROW SWITCH — AWAKEN HIM!";
        } else {
            s.actionPrompt = "Need " + std::to_string(5 - oc) + " more organ(s)" + (s.hasFuse ? "" : " & Tesla Fuse");
        }
        return;
    }

    // 6. Selected Elixir hint
    if (!s.inventory.empty() && s.inventory[s.selectedSlot] == ItemType::Elixir && s.bpm > BPM_BASE + 15.0f) {
        s.actionPrompt = "[E] Drink Calming Elixir (-75 BPM)";
    }
}

void GameLogic::handleInteract(GameState& s) {
    RoomData& r = s.world.getRoomMut(s.currentRoom);
    const glm::vec3 pp = s.playerPos;

    // 1. Pick up nearby item
    for (auto& pk : r.pickups) {
        if (!pk.collected && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(pk.pos.x, pk.pos.z)) < 1.55f) {
            pk.collected = true;
            addItem(s, pk.item);
            if (isOrganItem(pk.item)) {
                pushToast(s, std::string("Acquired Organ: ") + itemName(pk.item) +
                    " (" + std::to_string(organCount(s)) + "/5)");
                s.bpm = std::max(BPM_BASE, s.bpm - 10.0f);
            } else {
                pushToast(s, std::string("Found ") + itemName(pk.item));
            }
            return;
        }
    }

    // 2. Doors (unlock matching color or break cracked wall)
    for (int d = 0; d < 4; ++d) {
        DoorInfo& di = r.doors[d];
        glm::vec3 dp = WorldData::doorPosition(static_cast<Direction>(d));
        if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(dp.x, dp.z)) >= 2.35f) continue;

        if (di.state == DoorState::Locked) {
            ItemType needed = keyColorToItem(di.lockColor);
            if (hasItem(s, needed)) {
                consumeItem(s, needed);
                di.state = DoorState::Open;
                if (di.targetRoom >= 0) {
                    s.world.getRoomMut(di.targetRoom).doors[static_cast<int>(oppositeDir(static_cast<Direction>(d)))].state = DoorState::Open;
                }
                pushToast(s, std::string("Unlocked door with ") + itemName(needed) + "!");
                return;
            } else {
                pushToast(s, std::string("Locked! Requires ") + itemName(needed));
                return;
            }
        }
        if (di.state == DoorState::Cracked) {
            if (s.hasPickaxe) {
                di.state = DoorState::Open;
                if (di.targetRoom >= 0) {
                    s.world.getRoomMut(di.targetRoom).doors[static_cast<int>(oppositeDir(static_cast<Direction>(d)))].state = DoorState::Open;
                }
                s.lightningFlash = 0.25f;
                pushToast(s, "Cracked wall shattered!");
                // Dust/rubble burst
                for (int i = 0; i < 28; ++i) {
                    Particle p{};
                    p.pos = dp + glm::vec3((randFloat(s) - 0.5f) * 1.4f, 0.5f + randFloat(s) * 1.8f, (randFloat(s) - 0.5f) * 1.4f);
                    p.vel = glm::vec3((randFloat(s) - 0.5f) * 3.0f, 1.5f + randFloat(s) * 2.5f, (randFloat(s) - 0.5f) * 3.0f);
                    p.color = glm::vec4(0.55f, 0.52f, 0.48f, 0.85f);
                    p.size = 0.14f;
                    p.life = 0.0f;
                    p.maxLife = 0.9f + randFloat(s) * 0.5f;
                    p.kind = 2;
                    s.particles.push_back(p);
                }
                return;
            } else {
                pushToast(s, "This stone wall is cracked. Find the Iron Pickaxe!");
                return;
            }
        }
    }

    // 3. Dig marked graves
    for (auto& pr : r.props) {
        if (pr.type == PropType::GraveMound && pr.isMarkedGrave && !pr.dug) {
            if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(pr.pos.x, pr.pos.z)) < 1.8f) {
                if (s.hasSpade) {
                    pr.dug = true;
                    if (pr.graveLoot != ItemType::None) {
                        addItem(s, pr.graveLoot);
                        if (isOrganItem(pr.graveLoot)) {
                            pushToast(s, std::string("Unearthed Organ: ") + itemName(pr.graveLoot) +
                                " (" + std::to_string(organCount(s)) + "/5)!");
                        } else {
                            pushToast(s, std::string("Unearthed ") + itemName(pr.graveLoot) + "!");
                        }
                    } else {
                        pushToast(s, "Nothing buried here...");
                    }
                    s.bpm = std::min(BPM_FATAL - 5.0f, s.bpm + 6.0f);
                    return;
                } else {
                    pushToast(s, "Freshly turned soil. Find the Gravedigger Spade!");
                    return;
                }
            }
        }
    }

    // 4. Free / speak to prisoner
    if (r.prisoner.present && !r.prisoner.freed) {
        if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(r.prisoner.pos.x, r.prisoner.pos.z)) < 2.5f) {
            r.prisoner.freed = true;
            s.prisonersFreed++;
            addItem(s, r.prisoner.rewardItem);
            pushToast(s, r.prisoner.message, 5.0f);
            return;
        }
    }

    // 5. Final Revival in Tower Lab
    if ((r.hasSwitchConsole && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(r.switchPos.x, r.switchPos.z)) < 2.3f) ||
        (r.hasFrankieSlab && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(r.slabPos.x, r.slabPos.z)) < 2.6f)) {
        if (organCount(s) == 5 && s.hasFuse) {
            s.phase = GamePhase::Victory;
            s.victoryTimer = 0.0f;
            s.lightningFlash = 1.0f;
            s.bpm = BPM_BASE;
            pushToast(s, "IT'S ALIVE! IT'S ALIVE!!", 8.0f);
            return;
        } else {
            pushToast(s, "Complete all 5 organs and install the Tesla Fuse first!");
            return;
        }
    }

    // 6. Drink selected Elixir (or smart fallback if carrying one)
    if (!s.inventory.empty() && s.inventory[s.selectedSlot] == ItemType::Elixir) {
        consumeItem(s, ItemType::Elixir);
        s.bpm = std::max(BPM_BASE, s.bpm - 75.0f);
        pushToast(s, "Drank Calming Elixir! Heart rate steadied.");
        return;
    }
    if (s.bpm > 140.0f && consumeItem(s, ItemType::Elixir)) {
        s.bpm = std::max(BPM_BASE, s.bpm - 75.0f);
        pushToast(s, "Emergency Elixir! Heart rate steadied.");
        return;
    }
}

void GameLogic::updateEnemies(GameState& s, float dt) {
    const RoomData& r = s.world.getRoom(s.currentRoom);
    const bool calmSafe = s.inSanctuary;

    for (auto& e : s.enemies) {
        e.animPhase += dt * (e.type == EnemyType::Ghost ? 2.6f : 5.5f);
        if (e.attackCooldown > 0.0f) e.attackCooldown -= dt;

        glm::vec3 toPlayer = s.playerPos - e.pos;
        toPlayer.y = 0.0f;
        float dist = glm::length(toPlayer);

        // Proximity stress (BPM creeps up when monsters are close)
        if (!calmSafe && dist < 4.2f) {
            float stress = (1.0f - dist / 4.2f) * (e.type == EnemyType::Ghoul ? 11.0f : 7.5f);
            s.bpm += stress * dt;
        }

        if (e.type == EnemyType::Ghost) {
            // Drifts smoothly between patrol points, gently homes when player is close
            glm::vec3 target = (dist < 4.5f && !calmSafe) ? s.playerPos : (e.goingToB ? e.patrolB : e.patrolA);
            glm::vec3 dir = target - e.pos;
            dir.y = 0.0f;
            float d = glm::length(dir);
            if (d > 0.1f) {
                dir /= d;
                e.pos += dir * 1.45f * dt;
                e.yaw = std::atan2(dir.x, dir.z);
            } else if (dist >= 4.5f) {
                e.goingToB = !e.goingToB;
            }
            e.pos.y = 0.28f + 0.16f * std::sin(e.animPhase);
        } else if (e.type == EnemyType::Skeleton) {
            // Crisp patrol along corridor
            glm::vec3 target = e.goingToB ? e.patrolB : e.patrolA;
            glm::vec3 dir = target - e.pos;
            dir.y = 0.0f;
            float d = glm::length(dir);
            if (d > 0.15f) {
                dir /= d;
                e.pos += dir * 1.9f * dt;
                e.yaw = std::atan2(dir.x, dir.z);
            } else {
                e.goingToB = !e.goingToB;
            }
            e.pos.y = 0.0f;
        } else {
            // Ghoul: chases when player enters sight range (shorter if dark & no lamp!)
            float sight = (r.dark && !s.hasLamp) ? 4.0f : 6.2f;
            if (dist < sight && !calmSafe) {
                e.alert = true;
                glm::vec3 dir = (dist > 0.01f) ? (toPlayer / dist) : glm::vec3(0, 0, 1);
                e.pos += dir * 2.25f * dt;
                e.yaw = std::atan2(dir.x, dir.z);
            } else {
                e.alert = false;
            }
            e.pos.y = 0.0f;
            resolveCollisions(s, e.pos, 0.38f);
        }

        // Hit / terror spike on contact
        if (!calmSafe && dist < 0.88f && s.invulnTimer <= 0.0f && e.attackCooldown <= 0.0f) {
            float spike = (e.type == EnemyType::Ghoul) ? 34.0f : (e.type == EnemyType::Skeleton ? 26.0f : 22.0f);
            s.bpm += spike;
            s.invulnTimer = 1.15f;
            e.attackCooldown = 1.4f;
            glm::vec3 push = (dist > 0.01f) ? (toPlayer / dist) : glm::vec3(0, 0, 1);
            s.playerPos += push * 0.95f;
            resolveCollisions(s, s.playerPos, 0.36f);
            pushToast(s, e.type == EnemyType::Ghost ? "Spectral chill! Your heart races!" : "Frightened! Pulse surging!");
        }
    }
}

void GameLogic::updateHeartbeat(GameState& s, float dt) {
    const RoomData& r = s.world.getRoom(s.currentRoom);
    s.inSanctuary = r.hasSanctuary &&
        glm::distance(glm::vec2(s.playerPos.x, s.playerPos.z), glm::vec2(r.sanctuaryPos.x, r.sanctuaryPos.z)) < 2.25f;

    if (s.inSanctuary) {
        s.bpm = std::max(BPM_BASE, s.bpm - 28.0f * dt);
    } else if (r.dark && !s.hasLamp) {
        // Darkness dread without the lamp!
        s.bpm += 2.6f * dt;
    } else {
        // Natural slow calm when safe
        s.bpm = std::max(BPM_BASE, s.bpm - 1.4f * dt);
    }

    if (s.bpm >= BPM_FATAL) {
        s.bpm = BPM_FATAL;
        s.phase = GamePhase::GameOver;
        s.gameOverFade = 0.0f;
        return;
    }

    // Beat cycle & realistic ECG P-Q-R-S-T waveform
    float beatsPerSec = s.bpm / 60.0f;
    s.ecgPhase += beatsPerSec * dt;
    if (s.ecgPhase >= 1.0f) {
        s.ecgPhase -= std::floor(s.ecgPhase);
        s.heartbeatPulse = 1.0f;
    }
    s.heartbeatPulse = std::max(0.0f, s.heartbeatPulse - dt * 4.2f);

    s.ecgSampleAccum += dt;
    const float sampleStep = 1.0f / 60.0f;
    while (s.ecgSampleAccum >= sampleStep) {
        s.ecgSampleAccum -= sampleStep;
        float t = s.ecgPhase;
        float y = 0.0f;
        auto gauss = [](float x, float c, float w) {
            float d = (x - c) / w;
            return std::exp(-d * d);
        };
        y +=  0.16f * gauss(t, 0.16f, 0.045f); // P wave
        y += -0.18f * gauss(t, 0.28f, 0.015f); // Q dip
        y +=  1.00f * gauss(t, 0.31f, 0.016f); // R spike
        y += -0.32f * gauss(t, 0.35f, 0.016f); // S dip
        y +=  0.26f * gauss(t, 0.56f, 0.065f); // T wave
        s.ecgHistory[s.ecgWriteIdx] = y;
        s.ecgWriteIdx = (s.ecgWriteIdx + 1) % s.ecgHistory.size();
    }
}

void GameLogic::addLightningBolt(GameState& s, glm::vec3 a, glm::vec3 b, glm::vec4 color, int segments, float jitter) {
    glm::vec3 prev = a;
    glm::vec3 diff = b - a;
    glm::vec3 perp = glm::normalize(glm::cross(diff, glm::vec3(0, 0, 1)));
    if (glm::length(perp) < 0.01f) perp = glm::vec3(1, 0, 0);

    for (int i = 1; i <= segments; ++i) {
        float t = static_cast<float>(i) / segments;
        glm::vec3 next = a + diff * t;
        if (i < segments) {
            float amp = jitter * (1.0f - std::abs(t - 0.5f) * 1.4f);
            next += perp * ((randFloat(s) - 0.5f) * 2.0f * amp);
            next.y += (randFloat(s) - 0.5f) * amp * 0.6f;
        }
        if (s.lightningVerts.size() + 2 <= MAX_LIGHTNING_VERTS) {
            s.lightningVerts.push_back({ prev, color.a, color });
            s.lightningVerts.push_back({ next, color.a, color });
        }
        prev = next;
    }
}

void GameLogic::updateStormAndVFX(GameState& s, float dt) {
    const RoomData& r = s.world.getRoom(s.currentRoom);
    s.lightningVerts.clear();

    // Storm flashes
    s.stormTimer -= dt;
    if (s.stormTimer <= 0.0f) {
        s.lightningFlash = (r.outdoor || r.hasFrankieSlab) ? (0.85f + randFloat(s) * 0.15f) : 0.35f;
        s.stormTimer = (s.phase == GamePhase::Victory) ? (0.28f + randFloat(s) * 0.25f) : (6.0f + randFloat(s) * 8.0f);
    }
    s.lightningFlash = std::max(0.0f, s.lightningFlash - dt * (s.phase == GamePhase::Victory ? 2.2f : 3.2f));

    // Tesla arcs in Tower Lab & Dynamo Workshop
    s.sparkArcTimer -= dt;
    if (s.sparkArcTimer <= 0.0f) s.sparkArcTimer = 0.06f;

    std::vector<glm::vec3> coilTops;
    for (const auto& pr : r.props) {
        if (pr.type == PropType::TeslaCoil) {
            coilTops.push_back(pr.pos + glm::vec3(0.0f, 2.88f * pr.scale.y, 0.0f));
        }
    }
    for (size_t i = 0; i < coilTops.size(); ++i) {
        if (i + 1 < coilTops.size() && (randFloat(s) > 0.35f || s.phase == GamePhase::Victory)) {
            addLightningBolt(s, coilTops[i], coilTops[i + 1], glm::vec4(0.68f, 0.56f, 1.0f, 0.95f), 10, 0.55f);
        }
        if (r.hasFrankieSlab && s.phase == GamePhase::Victory) {
            addLightningBolt(s, coilTops[i], r.slabPos + glm::vec3(0.0f, 1.25f, 0.0f), glm::vec4(0.55f, 0.85f, 1.0f, 1.0f), 12, 0.45f);
        }
    }
    if (s.phase == GamePhase::Victory && r.hasFrankieSlab) {
        addLightningBolt(s, r.slabPos + glm::vec3(0.0f, 8.5f, 0.0f), r.slabPos + glm::vec3(0.0f, 1.3f, 0.0f), glm::vec4(0.88f, 0.92f, 1.0f, 1.0f), 16, 0.65f);
    }

    // Ambient spawners helper (declared early so rain impact can spawn splash rings)
    auto spawn = [&](Particle p) {
        if (s.particles.size() < MAX_PARTICLES) s.particles.push_back(p);
    };

    // Update particles
    for (size_t i = 0; i < s.particles.size(); ) {
        Particle& p = s.particles[i];
        p.life += dt;
        p.pos += p.vel * dt;

        if (p.kind == 0 && p.pos.y < 0.0f) {
            // Spawn subtle expanding concentric rain splash ring on wet floor!
            if (randFloat(s) < 0.28f) {
                Particle sp{};
                sp.pos = glm::vec3(p.pos.x, 0.025f, p.pos.z);
                sp.vel = glm::vec3(0.0f);
                sp.color = glm::vec4(0.68f, 0.78f, 0.98f, 0.34f);
                sp.size = 0.05f;
                sp.life = 0.0f;
                sp.maxLife = 0.42f;
                sp.kind = 5; // splash ring
                spawn(sp);
            }
            // Recycle rain streak seamlessly
            p.pos.y = 6.5f + randFloat(s) * 1.5f;
            p.pos.x = ROOM_MIN_X + randFloat(s) * ROOM_W;
            p.pos.z = ROOM_MIN_Z + randFloat(s) * ROOM_D;
            p.life = 0.0f;
            ++i;
            continue;
        }
        if (p.kind == 5) {
            // Expand splash ring smoothly
            p.size = 0.06f + (p.life / p.maxLife) * 0.36f;
        }
        if (p.kind == 6) {
            // Smoke wisp grows gently as it rises
            p.size += dt * 0.24f;
        }
        if (p.life >= p.maxLife) {
            s.particles[i] = s.particles.back();
            s.particles.pop_back();
            continue;
        }
        ++i;
    }

    if (r.outdoor && s.particles.size() < 340) {
        for (int k = 0; k < 8; ++k) {
            Particle p{};
            p.pos = glm::vec3(ROOM_MIN_X + randFloat(s) * ROOM_W, 6.2f, ROOM_MIN_Z + randFloat(s) * ROOM_D);
            p.vel = glm::vec3(-0.7f, -12.5f, 0.45f);
            p.color = glm::vec4(0.64f, 0.74f, 0.98f, 0.34f);
            p.size = 0.14f;
            p.maxLife = 1.5f;
            p.kind = 0;
            spawn(p);
        }
    }

    // Torch/brazier/candelabra embers & rising smoke wisps, sanctuary motes, Tesla sparks
    for (const auto& pr : r.props) {
        if ((pr.type == PropType::Torch || pr.type == PropType::Candelabra || pr.type == PropType::Brazier)) {
            float fy = (pr.type == PropType::Torch) ? 0.56f : (pr.type == PropType::Brazier ? 1.28f : 2.08f);
            float fz = (pr.type == PropType::Torch) ? 0.42f : 0.0f;
            float rate = (pr.type == PropType::Brazier) ? 20.0f : 10.0f;
            if (randFloat(s) < dt * rate) {
                Particle p{};
                p.pos = pr.pos + glm::vec3((randFloat(s) - 0.5f) * 0.32f, fy, fz + (randFloat(s) - 0.5f) * 0.32f);
                p.vel = glm::vec3((randFloat(s) - 0.5f) * 0.55f, 1.0f + randFloat(s) * 1.15f, (randFloat(s) - 0.5f) * 0.55f);
                p.color = glm::vec4(1.0f, 0.52f + randFloat(s) * 0.32f, 0.12f, 0.98f);
                p.size = 0.048f + randFloat(s) * 0.024f;
                p.maxLife = 0.65f + randFloat(s) * 0.55f;
                p.kind = 1;
                spawn(p);
            }
            if (randFloat(s) < dt * (pr.type == PropType::Brazier ? 8.0f : 3.5f)) {
                Particle sm{};
                sm.pos = pr.pos + glm::vec3((randFloat(s) - 0.5f) * 0.22f, fy + 0.32f, fz + (randFloat(s) - 0.5f) * 0.22f);
                sm.vel = glm::vec3((randFloat(s) - 0.5f) * 0.28f, 0.72f + randFloat(s) * 0.35f, (randFloat(s) - 0.5f) * 0.28f);
                sm.color = glm::vec4(0.10f, 0.09f, 0.11f, 0.26f);
                sm.size = 0.18f;
                sm.maxLife = 1.4f + randFloat(s) * 0.7f;
                sm.kind = 6; // dark translucent smoke wisp
                spawn(sm);
            }
        }
        if (pr.type == PropType::TeslaCoil && randFloat(s) < dt * (s.phase == GamePhase::Victory ? 28.0f : 12.0f)) {
            Particle p{};
            p.pos = pr.pos + glm::vec3(0.0f, 2.85f * pr.scale.y, 0.0f);
            p.vel = glm::vec3((randFloat(s) - 0.5f) * 4.5f, (randFloat(s) - 0.2f) * 3.5f, (randFloat(s) - 0.5f) * 4.5f);
            p.color = glm::vec4(0.65f, 0.52f, 1.0f, 1.0f);
            p.size = 0.075f;
            p.maxLife = 0.35f + randFloat(s) * 0.25f;
            p.kind = 4;
            spawn(p);
        }
    }
    if (r.hasSanctuary && randFloat(s) < dt * 16.0f) {
        float a = randFloat(s) * glm::two_pi<float>();
        Particle p{};
        p.pos = r.sanctuaryPos + glm::vec3(std::cos(a) * 1.15f, 0.15f + randFloat(s) * 0.4f, std::sin(a) * 1.15f);
        p.vel = glm::vec3(0.0f, 0.65f + randFloat(s) * 0.5f, 0.0f);
        p.color = glm::vec4(0.45f, 0.95f, 1.0f, 0.85f);
        p.size = 0.065f;
        p.maxLife = 1.6f;
        p.kind = 3;
        spawn(p);
    }
    for (const auto& e : s.enemies) {
        if (e.type == EnemyType::Ghost && randFloat(s) < dt * 10.0f) {
            Particle p{};
            p.pos = e.pos + glm::vec3((randFloat(s) - 0.5f) * 0.5f, 0.5f + randFloat(s) * 0.9f, (randFloat(s) - 0.5f) * 0.5f);
            p.vel = glm::vec3((randFloat(s) - 0.5f) * 0.3f, 0.45f, (randFloat(s) - 0.5f) * 0.3f);
            p.color = glm::vec4(0.32f, 0.95f, 0.78f, 0.72f);
            p.size = 0.07f;
            p.maxLife = 0.9f;
            p.kind = 3;
            spawn(p);
        }
    }

    // Pack GPU buffer
    s.particleGPUVerts.clear();
    for (const auto& p : s.particles) {
        float fade = (p.kind == 0) ? 1.0f : (1.0f - p.life / p.maxLife);
        glm::vec4 col = p.color;
        col.a *= fade;
        s.particleGPUVerts.push_back({ p.pos, p.size, col, p.kind, 0.0f, 0.0f, 0.0f });
    }
}

void GameLogic::update(GameState& s, const InputState& in, float dt) {
    dt = std::min(dt, 0.05f);
    s.totalTime += dt;

    if (s.roomBannerTimer > 0.0f) s.roomBannerTimer = std::max(0.0f, s.roomBannerTimer - dt);
    if (s.roomTransitionFade > 0.0f) s.roomTransitionFade = std::max(0.0f, s.roomTransitionFade - dt * 2.4f);
    if (s.toastTimer > 0.0f) s.toastTimer = std::max(0.0f, s.toastTimer - dt);
    if (s.invulnTimer > 0.0f) s.invulnTimer = std::max(0.0f, s.invulnTimer - dt);

    if (s.phase == GamePhase::Title) {
        updateStormAndVFX(s, dt);
        if (in.startPressed || in.interactPressed) {
            s.phase = GamePhase::Playing;
            pushToast(s, "Find the Spade, Lamp & Pickaxe. Gather all 5 organs to revive Frankie!");
        }
        return;
    }

    if (in.restartPressed && (s.phase == GamePhase::GameOver || s.phase == GamePhase::Victory || s.phase == GamePhase::Paused)) {
        restart(s);
        return;
    }

    if (s.phase == GamePhase::Playing && in.pausePressed) {
        s.phase = GamePhase::Paused;
        return;
    }
    if (s.phase == GamePhase::Paused) {
        if (in.pausePressed || in.startPressed) s.phase = GamePhase::Playing;
        return;
    }

    if (s.phase == GamePhase::GameOver) {
        s.gameOverFade = std::min(1.0f, s.gameOverFade + dt * 1.4f);
        updateStormAndVFX(s, dt);
        return;
    }

    if (s.phase == GamePhase::Victory) {
        s.victoryTimer += dt;
        updateStormAndVFX(s, dt);
        return;
    }

    // Playing state
    if (in.cyclePressed && !s.inventory.empty()) {
        s.selectedSlot = (s.selectedSlot + 1) % static_cast<int>(s.inventory.size());
    }

    updateMovement(s, in, dt);
    if (in.interactPressed) {
        handleInteract(s);
    }
    updatePrompt(s);
    updateEnemies(s, dt);
    updateHeartbeat(s, dt);
    updateStormAndVFX(s, dt);
}

} // namespace fk
