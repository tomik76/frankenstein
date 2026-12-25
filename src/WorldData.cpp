#include "WorldData.h"

namespace fk {

glm::vec3 WorldData::doorPosition(Direction d) {
    switch (d) {
        case Direction::North: return glm::vec3(0.0f, 0.0f, ROOM_MIN_Z);
        case Direction::East:  return glm::vec3(ROOM_MAX_X, 0.0f, 0.0f);
        case Direction::South: return glm::vec3(0.0f, 0.0f, ROOM_MAX_Z);
        case Direction::West:  return glm::vec3(ROOM_MIN_X, 0.0f, 0.0f);
    }
    return glm::vec3(0.0f);
}

glm::vec3 WorldData::spawnPosForEntry(Direction fromDoor) {
    switch (fromDoor) {
        case Direction::North: return glm::vec3(0.0f, 0.0f, ROOM_MIN_Z + 1.45f);
        case Direction::South: return glm::vec3(0.0f, 0.0f, ROOM_MAX_Z - 1.45f);
        case Direction::East:  return glm::vec3(ROOM_MAX_X - 1.45f, 0.0f, 0.0f);
        case Direction::West:  return glm::vec3(ROOM_MIN_X + 1.45f, 0.0f, 0.0f);
    }
    return glm::vec3(0.0f);
}

void WorldData::connect(int a, Direction dirA, int b, DoorState state, KeyColor lock) {
    Direction dirB = oppositeDir(dirA);
    rooms[a].doors[static_cast<int>(dirA)] = { state, b, lock };
    rooms[b].doors[static_cast<int>(dirB)] = { state, a, lock };
}

void WorldData::build() {
    rooms = {};
    for (int gy = 0; gy < GRID_H; ++gy) {
        for (int gx = 0; gx < GRID_W; ++gx) {
            int id = roomId(gx, gy);
            RoomData& r = rooms[id];
            r.id = id; r.gx = gx; r.gy = gy;
            r.shape = RoomShape::Standard;
            r.minX = ROOM_MIN_X; r.maxX = ROOM_MAX_X;
            r.minZ = ROOM_MIN_Z; r.maxZ = ROOM_MAX_Z;
            r.towerRadius = 5.4f;
            r.zone = (gy >= 4) ? ZoneType::Graveyard : ZoneType::Castle;
            r.outdoor = (gy >= 4);
            r.dark = false;
        }
    }

    auto setRoom = [&](int gx, int gy, ZoneType zone, const char* name, bool outdoor, bool dark) {
        RoomData& r = rooms[roomId(gx, gy)];
        r.zone = zone; r.name = name; r.outdoor = outdoor; r.dark = dark;
    };

    setRoom(0, 5, ZoneType::Graveyard, "Weeping Yew Graves",      true,  false);
    setRoom(1, 5, ZoneType::Graveyard, "South Gatehouse Path",    true,  false);
    setRoom(2, 5, ZoneType::Graveyard, "Misty Courtyard",         true,  false);
    setRoom(3, 5, ZoneType::Graveyard, "East Tomb Row",           true,  false);
    setRoom(4, 5, ZoneType::Graveyard, "Old Sexton's Shed",       true,  false);
    setRoom(5, 5, ZoneType::Graveyard, "Mausoleum Steps",         true,  false);

    setRoom(0, 4, ZoneType::Sanctuary, "West Sanctuary Cloister", true,  false);
    setRoom(1, 4, ZoneType::Graveyard, "West Grave Garden",       true,  false);
    setRoom(2, 4, ZoneType::Graveyard, "Castle Gate Courtyard",   true,  false);
    setRoom(3, 4, ZoneType::Graveyard, "Cemetery Wall",           true,  false);
    setRoom(4, 4, ZoneType::Graveyard, "Caretaker's Terrace",     true,  false);
    setRoom(5, 4, ZoneType::Graveyard, "East Rainy Alley",        true,  false);

    setRoom(0, 3, ZoneType::Crypt,     "Flooded Catacombs",       false, true);
    setRoom(1, 3, ZoneType::Crypt,     "Crypt Descent",           false, true);
    setRoom(2, 3, ZoneType::Castle,    "Grand Entrance Hall",     false, false);
    setRoom(3, 3, ZoneType::Castle,    "Banquet Gallery",         false, false);
    setRoom(4, 3, ZoneType::Castle,    "East Conservatory",       false, false);
    setRoom(5, 3, ZoneType::Sanctuary, "East Sanctuary Cloister", false, false);

    setRoom(0, 2, ZoneType::Crypt,     "Torture Chamber",         false, true);
    setRoom(1, 2, ZoneType::Crypt,     "Dungeon Guardroom",       false, true);
    setRoom(2, 2, ZoneType::Castle,    "Portrait Corridor",       false, false);
    setRoom(3, 2, ZoneType::Castle,    "Grand Library",           false, false);
    setRoom(4, 2, ZoneType::Castle,    "Clockwork Study",         false, false);
    setRoom(5, 2, ZoneType::Castle,    "Sealed Reliquary",        false, false);

    setRoom(0, 1, ZoneType::Crypt,     "Bone Vault",              false, true);
    setRoom(1, 1, ZoneType::Crypt,     "Deep Cellblock",          false, true);
    setRoom(2, 1, ZoneType::Castle,    "Narrow Chasm Tunnel",     false, false);
    setRoom(3, 1, ZoneType::Castle,    "Royal Apothecary",        false, false);
    setRoom(4, 1, ZoneType::Castle,    "Dynamo Workshop",         false, false);
    setRoom(5, 1, ZoneType::Castle,    "Generator Annex",         false, false);

    setRoom(0, 0, ZoneType::Castle,    "Ossuary Belfry",          false, false);
    setRoom(1, 0, ZoneType::Sanctuary, "North Sanctuary Cloister",false, false);
    setRoom(2, 0, ZoneType::Castle,    "Spiral Bell Tower",       false, false);
    setRoom(3, 0, ZoneType::TowerLab,  "Lightning Bridge",        true,  false);
    setRoom(4, 0, ZoneType::TowerLab,  "Tower Chasm Tunnel",      false, false);
    setRoom(5, 0, ZoneType::TowerLab,  "Upper Tower Laboratory",  false, false);

    // NON-SQUARE ROOM SHAPES!
    // 1. Vertical narrow tunnel (6 x 12) with unbypassable chasm & crumbling pillars!
    {
        RoomData& r = rooms[roomId(2, 1)];
        r.shape = RoomShape::TunnelV;
        r.minX = -3.0f; r.maxX = 3.0f; r.minZ = -6.0f; r.maxZ = 6.0f;
        r.props.push_back({ PropType::AbyssGap, {0.0f, 0.0f, 0.0f}, 0.0f, {6.2f, 1.0f, 4.4f}, false, 0.0f });
        r.props.push_back({ PropType::CrumblePillar, {0.0f, 0.0f,  0.90f}, 0.0f, {1.0f, 1.0f, 1.0f}, false, 0.90f });
        r.props.push_back({ PropType::CrumblePillar, {0.0f, 0.0f, -0.90f}, 0.0f, {1.0f, 1.0f, 1.0f}, false, 0.90f });
    }
    // 2. TRUE ROUND CIRCULAR TOWER with 20-step spiral staircase!
    {
        RoomData& r = rooms[roomId(2, 0)];
        r.shape = RoomShape::CircularTower;
        r.towerRadius = 5.4f;
        r.minX = -5.4f; r.maxX = 5.4f; r.minZ = -5.4f; r.maxZ = 5.4f;
    }
    // 3. Horizontal narrow storm bridge tunnel (14 x 5) with abyss + 2 crumbling pillars!
    {
        RoomData& r = rooms[roomId(3, 0)];
        r.shape = RoomShape::TunnelH;
        r.minX = -7.0f; r.maxX = 7.0f; r.minZ = -2.5f; r.maxZ = 2.5f;
        r.props.push_back({ PropType::AbyssGap, {0.0f, 0.0f, 0.0f}, 0.0f, {5.0f, 1.0f, 5.2f}, false, 0.0f });
        r.props.push_back({ PropType::CrumblePillar, {-0.95f, 0.0f, 0.0f}, 0.0f, {1.0f, 1.0f, 1.0f}, false, 0.90f });
        r.props.push_back({ PropType::CrumblePillar, { 0.95f, 0.0f, 0.0f}, 0.0f, {1.0f, 1.0f, 1.0f}, false, 0.90f });
    }
    // 4. Horizontal tower approach tunnel (14 x 6) with wide chasm + 3 zigzag crumbling pillars!
    {
        RoomData& r = rooms[roomId(4, 0)];
        r.shape = RoomShape::TunnelH;
        r.minX = -7.0f; r.maxX = 7.0f; r.minZ = -3.0f; r.maxZ = 3.0f;
        r.props.push_back({ PropType::AbyssGap, {0.0f, 0.0f, 0.0f}, 0.0f, {6.6f, 1.0f, 6.2f}, false, 0.0f });
        r.props.push_back({ PropType::CrumblePillar, {-1.85f, 0.0f, -0.95f}, 0.0f, {1.0f, 1.0f, 1.0f}, false, 0.90f });
        r.props.push_back({ PropType::CrumblePillar, { 0.00f, 0.0f,  0.95f}, 0.0f, {1.0f, 1.0f, 1.0f}, false, 0.90f });
        r.props.push_back({ PropType::CrumblePillar, { 1.85f, 0.0f, -0.95f}, 0.0f, {1.0f, 1.0f, 1.0f}, false, 0.90f });
    }

    // Connections
    connect(roomId(0,5), Direction::East,  roomId(1,5), DoorState::Open);
    connect(roomId(1,5), Direction::East,  roomId(2,5), DoorState::Open);
    connect(roomId(2,5), Direction::East,  roomId(3,5), DoorState::Open);
    connect(roomId(3,5), Direction::East,  roomId(4,5), DoorState::Open);
    connect(roomId(4,5), Direction::East,  roomId(5,5), DoorState::Open);

    connect(roomId(0,5), Direction::North, roomId(0,4), DoorState::Open);
    connect(roomId(1,5), Direction::North, roomId(1,4), DoorState::Open);
    connect(roomId(2,5), Direction::North, roomId(2,4), DoorState::Open);
    connect(roomId(3,5), Direction::North, roomId(3,4), DoorState::Open);
    connect(roomId(4,5), Direction::North, roomId(4,4), DoorState::Open);
    connect(roomId(5,5), Direction::North, roomId(5,4), DoorState::Open);

    connect(roomId(0,4), Direction::East,  roomId(1,4), DoorState::Open);
    connect(roomId(1,4), Direction::East,  roomId(2,4), DoorState::Open);
    connect(roomId(2,4), Direction::East,  roomId(3,4), DoorState::Open);
    connect(roomId(3,4), Direction::East,  roomId(4,4), DoorState::Open);
    connect(roomId(4,4), Direction::East,  roomId(5,4), DoorState::Open);

    connect(roomId(2,4), Direction::North, roomId(2,3), DoorState::Locked, KeyColor::Iron);
    connect(roomId(4,4), Direction::North, roomId(4,3), DoorState::Cracked);

    connect(roomId(2,3), Direction::East,  roomId(3,3), DoorState::Open);
    connect(roomId(3,3), Direction::East,  roomId(4,3), DoorState::Open);
    connect(roomId(4,3), Direction::East,  roomId(5,3), DoorState::Open);

    connect(roomId(2,3), Direction::North, roomId(2,2), DoorState::Open);
    connect(roomId(3,3), Direction::North, roomId(3,2), DoorState::Open);
    connect(roomId(4,3), Direction::North, roomId(4,2), DoorState::Open);

    connect(roomId(2,2), Direction::East,  roomId(3,2), DoorState::Open);
    connect(roomId(3,2), Direction::East,  roomId(4,2), DoorState::Open);
    connect(roomId(4,2), Direction::East,  roomId(5,2), DoorState::Cracked);
    connect(roomId(2,2), Direction::North, roomId(2,1), DoorState::Open);

    connect(roomId(2,3), Direction::West,  roomId(1,3), DoorState::Locked, KeyColor::Amber);
    connect(roomId(1,3), Direction::West,  roomId(0,3), DoorState::Open);
    connect(roomId(1,3), Direction::North, roomId(1,2), DoorState::Open);
    connect(roomId(0,3), Direction::North, roomId(0,2), DoorState::Open);
    connect(roomId(0,2), Direction::East,  roomId(1,2), DoorState::Open);

    connect(roomId(0,2), Direction::North, roomId(0,1), DoorState::Locked, KeyColor::Ruby);
    connect(roomId(1,2), Direction::North, roomId(1,1), DoorState::Locked, KeyColor::Sapphire);
    connect(roomId(3,2), Direction::North, roomId(3,1), DoorState::Locked, KeyColor::Emerald);
    connect(roomId(3,1), Direction::East,  roomId(4,1), DoorState::Open);
    connect(roomId(4,1), Direction::East,  roomId(5,1), DoorState::Open);

    connect(roomId(2,1), Direction::North, roomId(2,0), DoorState::Locked, KeyColor::Amethyst);
    connect(roomId(2,0), Direction::West,  roomId(1,0), DoorState::Open);
    connect(roomId(1,0), Direction::West,  roomId(0,0), DoorState::Open);
    connect(roomId(2,0), Direction::East,  roomId(3,0), DoorState::Open);
    connect(roomId(3,0), Direction::East,  roomId(4,0), DoorState::Open);
    connect(roomId(4,0), Direction::East,  roomId(5,0), DoorState::Locked, KeyColor::Gold);

    auto setupSanctuary = [&](int gx, int gy) {
        RoomData& r = rooms[roomId(gx, gy)];
        r.hasSanctuary = true; r.sanctuaryPos = glm::vec3(0.0f, 0.0f, -0.5f);
        r.props.push_back({ PropType::SanctuaryArch, r.sanctuaryPos, 0.0f, glm::vec3(1.1f), false, 0.0f });
        r.lights.push_back({ glm::vec3(0.0f, 2.4f, -0.5f), glm::vec3(0.45f, 0.90f, 1.0f), 4.2f, 9.5f, 0.3f });
    };
    setupSanctuary(0, 4); setupSanctuary(5, 3); setupSanctuary(1, 0);

    auto addPickup = [&](int gx, int gy, ItemType item, glm::vec3 pos) {
        rooms[roomId(gx, gy)].pickups.push_back({ item, pos, false, false });
    };
    auto addGrave = [&](int gx, int gy, glm::vec3 pos, bool marked, ItemType loot) {
        PropInstance p{}; p.type = PropType::GraveMound; p.pos = pos;
        p.collides = false; p.radius = 0.0f; p.isMarkedGrave = marked; p.graveLoot = loot;
        rooms[roomId(gx, gy)].props.push_back(p);
        rooms[roomId(gx, gy)].props.push_back({ PropType::Gravestone, pos + glm::vec3(0.0f, 0.0f, -0.82f), (marked ? 0.0f : 0.08f), glm::vec3(1.0f), true, 0.42f });
    };
    auto addDitch = [&](int gx, int gy, glm::vec3 pos, float yaw, glm::vec3 sc = glm::vec3(1.0f)) {
        rooms[roomId(gx, gy)].props.push_back({ PropType::Ditch, pos, yaw, sc, false, 0.0f });
    };

    // Spawn Room (1,5)
    addPickup(1, 5, ItemType::Spade, glm::vec3(1.8f, 0.0f, -0.8f));
    rooms[roomId(1,5)].props.push_back({ PropType::Crate, glm::vec3(-4.5f, 0.0f, -3.6f), 0.25f, glm::vec3(1.05f), true, 0.55f });
    rooms[roomId(1,5)].props.push_back({ PropType::Gravestone, glm::vec3(-3.6f, 0.0f, 3.0f), -0.18f, glm::vec3(0.95f), true, 0.38f });
    rooms[roomId(1,5)].props.push_back({ PropType::CrossBroken, glm::vec3(4.3f, 0.0f, -3.0f), 0.25f, glm::vec3(1.1f), true, 0.35f });

    addGrave(0, 5, glm::vec3(-3.2f, 0.0f, -1.5f), true,  ItemType::Elixir);
    addGrave(0, 5, glm::vec3( 2.8f, 0.0f,  1.6f), false, ItemType::None);
    addGrave(0, 5, glm::vec3(-2.6f, 0.0f,  2.8f), false, ItemType::None);
    addDitch(0, 5, glm::vec3( 0.8f, 0.0f, -2.4f), 0.0f, glm::vec3(1.1f, 1.0f, 1.15f));

    addPickup(2, 5, ItemType::Lamp, glm::vec3(0.0f, 0.0f, -1.4f));
    rooms[roomId(2,5)].props.push_back({ PropType::Gravestone, glm::vec3(-3.8f, 0.0f, -3.0f), 0.14f, glm::vec3(1.0f), true, 0.38f });
    rooms[roomId(2,5)].props.push_back({ PropType::Gravestone, glm::vec3( 3.8f, 0.0f, -3.0f), -0.12f, glm::vec3(1.0f), true, 0.38f });
    addDitch(2, 5, glm::vec3( 2.5f, 0.0f,  1.8f), 0.0f, glm::vec3(1.05f, 1.0f, 1.0f));

    addGrave(3, 5, glm::vec3(-2.4f, 0.0f, -1.8f), true,  ItemType::KeyIron);
    addGrave(3, 5, glm::vec3( 2.8f, 0.0f, -1.8f), false, ItemType::None);
    addGrave(3, 5, glm::vec3(-2.4f, 0.0f,  2.6f), false, ItemType::None);
    addGrave(3, 5, glm::vec3( 2.8f, 0.0f,  2.6f), false, ItemType::None);
    addDitch(3, 5, glm::vec3( 0.4f, 0.0f,  0.5f), glm::half_pi<float>(), glm::vec3(1.0f, 1.0f, 1.05f));

    addPickup(4, 5, ItemType::Pickaxe, glm::vec3(-2.2f, 0.0f, -1.8f));
    addPickup(4, 5, ItemType::Elixir,  glm::vec3( 2.6f, 0.0f, -1.6f));
    rooms[roomId(4,5)].props.push_back({ PropType::Crate, glm::vec3(-4.6f, 0.0f, -3.5f), -0.15f, glm::vec3(1.1f), true, 0.6f });
    rooms[roomId(4,5)].props.push_back({ PropType::Crate, glm::vec3(-3.4f, 0.0f, -3.7f),  0.30f, glm::vec3(0.9f), true, 0.5f });
    rooms[roomId(4,5)].props.push_back({ PropType::Crate, glm::vec3( 4.6f, 0.0f, -3.2f),  0.12f, glm::vec3(1.05f), true, 0.55f });

    addGrave(5, 5, glm::vec3( 0.0f, 0.0f, -1.4f), true,  ItemType::OrganKidneys);
    addGrave(5, 5, glm::vec3(-3.4f, 0.0f,  1.8f), false, ItemType::None);
    addGrave(5, 5, glm::vec3( 3.4f, 0.0f,  1.8f), false, ItemType::None);
    rooms[roomId(5,5)].props.push_back({ PropType::Sarcophagus, glm::vec3(-4.0f, 0.0f, -3.5f), 0.0f, glm::vec3(0.9f), true, 0.9f });

    rooms[roomId(2,4)].props.push_back({ PropType::Brazier, glm::vec3(-2.4f, 0.0f, -4.3f), 0.0f, glm::vec3(1.1f), true, 0.48f });
    rooms[roomId(2,4)].props.push_back({ PropType::Brazier, glm::vec3( 2.4f, 0.0f, -4.3f), 0.0f, glm::vec3(1.1f), true, 0.48f });
    rooms[roomId(2,4)].lights.push_back({ glm::vec3(-2.4f, 1.65f, -4.3f), glm::vec3(1.0f, 0.56f, 0.16f), 5.6f, 11.0f, 2.4f });
    rooms[roomId(2,4)].lights.push_back({ glm::vec3( 2.4f, 1.65f, -4.3f), glm::vec3(1.0f, 0.56f, 0.16f), 5.6f, 11.0f, 2.6f });
    rooms[roomId(2,4)].props.push_back({ PropType::Gravestone, glm::vec3(-4.5f, 0.0f, 2.8f), 0.2f, glm::vec3(1.0f), true, 0.4f });
    rooms[roomId(2,4)].props.push_back({ PropType::Gravestone, glm::vec3( 4.6f, 0.0f, 2.6f), -0.15f, glm::vec3(1.0f), true, 0.4f });

    addGrave(1, 4, glm::vec3(-3.2f, 0.0f, -2.5f), false, ItemType::None);
    addGrave(1, 4, glm::vec3( 3.0f, 0.0f, -2.5f), false, ItemType::None);
    addDitch(1, 4, glm::vec3( 0.0f, 0.0f,  1.6f), 0.0f, glm::vec3(1.15f, 1.0f, 1.05f));

    addGrave(3, 4, glm::vec3(-3.4f, 0.0f, -2.4f), false, ItemType::None);
    addGrave(3, 4, glm::vec3( 0.0f, 0.0f, -2.4f), false, ItemType::None);
    addGrave(3, 4, glm::vec3( 3.4f, 0.0f, -2.4f), false, ItemType::None);

    rooms[roomId(4,4)].props.push_back({ PropType::Rubble, glm::vec3(-1.8f, 0.0f, -4.2f), 0.4f, glm::vec3(1.1f), false, 0.0f });
    rooms[roomId(4,4)].props.push_back({ PropType::Rubble, glm::vec3( 1.9f, 0.0f, -4.1f), -0.6f, glm::vec3(1.2f), false, 0.0f });
    addDitch(4, 4, glm::vec3( 0.0f, 0.0f, -1.6f), 0.0f, glm::vec3(1.1f, 1.0f, 1.0f));

    addPickup(3, 3, ItemType::KeyAmber, glm::vec3(0.0f, 0.0f, -2.0f));
    addPickup(4, 3, ItemType::KeyEmerald, glm::vec3(2.2f, 0.0f, -1.6f));
    addPickup(5, 3, ItemType::Elixir, glm::vec3(-3.0f, 0.0f, 1.8f));
    addPickup(3, 2, ItemType::KeySapphire, glm::vec3(3.1f, 0.0f, -1.8f));
    addPickup(5, 2, ItemType::OrganLungs, glm::vec3(0.5f, 0.0f, -0.5f));
    addPickup(0, 3, ItemType::KeyRuby, glm::vec3(-2.8f, 0.0f, -1.6f));

    addDitch(0, 3, glm::vec3( 0.4f, 0.0f,  0.6f), 0.0f, glm::vec3(1.2f, 1.0f, 1.1f));
    addDitch(1, 3, glm::vec3(-0.6f, 0.0f, -1.6f), glm::half_pi<float>(), glm::vec3(1.1f, 1.0f, 1.0f));

    rooms[roomId(0,2)].prisoner = { true, glm::vec3(3.5f, 0.0f, -3.4f), false, ItemType::Elixir, "Thank mercy! Ruby Door hides the Amethyst Key." };
    rooms[roomId(0,2)].props.push_back({ PropType::PrisonCell, glm::vec3(3.5f, 0.0f, -2.8f), 0.0f, glm::vec3(1.0f), true, 1.25f });
    addPickup(0, 1, ItemType::KeyAmethyst, glm::vec3(-2.6f, 0.0f, -1.2f));
    rooms[roomId(0,1)].prisoner = { true, glm::vec3(3.2f, 0.0f, -3.4f), false, ItemType::Elixir, "Tower Lab needs the Fuse from the Dynamo Workshop!" };
    rooms[roomId(0,1)].props.push_back({ PropType::PrisonCell, glm::vec3(3.2f, 0.0f, -2.8f), 0.0f, glm::vec3(1.0f), true, 1.25f });

    addPickup(1, 1, ItemType::OrganHeart, glm::vec3(0.0f, 0.0f, -1.0f));
    addPickup(3, 1, ItemType::OrganLiver, glm::vec3(-2.2f, 0.0f, -1.8f));
    addPickup(3, 1, ItemType::Elixir,     glm::vec3( 2.8f, 0.0f,  1.6f));
    addPickup(4, 1, ItemType::Fuse,       glm::vec3( 0.0f, 0.0f, -1.5f));
    rooms[roomId(4,1)].props.push_back({ PropType::TeslaCoil, glm::vec3(-4.0f, 0.0f, -2.8f), 0.0f, glm::vec3(0.85f), true, 0.7f });
    rooms[roomId(4,1)].props.push_back({ PropType::TeslaCoil, glm::vec3( 4.0f, 0.0f, -2.8f), 0.0f, glm::vec3(0.85f), true, 0.7f });

    rooms[roomId(5,1)].prisoner = { true, glm::vec3(0.0f, 0.0f, -3.2f), false, ItemType::Elixir, "In the Lab: tune the 3 coils to II - III - I!" };
    rooms[roomId(5,1)].props.push_back({ PropType::PrisonCell, glm::vec3(0.0f, 0.0f, -2.5f), 0.0f, glm::vec3(1.0f), true, 1.25f });

    addPickup(0, 0, ItemType::OrganBrain, glm::vec3(-2.4f, 0.0f, -1.2f));
    addPickup(0, 0, ItemType::KeyGold,    glm::vec3( 2.6f, 0.0f, -1.5f));

    // Upper Tower Laboratory (5,0) — Finale Coil Harmony Puzzle (Target: II - III - I)!
    {
        RoomData& lab = rooms[roomId(5, 0)];
        lab.hasFrankieSlab = true; lab.slabPos = glm::vec3(0.0f, 0.0f, -1.0f);
        lab.hasSwitchConsole = true; lab.switchPos = glm::vec3(-3.4f, 0.0f, 1.4f);
        lab.props.push_back({ PropType::OperatingSlab, lab.slabPos, 0.0f, glm::vec3(1.0f), true, 1.15f });
        lab.props.push_back({ PropType::SwitchConsole, lab.switchPos, 0.5f, glm::vec3(1.0f), true, 0.72f });

        PropInstance c0{ PropType::TeslaCoil, {-4.4f, 0.0f, -3.2f}, 0.0f, {1.1f,1.1f,1.1f}, true, 0.72f }; c0.dialIndex = 0;
        PropInstance c1{ PropType::TeslaCoil, { 4.4f, 0.0f, -3.2f}, 0.0f, {1.1f,1.1f,1.1f}, true, 0.72f }; c1.dialIndex = 1;
        PropInstance c2{ PropType::TeslaCoil, { 4.4f, 0.0f,  3.1f}, 0.0f, {0.95f,0.95f,0.95f}, true, 0.68f }; c2.dialIndex = 2;
        PropInstance cG{ PropType::TeslaCoil, {-4.4f, 0.0f,  3.1f}, 0.0f, {0.95f,0.95f,0.95f}, true, 0.68f };
        lab.props.push_back(c0); lab.props.push_back(c1); lab.props.push_back(c2); lab.props.push_back(cG);
    }

    rooms[roomId(2,3)].props.push_back({ PropType::Pillar, {-3.0f,0,-2.5f}, 0.0f, {1,1,1}, true, 0.48f });
    rooms[roomId(2,3)].props.push_back({ PropType::Pillar, { 3.0f,0,-2.5f}, 0.0f, {1,1,1}, true, 0.48f });
    rooms[roomId(2,3)].props.push_back({ PropType::Pillar, {-3.0f,0, 2.5f}, 0.0f, {1,1,1}, true, 0.48f });
    rooms[roomId(2,3)].props.push_back({ PropType::Pillar, { 3.0f,0, 2.5f}, 0.0f, {1,1,1}, true, 0.48f });
    rooms[roomId(3,3)].props.push_back({ PropType::Sarcophagus, {-2.6f,0,-3.5f}, glm::half_pi<float>(), {0.8f,0.72f,1.0f}, true, 0.85f });
    rooms[roomId(3,3)].props.push_back({ PropType::Sarcophagus, { 2.6f,0,-3.5f}, glm::half_pi<float>(), {0.8f,0.72f,1.0f}, true, 0.85f });
    rooms[roomId(3,2)].props.push_back({ PropType::Bookshelf, {-3.8f,0,-5.0f}, 0.0f, {1.1f,1.1f,1.1f}, true, 0.65f });
    rooms[roomId(3,2)].props.push_back({ PropType::Bookshelf, { 3.8f,0,-5.0f}, 0.0f, {1.1f,1.1f,1.1f}, true, 0.65f });
    rooms[roomId(3,2)].props.push_back({ PropType::Bookshelf, {-5.8f,0, 2.6f}, glm::half_pi<float>(), {1,1,1}, true, 0.65f });
    rooms[roomId(3,2)].props.push_back({ PropType::Crate,     { 4.6f,0, 3.2f}, 0.25f, {1,1,1}, true, 0.52f });
    rooms[roomId(3,1)].props.push_back({ PropType::Bookshelf, {-3.6f,0,-5.0f}, 0.0f, {1,1,1}, true, 0.65f });
    rooms[roomId(3,1)].props.push_back({ PropType::Crate,     { 4.6f,0,-3.2f}, 0.1f, {1.1f,1.1f,1.1f}, true, 0.55f });

    auto addGhost = [&](int gx, int gy, glm::vec3 p) { rooms[roomId(gx, gy)].enemySpawns.push_back({ EnemyType::Ghost, p, p + glm::vec3(-2.5f,0,0), p + glm::vec3(2.5f,0,0) }); };
    auto addSkel  = [&](int gx, int gy, glm::vec3 a, glm::vec3 b) { rooms[roomId(gx, gy)].enemySpawns.push_back({ EnemyType::Skeleton, a, a, b }); };
    auto addGhoul = [&](int gx, int gy, glm::vec3 p) { rooms[roomId(gx, gy)].enemySpawns.push_back({ EnemyType::Ghoul, p, p, p }); };

    addGhost(0, 5, {1.5f,0,-1.5f}); addSkel(3, 5, {-3.0f,0,2.2f}, {3.0f,0,2.2f}); addGhost(5, 5, {0.0f,0,-3.0f});
    addSkel(1, 4, {-3.2f,0,-0.4f}, {2.8f,0,-0.4f}); addGhoul(5, 4, {2.5f,0,-2.2f});
    addSkel(3, 3, {-3.8f,0,0.8f}, {3.8f,0,0.8f}); addGhoul(4, 3, {-2.2f,0,-2.0f}); addGhost(2, 2, {0.0f,0,-1.5f}); addGhost(5, 2, {-1.5f,0,-1.2f});
    addSkel(2, 1, {-1.5f,0,-3.8f}, {1.5f,0,-3.8f}); addGhoul(4, 1, {2.2f,0,1.6f});
    addGhoul(0, 3, {1.8f,0,-1.8f}); addSkel(1, 3, {-2.8f,0,1.4f}, {2.8f,0,1.4f}); addSkel(0, 2, {-3.2f,0,1.2f}, {1.0f,0,1.2f});
    addGhost(1, 2, {2.2f,0,-2.0f}); addGhoul(1, 1, {-2.8f,0,-1.5f}); addGhost(1, 1, {2.6f,0,1.5f});
    addGhost(0, 0, {0.0f,0,1.6f}); addSkel(0, 0, {-2.8f,0,1.6f}, {2.8f,0,1.6f}); addGhoul(0, 0, {0.0f,0,-2.8f});

    populateRoomAtmosphere();
}

void WorldData::populateRoomAtmosphere() {
    for (int i = 0; i < ROOM_COUNT; ++i) {
        RoomData& r = rooms[i];

        if (r.shape == RoomShape::CircularTower) {
            r.lights.push_back({ {-3.2f, 2.8f, -3.2f}, {1.0f,0.58f,0.18f}, 5.2f, 11.0f, 2.2f });
            r.lights.push_back({ { 3.2f, 2.6f, -3.0f}, {0.58f,0.72f,1.0f}, 4.5f, 10.5f, 1.0f });
            r.props.push_back({ PropType::Moonbeam, {0.0f, 0.0f, 0.0f}, 0.0f, {1.1f,1.0f,1.0f}, false, 0.0f });
            continue;
        }
        if (r.shape == RoomShape::TunnelH) {
            r.props.push_back({ PropType::Brazier, {-4.4f, 0.0f, r.minZ + 1.1f}, 0.0f, {0.9f,0.9f,0.9f}, true, 0.42f });
            r.props.push_back({ PropType::Brazier, { 4.4f, 0.0f, r.minZ + 1.1f}, 0.0f, {0.9f,0.9f,0.9f}, true, 0.42f });
            r.lights.push_back({ {-4.4f, 1.45f, r.minZ + 1.1f}, {1.0f,0.55f,0.18f}, 5.2f, 10.5f, 2.5f });
            r.lights.push_back({ { 4.4f, 1.45f, r.minZ + 1.1f}, {0.56f,0.46f,1.0f}, 5.4f, 10.5f, 3.6f });
            continue;
        }
        if (r.shape == RoomShape::TunnelV) {
            r.props.push_back({ PropType::Torch, {-1.6f, 2.0f, r.minZ + 0.36f}, 0.0f, {1,1,1}, false, 0.0f });
            r.props.push_back({ PropType::Torch, { 1.6f, 2.0f, r.minZ + 0.36f}, 0.0f, {1,1,1}, false, 0.0f });
            r.lights.push_back({ {-1.6f, 2.5f, r.minZ + 0.85f}, {1.0f,0.55f,0.16f}, 5.0f, 10.5f, 2.3f });
            r.lights.push_back({ { 1.6f, 2.5f, r.minZ + 0.85f}, {1.0f,0.55f,0.16f}, 5.0f, 10.5f, 2.6f });
            r.props.push_back({ PropType::WallMoss, {r.minX, 0.0f, -3.6f}, glm::half_pi<float>(), {1.0f,1.0f,1.0f}, false, 0.0f });
            continue;
        }

        if (r.zone == ZoneType::Graveyard || r.zone == ZoneType::Crypt || (r.zone == ZoneType::Castle && (i % 2 == 1))) {
            r.props.push_back({ PropType::WallMoss, {-3.8f + (i % 3) * 0.6f, 0.0f, r.minZ}, 0.0f, glm::vec3(1.0f + (i % 2) * 0.25f), false, 0.0f });
            if (i % 2 == 0) r.props.push_back({ PropType::WallMoss, {r.minX, 0.0f, -2.8f + (i % 3) * 0.5f}, glm::half_pi<float>(), glm::vec3(1.05f), false, 0.0f });
            if (i % 3 != 1) r.props.push_back({ PropType::WallMoss, {3.6f, 0.0f, r.minZ}, 0.0f, glm::vec3(0.9f), false, 0.0f });
            r.props.push_back({ PropType::FloorMoss, {-5.2f + (i % 3) * 0.8f, 0.0f, -4.4f}, 0.3f * i, glm::vec3(1.1f), false, 0.0f });
            r.props.push_back({ PropType::FloorMoss, {4.8f - (i % 2) * 1.1f, 0.0f, 3.8f}, -0.5f * i, glm::vec3(0.95f), false, 0.0f });
        }

        if (r.zone == ZoneType::Graveyard && !r.hasSanctuary) {
            int v = (r.gx * 3 + r.gy * 5) % 4;
            if (v == 0) {
                r.props.push_back({ PropType::DeadTree, {-5.1f,0,-3.9f}, 0.3f, {1.18f,1.18f,1.18f}, true, 0.55f });
                r.props.push_back({ PropType::CrossBroken, {4.8f,0,2.8f}, -0.35f, {1.15f,1.15f,1.15f}, true, 0.35f });
                r.props.push_back({ PropType::Brazier, {3.6f,0,-3.6f}, 0.0f, {1,1,1}, true, 0.45f });
                r.lights.push_back({ {3.6f,1.55f,-3.6f}, {1,0.56f,0.16f}, 5.6f, 11.5f, 2.6f });
                r.props.push_back({ PropType::Puddle, {-1.4f,0.012f,1.5f}, 0.0f, {3.2f,1,2.1f}, false, 0.0f });
            } else if (v == 1) {
                r.props.push_back({ PropType::DeadTree, {5.1f,0,-3.6f}, -0.8f, {1.05f,1.05f,1.05f}, true, 0.52f });
                r.props.push_back({ PropType::Candelabra, {-3.5f,0,-3.8f}, 0.0f, {1.05f,1.05f,1.05f}, true, 0.35f });
                r.lights.push_back({ {-3.5f,2.05f,-3.8f}, {1,0.62f,0.24f}, 4.2f, 9.5f, 1.8f });
                r.props.push_back({ PropType::Gravestone, {-5.0f,0,2.8f}, 0.25f, {1.08f,1.08f,1.08f}, true, 0.38f });
                r.props.push_back({ PropType::Rubble, {4.2f,0,3.4f}, 0.6f, {1.2f,1.2f,1.2f}, false, 0.0f });
                r.props.push_back({ PropType::Puddle, {2.4f,0.012f,-1.2f}, 0.4f, {2.6f,1,1.9f}, false, 0.0f });
            } else if (v == 2) {
                r.props.push_back({ PropType::DeadTree, {-5.0f,0,3.2f}, 1.4f, {1,1,1}, true, 0.5f });
                r.props.push_back({ PropType::Brazier, {-3.4f,0,-3.6f}, 0.0f, {0.95f,0.95f,0.95f}, true, 0.44f });
                r.lights.push_back({ {-3.4f,1.50f,-3.6f}, {1,0.54f,0.14f}, 5.2f, 10.5f, 2.8f });
                r.props.push_back({ PropType::SkullPile, {4.5f,0,-3.4f}, 0.4f, {1.05f,1.05f,1.05f}, false, 0.0f });
                r.props.push_back({ PropType::CrossBroken, {-4.2f,0,-2.2f}, 0.18f, {1.05f,1.05f,1.05f}, true, 0.35f });
            } else {
                r.props.push_back({ PropType::DeadTree, {-4.8f,0,-4.0f}, -0.4f, {1.1f,1.1f,1.1f}, true, 0.52f });
                r.props.push_back({ PropType::DeadTree, {5.0f,0,2.8f}, 1.1f, {0.92f,0.92f,0.92f}, true, 0.48f });
                r.props.push_back({ PropType::Candelabra, {3.4f,0,-3.8f}, 0.0f, {1,1,1}, true, 0.35f });
                r.lights.push_back({ {3.4f,2.05f,-3.8f}, {1,0.62f,0.24f}, 4.0f, 9.0f, 1.9f });
                r.props.push_back({ PropType::Rubble, {-4.2f,0,3.6f}, 0.8f, {1.1f,1.1f,1.1f}, false, 0.0f });
                r.props.push_back({ PropType::Puddle, {0.0f,0.012f,1.6f}, 0.2f, {3.0f,1,1.8f}, false, 0.0f });
            }
            if (i % 2 == 0) r.props.push_back({ PropType::Moonbeam, {-0.6f + (v - 1.5f) * 0.6f,0,-0.4f}, 0.0f, {1.05f,1,1}, false, 0.0f });
        } else if (r.zone == ZoneType::Castle) {
            r.props.push_back({ PropType::Pillar, {-5.2f,0,-4.2f}, 0.0f, {1,1,1}, true, 0.5f });
            r.props.push_back({ PropType::Pillar, { 5.2f,0,-4.2f}, 0.0f, {1,1,1}, true, 0.5f });
            r.props.push_back({ PropType::Torch, {-4.0f,2.0f,r.minZ + 0.36f}, 0.0f, {1,1,1}, false, 0.0f });
            r.props.push_back({ PropType::Torch, { 4.0f,2.0f,r.minZ + 0.36f}, 0.0f, {1,1,1}, false, 0.0f });
            r.lights.push_back({ {-4.0f,2.55f,r.minZ + 0.85f}, {1,0.54f,0.16f}, 4.8f, 10.5f, 2.4f });
            r.lights.push_back({ { 4.0f,2.55f,r.minZ + 0.85f}, {1,0.54f,0.16f}, 4.8f, 10.5f, 2.7f });
            if (i % 2 == 0) { r.props.push_back({ PropType::Candelabra, {-2.8f,0,-4.1f}, 0.0f, {1.05f,1.05f,1.05f}, true, 0.35f }); r.lights.push_back({ {-2.8f,2.15f,-4.1f}, {1,0.62f,0.24f}, 4.2f, 9.5f, 2.0f }); }
            else { r.props.push_back({ PropType::Brazier, {3.6f,0,3.1f}, 0.0f, {0.95f,0.95f,0.95f}, true, 0.44f }); r.lights.push_back({ {3.6f,1.50f,3.1f}, {1,0.52f,0.14f}, 4.4f, 9.5f, 2.8f }); }
            r.props.push_back({ PropType::Rubble, {5.2f,0,3.8f}, 1.1f, {0.9f,0.9f,0.9f}, false, 0.0f });
        } else if (r.zone == ZoneType::Crypt) {
            r.props.push_back({ PropType::Pillar, {-4.9f,0,-3.9f}, 0.0f, {1,1,1}, true, 0.5f });
            r.props.push_back({ PropType::Sarcophagus, {(i % 2 == 0 ? 4.4f : -4.4f),0,-3.2f}, 0.0f, {0.95f,0.95f,0.95f}, true, 0.95f });
            r.props.push_back({ PropType::ChainHang, {-3.0f,0,-4.6f}, 0.0f, {1,1,1}, false, 0.0f });
            r.props.push_back({ PropType::ChainHang, { 2.8f,0,-4.6f}, 0.4f, {1,1,1}, false, 0.0f });
            r.props.push_back({ PropType::SkullPile, {-4.2f,0,2.8f}, 0.3f, {1.1f,1.1f,1.1f}, false, 0.0f });
            r.props.push_back({ PropType::Torch, {-3.5f,1.9f,r.minZ + 0.36f}, 0.0f, {0.95f,0.95f,0.95f}, false, 0.0f });
            r.lights.push_back({ {-3.5f,2.40f,r.minZ + 0.85f}, {0.28f,0.72f,0.62f}, 2.1f, 6.5f, 1.8f });
            r.props.push_back({ PropType::Puddle, {-0.8f,0.012f,0.8f}, 0.3f, {2.8f,1,2.0f}, false, 0.0f });
        } else if (r.zone == ZoneType::TowerLab && r.hasFrankieSlab) {
            r.lights.push_back({ {-4.4f,3.2f,-3.2f}, {0.62f,0.42f,1.0f}, 6.2f, 12.0f, 5.2f });
            r.lights.push_back({ { 4.4f,3.2f,-3.2f}, {0.45f,0.72f,1.0f}, 6.2f, 12.0f, 4.8f });
            r.lights.push_back({ { 0.0f,3.0f,-1.0f}, {0.75f,0.88f,1.0f}, 4.2f, 10.0f, 0.8f });
            r.props.push_back({ PropType::Moonbeam, {0.0f,0,-1.0f}, 0.0f, {1.25f,1,1}, false, 0.0f });
            r.props.push_back({ PropType::Puddle, {0.0f,0.012f,2.2f}, 0.0f, {3.4f,1,1.9f}, false, 0.0f });
        } else if (r.zone == ZoneType::Sanctuary) {
            r.props.push_back({ PropType::Pillar, {-4.8f,0,-3.8f}, 0.0f, {1,1,1}, true, 0.5f });
            r.props.push_back({ PropType::Pillar, { 4.8f,0,-3.8f}, 0.0f, {1,1,1}, true, 0.5f });
            r.props.push_back({ PropType::Candelabra, {-2.6f,0,-2.8f}, 0.0f, {1.05f,1.05f,1.05f}, true, 0.35f });
            r.props.push_back({ PropType::Candelabra, { 2.6f,0,-2.8f}, 0.0f, {1.05f,1.05f,1.05f}, true, 0.35f });
            r.lights.push_back({ {-2.6f,2.10f,-2.8f}, {1,0.72f,0.38f}, 3.6f, 8.5f, 1.2f });
            r.lights.push_back({ { 2.6f,2.10f,-2.8f}, {1,0.72f,0.38f}, 3.6f, 8.5f, 1.2f });
            r.props.push_back({ PropType::Puddle, {0.0f,0.012f,1.8f}, 0.0f, {3.0f,1,1.8f}, false, 0.0f });
            r.props.push_back({ PropType::Moonbeam, {0.0f,0,-0.5f}, 0.0f, {1.15f,1,1}, false, 0.0f });
        }
    }
}

} // namespace fk
