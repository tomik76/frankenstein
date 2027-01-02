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

const char* romanNum(int v) { return (v == 1) ? "I" : (v == 2 ? "II" : "III"); }

void ensureCastleColliderLoaded() {
    if (gCastleColTried) return;
    gCastleColTried = true;
    const char* paths[] = {
        "castle_col.fkmesh", "assets/castle_col.fkmesh", "data/castle_col.fkmesh",
        "../castle_col.fkmesh", "../assets/castle_col.fkmesh", "../../castle_col.fkmesh",
    };
    std::vector<CastleBatch> colBatches;
    for (const char* p : paths) {
        if (loadCastleFKMesh(p, colBatches, false) && !colBatches.empty()) {
            glm::vec3 mn(1e9f), mx(-1e9f);
            for (const auto& bt : colBatches) {
                for (const auto& v : bt.mesh.vertices) { mn = glm::min(mn, v.pos); mx = glm::max(mx, v.pos); }
            }
            if (mn.x < mx.x) { gCastleMin = mn; gCastleMax = mx; }
            gCastleCol.build(colBatches);
            gCastleColLoaded = true;
            std::printf("[FKMC] Loaded collision '%s' (%zu batches)\n", p, colBatches.size());
            return;
        }
    }
}

float querySurfaceY(const GameState& s, float x, float z, float refY, float maxStepUp = 0.85f) {
    if (gCastleColLoaded) return gCastleCol.surfaceHeightAt(x, z, refY, maxStepUp);
    return s.world.surfaceHeightAt(x, z);
}

void detectBlenderZone(float x, float z, float y, std::string& outName, ZoneType& outType, bool& outOutdoor, bool& outDark) {
    float bx = x, by = -z; outDark = false;
    if (bx >= 19.0f && by >= 19.0f) { outName = "Cmentarz Rodu von Frankenstein"; outType = ZoneType::Graveyard; outOutdoor = true; }
    else if (bx >= -31.5f && bx <= 3.5f && by >= 17.5f && by <= 50.0f) {
        outName = (y >= 15.0f) ? "Laboratorium Glowne (Strych F4)" : (y >= 10.2f ? "Laboratorium Glowne (Poddasze F3)" : (y >= 5.8f ? "Laboratorium Glowne (Pietro F2)" : "Laboratorium Glowne (Parter F1)"));
        outType = ZoneType::TowerLab; outOutdoor = false;
    } else if (glm::distance(glm::vec2(bx, by), glm::vec2(15.5f, 13.5f)) <= 7.2f) {
        outName = (y >= 16.5f) ? "Wieza Piorunow (Dzwonnica)" : (y >= 10.2f ? "Wieza Piorunow (Most B)" : (y >= 4.6f ? "Wieza Piorunow (Most C)" : "Wieza Piorunow (Parter)"));
        outType = ZoneType::TowerLab; outOutdoor = false;
    } else if (bx >= 2.0f && bx <= 13.5f && by >= 14.0f && by <= 28.0f && y >= 1.8f) {
        outName = (y >= 9.0f) ? "Most B (Skybridge na Poddasze)" : "Most B (Dolny)"; outType = ZoneType::TowerLab; outOutdoor = true;
    } else if (bx >= 20.5f && bx <= 26.5f && by >= 10.5f && by <= 16.5f && y >= 4.5f) {
        outName = "Most C (Wieza - East Wing)"; outType = ZoneType::Castle; outOutdoor = true;
    } else if (bx >= -33.0f && bx <= -25.5f && by >= -20.5f && by <= -15.5f && y >= 8.0f) {
        outName = "Most A (Baszta 21 - Poddasze)"; outType = ZoneType::Castle; outOutdoor = true;
    } else if (glm::distance(glm::vec2(bx, by), glm::vec2(-36.2f, -18.0f)) <= 5.0f) {
        outName = (y >= 8.0f) ? "Baszta 21 (Pietro Mostu A)" : "Baszta 21 (Parter)"; outType = ZoneType::Castle; outOutdoor = false;
    } else if (bx >= -26.2f && bx <= -10.8f && by >= -21.8f && by <= 7.2f) {
        outName = (y >= 8.0f) ? "Wielka Sala (Poddasze)" : "Wielka Sala (Great Hall)"; outType = ZoneType::Castle; outOutdoor = false;
    } else if (bx >= -11.0f && bx <= 6.2f && by >= -17.2f && by <= 7.2f) {
        outName = (y >= 9.0f) ? "Banqueting Hall (Poddasze)" : (y >= 4.4f ? "Banqueting Hall (Pietro)" : "Banqueting Hall"); outType = ZoneType::Castle; outOutdoor = false;
    } else if (bx >= -55.0f && bx <= -26.0f && by >= -14.2f && by <= 14.2f) {
        if (bx <= -44.0f && by >= 3.8f && y >= 10.0f) { outName = "Wieza CO 16 (West Wing)"; outType = ZoneType::Castle; }
        else if (by >= 2.5f) { outName = (y >= 4.4f) ? "West Wing (Skryptorium F2)" : "Krypta Rodzinna"; outType = ZoneType::Crypt; outDark = (y < 4.4f); }
        else { outName = (y >= 4.4f) ? "West Wing (Pietro F2)" : "West Wing / Lochy"; outType = ZoneType::Crypt; outDark = (y < 4.4f); }
        outOutdoor = false;
    } else if (bx >= 25.8f && bx <= 48.5f && by >= -15.2f && by <= 17.8f) {
        outName = (bx >= 37.5f && by <= 2.0f && y < 4.5f) ? "Prosektorium" : (y >= 9.4f ? "East Wing (Poddasze F3)" : (y >= 4.4f ? "East Wing (Kwatery F2)" : "East Wing (Biblioteka / Apteka)"));
        outType = ZoneType::Castle; outOutdoor = false;
    } else if (bx >= 4.0f && bx <= 34.0f && by >= -26.0f && by <= 2.0f) {
        outName = "Dziedziniec (Courtyard)"; outType = ZoneType::Graveyard; outOutdoor = true;
    } else if (bx >= 7.0f && bx <= 44.0f && by <= -19.0f) {
        outName = (y >= 3.6f) ? "South Wing (Koszary F2)" : "South Wing & Watchtowers"; outType = ZoneType::Castle; outOutdoor = false;
    } else if (bx <= -24.0f && by >= 18.0f) { outName = "Obejscie / Podzamcze"; outType = ZoneType::Graveyard; outOutdoor = true; }
    else if (bx <= -38.0f && by <= -24.0f) { outName = "Stajnie (Stables)"; outType = ZoneType::Graveyard; outOutdoor = true; }
    else if (bx >= -42.0f && bx <= 10.0f && by <= -18.0f) { outName = "Forecastle & Gatehouse"; outType = ZoneType::Graveyard; outOutdoor = true; }
    else { outName = "Castle Frankenstein Grounds"; outType = ZoneType::Graveyard; outOutdoor = true; }
}

void setupBlenderGameplayWorld(WorldData& w) {
    w.doors.clear(); w.pickups.clear(); w.enemySpawns.clear(); w.prisoners.clear();
    w.props.clear(); w.sanctuaryPositions.clear();
    w.playerStartPos = glm::vec3(-18.5f, 0.0f, 31.5f);
    w.slabPos        = glm::vec3(-14.0f, 2.6f, -32.6f);
    w.switchPos      = glm::vec3(-12.0f, 2.6f, -20.0f);
    w.towerCenter    = glm::vec3( 15.5f, 0.0f, -13.5f);
    w.towerRadius    = 6.7f;

    auto door = [&](float x, float y, float z, bool horiz, DoorState st, KeyColor kc) {
        WorldDoor d{}; d.pos = glm::vec3(x, y, z); d.isHorizontal = horiz;
        d.yaw = horiz ? 0.0f : glm::half_pi<float>(); d.state = st; d.lockColor = kc;
        w.doors.push_back(d);
    };
    door(-26.0f, 0.0f,   0.0f, false, DoorState::Locked,  KeyColor::Amber);
    door( 31.5f, 0.0f,  -1.0f, true,  DoorState::Locked,  KeyColor::Emerald);
    door(-40.5f, 0.0f,   2.6f, true,  DoorState::Locked,  KeyColor::Sapphire);
    door(-40.5f, 0.0f,  -3.0f, true,  DoorState::Locked,  KeyColor::Iron);
    door(  3.0f, 2.6f, -26.0f, false, DoorState::Locked,  KeyColor::Amethyst);
    door(-14.0f, 2.6f, -28.5f, true,  DoorState::Locked,  KeyColor::Gold);
    door( 37.5f, 0.0f,   7.0f, false, DoorState::Cracked, KeyColor::None);

    auto pk = [&](ItemType it, float x, float y, float z) { w.pickups.push_back({ it, glm::vec3(x, y, z), false, false }); };
    pk(ItemType::Spade,       -49.0f, 0.0f,  31.0f);
    pk(ItemType::Pickaxe,     -42.0f, 0.0f, -34.0f);
    pk(ItemType::Fuse,        -14.0f, 2.6f, -24.5f);
    pk(ItemType::KeyAmber,     -3.0f, 0.0f,   4.0f);
    pk(ItemType::KeyEmerald,   20.0f, 0.0f,  26.0f);
    pk(ItemType::KeySapphire,  31.0f, 0.0f,   7.5f);
    pk(ItemType::KeyRuby,     -41.0f, 0.0f,   8.0f);
    pk(ItemType::KeyAmethyst, -40.0f, 0.0f,  -8.0f);
    pk(ItemType::KeyGold,      15.5f, 0.0f, -10.5f);
    pk(ItemType::OrganHeart,  -49.0f, 0.0f,   8.0f);
    pk(ItemType::OrganBrain,  -24.0f, 2.6f, -33.0f);
    pk(ItemType::OrganLungs,   42.5f, 0.0f,   7.0f);
    pk(ItemType::OrganLiver,   31.5f, 0.0f,  -3.5f);
    pk(ItemType::Elixir,       17.5f, 0.0f,  15.5f);
    pk(ItemType::Elixir,      -24.0f, 0.0f,  26.0f);

    auto grave = [&](float x, float z, ItemType loot) {
        PropInstance p{}; p.type = PropType::GraveMound; p.pos = glm::vec3(x, 1.8f, z);
        p.isMarkedGrave = true; p.graveLoot = loot; p.collides = false; w.props.push_back(p);
    };
    grave(36.0f, -32.0f, ItemType::OrganKidneys);
    grave(49.0f, -42.0f, ItemType::KeyIron);
    grave(31.0f, -48.0f, ItemType::Elixir);

    w.props.push_back({ PropType::OperatingSlab, w.slabPos, 0.0f, glm::vec3(1.0f), true, 1.15f });
    w.props.push_back({ PropType::SwitchConsole, w.switchPos, 0.5f, glm::vec3(1.0f), true, 0.72f });
    const glm::vec3 cp[3] = { glm::vec3(-18.2f, 2.6f, -36.2f), glm::vec3(-14.0f, 2.6f, -37.2f), glm::vec3(-9.8f, 2.6f, -36.2f) };
    for (int i = 0; i < 3; ++i) { PropInstance c{ PropType::TeslaCoil, cp[i], 0.0f, glm::vec3(1.0f), true, 0.72f }; c.dialIndex = i; w.props.push_back(c); }

    w.prisoners.push_back({ true, glm::vec3(-32.0f, 0.0f,  8.0f), false, ItemType::Elixir, "Szukaj kluczow w Banqueting, South i East Wing!" });
    w.prisoners.push_back({ true, glm::vec3(-32.0f, 0.0f, -8.0f), false, ItemType::Elixir, "Klucz Amethyst otwiera Most B do Labu!" });
    w.prisoners.push_back({ true, glm::vec3( 26.0f, 0.0f, 24.0f), false, ItemType::Elixir, "W Labie: 5 organow, bezpiecznik, cewki II-III-I!" });

    auto sk = [&](glm::vec3 a, glm::vec3 b) { w.enemySpawns.push_back({ EnemyType::Skeleton, 0.5f * (a + b), a, b }); };
    auto gh = [&](glm::vec3 p, glm::vec3 o) { w.enemySpawns.push_back({ EnemyType::Ghost, p, p - o, p + o }); };
    auto gu = [&](glm::vec3 p)              { w.enemySpawns.push_back({ EnemyType::Ghoul, p, p, p }); };
    sk(glm::vec3(-25.0f, 0.0f, 28.0f), glm::vec3(-12.0f, 0.0f, 28.0f));
    sk(glm::vec3(-18.5f, 0.0f, 14.0f), glm::vec3(-18.5f, 0.0f,  0.0f));
    sk(glm::vec3( 12.0f, 0.0f, 12.5f), glm::vec3( 24.0f, 0.0f, 12.5f));
    sk(glm::vec3( 28.0f, 1.8f,-28.0f), glm::vec3( 48.0f, 1.8f,-28.0f));
    sk(glm::vec3(-24.0f, 2.6f,-23.0f), glm::vec3(-12.0f, 2.6f,-23.0f));
    gh(glm::vec3( 33.0f, 1.8f,-32.0f), glm::vec3(4.0f, 0.0f, 0.0f));
    gh(glm::vec3( 52.0f, 1.8f,-42.0f), glm::vec3(0.0f, 0.0f, 4.5f));
    gh(glm::vec3(-40.0f, 0.0f, -8.0f), glm::vec3(3.5f, 0.0f, 0.0f));
    gh(glm::vec3( 31.0f, 0.0f,  8.0f), glm::vec3(2.5f, 0.0f, 0.0f));
    gh(glm::vec3(-24.0f, 2.6f,-34.0f), glm::vec3(0.0f, 0.0f, 3.0f));
    gu(glm::vec3(-41.0f, 0.0f,  8.0f));
    gu(glm::vec3( 42.0f, 0.0f,  4.0f));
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
        if (pos.x >= fl.minX + 0.1f && pos.x <= fl.maxX - 0.1f && pos.z >= fl.minZ + 0.1f && pos.z <= fl.maxZ - 0.1f) { inGap = true; break; }
    }
    if (!inGap) return false;
    for (const auto& pr : s.world.props) {
        if (pr.type == PropType::CrumblePillar && pr.crumbleState != 2 &&
            glm::distance(glm::vec2(pos.x, pos.z), glm::vec2(pr.pos.x, pr.pos.z)) < 1.08f) {
            onSafePillar = true; return false;
        }
    }
    return true;
}

void GameLogic::spawnWorldEntities(GameState& s) {
    s.enemies.clear();
    for (size_t i = 0; i < s.world.enemySpawns.size(); ++i) {
        const EnemySpawn& sp = s.world.enemySpawns[i];
        EnemyEntity e{};
        e.type = sp.type; e.pos = sp.pos; e.homePos = sp.pos;
        e.patrolA = sp.patrolA; e.patrolB = sp.patrolB;
        e.animPhase = static_cast<float>(i) * 1.73f; e.goingToB = true; e.hp = 3;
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
    s.coilLevels = { 1, 1, 2 }; s.cameraZoomMul = 1.0f;
    s.bpm = BPM_BASE; s.ecgPhase = 0.0f; s.heartbeatPulse = 0.0f; s.ecgHistory.fill(0.0f);
    s.ecgWriteIdx = 0; s.ecgSampleAccum = 0.0f; s.inSanctuary = false; s.invulnTimer = 0.0f;
    s.stormTimer = 5.5f; s.lightningFlash = 0.0f; s.victoryTimer = 0.0f; s.gameOverFade = 0.0f;
    s.stepCount = 0; s.prisonersFreed = 0; s.toastTimer = 0.0f; s.toastText.clear(); s.actionPrompt.clear();
    s.showAutomap = false; s.hasMoveTarget = false;

    if (gCastleColLoaded) {
        setupBlenderGameplayWorld(s.world);
        s.hasLamp = true;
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
    s.playerVel = glm::vec3(0.0f); s.walkWeight = 0.0f; s.moveLean = 0.0f; s.turnRate = 0.0f; s.breathPhase = 0.0f;
    s.playerAnim = PlayerAnim::Idle; s.playerAnimTimer = 0.0f; s.playerAnimDuration = 0.50f;
    s.swingImpactDone = false; s.combatReady = false; s.bashTargetIdx = -1; s.digTargetPropIdx = -1;
    s.cameraShakeTimer = s.cameraShakeAmp = s.bonkTimer = s.slashTimer = 0.0f; s.bonkText.clear();
    s.roomTransitionFade = 0.0f;
    s.lampWorldPos = s.playerPos + glm::vec3(0.0f, 1.32f + s.playerBaseY, 0.0f);

    s.particles.clear(); s.particles.reserve(MAX_PARTICLES);
    s.particleGPUVerts.reserve(MAX_PARTICLES); s.lightningVerts.reserve(MAX_LIGHTNING_VERTS);
    spawnWorldEntities(s);

    s.currentZoneIdx = -1;
    updateZoneTracking(s);
    updateObjective(s);
}

void GameLogic::restart(GameState& s) {
    init(s); s.phase = GamePhase::Playing;
    pushToast(s, "WASD/Click: Ruch | O + mysz: Obrot | E: Akcja | SPACE: Skok | F2: Warp");
}

void GameLogic::updateZoneTracking(GameState& s) {
    if (gCastleColLoaded) {
        std::string zName; ZoneType zType = ZoneType::Graveyard; bool zOut = true, zDark = false;
        detectBlenderZone(s.playerPos.x, s.playerPos.z, s.playerBaseY, zName, zType, zOut, zDark);
        if (zName != s.currentZoneName) {
            s.currentZoneName = zName; s.currentZoneType = zType;
            s.currentOutdoor = zOut; s.currentDark = zDark;
            s.roomBannerTimer = 2.2f; s.stepCount++; updateObjective(s);
        }
        return;
    }
    int zi = s.world.findZoneAt(s.playerPos.x, s.playerPos.z);
    if (zi != s.currentZoneIdx) {
        s.currentZoneIdx = zi;
        if (WorldZone* wz = s.world.getZoneMut(zi)) {
            if (!wz->visited) { wz->visited = true; s.stepCount++; }
            s.currentZoneName = wz->name; s.currentZoneType = wz->zone; s.currentOutdoor = wz->outdoor; s.currentDark = wz->dark;
            s.roomBannerTimer = 2.6f;
        } else {
            s.currentZoneName = "Castle Grounds"; s.currentZoneType = ZoneType::Graveyard; s.currentOutdoor = true; s.currentDark = false;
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
        for (const auto& d : s.world.doors) {
            if (d.state == DoorState::Open || std::abs(queryY - d.pos.y) > 1.6f) continue;
            float hx = (d.isHorizontal ? DOOR_HALF_W : 0.35f) + radius;
            float hz = (d.isHorizontal ? 0.35f : DOOR_HALF_W) + radius;
            float dx = pos.x - d.pos.x, dz = pos.z - d.pos.z;
            if (std::abs(dx) < hx && std::abs(dz) < hz) {
                if ((hx - std::abs(dx)) < (hz - std::abs(dz))) pos.x = d.pos.x + ((dx >= 0.0f) ? hx : -hx);
                else pos.z = d.pos.z + ((dz >= 0.0f) ? hz : -hz);
            }
        }
        return;
    }

    (void)airborne;
    pos.x = glm::clamp(pos.x, WORLD_MIN_X + 1.0f + radius, WORLD_MAX_X - 1.0f - radius);
    pos.z = glm::clamp(pos.z, WORLD_MIN_Z + 1.0f + radius, WORLD_MAX_Z - 1.0f - radius);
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
}

void GameLogic::updateCrumblePillars(GameState& s, float dt) {
    if (gCastleColLoaded) return;
    for (auto& pr : s.world.props) {
        if (pr.type != PropType::CrumblePillar) continue;
        if (pr.crumbleState == 0 && s.playerGrounded && glm::distance(glm::vec2(s.playerPos.x, s.playerPos.z), glm::vec2(pr.pos.x, pr.pos.z)) < 1.05f) {
            pr.crumbleState = 1; pr.crumbleTimer = 1.15f;
        } else if (pr.crumbleState == 1) {
            pr.crumbleTimer -= dt;
            if (pr.crumbleTimer <= 0.0f) { pr.crumbleState = 2; pr.crumbleTimer = 3.2f; }
        } else if (pr.crumbleState == 2) {
            pr.crumbleTimer -= dt;
            if (pr.crumbleTimer <= 0.0f) { pr.crumbleState = 0; pr.crumbleTimer = 0.0f; }
        }
    }
}

void GameLogic::updateMovement(GameState& s, const InputState& in, float dt) {
    if (in.jumpPressed && s.playerGrounded) {
        s.playerJumpVel = 6.9f; s.playerGrounded = false; s.landSquashTimer = 0.0f;
        spawnBurst(s, s.playerPos + glm::vec3(0.0f, s.playerBaseY + 0.05f, 0.0f), glm::vec4(0.58f, 0.56f, 0.50f, 0.55f), 6, 2, 1.1f);
    }
    if (!s.playerGrounded) {
        s.playerJumpY += s.playerJumpVel * dt; s.playerJumpVel -= 24.0f * dt;
        if (s.playerJumpY <= 0.0f) {
            s.playerJumpY = 0.0f; s.playerJumpVel = 0.0f; s.playerGrounded = true; s.landSquashTimer = 0.18f;
            resolveCollisions(s, s.playerPos, 0.36f, false);
        }
    }

    glm::vec3 move(0.0f);
    if (in.up) move.z -= 1.0f; if (in.down) move.z += 1.0f;
    if (in.right) move.x += 1.0f; if (in.left) move.x -= 1.0f;
    bool hasKeyMove = (glm::length(move) > 0.01f);
    if (hasKeyMove) s.hasMoveTarget = false;
    else if (in.clickMoveActive) { s.moveTarget = in.clickWorldPos; s.hasMoveTarget = true; }

    bool hasMove = hasKeyMove;
    if (!hasKeyMove && s.hasMoveTarget) {
        glm::vec3 toTgt = s.moveTarget - s.playerPos; toTgt.y = 0.0f;
        float dist = glm::length(toTgt);
        if (dist > 0.32f) { move = toTgt / dist; hasMove = true; } else s.hasMoveTarget = false;
    }

    float speedMul = (s.playerAnim == PlayerAnim::Pickup) ? 0.38f : ((s.playerAnim == PlayerAnim::Swing || s.playerAnim == PlayerAnim::Bash) ? 0.52f : 1.0f);
    if (!s.playerGrounded) speedMul = 1.25f;
    float baseSpeed = gCastleColLoaded ? 7.6f : 5.8f;
    glm::vec3 targetVel = hasMove ? (glm::normalize(move) * (baseSpeed * speedMul)) : glm::vec3(0.0f);
    glm::vec3 prevVel = s.playerVel;
    s.playerVel = glm::mix(s.playerVel, targetVel, 1.0f - std::exp(-(hasMove ? 14.5f : 11.5f) * dt));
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

    float probeY = querySurfaceY(s, s.playerPos.x, s.playerPos.z, s.playerBaseY, 0.85f);
    if (std::abs(probeY - s.playerBaseY) > 0.65f && s.playerGrounded) {
        glm::vec3 tryX(s.playerPos.x, 0.0f, beforePos.z), tryZ(beforePos.x, 0.0f, s.playerPos.z);
        float yX = querySurfaceY(s, tryX.x, tryX.z, s.playerBaseY, 0.85f);
        float yZ = querySurfaceY(s, tryZ.x, tryZ.z, s.playerBaseY, 0.85f);
        if (std::abs(yX - s.playerBaseY) <= 0.65f) { s.playerPos = tryX; probeY = yX; }
        else if (std::abs(yZ - s.playerBaseY) <= 0.65f) { s.playerPos = tryZ; probeY = yZ; }
        else { s.playerPos = beforePos; probeY = s.playerBaseY; }
    }
    s.playerBaseY += (probeY - s.playerBaseY) * std::min(1.0f, dt * 16.0f);

    glm::vec3 actualDisp = s.playerPos - beforePos; actualDisp.y = 0.0f;
    float actualSpeedNorm = glm::clamp(glm::length(actualDisp) / std::max(dt * baseSpeed, 0.001f), 0.0f, 1.0f);
    s.playerMoving = (actualSpeedNorm > 0.08f);
    s.walkWeight = glm::mix(s.walkWeight, actualSpeedNorm, 1.0f - std::exp(-(actualSpeedNorm > s.walkWeight ? 14.0f : 10.0f) * dt));
    if (s.walkWeight > 0.005f) s.playerWalkPhase += dt * (4.0f + 9.0f * actualSpeedNorm);
    glm::vec3 fwd(std::sin(s.playerYaw), 0.0f, std::cos(s.playerYaw));
    float fwdAccel = glm::dot((s.playerVel - prevVel) / std::max(dt, 0.001f), fwd);
    s.moveLean = glm::mix(s.moveLean, glm::clamp(actualSpeedNorm * 0.075f + fwdAccel * 0.0028f, -0.07f, 0.13f), 1.0f - std::exp(-10.0f * dt));
}

void GameLogic::updateAutoPickup(GameState& s) {
    for (auto& pk : s.world.pickups) {
        if (pk.collected) continue;
        if (glm::distance(glm::vec2(s.playerPos.x, s.playerPos.z), glm::vec2(pk.pos.x, pk.pos.z)) < 1.45f &&
            std::abs(s.playerBaseY - pk.pos.y) < 1.8f) {
            bool dup = (pk.item == ItemType::Spade && s.hasSpade) || (pk.item == ItemType::Pickaxe && s.hasPickaxe) ||
                       (pk.item == ItemType::Lamp && s.hasLamp) || (pk.item == ItemType::Fuse && s.hasFuse);
            if (dup) continue;
            pk.collected = true; addItem(s, pk.item);
            startAnim(s, PlayerAnim::Pickup, 0.46f, pk.item);
            s.emitAudio(AudioEventType::Pickup, 1.0f, 0.0f);
            spawnBurst(s, pk.pos + glm::vec3(0.0f, 0.35f, 0.0f),
                       isOrganItem(pk.item) ? glm::vec4(0.42f, 1.0f, 0.72f, 0.95f) : glm::vec4(1.0f, 0.86f, 0.42f, 0.95f), 18, 3, 1.8f);
            if (isOrganItem(pk.item)) { pushToast(s, std::string("Organ: ") + itemName(pk.item) + " (" + std::to_string(organCount(s)) + "/5)!"); s.bpm = std::max(BPM_BASE, s.bpm - 12.0f); }
            else pushToast(s, std::string("Zebrano: ") + itemName(pk.item));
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
        s.slashTimer = 0.28f; s.slashCenter = s.playerPos + fwd * 1.1f + glm::vec3(0.0f, 1.25f + s.playerBaseY, 0.0f);
        bool isHeavy = (s.animItem == ItemType::Spade || s.animItem == ItemType::Pickaxe);
        for (size_t i = 0; i < s.enemies.size(); ) {
            EnemyEntity& e = s.enemies[i];
            float dist = glm::distance(glm::vec2(e.pos.x, e.pos.z), glm::vec2(s.playerPos.x, s.playerPos.z));
            if (dist < 2.85f && std::abs(s.playerBaseY - e.pos.y) < 1.8f) {
                glm::vec3 d = e.pos - s.playerPos; d.y = 0.0f;
                glm::vec3 push = (dist > 0.01f) ? glm::normalize(d) : fwd;
                e.pos += push * (isHeavy ? 1.5f : 0.95f);
                if (e.type != EnemyType::Ghost) resolveCollisions(s, e.pos, 0.38f, false);
                e.hitReactTimer = 0.9f; e.hitReactYaw = std::atan2(-push.x, -push.z); e.stunTimer = isHeavy ? 1.65f : 0.95f;
                if (isHeavy) e.hp--;
                s.cameraShakeTimer = 0.14f; s.cameraShakeAmp = isHeavy ? 0.22f : 0.12f;
                s.bonkWorldPos = e.pos + glm::vec3(0.0f, 1.85f, 0.0f); s.bonkTimer = 0.72f;
                if (e.hp <= 0) {
                    s.bonkText = (e.type == EnemyType::Ghost) ? "BANISHED!" : "SMASHED!";
                    s.emitAudio(AudioEventType::EnemyKill, 1.0f, 0.0f);
                    s.enemies.erase(s.enemies.begin() + static_cast<std::ptrdiff_t>(i)); continue;
                } else { s.bonkText = isHeavy ? "BONK!" : "THWACK!"; s.emitAudio(AudioEventType::EnemyHit, 1.0f, 0.0f); }
            }
            ++i;
        }
    }
    if (s.playerAnim == PlayerAnim::Swing && !s.swingImpactDone && progress >= 0.45f) {
        s.swingImpactDone = true;
        if (s.digTargetPropIdx >= 0 && s.digTargetPropIdx < static_cast<int>(s.world.props.size())) {
            PropInstance& pr = s.world.props[s.digTargetPropIdx];
            if (pr.type == PropType::GraveMound && pr.isMarkedGrave && !pr.dug) {
                pr.digProgress = std::min(1.0f, pr.digProgress + 0.34f);
                if (pr.digProgress >= 0.99f) {
                    pr.dug = true; pr.digProgress = 1.0f;
                    if (pr.graveLoot != ItemType::None) { addItem(s, pr.graveLoot); s.emitAudio(AudioEventType::Pickup, 1.0f); pushToast(s, std::string("Wykopano: ") + itemName(pr.graveLoot) + "!"); }
                    updateObjective(s);
                } else pushToast(s, "Kopanie (" + std::to_string(int(std::round(pr.digProgress * 3.0f))) + "/3) [E]", 1.5f);
            }
            s.digTargetPropIdx = -1;
        }
    }
    if (s.playerAnimTimer <= 0.0f) { s.bashTargetIdx = -1; s.digTargetPropIdx = -1; s.playerAnim = s.playerMoving ? PlayerAnim::Walk : PlayerAnim::Idle; }
}

void GameLogic::updatePrompt(GameState& s) {
    s.actionPrompt.clear();
    const glm::vec3 pp = s.playerPos;
    if (!s.inSanctuary) for (const auto& e : s.enemies) {
        if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(e.pos.x, e.pos.z)) < 2.85f && std::abs(s.playerBaseY - e.pos.y) < 1.8f) {
            ItemType held = activeHeldItem(s);
            s.actionPrompt = (held == ItemType::Spade || held == ItemType::Pickaxe) ? (std::string("[E] Uderz (") + itemName(held) + ")!") : "[E] Odepchnij wroga!"; return;
        }
    }
    for (const auto& d : s.world.doors) {
        if ((d.state == DoorState::Locked || d.state == DoorState::Cracked) &&
            glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(d.pos.x, d.pos.z)) < 2.8f && std::abs(s.playerBaseY - d.pos.y) < 1.8f) {
            if (d.state == DoorState::Locked) {
                ItemType needed = keyColorToItem(d.lockColor);
                s.actionPrompt = hasItem(s, needed) ? (std::string("[E] Otworz (") + itemName(needed) + ")") : (std::string("Zamkniete - znajdz ") + itemName(needed));
            } else s.actionPrompt = s.hasPickaxe ? "[E] Rozbij peknieta sciane (Kilof)" : "Peknieta sciana - znajdz Kilof (Obejscie)";
            return;
        }
    }
    bool inLab = gCastleColLoaded ? (pp.x >= -31.5f && pp.x <= 3.5f && pp.z <= -17.5f && s.playerBaseY >= 1.8f)
                                  : (pp.x >= -12.5f && pp.x <= 10.5f && pp.z >= -36.5f && pp.z <= -17.5f);
    if (inLab) {
        for (const auto& pr : s.world.props) {
            if (pr.type == PropType::TeslaCoil && pr.dialIndex >= 0 && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(pr.pos.x, pr.pos.z)) < 2.8f) {
                s.actionPrompt = std::string("[E] Cewka ") + char('A' + pr.dialIndex) + " (" + romanNum(s.coilLevels[pr.dialIndex]) + ", Cel: II-III-I)"; return;
            }
        }
        if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(s.world.slabPos.x, s.world.slabPos.z)) < 3.0f) {
            s.actionPrompt = (!s.organsPlaced) ? ((organCount(s) == 5) ? "[E] Zamontuj 5 organow!" : ("Brakuje organow: " + std::to_string(5 - organCount(s)))) : "Organy gotowe!"; return;
        }
        if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(s.world.switchPos.x, s.world.switchPos.z)) < 2.8f) {
            s.actionPrompt = !s.fusePlaced ? (s.hasFuse ? "[E] Wloz bezpiecznik!" : "Brak bezpiecznika") : (!s.organsPlaced ? "Najpierw 5 organow!" : (!s.puzzleSolved ? "Ustaw cewki II-III-I!" : "[E] POCIAGNIJ DZWIGNIE!")); return;
        }
    }
    for (const auto& pr : s.world.props) {
        if (pr.type == PropType::GraveMound && !pr.dug && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(pr.pos.x, pr.pos.z)) < 2.6f && std::abs(s.playerBaseY - pr.pos.y) < 1.8f) {
            s.actionPrompt = s.hasSpade ? ("[E] Kop grob (" + std::to_string(int(std::round(pr.digProgress * 3.0f))) + "/3)") : "Oznaczony grob - znajdz Lopate (Stajnie)"; return;
        }
    }
    for (const auto& p : s.world.prisoners) {
        if (p.present && !p.freed && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(p.pos.x, p.pos.z)) < 2.8f && std::abs(s.playerBaseY - p.pos.y) < 1.8f) {
            s.actionPrompt = "[E] Porozmawiaj z wiezniem"; return;
        }
    }
    if (activeHeldItem(s) == ItemType::Elixir && s.bpm > BPM_BASE + 15.0f) s.actionPrompt = "[E] Wypij Eliksir (-75 BPM)";
}

void GameLogic::updateObjective(GameState& s) {
    int oc = organCount(s);
    if (!s.hasSpade) s.objectiveText = "Lopata w Stajniach (SW) | Organy " + std::to_string(oc) + "/5 | O+mysz: obrot | F2: warp";
    else if (!s.hasPickaxe) s.objectiveText = "Kilof w Obejsciu (NW) | Organy " + std::to_string(oc) + "/5 | O+mysz: obrot | F2: warp";
    else s.objectiveText = "Organy " + std::to_string(oc) + "/5 | Bezpiecznik: " + (s.hasFuse ? "OK" : "Lab F1") + " | Cewki: II-III-I | O+mysz: obrot";
}

void GameLogic::handleInteract(GameState& s) {
    if (s.playerAnimTimer > s.playerAnimDuration * 0.45f) return;
    const glm::vec3 pp = s.playerPos; ItemType held = activeHeldItem(s);
    if (!s.inSanctuary) {
        int best = -1; float bd = 2.85f;
        for (size_t i = 0; i < s.enemies.size(); ++i) {
            if (std::abs(s.playerBaseY - s.enemies[i].pos.y) >= 1.8f) continue;
            float d = glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(s.enemies[i].pos.x, s.enemies[i].pos.z));
            if (d < bd) { bd = d; best = static_cast<int>(i); }
        }
        if (best >= 0) {
            glm::vec3 toE = s.enemies[best].pos - pp; s.playerYaw = std::atan2(toE.x, toE.z); s.targetYaw = s.playerYaw;
            s.bashTargetIdx = best; startAnim(s, PlayerAnim::Bash, 0.52f, held); return;
        }
    }
    for (auto& di : s.world.doors) {
        if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(di.pos.x, di.pos.z)) >= 2.85f || std::abs(s.playerBaseY - di.pos.y) >= 1.8f) continue;
        if (di.state == DoorState::Locked) {
            ItemType needed = keyColorToItem(di.lockColor);
            if (hasItem(s, needed)) {
                startAnim(s, PlayerAnim::Unlock, 0.48f, needed); consumeItem(s, needed); di.state = DoorState::Open;
                s.emitAudio(AudioEventType::DoorUnlock, 1.0f, 0.0f); pushToast(s, std::string("Otwarto drzwi: ") + itemName(needed)); updateObjective(s); return;
            }
            pushToast(s, std::string("Zamkniete! Potrzebny: ") + itemName(needed)); return;
        }
        if (di.state == DoorState::Cracked) {
            if (s.hasPickaxe) {
                startAnim(s, PlayerAnim::Bash, 0.52f, ItemType::Pickaxe); di.state = DoorState::Open;
                s.emitAudio(AudioEventType::PickaxeBreak, 1.0f, 0.0f); pushToast(s, "Rozbito peknieta sciane!"); return;
            }
            pushToast(s, "Potrzebny Kilof (Obejscie NW)!"); return;
        }
    }
    bool inLab = gCastleColLoaded ? (pp.x >= -31.5f && pp.x <= 3.5f && pp.z <= -17.5f && s.playerBaseY >= 1.8f)
                                  : (pp.x >= -12.5f && pp.x <= 10.5f && pp.z >= -36.5f && pp.z <= -17.5f);
    if (inLab) {
        for (const auto& pr : s.world.props) {
            if (pr.type == PropType::TeslaCoil && pr.dialIndex >= 0 && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(pr.pos.x, pr.pos.z)) < 2.8f) {
                int idx = pr.dialIndex; s.coilLevels[idx] = (s.coilLevels[idx] % 3) + 1;
                s.emitAudio(AudioEventType::DialClick, 1.0f);
                s.puzzleSolved = (s.coilLevels == puzzleTarget());
                pushToast(s, s.puzzleSolved ? "CEWKI ZESTROJONE (II-III-I)! Pociagnij dzwignie!" : (std::string("Cewka ") + char('A' + idx) + " -> " + romanNum(s.coilLevels[idx])), 2.2f);
                return;
            }
        }
        if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(s.world.slabPos.x, s.world.slabPos.z)) < 3.0f && !s.organsPlaced && organCount(s) == 5) {
            s.organsPlaced = true; s.emitAudio(AudioEventType::PuzzleSolved, 0.9f); pushToast(s, "Zamontowano 5 organow!"); return;
        }
        if (glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(s.world.switchPos.x, s.world.switchPos.z)) < 2.8f) {
            if (!s.fusePlaced && s.hasFuse) { s.fusePlaced = true; s.emitAudio(AudioEventType::CoilZap, 1.0f); pushToast(s, "Wlozono bezpiecznik Tesli!"); return; }
            if (s.organsPlaced && s.fusePlaced && s.puzzleSolved) { s.phase = GamePhase::Victory; s.victoryTimer = 0.0f; s.lightningFlash = 1.0f; s.emitAudio(AudioEventType::Thunder, 1.3f); return; }
        }
    }
    for (size_t i = 0; i < s.world.props.size(); ++i) {
        const PropInstance& pr = s.world.props[i];
        if (pr.type == PropType::GraveMound && !pr.dug && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(pr.pos.x, pr.pos.z)) < 2.6f && std::abs(s.playerBaseY - pr.pos.y) < 1.8f) {
            if (s.hasSpade) { s.digTargetPropIdx = static_cast<int>(i); startAnim(s, PlayerAnim::Swing, 0.56f, ItemType::Spade); return; }
            pushToast(s, "Wez Lopate ze Stajni (SW)!"); return;
        }
    }
    for (auto& p : s.world.prisoners) {
        if (p.present && !p.freed && glm::distance(glm::vec2(pp.x, pp.z), glm::vec2(p.pos.x, p.pos.z)) < 2.8f && std::abs(s.playerBaseY - p.pos.y) < 1.8f) {
            p.freed = true; s.prisonersFreed++; addItem(s, p.rewardItem); s.emitAudio(AudioEventType::Pickup, 0.9f); pushToast(s, p.message, 5.0f); return;
        }
    }
    if (held == ItemType::Elixir) {
        startAnim(s, PlayerAnim::Drink, 0.52f, ItemType::Elixir); consumeItem(s, ItemType::Elixir);
        s.bpm = std::max(BPM_BASE, s.bpm - 75.0f); s.emitAudio(AudioEventType::CalmPotion, 1.0f); pushToast(s, "Wypito Eliksir!"); return;
    }
    startAnim(s, PlayerAnim::Swing, 0.48f, held);
}

void GameLogic::updateEnemies(GameState& s, float dt) {
    const bool calmSafe = s.inSanctuary;
    bool enemyNear = false; float maxThreat = 0.0f;
    for (auto& e : s.enemies) {
        if (glm::distance(glm::vec2(s.playerPos.x, s.playerPos.z), glm::vec2(e.pos.x, e.pos.z)) > 34.0f) continue;
        if (e.hitReactTimer > 0.0f) e.hitReactTimer = std::max(0.0f, e.hitReactTimer - dt);
        if (e.stunTimer > 0.0f) { e.stunTimer = std::max(0.0f, e.stunTimer - dt); continue; }
        e.animPhase += dt * (e.type == EnemyType::Ghost ? 2.6f : 5.5f);
        if (e.attackCooldown > 0.0f) e.attackCooldown -= dt;

        bool sameFloor = (std::abs(s.playerBaseY - e.pos.y) < 1.8f);
        glm::vec3 toP = s.playerPos - e.pos; toP.y = 0.0f; float dist = glm::length(toP);
        if (!calmSafe && sameFloor && dist < 3.6f) enemyNear = true;
        if (!calmSafe && sameFloor && dist < 6.0f) maxThreat = std::max(maxThreat, 1.0f - dist / 6.0f);
        if (!calmSafe && sameFloor && dist < 4.2f) s.bpm += (1.0f - dist / 4.2f) * (e.type == EnemyType::Ghoul ? 11.0f : 7.5f) * dt;

        if (e.type == EnemyType::Ghost) {
            glm::vec3 tgt = (dist < 5.5f && sameFloor && !calmSafe) ? s.playerPos : (e.goingToB ? e.patrolB : e.patrolA);
            glm::vec3 d = tgt - e.pos; d.y = 0.0f; float dl = glm::length(d);
            if (dl > 0.1f) { e.vel = glm::mix(e.vel, (d / dl) * 1.45f, 1.0f - std::exp(-6.0f * dt)); e.pos += e.vel * dt; e.yaw = std::atan2(e.vel.x, e.vel.z); }
            else if (dist >= 5.5f || !sameFloor) e.goingToB = !e.goingToB;
            e.pos.y = (gCastleColLoaded ? e.homePos.y : 0.0f) + 0.35f + 0.16f * std::sin(e.animPhase);
        } else if (e.type == EnemyType::Skeleton) {
            glm::vec3 tgt = (dist < 4.2f && sameFloor && !calmSafe) ? s.playerPos : (e.goingToB ? e.patrolB : e.patrolA);
            glm::vec3 d = tgt - e.pos; d.y = 0.0f; float dl = glm::length(d);
            if (dl > 0.15f) { e.pos += (d / dl) * 1.9f * dt; e.yaw = std::atan2(d.x, d.z); } else e.goingToB = !e.goingToB;
            e.pos.y = gCastleColLoaded ? querySurfaceY(s, e.pos.x, e.pos.z, e.homePos.y + 0.5f, 1.5f) : 0.0f;
            resolveCollisions(s, e.pos, 0.38f, false);
        } else {
            if (dist < 6.4f && sameFloor && !calmSafe && glm::distance(e.pos, e.homePos) < 9.0f) {
                glm::vec3 dir = (dist > 0.01f) ? (toP / dist) : glm::vec3(0, 0, 1); e.pos += dir * 2.25f * dt; e.yaw = std::atan2(dir.x, dir.z);
            } else {
                glm::vec3 hd = e.homePos - e.pos; hd.y = 0.0f;
                if (glm::length(hd) > 0.3f) { e.pos += glm::normalize(hd) * 1.2f * dt; e.yaw = std::atan2(hd.x, hd.z); }
            }
            e.pos.y = gCastleColLoaded ? querySurfaceY(s, e.pos.x, e.pos.z, e.homePos.y + 0.5f, 1.5f) : 0.0f;
            resolveCollisions(s, e.pos, 0.38f, false);
        }
        if (!calmSafe && sameFloor && s.playerJumpY < 0.45f && dist < 0.88f && s.invulnTimer <= 0.0f && e.attackCooldown <= 0.0f) {
            s.bpm += (e.type == EnemyType::Ghoul) ? 34.0f : (e.type == EnemyType::Skeleton ? 26.0f : 22.0f);
            s.invulnTimer = 1.15f; e.attackCooldown = 1.4f;
            glm::vec3 push = (dist > 0.01f) ? (toP / dist) : glm::vec3(0, 0, 1);
            s.playerPos += push * 0.95f; resolveCollisions(s, s.playerPos, 0.36f, false);
            s.emitAudio(AudioEventType::PlayerHurt, 1.0f, 0.0f); pushToast(s, "Wcisnij [E], aby uderzyc!");
        }
    }
    s.combatReady = enemyNear; s.ghostThreatLevel = maxThreat;
}

void GameLogic::updateHeartbeat(GameState& s, float dt) {
    s.inSanctuary = false;
    if (s.currentDark && !s.hasLamp) s.bpm += 2.6f * dt;
    else s.bpm = std::max(BPM_BASE, s.bpm - 1.4f * dt);
    if (s.bpm >= BPM_FATAL) { s.bpm = BPM_FATAL; s.phase = GamePhase::GameOver; s.gameOverFade = 0.0f; return; }
    s.breathPhase += dt * 2.4f;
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
    glm::vec3 prev = a, diff = b - a, perp = glm::normalize(glm::cross(diff, glm::vec3(0, 0, 1)));
    if (glm::length(perp) < 0.01f) perp = glm::vec3(1, 0, 0);
    for (int i = 1; i <= segments; ++i) {
        float t = float(i) / segments; glm::vec3 next = a + diff * t;
        if (i < segments) next += perp * ((randFloat(s) - 0.5f) * 2.0f * jitter);
        if (s.lightningVerts.size() + 2 <= MAX_LIGHTNING_VERTS) { s.lightningVerts.push_back({prev, color.a, color}); s.lightningVerts.push_back({next, color.a, color}); }
        prev = next;
    }
}

void GameLogic::updateStormAndVFX(GameState& s, float dt) {
    s.lightningVerts.clear();
    s.stormTimer -= dt;
    if (s.stormTimer <= 0.0f) { s.lightningFlash = 0.85f; s.emitAudio(AudioEventType::Thunder, 0.9f, 0.25f); s.stormTimer = 7.0f + randFloat(s) * 7.0f; }
    s.lightningFlash = std::max(0.0f, s.lightningFlash - dt * 3.2f);
    if (gCastleColLoaded && s.lightningFlash > 0.35f) addLightningBolt(s, glm::vec3(15.5f, 70.0f, -13.5f), glm::vec3(15.5f, 56.0f, -13.5f), glm::vec4(0.72f, 0.84f, 1.0f, 0.95f), 10, 1.4f);

    for (size_t i = 0; i < s.particles.size(); ) {
        Particle& p = s.particles[i]; p.life += dt; p.pos += p.vel * dt;
        if (p.life >= p.maxLife) { s.particles[i] = s.particles.back(); s.particles.pop_back(); continue; }
        ++i;
    }
    s.particleGPUVerts.clear();
    for (const auto& p : s.particles) {
        glm::vec4 col = p.color; col.a *= (1.0f - p.life / p.maxLife);
        s.particleGPUVerts.push_back({ p.pos, p.size, col, p.kind, 0, 0, 0 });
    }
}

void GameLogic::update(GameState& s, const InputState& in, float dt) {
    dt = std::min(dt, 0.10f); s.totalTime += dt;
    if (in.mapTogglePressed && s.phase == GamePhase::Playing) s.showAutomap = !s.showAutomap;
    if (in.debugWarpPressed) {
        static int warpIdx = 0;
        const glm::vec3 targets[7] = {
            glm::vec3(-18.5f, 0.0f, 31.5f), glm::vec3(-18.5f, 0.0f, 8.0f), glm::vec3(-29.0f, 9.6f, 18.0f),
            glm::vec3( 38.0f, 1.8f,-34.0f), glm::vec3( 15.5f, 0.0f,-13.5f), glm::vec3(-14.0f, 2.6f,-32.6f), glm::vec3(-14.0f, 11.4f,-33.5f)
        };
        const char* names[7] = { "Forecastle", "Wielka Sala", "Most A (9.6m)", "Cmentarz (1.8m)", "Wieza Piorunow", "Lab F1 (2.6m)", "Lab Poddasze F3 (11.4m)" };
        int i = warpIdx % 7; s.phase = GamePhase::Playing; s.hasMoveTarget = false;
        s.playerPos = glm::vec3(targets[i].x, 0.0f, targets[i].z);
        s.playerBaseY = querySurfaceY(s, targets[i].x, targets[i].z, targets[i].y + 0.5f, 2.0f);
        if (std::abs(s.playerBaseY - targets[i].y) > 2.5f) s.playerBaseY = targets[i].y;
        s.safeCheckpoint = s.playerPos; s.playerJumpY = s.playerJumpVel = 0.0f; s.playerGrounded = true;
        updateZoneTracking(s); pushToast(s, std::string("WARP: ") + names[i], 2.5f); warpIdx = (warpIdx + 1) % 7; return;
    }
    if (s.roomBannerTimer > 0.0f) s.roomBannerTimer = std::max(0.0f, s.roomBannerTimer - dt);
    if (s.toastTimer > 0.0f) s.toastTimer = std::max(0.0f, s.toastTimer - dt);
    if (s.invulnTimer > 0.0f) s.invulnTimer = std::max(0.0f, s.invulnTimer - dt);
    if (s.cameraShakeTimer > 0.0f) s.cameraShakeTimer = std::max(0.0f, s.cameraShakeTimer - dt);
    if (s.bonkTimer > 0.0f) s.bonkTimer = std::max(0.0f, s.bonkTimer - dt);
    if (s.slashTimer > 0.0f) s.slashTimer = std::max(0.0f, s.slashTimer - dt);
    if (s.landSquashTimer > 0.0f) s.landSquashTimer = std::max(0.0f, s.landSquashTimer - dt);
    if (s.phase == GamePhase::Title) { updateStormAndVFX(s, dt); if (in.startPressed || in.interactPressed) s.phase = GamePhase::Playing; return; }
    if (in.restartPressed && (s.phase == GamePhase::GameOver || s.phase == GamePhase::Victory || s.phase == GamePhase::Paused)) { restart(s); return; }
    if (s.phase == GamePhase::Playing && in.pausePressed) { s.phase = GamePhase::Paused; return; }
    if (s.phase == GamePhase::Paused) { if (in.pausePressed || in.startPressed) s.phase = GamePhase::Playing; return; }
    if (s.phase == GamePhase::GameOver) { s.gameOverFade = std::min(1.0f, s.gameOverFade + dt * 1.4f); updateStormAndVFX(s, dt); return; }
    if (s.phase == GamePhase::Victory) { s.victoryTimer += dt; updateStormAndVFX(s, dt); return; }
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
