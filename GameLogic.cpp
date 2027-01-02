#include "GameLogic.h"
#include "CastleAsset.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace fk {

namespace {

CastleCollider gCastleCol;
bool gCastleColLoaded = false;
bool gCastleColTried = false;
glm::vec3 gCastleMin{-105.0f, -12.0f, -88.0f};
glm::vec3 gCastleMax{ 108.0f,  58.0f,  86.0f};

const char* romanNum(int v) {
    return (v == 1) ? "I" : (v == 2 ? "II" : "III");
}

void ensureCastleColliderLoaded() {
    if (gCastleColTried) return;
    gCastleColTried = true;

    const char* paths[] = {
        "castle_col.fkmesh",
        "assets/castle_col.fkmesh",
        "data/castle_col.fkmesh",
        "../castle_col.fkmesh",
        "../assets/castle_col.fkmesh",
        "../../castle_col.fkmesh",
    };

    std::vector<CastleBatch> colBatches;
    for (const char* p : paths) {
        if (loadCastleFKMesh(p, colBatches, false) && !colBatches.empty()) {
            glm::vec3 mn(1e9f), mx(-1e9f);
            for (const auto& bt : colBatches) {
                for (const auto& v : bt.mesh.vertices) {
                    mn = glm::min(mn, v.pos);
                    mx = glm::max(mx, v.pos);
                }
            }
            if (mn.x < mx.x) { gCastleMin = mn; gCastleMax = mx; }
            gCastleCol.build(colBatches);
            gCastleColLoaded = true;
            std::printf("[FKMC] Loaded collision '%s' (%zu batches), bounds X[%.1f..%.1f] Z[%.1f..%.1f]\n",
                        p, colBatches.size(), gCastleMin.x, gCastleMax.x, gCastleMin.z, gCastleMax.z);
            return;
        }
    }
    std::printf("[FKMC] castle_col.fkmesh not found — using procedural WorldData fallback.\n");
}

float querySurfaceY(const GameState& s, float x, float z, float refY, float maxStepUp = 0.85f) {
    if (gCastleColLoaded) return gCastleCol.surfaceHeightAt(x, z, refY, maxStepUp);
    return s.world.surfaceHeightAt(x, z);
}

// Wspolrzedne z Blendera (bx, by, bz) -> Gra (x=bx, y=bz, z=-by)
void detectBlenderZone(float x, float z, float y, std::string& outName, ZoneType& outType, bool& outOutdoor, bool& outDark) {
    float bx = x, by = -z;
    outDark = false;
    if (bx >= 19.0f && by >= 19.0f) {
        outName = "Cmentarz Rodu von Frankenstein"; outType = ZoneType::Graveyard; outOutdoor = true;
    } else if (bx >= -31.5f && bx <= 3.5f && by >= 17.5f && by <= 50.0f) {
        if (y >= 15.0f) outName = "Laboratorium Glowne (Strych F4)";
        else if (y >= 10.2f) outName = "Laboratorium Glowne (Poddasze F3)";
        else if (y >= 5.8f) outName = "Laboratorium Glowne (Pietro F2)";
        else outName = "Laboratorium Glowne (Parter F1)";
        outType = ZoneType::TowerLab; outOutdoor = false;
    } else if (glm::distance(glm::vec2(bx, by), glm::vec2(15.5f, 13.5f)) <= 7.2f) {
        if (y >= 16.5f) outName = "Wieza Piorunow (Dzwonnica)";
        else if (y >= 10.2f) outName = "Wieza Piorunow (Poziom Mostu B)";
        else if (y >= 4.6f) outName = "Wieza Piorunow (Poziom Mostu C)";
        else outName = "Wieza Piorunow (Parter)";
        outType = ZoneType::TowerLab; outOutdoor = false;
    } else if (bx >= 2.0f && bx <= 13.5f && by >= 14.0f && by <= 28.0f && y >= 1.8f) {
        outName = (y >= 9.0f) ? "Most B (Skybridge na Poddasze)" : "Most B (Dolny)";
        outType = ZoneType::TowerLab; outOutdoor = true;
    } else if (bx >= 20.5f && bx <= 26.5f && by >= 10.5f && by <= 16.5f && y >= 4.5f) {
        outName = "Most C (Wieza - East Wing)";
        outType = ZoneType::Castle; outOutdoor = true;
    } else if (bx >= -33.0f && bx <= -25.5f && by >= -20.5f && by <= -15.5f && y >= 8.0f) {
        outName = "Most A (Baszta 21 - Poddasze)";
        outType = ZoneType::Castle; outOutdoor = true;
    } else if (glm::distance(glm::vec2(bx, by), glm::vec2(-36.2f, -18.0f)) <= 5.0f) {
        outName = (y >= 8.0f) ? "Baszta 21 (Pietro Mostu A)" : "Baszta 21 (Parter)";
        outType = ZoneType::Castle; outOutdoor = false;
    } else if (bx >= -26.2f && bx <= -10.8f && by >= -21.8f && by <= 7.2f) {
        outName = (y >= 8.0f) ? "Wielka Sala (Poddasze / Galeria)" : "Wielka Sala (Great Hall)";
        outType = ZoneType::Castle; outOutdoor = false;
    } else if (bx >= -11.0f && bx <= 6.2f && by >= -17.2f && by <= 7.2f) {
        outName = (y >= 9.0f) ? "Banqueting Hall (Poddasze)" : ((y >= 4.4f) ? "Banqueting Hall (Pietro)" : "Banqueting Hall");
        outType = ZoneType::Castle; outOutdoor = false;
    } else if (bx >= -55.0f && bx <= -26.0f && by >= -14.2f && by <= 14.2f) {
        if (bx <= -44.0f && by >= 3.8f && y >= 10.0f) { outName = "Wieza CO 16 (West Wing)"; outType = ZoneType::Castle; }
        else if (by >= 2.5f) { outName = (y >= 4.4f) ? "West Wing (Skryptorium F2)" : "Krypta Rodzinna"; outType = ZoneType::Crypt; outDark = (y < 4.4f); }
        else { outName = (y >= 4.4f) ? "West Wing (Pietro F2)" : "West Wing / Lochy"; outType = ZoneType::Crypt; outDark = (y < 4.4f); }
        outOutdoor = false;
    } else if (bx >= 25.8f && bx <= 48.5f && by >= -15.2f && by <= 17.8f) {
        if (bx >= 37.5f && by <= 2.0f && y < 4.5f) outName = "Prosektorium";
        else if (y >= 9.4f) outName = "East Wing (Poddasze F3)";
        else if (y >= 4.4f) outName = "East Wing (Kwatery F2)";
        else outName = "East Wing (Biblioteka / Apteka)";
        outType = ZoneType::Castle; outOutdoor = false;
    } else if (bx >= 4.0f && bx <= 34.0f && by >= -26.0f && by <= 2.0f) {
        outName = "Dziedziniec (Courtyard)"; outType = ZoneType::Graveyard; outOutdoor = true;
    } else if (bx >= 7.0f && bx <= 44.0f && by <= -19.0f) {
        outName = (y >= 3.6f) ? "South Wing (Koszary F2)" : "South Wing & Watchtowers";
        outType = ZoneType::Castle; outOutdoor = false;
    } else if (bx <= -24.0f && by >= 18.0f) {
        outName = "Obejscie / Podzamcze"; outType = ZoneType::Graveyard; outOutdoor = true;
    } else if (bx <= -38.0f && by <= -24.0f) {
        outName = "Stajnie (Stables)"; outType = ZoneType::Graveyard; outOutdoor = true;
    } else if (bx >= -42.0f && bx <= 10.0f && by <= -18.0f) {
        outName = "Forecastle & Gatehouse"; outType = ZoneType::Graveyard; outOutdoor = true;
    } else {
        outName = "Castle Frankenstein Grounds"; outType = ZoneType::Graveyard; outOutdoor = true;
    }
}

} // namespace

float GameLogic::randFloat(GameState& s) {
    uint32_t x = s.rngState; x ^= x << 13; x ^= x >> 17; x ^= x << 5; s.rngState = x;
    return static_cast<float>(x & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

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

bool GameLogic::isOverAbyss(const GameState& s, const glm::vec3& pos, bool& onSafePillar) {
    onSafePillar = false;
    if (gCastleColLoaded) return false;
    bool inGap = false;
    for (const auto& fl : s.world.floors) {
        if (!fl.isAbyss) continue;
        if (pos.x >= fl.minX + 0.1f && pos.x <= fl.maxX - 0.1f &&
            pos.z >= fl.minZ + 0.1f && pos.z <= fl.maxZ - 0.1f) { inGap = true; break; }
    }
    if (!inGap) return false;
    for (const auto& pr : s.world.props) {
        if (pr.type == PropType::CrumblePillar && pr.crumbleState != 2) {
            if (glm::distance(glm::vec2(pos.x, pos.z), glm::vec2(pr.pos.x, pr.pos.z)) < 1.08f) {
                onSafePillar = true; return false;
            }
        }
    }
    return true;
}

void GameLogic::spawnWorldEntities(GameState& s) {
    s.enemies.clear();
    if (gCastleColLoaded) return; // W nowym zamku z Blendera unikamy wrogow w scianach
    for (size_t i = 0; i < s.world.enemySpawns.size(); ++i) {
        const EnemySpawn& sp = s.world.enemySpawns[i];
        EnemyEntity e;
        e.type = sp.type; e.pos = sp.pos; e.homePos = sp.pos;
        e.patrolA = sp.patrolA; e.patrolB = sp.patrolB;
        e.animPhase = static_cast<float>(i) * 1.73f;
        e.goingToB = true; e.hp = 3;
        s.enemies.push_back(e);
    }
}

void GameLogic::init(GameState& s) {
    ensureCastleColliderLoaded();
    s.world.build();
    s.phase = GamePhase::Title;
    s.organsCollected.fill(false); s.inventory.clear(); s.selectedSlot = 0;
    s.hasLamp = s.hasSpade = s.hasPickaxe = s.hasFuse = false;
    s.organsPlaced = s.fusePlaced = s.puzzleSolved = false;
    s.coilLevels = { 1, 1, 2 };
    s.cameraZoomMul = 1.0f;
    s.bpm = BPM_BASE; s.ecgPhase = 0.0f; s.heartbeatPulse = 0.0f; s.ecgHistory.fill(0.0f);
    s.ecgWriteIdx = 0; s.ecgSampleAccum = 0.0f; s.inSanctuary = false; s.invulnTimer = 0.0f;
    s.stormTimer = 5.5f; s.lightningFlash = 0.0f; s.victoryTimer = 0.0f; s.gameOverFade = 0.0f;
    s.stepCount = 0; s.prisonersFreed = 0; s.toastTimer = 0.0f; s.toastText.clear(); s.actionPrompt.clear();
    s.showAutomap = false; s.hasMoveTarget = false;

    if (gCastleColLoaded) {
        s.world.playerStartPos = { -18.5f, 0.0f, 31.5f }; // Forecastle przed brama Wielkiej Sali
        s.world.slabPos        = { -14.0f, 2.6f, -32.6f }; // Lab F1
        s.world.switchPos      = { -12.0f, 2.6f, -20.0f };
        s.world.towerCenter    = {  15.5f, 0.0f, -13.5f };
        s.world.towerRadius    = 6.7f;
        s.hasLamp = true; // Latarnia startowa ulatwia zwiedzanie wnetrz
        s.playerPos = s.world.playerStartPos;
        s.playerBaseY = querySurfaceY(s, s.playerPos.x, s.playerPos.z, 0.5f, 2.0f);
        s.playerPos.y = 0.0f;
    } else {
        s.playerPos = s.world.playerStartPos;
        s.playerBaseY = s.world.surfaceHeightAt(s.playerPos.x, s.playerPos.z);
    }

    s.safeCheckpoint = s.playerPos;
    s.playerJumpY = s.playerJumpVel = 0.0f; s.playerGrounded = true; s.landSquashTimer = 0.0f;
    s.playerYaw = 3.14f; s.targetYaw = 3.14f;
    s.playerVel = {0,0,0}; s.walkWeight = 0.0f; s.moveLean = 0.0f; s.turnRate = 0.0f; s.breathPhase = 0.0f;
    s.playerAnim = PlayerAnim::Idle; s.playerAnimTimer = 0.0f; s.playerAnimDuration = 0.50f;
    s.swingImpactDone = false; s.combatReady = false; s.bashTargetIdx = -1; s.digTargetPropIdx = -1;
    s.cameraShakeTimer = s.cameraShakeAmp = s.bonkTimer = s.slashTimer = 0.0f; s.bonkText.clear();
    s.roomTransitionFade = 0.0f;
    s.lampWorldPos = s.playerPos + glm::vec3(0.0f, 1.32f + s.playerBaseY, 0.0f);

    s.particles.clear(); s.particles.reserve(MAX_PARTICLES);
    s.particleGPUVerts.reserve(MAX_PARTICLES); s.lightningVerts.reserve(MAX_LIGHTNING_VERTS);

    spawnWorldEntities(s);

    for (int i = 0; i < 160; ++i) {
        Particle p{};
        p.pos = s.playerPos + glm::vec3((randFloat(s) - 0.5f) * 32.0f, randFloat(s) * 6.5f, (randFloat(s) - 0.5f) * 28.0f);
        p.vel = {-0.6f, -11.5f - randFloat(s) * 2.5f, 0.4f};
        p.color = {0.62f, 0.72f, 0.96f, 0.36f};
        p.size = 0.13f; p.kind = 0; p.maxLife = 1.0f + randFloat(s) * 2.0f; p.life = randFloat(s) * p.maxLife;
        s.particles.push_back(p);
    }

    s.currentZoneIdx = -1;
    updateZoneTracking(s);
    updateObjective(s);
}

void GameLogic::restart(GameState& s) {
    init(s); s.phase = GamePhase::Playing;
    pushToast(s, "WASD / Click: Move | E: Action | SPACE: Jump | M: Map | F2: Warp");
}

void GameLogic::updateZoneTracking(GameState& s) {
    if (gCastleColLoaded) {
        std::string zName; ZoneType zType = ZoneType::Graveyard; bool zOut = true, zDark = false;
        detectBlenderZone(s.playerPos.x, s.playerPos.z, s.playerBaseY, zName, zType, zOut, zDark);
        if (zName != s.currentZoneName) {
            s.currentZoneName = zName;
            s.currentZoneType = zType;
            s.currentOutdoor = zOut;
            s.currentDark = zDark;
            s.roomBannerTimer = 2.4f;
            s.stepCount++;
            updateObjective(s);
        }
        return;
    }

    int zi = s.world.findZoneAt(s.playerPos.x, s.playerPos.z);
    if (zi != s.currentZoneIdx) {
        s.currentZoneIdx = zi;
        if (WorldZone* wz = s.world.getZoneMut(zi)) {
            if (!wz->visited) { wz->visited = true; s.stepCount++; }
            s.currentZoneName = wz->name;
            s.currentZoneType = wz->zone;
            s.currentOutdoor = wz->outdoor;
            s.currentDark = wz->dark;
            s.roomBannerTimer = 2.6f;
        } else {
            s.currentZoneName = "Castle Grounds";
            s.currentZoneType = ZoneType::Graveyard;
            s.currentOutdoor = true;
            s.currentDark = false;
        }
        updateObjective(s);
    }
}

void GameLogic::resolveCollisions(GameState& s, glm::vec3& pos, float radius, bool airborne) {
    if (gCastleColLoaded) {
        pos.x = glm::clamp(pos.x, gCastleMin.x + 1.0f + radius, gCastleMax.x - 1.0f - radius);
        pos.z = glm::clamp(pos.z, gCastleMin.z + 1.0f + radius, gCastleMax.z - 1.0f - radius);
        float queryY = (&pos == &s.playerPos) ? s.playerBaseY : pos.y;
        gCastleCol.resolveWalls(pos, radius, queryY, 1.0f);
        return;
    }

    pos.x = glm::clamp(pos.x, WORLD_MIN_X + 1.0f + radius, WORLD_MAX_X - 1.0f - radius);
    pos.z = glm::clamp(pos.z, WORLD_MIN_Z + 1.0f + radius, WORLD_MAX_Z - 1.0f - radius);

    glm::vec2 twOff = glm::vec2(pos.x, pos.z) - glm::vec2(s.world.towerCenter.x, s.world.towerCenter.z);
    float twDist = glm::length(twOff);
    if (twDist < s.world.towerRadius + 0.55f) {
        if (twDist < 1.32f + radius) {
            glm::vec2 dir = (twDist > 1e-4f) ? (twOff / twDist) : glm::vec2(0, 1);
            pos.x = s.world.towerCenter.x + dir.x * (1.32f + radius);
            pos.z = s.world.towerCenter.z + dir.y * (1.32f + radius);
        }
        float innerMaxR = s.world.towerRadius - 0.55f - radius;
        float outerMinR = s.world.towerRadius + 0.35f + radius;
        if (twDist > innerMaxR && twDist < outerMinR) {
            bool southGate = (twOff.y > 0.0f && std::abs(twOff.x) < 1.25f && s.playerBaseY < 0.8f);
            bool westBridge = (twOff.x < 0.0f && std::abs(twOff.y) < 1.25f && s.playerBaseY > 1.4f);
            if (!southGate && !westBridge) {
                glm::vec2 dir = twOff / std::max(twDist, 1e-4f);
                float pushR = (twDist < s.world.towerRadius) ? innerMaxR : outerMinR;
                pos.x = s.world.towerCenter.x + dir.x * pushR;
                pos.z = s.world.towerCenter.z + dir.y * pushR;
            }
        }
    }

    if (pos.x >= 7.5f && pos.x <= 14.8f && pos.z >= -13.6f && pos.z <= -8.4f && s.playerBaseY > 1.2f)
        pos.z = glm::clamp(pos.z, -13.0f + 0.30f + radius, -9.0f - 0.30f - radius);

    bool onBridge = s.world.isOnBridge(pos.x, pos.z);
    if (onBridge) {
        if (pos.z > 32.0f) pos.x = glm::clamp(pos.x, -11.55f + radius, -6.45f - radius);
        else               pos.z = glm::clamp(pos.z, -26.55f + radius, -21.45f - radius);
    } else {
        for (const auto& fl : s.world.floors) {
            if (!fl.isMoat) continue;
            float hx = 0.5f * (fl.maxX - fl.minX) + radius, hz = 0.5f * (fl.maxZ - fl.minZ) + radius;
            float cx = 0.5f * (fl.minX + fl.maxX), cz = 0.5f * (fl.minZ + fl.maxZ);
            float dx = pos.x - cx, dz = pos.z - cz;
            if (std::abs(dx) < hx && std::abs(dz) < hz) {
                if ((hx - std::abs(dx)) < (hz - std::abs(dz))) pos.x = cx + ((dx >= 0.0f) ? hx : -hx);
                else pos.z = cz + ((dz >= 0.0f) ? hz : -hz);
            }
        }
    }

    for (const auto& w : s.world.walls) {
        if (s.playerBaseY + 1.5f < w.baseY || s.playerBaseY > w.baseY + w.height - 0.2f) continue;
        float hx = (w.isHorizontal ? w.length * 0.5f : w.thickness * 0.5f) + radius;
        float hz = (w.isHorizontal ? w.thickness * 0.5f : w.length * 0.5f) + radius;
        float dx = pos.x - w.pos.x, dz = pos.z - w.pos.z;
        if (std::abs(dx) < hx && std::abs(dz) < hz) {
            if ((hx - std::abs(dx)) < (hz - std::abs(dz))) pos.x = w.pos.x + ((dx >= 0.0f) ? hx : -hx);
            else pos.z = w.pos.z + ((dz >= 0.0f) ? hz : -hz);
        }
    }

    for (const auto& d : s.world.doors) {
        if (d.state == DoorState::Open || std::abs(s.playerBaseY - d.pos.y) > 1.4f) continue;
        float hx = (d.isHorizontal ? DOOR_HALF_W : 0.32f) + radius;
        float hz = (d.isHorizontal ? 0.32f : DOOR_HALF_W) + radius;
        float dx = pos.x - d.pos.x, dz = pos.z - d.pos.z;
        if (std::abs(dx) < hx && std::abs(dz) < hz) {
            if ((hx - std::abs(dx)) < (hz - std::abs(dz))) pos.x = d.pos.x + ((dx >= 0.0f) ? hx : -hx);
            else pos.z = d.pos.z + ((dz >= 0.0f) ? hz : -hz);
        }
    }

    for (const auto& p : s.world.props) {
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
        if (p.type == PropType::BanquetTable) {
            float hx = 2.25f * p.scale.x + radius, hz = 0.78f * p.scale.z + radius;
            float dx = pos.x - p.pos.x, dz = pos.z - p.pos.z;
            if (std::abs(dx) < hx && std::abs(dz) < hz) {
                if ((hx - std::abs(dx)) < (hz - std::abs(dz))) pos.x = p.pos.x + ((dx >= 0.0f) ? hx : -hx);
                else pos.z = p.pos.z + ((dz >= 0.0f) ? hz : -hz);
            }
            continue;
        }
        if (!p.collides || p.radius <= 0.0f) continue;
        if (p.type != PropType::Watchtower && std::abs(s.playerBaseY - p.pos.y) > 1.5f) continue;
        glm::vec2 d(pos.x - p.pos.x, pos.z - p.pos.z);
        float dist = glm::length(d), minD = p.radius + radius;
        if (dist < minD) {
            d = (dist < 1e-4f) ? glm::vec2(0, 1) : (d / dist);
            pos.x = p.pos.x + d.x * minD; pos.z = p.pos.z + d.y * minD;
        }
    }
}

void GameLogic::updateCrumblePillars(GameState& s, float dt) {
    if (gCastleColLoaded) return;
    for (auto& pr : s.world.props) {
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
                pr.crumbleState = 2; pr.crumbleTimer = 3.2f;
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
    const glm::vec3 scrUp    = glm::vec3(0.0f, 0.0f, -1.0f);
    const glm::vec3 scrRight = glm::vec3(1.0f, 0.0f,  0.0f);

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
    bool hasKeyMove = (glm::length(move) > 0.01f);

    if (hasKeyMove) s.hasMoveTarget = false;
    else if (in.clickMoveActive) { s.moveTarget = in.clickWorldPos; s.hasMoveTarget = true; }

    bool hasMove = hasKeyMove;
    if (!hasKeyMove && s.hasMoveTarget) {
        glm::vec3 toTgt = s.moveTarget - s.playerPos; toTgt.y = 0.0f;
        float dist = glm::length(toTgt);
        if (dist > 0.32f) { move = toTgt / dist; hasMove = true; }
        else s.hasMoveTarget = false;
    }

    float speedMul = (s.playerAnim == PlayerAnim::Pickup) ? 0.38f
                   : ((s.playerAnim == PlayerAnim::Swing || s.playerAnim == PlayerAnim::Bash) ? 0.52f : 1.0f);
    if (!s.playerGrounded) speedMul = 1.25f;

    float bpmNorm = glm::clamp((s.bpm - BPM_BASE) / (BPM_FATAL - BPM_BASE), 0.0f, 1.0f);
    float baseSpeed = gCastleColLoaded ? 7.6f : 5.8f; // nieco szybciej po wiekszym zamku z Blendera
    glm::vec3 targetVel = hasMove ? (glm::normalize(move) * (baseSpeed * speedMul)) : glm::vec3(0.0f);

    float accelRate = hasMove ? 14.5f : 11.5f;
    glm::vec3 prevVel = s.playerVel;
    s.playerVel = glm::mix(s.playerVel, targetVel, 1.0f - std::exp(-accelRate * dt));
    if (!hasMove && glm::length(s.playerVel) < 0.04f) s.playerVel = glm::vec3(0.0f);

    bool lockedFacing = (s.playerAnim == PlayerAnim::Bash || s.playerAnim == PlayerAnim::Swing);
    if (hasMove && !lockedFacing) s.targetYaw = std::atan2(move.x, move.z);
    else if (lockedFacing) s.targetYaw = s.playerYaw;

    float yawDiff = std::atan2(std::sin(s.targetYaw - s.playerYaw), std::cos(s.targetYaw - s.playerYaw));
    s.playerYaw += yawDiff * (1.0f - std::exp(-16.0f * dt));
    s.turnRate = glm::mix(s.turnRate, glm::clamp(yawDiff * 1.2f, -1.5f, 1.5f), 1.0f - std::exp(-14.0f * dt));

    glm::vec3 beforePos = s.playerPos;
    s.playerPos += s.playerVel * dt;
    resolveCollisions(s, s.playerPos, 0.36f, s.playerJumpY >= 0.08f);

    glm::vec3 actualDisp = s.playerPos - beforePos; actualDisp.y = 0.0f;

    float probeY = querySurfaceY(s, s.playerPos.x, s.playerPos.z, s.playerBaseY, 0.85f);
    if (std::abs(probeY - s.playerBaseY) > 0.65f && s.playerGrounded) {
        glm::vec3 tryX(s.playerPos.x, 0.0f, beforePos.z);
        glm::vec3 tryZ(beforePos.x, 0.0f, s.playerPos.z);
        float yX = querySurfaceY(s, tryX.x, tryX.z, s.playerBaseY, 0.85f);
        float yZ = querySurfaceY(s, tryZ.x, tryZ.z, s.playerBaseY, 0.85f);
        if (std::abs(yX - s.playerBaseY) <= 0.65f) { s.playerPos = tryX; probeY = yX; }
        else if (std::abs(yZ - s.playerBaseY) <= 0.65f) { s.playerPos = tryZ; probeY = yZ; }
        else { s.playerPos = beforePos; probeY = s.playerBaseY; }
    }
    s.playerBaseY += (probeY - s.playerBaseY) * std::min(1.0f, dt * 16.0f);

    float actualSpeedNorm = glm::clamp(glm::length(actualDisp) / std::max(dt * baseSpeed, 0.001f), 0.0f, 1.0f);
    s.playerMoving = (actualSpeedNorm > 0.08f);

    float wRate = (actualSpeedNorm > s.walkWeight) ? 14.0f : 10.0f;
    s.walkWeight = glm::mix(s.walkWeight, actualSpeedNorm, 1.0f - std::exp(-wRate * dt));
    if (s.walkWeight < 0.005f) s.walkWeight = 0.0f;
    if (s.walkWeight > 0.005f) {
        float bpmCadence = 1.0f + 0.18f * bpmNorm;
        s.playerWalkPhase += dt * (4.0f + 9.0f * actualSpeedNorm) * bpmCadence;
        if (s.playerWalkPhase > glm::two_pi<float>() * 100.0f) s.playerWalkPhase -= glm::two_pi<float>() * 100.0f;
    }

    glm::vec3 fwd(std::sin(s.playerYaw), 0.0f, std::cos(s.playerYaw));
    glm::vec3 accelVec = (s.playerVel - prevVel) / std::max(dt, 0.001f);
    float fwdAccel = glm::dot(accelVec, fwd);
    float tgtLean = glm::clamp(actualSpeedNorm * 0.075f + fwdAccel * 0.0028f, -0.07f, 0.13f);
    s.moveLean = glm::mix(s.moveLean, tgtLean, 1.0f - std::exp(-10.0f * dt));

    if (s.playerGrounded && !gCastleColLoaded) {
        bool onPillar = false;
        if (isOverAbyss(s, s.playerPos, onPillar)) {
            s.bpm = std::min(BPM_FATAL - 8.0f, s.bpm + 18.0f);
            s.cameraShakeTimer = 0.24f; s.cameraShakeAmp = 0.32f;
            s.playerPos = s.safeCheckpoint;
            s.playerBaseY = s.world.surfaceHeightAt(s.playerPos.x, s.playerPos.z);
            s.playerVel = {0,0,0}; s.walkWeight = 0.0f; s.moveLean = 0.0f; s.hasMoveTarget = false;
            spawnBurst(s, s.playerPos + glm::vec3(0, 0.3f, 0), {0.55f,0.48f,0.42f,0.85f}, 14, 2, 1.8f);
            s.emitAudio(AudioEventType::PlayerHurt, 1.0f, 0.0f);
            pushToast(s, "Fell in chasm! Jump [SPACE] onto stone pillars!", 2.4f);
        } else if (!onPillar) {
            bool nearAnyGap = false;
            for (const auto& fl : s.world.floors) {
                if (fl.isAbyss && s.playerPos.x >= fl.minX - 0.5f && s.playerPos.x <= fl.maxX + 0.5f &&
                    s.playerPos.z >= fl.minZ - 0.5f && s.playerPos.z <= fl.maxZ + 0.5f) { nearAnyGap = true; break; }
            }
            if (!nearAnyGap) s.safeCheckpoint = s.playerPos;
        }
    }
}

void GameLogic::updateAutoPickup(GameState& s) {
    if (gCastleColLoaded) return;
    for (auto& pk : s.world.pickups) {
        if (pk.collected) continue;
        if (glm::distance(glm::vec2(s.playerPos.x, s.playerPos.z), glm::vec2(pk.pos.x, pk.pos.z)) < 1.25f &&
            std::abs(s.playerBaseY - pk.pos.y) < 1.3f) {
            bool dupTool = (pk.item == ItemType::Spade && s.hasSpade) || (pk.item == ItemType::Pickaxe && s.hasPickaxe) ||
                           (pk.item == ItemType::Lamp && s.hasLamp) || (pk.item == ItemType::Fuse && s.hasFuse);
            if (dupTool) continue;
            pk.collected = true; addItem(s, pk.item);
            startAnim(s, PlayerAnim::Pickup, 0.46f, pk.item);
            s.emitAudio(AudioEventType::Pickup, 1.0f, 0.0f);
            spawnBurst(s, pk.pos + glm::vec3(0, 0.3f, 0),
                       isOrganItem(pk.item) ? glm::vec4(0.42f, 1, 0.72f, 0.95f) : glm::vec4(1, 0.86f, 0.42f, 0.95f), 18, 3, 1.8f);
            if (isOrganItem(pk.item)) {
                pushToast(s, std::string("Organ: ") + itemName(pk.item) + " (" + std::to_string(organCount(s)) + "/5)!");
                s.bpm = std::max(BPM_BASE, s.bpm - 12.0f);
            } else pushToast(s, std::string("Picked up ") + itemName(pk.item));
            updateObjective(s); return;
        }
    }
}

void GameLogic::updateActionAnim(GameState& s, float dt) {
    if (s.playerAnimTimer <= 0.0f) { s.playerAnim = s.playerMoving ? PlayerAnim::Walk : PlayerAnim::Idle; return; }
    s.playerAnimTimer = std::max(0.0f, s.playerAnimTimer - dt);
    float progress = 1.0f - (s.playerAnimTimer / std::max(s.playerAnimDuration, 0.05f));

    if (s.playerAnim == PlayerAnim::Bash && !s.swingImpactDone && progress >= 0.45f) {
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
                    s.emitAudio(AudioEventType::EnemyKill, 1.0f, 0.0f);
                    spawnBurst(s, e.pos + glm::vec3(0,0.85f,0), e.type == EnemyType::Ghost ? glm::vec4(0.30f,0.95f,0.78f,0.85f) : glm::vec4(0.75f,0.68f,0.56f,0.9f), 26, (e.type == EnemyType::Ghost ? 3u : 6u), 2.4f);
                    s.bpm = std::max(BPM_BASE, s.bpm - 10.0f); pushToast(s, e.type == EnemyType::Ghost ? "Ghost banished!" : "Enemy defeated!", 1.8f);
                    s.enemies.erase(s.enemies.begin() + static_cast<std::ptrdiff_t>(i)); continue;
                } else { s.bonkText = isHeavy ? "BONK!" : "THWACK!"; s.emitAudio(AudioEventType::EnemyHit, 1.0f, 0.0f); }
            }
            ++i;
        }
        if (!hitAny) spawnBurst(s, s.playerPos + fwd * 0.95f + glm::vec3(0, s.playerBaseY + 0.12f, 0), {0.55f,0.48f,0.38f,0.65f}, 6, 2, 1.2f);
    }

    if (s.playerAnim == PlayerAnim::Swing && !s.swingImpactDone && progress >= 0.45f) {
        s.swingImpactDone = true;
        glm::vec3 fwd(std::sin(s.playerYaw), 0.0f, std::cos(s.playerYaw));
        glm::vec3 side(std::cos(s.playerYaw), 0.0f, -std::sin(s.playerYaw));
        glm::vec3 scoopPos = s.playerPos + fwd * 0.85f + glm::vec3(0, s.playerBaseY + 0.14f, 0);
        if (s.animItem == ItemType::Spade || s.animItem == ItemType::Pickaxe) {
            for (int k = 0; k < 14; ++k) {
                if (s.particles.size() >= MAX_PARTICLES) break;
                Particle clod{}; clod.pos = scoopPos + glm::vec3((randFloat(s)-0.5f)*0.3f, 0.05f, (randFloat(s)-0.5f)*0.3f);
                clod.vel = side * (1.2f + randFloat(s)*1.4f) - fwd * (0.4f + randFloat(s)*0.7f) + glm::vec3(0, 2.0f + randFloat(s)*1.5f, 0);
                clod.color = {0.36f+randFloat(s)*0.12f, 0.27f+randFloat(s)*0.08f, 0.17f, 0.92f}; clod.size = 0.095f + randFloat(s)*0.045f;
                clod.maxLife = 0.48f + randFloat(s)*0.22f; clod.kind = 2; s.particles.push_back(clod);
            }
        }
        if (s.digTargetPropIdx >= 0 && s.digTargetPropIdx < static_cast<int>(s.world.props.size())) {
            PropInstance& pr = s.world.props[s.digTargetPropIdx];
            if (pr.type == PropType::GraveMound && pr.isMarkedGrave && !pr.dug) {
                pr.digProgress = std::min(1.0f, pr.digProgress + 0.34f); s.cameraShakeTimer = 0.09f; s.cameraShakeAmp = 0.09f;
                if (pr.digProgress >= 0.99f) {
                    pr.dug = true; pr.digProgress = 1.0f;
                    spawnBurst(s, pr.pos + glm::vec3(0, 0.25f, 0), {1,0.86f,0.34f,0.95f}, 24, 3, 2.2f);
                    if (pr.graveLoot != ItemType::None) {
                        addItem(s, pr.graveLoot); s.emitAudio(AudioEventType::Pickup, 1.0f);
                        pushToast(s, std::string("Unearthed ") + itemName(pr.graveLoot) + "!");
                    } else pushToast(s, "Nothing buried here...");
                    s.bpm = std::min(BPM_FATAL - 5.0f, s.bpm + 6.0f); updateObjective(s);
                } else pushToast(s, "Scooped soil! (" + std::to_string(static_cast<int>(std::round(pr.digProgress * 3.0f))) + "/3) Press [E]!", 1.6f);
            }
            s.digTargetPropIdx = -1;
        }
    }

    if (s.playerAnimTimer <= 0.0f) { s.bashTargetIdx = -1; s.digTargetPropIdx = -1; s.playerAnim = s.playerMoving ? PlayerAnim::Walk : PlayerAnim::Idle; }
}

void GameLogic::updatePrompt(GameState& s) {
    s.actionPrompt.clear();
    if (gCastleColLoaded) return;
    const glm::vec3 pp = s.playerPos;
    if (!s.inSanctuary) for (const auto& e : s.enemies) {
        if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(e.pos.x, e.pos.z)) < 2.65f) {
            ItemType held = activeHeldItem(s);
            s.actionPrompt = (held == ItemType::Spade || held == ItemType::Pickaxe) ? (std::string("[E] BASH HEAD with ") + itemName(held) + "!") : "[E] Repel enemy!";
            return;
        }
    }
    for (const auto& d : s.world.doors) {
        if (d.state == DoorState::Locked || d.state == DoorState::Cracked) {
            if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(d.pos.x, d.pos.z)) < 2.45f) {
                if (d.state == DoorState::Locked) {
                    ItemType needed = keyColorToItem(d.lockColor);
                    s.actionPrompt = hasItem(s, needed) ? (std::string("[E] Unlock with ") + itemName(needed)) : (std::string("Locked - find ") + itemName(needed));
                } else s.actionPrompt = s.hasPickaxe ? "[E] Smash cracked wall (Pickaxe)" : "Cracked wall - find Iron Pickaxe (NW Shed)";
                return;
            }
        }
    }
    for (const auto& pr : s.world.props) {
        if (pr.type == PropType::Ditch && s.playerGrounded && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(pr.pos.x, pr.pos.z)) < 2.6f) {
            s.actionPrompt = "[SPACE] Jump over pit / open grave!"; return;
        }
        if (pr.type == PropType::GraveMound && !pr.dug && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(pr.pos.x, pr.pos.z)) < 2.25f) {
            s.actionPrompt = pr.isMarkedGrave ? (s.hasSpade ? "[E] Dig grave" : "Marked grave - get Gravedigger Spade") : "Empty stone grave"; return;
        }
    }
    for (const auto& p : s.world.prisoners) {
        if (p.present && !p.freed && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(p.pos.x, p.pos.z)) < 2.6f) {
            s.actionPrompt = "[E] Speak to Prisoner"; return;
        }
    }
    if (activeHeldItem(s) == ItemType::Elixir && s.bpm > BPM_BASE + 15.0f) s.actionPrompt = "[E] Drink Calming Elixir (-75 BPM)";
}

void GameLogic::updateObjective(GameState& s) {
    if (gCastleColLoaded) {
        s.objectiveText = "BLENDER CASTLE | WASD/Click: Walk | F2: Warp floors & bridges | ROOFS button: toggle roofs";
        return;
    }
    if (s.currentZoneType == ZoneType::TowerLab && s.playerPos.z < -17.5f) {
        if (!s.organsPlaced) s.objectiveText = "FINALE: Press [E] at slab to install 5 organs";
        else if (!s.fusePlaced) s.objectiveText = "FINALE: Press [E] at console to insert Tesla Fuse";
        else if (!s.puzzleSolved) s.objectiveText = "FINALE: Tune coils A-B-C to II - III - I [E]";
        else s.objectiveText = "FINALE: PULL MAIN LEVER at console [E]!";
        return;
    }
    int oc = organCount(s);
    if (!s.hasLamp) s.objectiveText = "GOAL: Grab Storm Lamp in Forecastle | M: Full Map";
    else if (!s.hasSpade) s.objectiveText = "GOAL: Grab Spade in Stajnie (SW) -> Dig Cmentarz (NE)";
    else if (!s.hasPickaxe) s.objectiveText = "GOAL: Grab Pickaxe in NW Sexton's Shed | Collect Organs (" + std::to_string(oc) + "/5)";
    else if (oc < 5 || !s.hasFuse) s.objectiveText = "GOAL: Organs " + std::to_string(oc) + "/5 | " + (s.hasFuse ? "Fuse OK" : "Find Fuse (Dynamo Annex)") + " -> Laboratorium Glowne!";
    else s.objectiveText = "GOAL: Ascend Wieza Piorunow -> Cross Lightning Bridge -> Laboratorium!";
}

void GameLogic::handleInteract(GameState& s) {
    if (s.playerAnimTimer > s.playerAnimDuration * 0.45f) return;
    if (gCastleColLoaded) { startAnim(s, PlayerAnim::Swing, 0.44f, activeHeldItem(s)); return; }

    const glm::vec3 pp = s.playerPos;
    ItemType held = activeHeldItem(s);
    if (!s.inSanctuary) {
        int bestIdx = -1; float bestDist = 2.65f;
        for (size_t i = 0; i < s.enemies.size(); ++i) {
            float d = glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(s.enemies[i].pos.x, s.enemies[i].pos.z));
            if (d < bestDist) { bestDist = d; bestIdx = static_cast<int>(i); }
        }
        if (bestIdx >= 0) {
            glm::vec3 toE = s.enemies[bestIdx].pos - pp;
            s.playerYaw = std::atan2(toE.x, toE.z); s.targetYaw = s.playerYaw;
            s.bashTargetIdx = bestIdx; startAnim(s, PlayerAnim::Bash, 0.52f, held); return;
        }
    }
    for (auto& di : s.world.doors) {
        if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(di.pos.x, di.pos.z)) >= 2.55f) continue;
        if (di.state == DoorState::Locked) {
            ItemType needed = keyColorToItem(di.lockColor);
            if (hasItem(s, needed)) {
                startAnim(s, PlayerAnim::Unlock, 0.48f, needed); consumeItem(s, needed); di.state = DoorState::Open;
                s.emitAudio(AudioEventType::DoorUnlock, 1.0f, 0.0f);
                spawnBurst(s, di.pos + glm::vec3(0,1.2f,0), glm::vec4(keyColorRGB(di.lockColor),1), 18, 4, 2.2f);
                pushToast(s, std::string("Unlocked door with ") + itemName(needed) + "!"); updateObjective(s); return;
            } else { startAnim(s, PlayerAnim::Unlock, 0.34f, held); pushToast(s, std::string("Locked! Requires ") + itemName(needed)); return; }
        }
        if (di.state == DoorState::Cracked) {
            if (s.hasPickaxe) {
                startAnim(s, PlayerAnim::Bash, 0.52f, ItemType::Pickaxe); di.state = DoorState::Open;
                s.emitAudio(AudioEventType::PickaxeBreak, 1.0f, 0.0f);
                s.lightningFlash = 0.25f; s.cameraShakeTimer = 0.16f; s.cameraShakeAmp = 0.22f;
                pushToast(s, "Cracked wall shattered!");
                spawnBurst(s, di.pos + glm::vec3(0,1,0), {0.55f,0.52f,0.48f,0.85f}, 28, 2, 2.8f); return;
            } else { startAnim(s, PlayerAnim::Swing, 0.46f, held); pushToast(s, "Cracked wall - find the Iron Pickaxe!"); return; }
        }
    }
    if (pp.x >= -12.5f && pp.x <= 10.5f && pp.z >= -36.5f && pp.z <= -17.5f) {
        for (const auto& pr : s.world.props) {
            if (pr.type == PropType::TeslaCoil && pr.dialIndex >= 0 && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(pr.pos.x, pr.pos.z)) < 2.5f) {
                startAnim(s, PlayerAnim::Unlock, 0.38f, ItemType::Fuse);
                int idx = pr.dialIndex; s.coilLevels[idx] = (s.coilLevels[idx] % 3) + 1;
                s.emitAudio(AudioEventType::DialClick, 1.0f);
                auto target = puzzleTarget(); bool ok = (s.coilLevels[idx] == target[idx]);
                spawnBurst(s, pr.pos + glm::vec3(0, 2.8f, 0), ok ? glm::vec4(0.35f,1,0.55f,1) : glm::vec4(0.65f,0.50f,1,1), 16, 4, 2.4f);
                s.cameraShakeTimer = 0.08f; s.cameraShakeAmp = ok ? 0.14f : 0.08f;
                s.puzzleSolved = (s.coilLevels == target);
                if (s.puzzleSolved) { s.emitAudio(AudioEventType::PuzzleSolved, 1.1f); pushToast(s, "HARMONY LOCKED (II-III-I)! Pull the Main Lever!", 4.0f); }
                else pushToast(s, std::string("Coil ") + char('A' + idx) + " -> " + romanNum(s.coilLevels[idx]) + (ok ? " (RESONANT!)" : ""), 1.8f);
                updateObjective(s); return;
            }
        }
        if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(s.world.slabPos.x, s.world.slabPos.z)) < 2.9f) {
            if (!s.organsPlaced && organCount(s) == 5) {
                startAnim(s, PlayerAnim::Pickup, 0.50f, ItemType::None); s.organsPlaced = true;
                s.emitAudio(AudioEventType::PuzzleSolved, 0.9f);
                spawnBurst(s, s.world.slabPos + glm::vec3(0, 1.3f, 0), {0.35f,1,0.65f,1}, 28, 3, 2.4f);
                s.lightningFlash = 0.45f; pushToast(s, "All 5 organs installed! Insert Fuse & tune coils.", 3.5f); updateObjective(s); return;
            }
            pushToast(s, s.organsPlaced ? "Organs installed! Insert Fuse & tune coils." : "Gather all 5 organs first!"); return;
        }
        if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(s.world.switchPos.x, s.world.switchPos.z)) < 2.7f) {
            startAnim(s, PlayerAnim::Unlock, 0.48f, ItemType::Fuse);
            if (!s.fusePlaced) {
                if (s.hasFuse) {
                    s.fusePlaced = true; s.emitAudio(AudioEventType::CoilZap, 1.0f);
                    spawnBurst(s, s.world.switchPos + glm::vec3(0, 1.3f, 0), {0.72f,0.55f,1,1}, 20, 4, 2.4f);
                    pushToast(s, "Tesla Fuse inserted! Tune coils A-B-C to II-III-I!", 3.5f); updateObjective(s);
                } else pushToast(s, "Missing Tesla Fuse from Dynamo Annex!");
                return;
            }
            if (s.organsPlaced && s.fusePlaced && s.puzzleSolved) {
                s.phase = GamePhase::Victory; s.victoryTimer = 0.0f; s.lightningFlash = 1.0f; s.bpm = BPM_BASE;
                s.emitAudio(AudioEventType::Thunder, 1.3f, 0.1f); pushToast(s, "POWER SURGE! STAND BACK!", 5.0f);
            } else pushToast(s, !s.organsPlaced ? "Install 5 organs at the slab first!" : "Tune coils A-B-C to II - III - I first!");
            return;
        }
    }
    for (size_t i = 0; i < s.world.props.size(); ++i) {
        const PropInstance& pr = s.world.props[i];
        if (pr.type == PropType::GraveMound && !pr.dug && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(pr.pos.x, pr.pos.z)) < 2.35f) {
            glm::vec3 toG = pr.pos - pp; s.playerYaw = std::atan2(toG.x, toG.z); s.targetYaw = s.playerYaw;
            if (!pr.isMarkedGrave) { startAnim(s, PlayerAnim::Swing, 0.50f, held); pushToast(s, "Solid stone - look for golden DIG marker!", 2.2f); return; }
            if (s.hasSpade) { s.digTargetPropIdx = static_cast<int>(i); startAnim(s, PlayerAnim::Swing, 0.56f, ItemType::Spade); return; }
            else { startAnim(s, PlayerAnim::Pickup, 0.38f, ItemType::None); pushToast(s, "Grab the Gravedigger Spade first (Stajnie)!"); return; }
        }
    }
    for (auto& p : s.world.prisoners) {
        if (p.present && !p.freed && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(p.pos.x, p.pos.z)) < 2.7f) {
            startAnim(s, PlayerAnim::Unlock, 0.44f, held); p.freed = true; s.prisonersFreed++;
            addItem(s, p.rewardItem); s.emitAudio(AudioEventType::Pickup, 0.9f);
            pushToast(s, p.message, 5.2f); updateObjective(s); return;
        }
    }
    if (held == ItemType::Elixir) {
        startAnim(s, PlayerAnim::Drink, 0.52f, ItemType::Elixir); consumeItem(s, ItemType::Elixir);
        s.bpm = std::max(BPM_BASE, s.bpm - 75.0f); spawnBurst(s, pp + glm::vec3(0,1.2f,0), {0.32f,0.98f,0.85f,0.9f}, 14, 3, 1.5f);
        s.emitAudio(AudioEventType::CalmPotion, 1.0f, 0.0f); pushToast(s, "Drank Calming Elixir! Heart rate steadied."); return;
    }
    if (itemToKeyColor(held) != KeyColor::None) startAnim(s, PlayerAnim::Unlock, 0.40f, held);
    else startAnim(s, PlayerAnim::Swing, 0.52f, held);
}

void GameLogic::updateEnemies(GameState& s, float dt) {
    const bool calmSafe = s.inSanctuary;
    bool enemyNear = false; float maxThreat = 0.0f;
    for (auto& e : s.enemies) {
        if (glm::distance(glm::vec2(s.playerPos.x, s.playerPos.z), glm::vec2(e.pos.x, e.pos.z)) > 28.0f) continue;
        if (e.hitReactTimer > 0.0f) e.hitReactTimer = std::max(0.0f, e.hitReactTimer - dt);
        if (e.stunTimer > 0.0f) { e.stunTimer = std::max(0.0f, e.stunTimer - dt); continue; }
        e.animPhase += dt * (e.type == EnemyType::Ghost ? 2.6f : 5.5f);
        if (e.attackCooldown > 0.0f) e.attackCooldown -= dt;
        glm::vec3 toP = s.playerPos - e.pos; toP.y = 0.0f; float dist = glm::length(toP);
        if (!calmSafe && dist < 3.6f) enemyNear = true;
        if (!calmSafe && dist < 6.0f) maxThreat = std::max(maxThreat, 1.0f - dist / 6.0f);
        if (!calmSafe && dist < 4.2f) s.bpm += (1.0f - dist / 4.2f) * (e.type == EnemyType::Ghoul ? 11.0f : 7.5f) * dt;
        if (e.type == EnemyType::Ghost) {
            glm::vec3 tgt = (dist < 5.5f && !calmSafe) ? s.playerPos : (e.goingToB ? e.patrolB : e.patrolA);
            glm::vec3 d = tgt - e.pos; d.y = 0.0f; float dl = glm::length(d);
            if (dl > 0.1f) {
                e.vel = glm::mix(e.vel, (d / dl) * 1.45f, 1.0f - std::exp(-6.0f * dt));
                e.pos += e.vel * dt;
                float ty = std::atan2(e.vel.x, e.vel.z);
                e.yaw += std::atan2(std::sin(ty - e.yaw), std::cos(ty - e.yaw)) * (1.0f - std::exp(-7.0f * dt));
            } else { e.vel = glm::mix(e.vel, glm::vec3(0.0f), 1.0f - std::exp(-6.0f * dt)); if (dist >= 5.5f) e.goingToB = !e.goingToB; }
            e.pos.y = 0.28f + 0.16f * std::sin(e.animPhase);
        } else if (e.type == EnemyType::Skeleton) {
            glm::vec3 tgt = (dist < 4.2f && !calmSafe && glm::distance(e.pos, e.homePos) < 8.0f) ? s.playerPos : (e.goingToB ? e.patrolB : e.patrolA);
            glm::vec3 d = tgt - e.pos; d.y = 0.0f; float dl = glm::length(d);
            if (dl > 0.15f) { e.pos += (d / dl) * 1.9f * dt; e.yaw = std::atan2(d.x, d.z); } else if (dist >= 4.2f) e.goingToB = !e.goingToB;
            e.pos.y = 0.0f; resolveCollisions(s, e.pos, 0.38f, false);
        } else {
            float sight = (s.currentDark && !s.hasLamp) ? 4.2f : 6.4f;
            if (dist < sight && !calmSafe && glm::distance(e.pos, e.homePos) < 9.0f) {
                e.alert = true; glm::vec3 dir = (dist > 0.01f) ? (toP / dist) : glm::vec3(0,0,1);
                e.pos += dir * 2.25f * dt; e.yaw = std::atan2(dir.x, dir.z);
            } else {
                e.alert = false; glm::vec3 homeD = e.homePos - e.pos; homeD.y = 0.0f;
                if (glm::length(homeD) > 0.3f) { e.pos += glm::normalize(homeD) * 1.2f * dt; e.yaw = std::atan2(homeD.x, homeD.z); }
            }
            e.pos.y = 0.0f; resolveCollisions(s, e.pos, 0.38f, false);
        }
        if (!calmSafe && s.playerJumpY < 0.45f && dist < 0.88f && s.invulnTimer <= 0.0f && e.attackCooldown <= 0.0f) {
            s.bpm += (e.type == EnemyType::Ghoul) ? 34.0f : (e.type == EnemyType::Skeleton ? 26.0f : 22.0f);
            s.invulnTimer = 1.15f; e.attackCooldown = 1.4f;
            glm::vec3 push = (dist > 0.01f) ? (toP / dist) : glm::vec3(0,0,1);
            s.playerPos += push * 0.95f; resolveCollisions(s, s.playerPos, 0.36f, false);
            s.cameraShakeTimer = 0.16f; s.cameraShakeAmp = 0.24f;
            s.emitAudio(AudioEventType::PlayerHurt, 1.0f, 0.0f); pushToast(s, "Press [E] to bash enemies!");
        }
    }
    s.combatReady = enemyNear; s.ghostThreatLevel = maxThreat;
}

void GameLogic::updateHeartbeat(GameState& s, float dt) {
    s.inSanctuary = false;
    if (!gCastleColLoaded) {
        for (const auto& sp : s.world.sanctuaryPositions) {
            if (glm::distance(glm::vec2(s.playerPos.x, s.playerPos.z), glm::vec2(sp.x, sp.z)) < 2.4f) { s.inSanctuary = true; break; }
        }
    }
    if (s.inSanctuary) s.bpm = std::max(BPM_BASE, s.bpm - 28.0f * dt);
    else if (s.currentDark && !s.hasLamp) s.bpm += 2.6f * dt;
    else s.bpm = std::max(BPM_BASE, s.bpm - 1.4f * dt);
    if (s.bpm >= BPM_FATAL) { s.bpm = BPM_FATAL; s.phase = GamePhase::GameOver; s.gameOverFade = 0.0f; return; }

    float bpmNorm = glm::clamp((s.bpm - BPM_BASE) / (BPM_FATAL - BPM_BASE), 0.0f, 1.0f);
    s.breathPhase += dt * (2.2f + 3.8f * bpmNorm);
    if (s.breathPhase > glm::two_pi<float>() * 100.0f) s.breathPhase -= glm::two_pi<float>() * 100.0f;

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
    s.lightningVerts.clear();
    s.stormTimer -= dt;
    bool nearLab = (glm::distance(glm::vec2(s.playerPos.x, s.playerPos.z), glm::vec2(s.world.slabPos.x, s.world.slabPos.z)) < 16.0f);
    if (s.stormTimer <= 0.0f) {
        s.lightningFlash = (s.currentOutdoor || nearLab) ? (0.85f + randFloat(s) * 0.15f) : 0.35f;
        s.emitAudio(AudioEventType::Thunder, s.lightningFlash, s.currentOutdoor ? 0.25f : 0.65f);
        s.stormTimer = (s.phase == GamePhase::Victory) ? (0.18f + randFloat(s) * 0.18f) : (6.0f + randFloat(s) * 8.0f);
    }
    s.lightningFlash = std::max(0.0f, s.lightningFlash - dt * (s.phase == GamePhase::Victory ? 2.0f : 3.2f));

    if (gCastleColLoaded) {
        // Delikatna aura/blyskawice na piorunochronie Wiezy Piorunow i w Labie
        glm::vec3 rodTop(15.5f, 56.0f, -13.5f);
        if (s.lightningFlash > 0.35f) addLightningBolt(s, rodTop + glm::vec3(0, 14.0f, 0), rodTop, {0.72f, 0.84f, 1.0f, 0.95f}, 12, 1.4f);
        float dSlab = glm::distance(glm::vec2(s.playerPos.x, s.playerPos.z), glm::vec2(s.world.slabPos.x, s.world.slabPos.z));
        s.coilHumLevel = glm::clamp(1.0f - dSlab / 20.0f, 0.0f, 1.0f);
        if (dSlab < 22.0f && randFloat(s) > 0.35f) {
            addLightningBolt(s, {-18.2f, 7.2f, -36.2f}, {-14.0f, 8.8f, -37.2f}, {0.55f, 0.65f, 1.0f, 0.95f}, 8, 0.35f);
            addLightningBolt(s, {-14.0f, 8.8f, -37.2f}, {-9.8f, 5.4f, -36.2f},  {0.55f, 0.65f, 1.0f, 0.95f}, 8, 0.35f);
        }
    } else {
        auto target = puzzleTarget();
        std::vector<glm::vec3> coilTops; float nearestCoil = 99.0f;
        for (const auto& pr : s.world.props) {
            if (pr.type == PropType::TeslaCoil) {
                float d = glm::distance(glm::vec2(s.playerPos.x, s.playerPos.z), glm::vec2(pr.pos.x, pr.pos.z));
                nearestCoil = std::min(nearestCoil, d);
                if (d < 22.0f) {
                    glm::vec3 top = pr.pos + glm::vec3(0.0f, 2.88f * pr.scale.y, 0.0f);
                    coilTops.push_back(top);
                    if (pr.dialIndex >= 0 && s.coilLevels[pr.dialIndex] == target[pr.dialIndex])
                        addLightningBolt(s, top, s.world.slabPos + glm::vec3(0.0f, 1.35f, 0.0f), {0.32f, 1.0f, 0.62f, 0.95f}, 10, 0.25f);
                }
            }
        }
        s.coilHumLevel = glm::clamp(1.0f - nearestCoil / 14.0f, 0.0f, 1.0f);
        for (size_t i = 0; i < coilTops.size(); ++i) {
            if (i + 1 < coilTops.size() && glm::distance(coilTops[i], coilTops[i + 1]) < 15.0f && (randFloat(s) > 0.35f || s.phase == GamePhase::Victory))
                addLightningBolt(s, coilTops[i], coilTops[i + 1], {0.68f,0.56f,1.0f,0.95f}, 10, 0.55f);
            if (nearLab && s.phase == GamePhase::Victory)
                addLightningBolt(s, coilTops[i], s.world.slabPos + glm::vec3(0, 1.55f, 0), {0.45f,0.95f,1.0f,1.0f}, 12, 0.45f);
        }
    }

    auto spawn = [&](Particle p) { if (s.particles.size() < MAX_PARTICLES) s.particles.push_back(p); };
    for (size_t i = 0; i < s.particles.size(); ) {
        Particle& p = s.particles[i]; p.life += dt;
        if (p.kind == 2 && p.maxLife < 0.85f) p.vel.y -= 9.8f * dt;
        p.pos += p.vel * dt;
        if (p.kind == 0 && p.pos.y < s.playerBaseY) {
            if (randFloat(s) < 0.14f && s.currentOutdoor) {
                Particle sp{}; sp.pos = {p.pos.x, s.playerBaseY + 0.03f, p.pos.z}; sp.color = {0.55f,0.66f,0.92f,0.28f}; sp.size = 0.05f; sp.maxLife = 0.36f; sp.kind = 5; spawn(sp);
            }
            float rx = s.playerPos.x + (randFloat(s) - 0.5f) * 36.0f;
            float rz = s.playerPos.z + (randFloat(s) - 0.5f) * 32.0f;
            if (!gCastleColLoaded && s.world.isIndoors(rx, rz)) { s.particles[i] = s.particles.back(); s.particles.pop_back(); continue; }
            p.pos = {rx, s.playerBaseY + 8.5f + randFloat(s) * 2.5f, rz}; p.life = 0.0f; ++i; continue;
        }
        if (p.kind == 5) p.size = 0.05f + (p.life / p.maxLife) * 0.28f;
        if (p.kind == 6) p.size += dt * 0.22f;
        if (p.life >= p.maxLife) { s.particles[i] = s.particles.back(); s.particles.pop_back(); continue; }
        ++i;
    }

    if (s.particles.size() < 340 && s.currentOutdoor) {
        for (int k = 0; k < 6; ++k) {
            float rx = s.playerPos.x + (randFloat(s) - 0.5f) * 34.0f;
            float rz = s.playerPos.z + (randFloat(s) - 0.5f) * 30.0f;
            Particle p{}; p.pos = {rx, s.playerBaseY + 7.5f + randFloat(s) * 2.5f, rz};
            p.vel = {-0.6f, -11.5f - randFloat(s) * 2.5f, 0.4f}; p.color = {0.62f, 0.72f, 0.96f, 0.34f};
            p.size = 0.13f; p.kind = 0; p.maxLife = 1.6f; spawn(p);
        }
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

    if (in.mapTogglePressed && s.phase == GamePhase::Playing) s.showAutomap = !s.showAutomap;

    if (in.debugWarpPressed) {
        static int warpIdx = 0;
        if (gCastleColLoaded) {
            const int count = 7;
            // Wspolrzedne z Blendera v4 skonwertowane C: (bx, bz, -by)
            const glm::vec3 targets[count] = {
                { -18.5f,  0.0f,  31.5f }, // Forecastle & Gatehouse
                { -18.5f,  0.0f,   8.0f }, // Wielka Sala
                { -29.0f,  9.6f,  18.0f }, // Most A (Baszta 21 <-> Poddasze Wielkiej Sali)
                {  38.0f,  1.8f, -34.0f }, // Cmentarz
                {  15.5f,  0.0f, -13.5f }, // Wieza Piorunow (Parter)
                { -14.0f,  2.6f, -32.6f }, // Laboratorium Glowne F1
                { -14.0f, 11.4f, -33.5f }, // Laboratorium Poddasze F3 / Most B
            };
            const char* names[count] = {
                "WARP 1/7: Forecastle & Gatehouse",
                "WARP 2/7: Wielka Sala (Great Hall)",
                "WARP 3/7: Most A (Baszta 21 <-> Poddasze)",
                "WARP 4/7: Cmentarz Rodu von Frankenstein",
                "WARP 5/7: Wieza Piorunow (Spirala!)",
                "WARP 6/7: Laboratorium Glowne F1 (2.6m)",
                "WARP 7/7: Lab Poddasze F3 / Most B (11.4m)",
            };
            int i = warpIdx % count;
            s.phase = GamePhase::Playing; s.hasMoveTarget = false;
            s.playerPos = { targets[i].x, 0.0f, targets[i].z };
            s.playerBaseY = querySurfaceY(s, targets[i].x, targets[i].z, targets[i].y + 0.5f, 2.0f);
            if (std::abs(s.playerBaseY - targets[i].y) > 2.5f) s.playerBaseY = targets[i].y;
            s.safeCheckpoint = s.playerPos;
            s.playerJumpY = s.playerJumpVel = 0.0f; s.playerGrounded = true;
            updateZoneTracking(s);
            pushToast(s, names[i], 3.2f);
            warpIdx = (warpIdx + 1) % count;
            return;
        }

        const glm::vec3 targets[6] = {
            { -9.0f, 0.0f,  27.0f }, { -4.0f, 0.0f,   6.0f }, {-17.0f, 0.0f,   2.5f },
            { 31.0f, 0.0f, -26.0f }, { 20.0f, 0.0f,  -7.5f }, { -2.0f, 2.0f, -21.0f }
        };
        const char* names[6] = {
            "WARP 1/6: Forecastle & South Gatehouse", "WARP 2/6: Wielka Sala (Great Hall)",
            "WARP 3/6: Dungeon Chasm Tunnel", "WARP 4/6: Cmentarz Rodu Frankenstein",
            "WARP 5/6: Wieza Piorunow (Spiral Stairs!)", "WARP 6/6: Laboratorium Glowne Finale (All Items!)"
        };
        if (!s.hasSpade) addItem(s, ItemType::Spade);
        if (!s.hasPickaxe) addItem(s, ItemType::Pickaxe);
        if (!s.hasLamp) addItem(s, ItemType::Lamp);
        if (warpIdx == 5) {
            for (int o = 0; o < 5; ++o) s.organsCollected[o] = true;
            if (!s.hasFuse) addItem(s, ItemType::Fuse);
            s.organsPlaced = s.fusePlaced = s.puzzleSolved = false;
            s.coilLevels = { 1, 1, 2 }; s.cameraZoomMul = 1.0f; s.victoryTimer = 0.0f;
        }
        s.phase = GamePhase::Playing; s.hasMoveTarget = false;
        s.playerPos = targets[warpIdx]; s.safeCheckpoint = s.playerPos;
        s.playerBaseY = s.world.surfaceHeightAt(s.playerPos.x, s.playerPos.z); s.playerPos.y = 0.0f;
        s.playerJumpY = s.playerJumpVel = 0.0f; s.playerGrounded = true;
        updateZoneTracking(s); pushToast(s, names[warpIdx], 3.4f); warpIdx = (warpIdx + 1) % 6;
        return;
    }

    if (s.roomBannerTimer > 0.0f) s.roomBannerTimer = std::max(0.0f, s.roomBannerTimer - dt);
    if (s.toastTimer > 0.0f) s.toastTimer = std::max(0.0f, s.toastTimer - dt);
    if (s.invulnTimer > 0.0f) s.invulnTimer = std::max(0.0f, s.invulnTimer - dt);
    if (s.cameraShakeTimer > 0.0f) s.cameraShakeTimer = std::max(0.0f, s.cameraShakeTimer - dt);
    if (s.bonkTimer > 0.0f) s.bonkTimer = std::max(0.0f, s.bonkTimer - dt);
    if (s.slashTimer > 0.0f) s.slashTimer = std::max(0.0f, s.slashTimer - dt);
    if (s.landSquashTimer > 0.0f) s.landSquashTimer = std::max(0.0f, s.landSquashTimer - dt);

    if (s.phase == GamePhase::Title) {
        s.breathPhase += dt * 2.2f; s.walkWeight = 0.0f; s.moveLean = 0.0f; s.turnRate = 0.0f; s.playerVel = {0,0,0};
        updateStormAndVFX(s, dt);
        if (in.startPressed || in.interactPressed) { s.phase = GamePhase::Playing; pushToast(s, "WASD / Click: Move | E: Action | SPACE: Jump | M: Map | F2: Warp"); }
        return;
    }
    if (in.restartPressed && (s.phase == GamePhase::GameOver || s.phase == GamePhase::Victory || s.phase == GamePhase::Paused)) { restart(s); return; }
    if (s.phase == GamePhase::Playing && in.pausePressed) { s.phase = GamePhase::Paused; return; }
    if (s.phase == GamePhase::Paused) { if (in.pausePressed || in.startPressed) s.phase = GamePhase::Playing; return; }
    if (s.phase == GamePhase::GameOver) { s.gameOverFade = std::min(1.0f, s.gameOverFade + dt * 1.4f); updateStormAndVFX(s, dt); return; }
    if (s.phase == GamePhase::Victory) {
        s.victoryTimer += dt; s.breathPhase += dt * 2.2f;
        s.walkWeight = glm::mix(s.walkWeight, 0.0f, 1.0f - std::exp(-8.0f * dt));
        s.moveLean = glm::mix(s.moveLean, 0.0f, 1.0f - std::exp(-8.0f * dt));
        s.turnRate = 0.0f; s.playerVel = {0,0,0};
        float tgtZoom = (s.victoryTimer < 6.8f) ? 0.62f : 0.72f;
        s.cameraZoomMul += (tgtZoom - s.cameraZoomMul) * std::min(1.0f, dt * 1.8f);
        if (s.victoryTimer > 1.2f && s.victoryTimer < 5.6f) {
            s.cameraShakeTimer = 0.12f; s.cameraShakeAmp = 0.22f;
            if (randFloat(s) < dt * 14.0f) spawnBurst(s, s.world.slabPos + glm::vec3(0,1.4f,0), {0.42f,1.0f,0.72f,1.0f}, 8, 4, 2.8f);
        }
        if (s.victoryTimer >= 4.2f && s.victoryTimer - dt < 4.2f) pushToast(s, "IT'S ALIVE!  IT'S ALIVE!!", 4.5f);
        updateStormAndVFX(s, dt); return;
    }

    s.cameraZoomMul += (1.0f - s.cameraZoomMul) * std::min(1.0f, dt * 3.0f);
    if (in.cyclePressed && !s.inventory.empty()) s.selectedSlot = (s.selectedSlot + 1) % static_cast<int>(s.inventory.size());

    updateCrumblePillars(s, dt);
    updateMovement(s, in, dt);
    updateZoneTracking(s);
    updateAutoPickup(s);
    if (in.interactPressed) handleInteract(s);
    updateActionAnim(s, dt);
    updatePrompt(s);
    updateEnemies(s, dt);
    updateHeartbeat(s, dt);
    updateStormAndVFX(s, dt);
}

} // namespace fk
