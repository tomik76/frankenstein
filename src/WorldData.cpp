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
    // Player enters through `fromDoor`, place slightly inside that doorway
    switch (fromDoor) {
        case Direction::North: return glm::vec3(0.0f, 0.0f, ROOM_MIN_Z + 1.35f);
        case Direction::South: return glm::vec3(0.0f, 0.0f, ROOM_MAX_Z - 1.35f);
        case Direction::East:  return glm::vec3(ROOM_MAX_X - 1.35f, 0.0f, 0.0f);
        case Direction::West:  return glm::vec3(ROOM_MIN_X + 1.35f, 0.0f, 0.0f);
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
            r.id = id;
            r.gx = gx;
            r.gy = gy;
            r.zone = (gy >= 4) ? ZoneType::Graveyard : ZoneType::Castle;
            r.outdoor = (gy >= 4);
            r.dark = false;
        }
    }

    auto setRoom = [&](int gx, int gy, ZoneType zone, const char* name, bool outdoor, bool dark) {
        RoomData& r = rooms[roomId(gx, gy)];
        r.zone = zone;
        r.name = name;
        r.outdoor = outdoor;
        r.dark = dark;
    };

    // Row 5 (Graveyard South)
    setRoom(0, 5, ZoneType::Graveyard, "Weeping Yew Graves",      true,  false);
    setRoom(1, 5, ZoneType::Graveyard, "South Gatehouse Path",    true,  false);
    setRoom(2, 5, ZoneType::Graveyard, "Misty Courtyard",         true,  false);
    setRoom(3, 5, ZoneType::Graveyard, "East Tomb Row",           true,  false);
    setRoom(4, 5, ZoneType::Graveyard, "Old Sexton's Shed",       true,  false);
    setRoom(5, 5, ZoneType::Graveyard, "Mausoleum Steps",         true,  false);

    // Row 4 (Graveyard North & Sanctuary #1)
    setRoom(0, 4, ZoneType::Sanctuary, "West Sanctuary Cloister", true,  false);
    setRoom(1, 4, ZoneType::Graveyard, "West Grave Garden",       true,  false);
    setRoom(2, 4, ZoneType::Graveyard, "Outer Courtyard",         true,  false);
    setRoom(3, 4, ZoneType::Graveyard, "Cemetery Wall",           true,  false);
    setRoom(4, 4, ZoneType::Graveyard, "Caretaker's Terrace",     true,  false);
    setRoom(5, 4, ZoneType::Graveyard, "East Rainy Alley",        true,  false);

    // Row 3 (Crypt Descent, Main Hall, Sanctuary #2)
    setRoom(0, 3, ZoneType::Crypt,     "Flooded Catacombs",       false, true);
    setRoom(1, 3, ZoneType::Crypt,     "Crypt Descent",           false, true);
    setRoom(2, 3, ZoneType::Castle,    "Grand Entrance Hall",     false, false);
    setRoom(3, 3, ZoneType::Castle,    "Banquet Gallery",         false, false);
    setRoom(4, 3, ZoneType::Castle,    "East Conservatory",       false, false);
    setRoom(5, 3, ZoneType::Sanctuary, "East Sanctuary Cloister", false, false);

    // Row 2 (Dungeons, Halls, Sealed Reliquary)
    setRoom(0, 2, ZoneType::Crypt,     "Torture Chamber",         false, true);
    setRoom(1, 2, ZoneType::Crypt,     "Dungeon Guardroom",       false, true);
    setRoom(2, 2, ZoneType::Castle,    "Portrait Corridor",       false, false);
    setRoom(3, 2, ZoneType::Castle,    "Grand Library",           false, false);
    setRoom(4, 2, ZoneType::Castle,    "Clockwork Study",         false, false);
    setRoom(5, 2, ZoneType::Castle,    "Sealed Reliquary",        false, false);

    // Row 1 (Bone Vault, Deep Cellblock, Apothecary, Dynamo)
    setRoom(0, 1, ZoneType::Crypt,     "Bone Vault",              false, true);
    setRoom(1, 1, ZoneType::Crypt,     "Deep Cellblock",          false, true);
    setRoom(2, 1, ZoneType::Castle,    "Upper Landing",           false, false);
    setRoom(3, 1, ZoneType::Castle,    "Royal Apothecary",        false, false);
    setRoom(4, 1, ZoneType::Castle,    "Dynamo Workshop",         false, false);
    setRoom(5, 1, ZoneType::Castle,    "Generator Annex",         false, false);

    // Row 0 (Ossuary Belfry, Sanctuary #3, Tower Bridge, Tower Lab)
    setRoom(0, 0, ZoneType::Castle,    "Ossuary Belfry",          false, false);
    setRoom(1, 0, ZoneType::Sanctuary, "North Sanctuary Cloister",false, false);
    setRoom(2, 0, ZoneType::Castle,    "Bell Tower Stair",        false, false);
    setRoom(3, 0, ZoneType::TowerLab,  "Lightning Bridge",        true,  false);
    setRoom(4, 0, ZoneType::TowerLab,  "Tower Antechamber",       false, false);
    setRoom(5, 0, ZoneType::TowerLab,  "Upper Tower Laboratory",  false, false);

    // ========================================================================
    // Guaranteed-Solvable Bidirectional Connections
    // ========================================================================
    // Graveyard (open)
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

    // Tier 1: Main Castle Entrance (Iron Key)
    connect(roomId(2,4), Direction::North, roomId(2,3), DoorState::Locked, KeyColor::Iron);
    connect(roomId(4,4), Direction::North, roomId(4,3), DoorState::Cracked); // Pickaxe shortcut

    // Main Castle Halls
    connect(roomId(2,3), Direction::East,  roomId(3,3), DoorState::Open);
    connect(roomId(3,3), Direction::East,  roomId(4,3), DoorState::Open);
    connect(roomId(4,3), Direction::East,  roomId(5,3), DoorState::Open); // Sanctuary #2

    connect(roomId(2,3), Direction::North, roomId(2,2), DoorState::Open);
    connect(roomId(3,3), Direction::North, roomId(3,2), DoorState::Open);
    connect(roomId(4,3), Direction::North, roomId(4,2), DoorState::Open);

    connect(roomId(2,2), Direction::East,  roomId(3,2), DoorState::Open);
    connect(roomId(3,2), Direction::East,  roomId(4,2), DoorState::Open);
    connect(roomId(4,2), Direction::East,  roomId(5,2), DoorState::Cracked); // Pickaxe -> Lungs!
    connect(roomId(2,2), Direction::North, roomId(2,1), DoorState::Open);

    // Tier 2: West Crypts & Dungeons (Amber Key)
    connect(roomId(2,3), Direction::West,  roomId(1,3), DoorState::Locked, KeyColor::Amber);
    connect(roomId(1,3), Direction::West,  roomId(0,3), DoorState::Open);
    connect(roomId(1,3), Direction::North, roomId(1,2), DoorState::Open);
    connect(roomId(0,3), Direction::North, roomId(0,2), DoorState::Open);
    connect(roomId(0,2), Direction::East,  roomId(1,2), DoorState::Open);

    // Ruby Key -> Bone Vault (Amethyst Key)
    connect(roomId(0,2), Direction::North, roomId(0,1), DoorState::Locked, KeyColor::Ruby);

    // Sapphire Key -> Deep Cellblock (Organ: Heart)
    connect(roomId(1,2), Direction::North, roomId(1,1), DoorState::Locked, KeyColor::Sapphire);

    // Tier 3: Emerald Key -> Royal Apothecary & Dynamo Workshop (Liver + Tesla Fuse)
    connect(roomId(3,2), Direction::North, roomId(3,1), DoorState::Locked, KeyColor::Emerald);
    connect(roomId(3,1), Direction::East,  roomId(4,1), DoorState::Open);
    connect(roomId(4,1), Direction::East,  roomId(5,1), DoorState::Open);

    // Tier 4: Amethyst Key -> Bell Tower Stair, Sanctuary #3, Belfry (Brain + Gold Key), Bridge
    connect(roomId(2,1), Direction::North, roomId(2,0), DoorState::Locked, KeyColor::Amethyst);
    connect(roomId(2,0), Direction::West,  roomId(1,0), DoorState::Open); // Sanctuary #3
    connect(roomId(1,0), Direction::West,  roomId(0,0), DoorState::Open); // Brain + Gold Key
    connect(roomId(2,0), Direction::East,  roomId(3,0), DoorState::Open); // Lightning Bridge
    connect(roomId(3,0), Direction::East,  roomId(4,0), DoorState::Open); // Antechamber

    // Final Door: Gold Key -> Upper Tower Laboratory
    connect(roomId(4,0), Direction::East,  roomId(5,0), DoorState::Locked, KeyColor::Gold);

    // ========================================================================
    // Sanctuaries (3 Cloisters)
    // ========================================================================
    auto setupSanctuary = [&](int gx, int gy) {
        RoomData& r = rooms[roomId(gx, gy)];
        r.hasSanctuary = true;
        r.sanctuaryPos = glm::vec3(0.0f, 0.0f, -0.5f);
        r.props.push_back({ PropType::SanctuaryArch, r.sanctuaryPos, 0.0f, glm::vec3(1.1f), false, 0.0f });
        r.lights.push_back({ glm::vec3(0.0f, 2.4f, -0.5f), glm::vec3(0.45f, 0.90f, 1.0f), 4.6f, 9.5f, 0.4f });
    };
    setupSanctuary(0, 4);
    setupSanctuary(5, 3);
    setupSanctuary(1, 0);

    // ========================================================================
    // Key Items, Tools, 5 Organs, Marked Graves & Prisoners
    // ========================================================================
    auto addPickup = [&](int gx, int gy, ItemType item, glm::vec3 pos) {
        rooms[roomId(gx, gy)].pickups.push_back({ item, pos, false, false });
    };
    auto addGrave = [&](int gx, int gy, glm::vec3 pos, bool marked, ItemType loot) {
        PropInstance p{};
        p.type = PropType::GraveMound;
        p.pos = pos;
        p.collides = false;
        p.radius = 0.0f;
        p.isMarkedGrave = marked;
        p.graveLoot = loot;
        rooms[roomId(gx, gy)].props.push_back(p);
        rooms[roomId(gx, gy)].props.push_back({ PropType::Gravestone, pos + glm::vec3(0.0f, 0.0f, -0.82f), 0.0f, glm::vec3(1.0f), true, 0.42f });
    };

    // Spawn Room (1,5): Spade!
    addPickup(1, 5, ItemType::Spade, glm::vec3(2.4f, 0.0f, -1.6f));
    rooms[roomId(1,5)].props.push_back({ PropType::Crate, glm::vec3(-4.2f, 0.0f, -3.5f), 0.25f, glm::vec3(1.0f), true, 0.55f });

    // (0,5) Weeping Yew Graves: Marked grave -> Elixir
    addGrave(0, 5, glm::vec3(-2.6f, 0.0f, -1.2f), true,  ItemType::Elixir);
    addGrave(0, 5, glm::vec3( 2.2f, 0.0f,  1.2f), false, ItemType::None);
    addGrave(0, 5, glm::vec3(-2.4f, 0.0f,  2.5f), false, ItemType::None);

    // (2,5) Misty Courtyard: Storm Lamp!
    addPickup(2, 5, ItemType::Lamp, glm::vec3(-2.0f, 0.0f, -2.1f));

    // (3,5) East Tomb Row: Marked grave -> Iron Key!
    addGrave(3, 5, glm::vec3(-1.8f, 0.0f, -1.5f), true,  ItemType::KeyIron);
    addGrave(3, 5, glm::vec3( 2.6f, 0.0f,  0.8f), false, ItemType::None);

    // (4,5) Old Sexton's Shed: Pickaxe + Elixir
    addPickup(4, 5, ItemType::Pickaxe, glm::vec3(-2.5f, 0.0f, -2.2f));
    addPickup(4, 5, ItemType::Elixir,  glm::vec3( 2.8f, 0.0f, -2.0f));
    rooms[roomId(4,5)].props.push_back({ PropType::Crate, glm::vec3(-4.6f, 0.0f, -3.4f), -0.15f, glm::vec3(1.1f), true, 0.6f });
    rooms[roomId(4,5)].props.push_back({ PropType::Crate, glm::vec3( 4.6f, 0.0f, -3.2f),  0.12f, glm::vec3(1.0f), true, 0.55f });

    // (5,5) Mausoleum Steps: Marked grave -> Organ: Kidneys!
    addGrave(5, 5, glm::vec3( 0.0f, 0.0f, -1.2f), true,  ItemType::OrganKidneys);
    addGrave(5, 5, glm::vec3(-3.3f, 0.0f,  1.6f), false, ItemType::None);
    addGrave(5, 5, glm::vec3( 3.2f, 0.0f,  1.6f), false, ItemType::None);

    // (3,3) Banquet Gallery: Amber Key
    addPickup(3, 3, ItemType::KeyAmber, glm::vec3(0.0f, 0.0f, -2.0f));

    // (4,3) East Conservatory: Emerald Key
    addPickup(4, 3, ItemType::KeyEmerald, glm::vec3(2.2f, 0.0f, -1.6f));

    // (5,3) East Sanctuary: bonus Elixir
    addPickup(5, 3, ItemType::Elixir, glm::vec3(-3.0f, 0.0f, 1.8f));

    // (3,2) Grand Library: Sapphire Key
    addPickup(3, 2, ItemType::KeySapphire, glm::vec3(3.1f, 0.0f, -1.8f));

    // (5,2) Sealed Reliquary (behind cracked wall): Organ: Lungs!
    addPickup(5, 2, ItemType::OrganLungs, glm::vec3(0.5f, 0.0f, -0.5f));

    // (0,3) Flooded Catacombs (Dark): Ruby Key
    addPickup(0, 3, ItemType::KeyRuby, glm::vec3(-2.8f, 0.0f, -1.6f));

    // (0,2) Torture Chamber (Dark): Prisoner #1
    rooms[roomId(0,2)].prisoner = { true, glm::vec3(3.5f, 0.0f, -3.4f), false, ItemType::Elixir,
        "Thank mercy! Take this elixir. The Ruby Door hides the Amethyst Key." };
    rooms[roomId(0,2)].props.push_back({ PropType::PrisonCell, glm::vec3(3.5f, 0.0f, -2.8f), 0.0f, glm::vec3(1.0f), true, 1.25f });

    // (0,1) Bone Vault (Dark): Amethyst Key + Prisoner #2
    addPickup(0, 1, ItemType::KeyAmethyst, glm::vec3(-2.6f, 0.0f, -1.2f));
    rooms[roomId(0,1)].prisoner = { true, glm::vec3(3.2f, 0.0f, -3.4f), false, ItemType::Elixir,
        "The High Tower needs the Tesla Fuse from the Dynamo Workshop!" };
    rooms[roomId(0,1)].props.push_back({ PropType::PrisonCell, glm::vec3(3.2f, 0.0f, -2.8f), 0.0f, glm::vec3(1.0f), true, 1.25f });

    // (1,1) Deep Cellblock (Dark): Organ: Heart!
    addPickup(1, 1, ItemType::OrganHeart, glm::vec3(0.0f, 0.0f, -1.0f));

    // (3,1) Royal Apothecary: Organ: Liver + Elixir
    addPickup(3, 1, ItemType::OrganLiver, glm::vec3(-2.2f, 0.0f, -1.8f));
    addPickup(3, 1, ItemType::Elixir,     glm::vec3( 2.8f, 0.0f,  1.6f));

    // (4,1) Dynamo Workshop: Tesla Fuse!
    addPickup(4, 1, ItemType::Fuse, glm::vec3(0.0f, 0.0f, -1.5f));
    rooms[roomId(4,1)].props.push_back({ PropType::TeslaCoil, glm::vec3(-4.0f, 0.0f, -2.8f), 0.0f, glm::vec3(0.85f), true, 0.7f });
    rooms[roomId(4,1)].props.push_back({ PropType::TeslaCoil, glm::vec3( 4.0f, 0.0f, -2.8f), 0.0f, glm::vec3(0.85f), true, 0.7f });

    // (5,1) Generator Annex: Prisoner #3 (Igor)
    rooms[roomId(5,1)].prisoner = { true, glm::vec3(0.0f, 0.0f, -3.2f), false, ItemType::Elixir,
        "Bring all 5 organs and the Fuse to the Tower Lab switch to awaken him!" };
    rooms[roomId(5,1)].props.push_back({ PropType::PrisonCell, glm::vec3(0.0f, 0.0f, -2.5f), 0.0f, glm::vec3(1.0f), true, 1.25f });

    // (0,0) Ossuary Belfry: Organ: Brain + Gold Key!
    addPickup(0, 0, ItemType::OrganBrain, glm::vec3(-2.4f, 0.0f, -1.2f));
    addPickup(0, 0, ItemType::KeyGold,    glm::vec3( 2.6f, 0.0f, -1.5f));

    // (5,0) Upper Tower Laboratory: Operating Slab with Frankie + 4 Tesla Coils + Switch Console
    {
        RoomData& lab = rooms[roomId(5, 0)];
        lab.hasFrankieSlab = true;
        lab.slabPos = glm::vec3(0.0f, 0.0f, -1.0f);
        lab.hasSwitchConsole = true;
        lab.switchPos = glm::vec3(-3.6f, 0.0f, 1.4f);

        lab.props.push_back({ PropType::OperatingSlab, lab.slabPos, 0.0f, glm::vec3(1.0f), true, 1.15f });
        lab.props.push_back({ PropType::SwitchConsole, lab.switchPos, 0.5f, glm::vec3(1.0f), true, 0.72f });
        lab.props.push_back({ PropType::TeslaCoil, glm::vec3(-4.4f, 0.0f, -3.2f), 0.0f, glm::vec3(1.1f), true, 0.72f });
        lab.props.push_back({ PropType::TeslaCoil, glm::vec3( 4.4f, 0.0f, -3.2f), 0.0f, glm::vec3(1.1f), true, 0.72f });
        lab.props.push_back({ PropType::TeslaCoil, glm::vec3(-4.4f, 0.0f,  3.1f), 0.0f, glm::vec3(0.95f), true, 0.68f });
        lab.props.push_back({ PropType::TeslaCoil, glm::vec3( 4.4f, 0.0f,  3.1f), 0.0f, glm::vec3(0.95f), true, 0.68f });
    }

    // ========================================================================
    // Enemy Spawns (Ghosts drift, Skeletons patrol, Ghouls chase)
    // ========================================================================
    auto addGhost = [&](int gx, int gy, glm::vec3 p) {
        rooms[roomId(gx, gy)].enemySpawns.push_back({ EnemyType::Ghost, p, p + glm::vec3(-2.5f,0,0), p + glm::vec3(2.5f,0,0) });
    };
    auto addSkel = [&](int gx, int gy, glm::vec3 a, glm::vec3 b) {
        rooms[roomId(gx, gy)].enemySpawns.push_back({ EnemyType::Skeleton, a, a, b });
    };
    auto addGhoul = [&](int gx, int gy, glm::vec3 p) {
        rooms[roomId(gx, gy)].enemySpawns.push_back({ EnemyType::Ghoul, p, p, p });
    };

    // Graveyard threats (gentle onboarding, sanctuaries nearby)
    addGhost(0, 5, glm::vec3(1.5f, 0.0f, -1.5f));
    addSkel (3, 5, glm::vec3(-3.0f, 0.0f, 1.8f), glm::vec3(3.0f, 0.0f, 1.8f));
    addGhost(5, 5, glm::vec3(0.0f, 0.0f, -3.0f));
    addSkel (1, 4, glm::vec3(-3.2f, 0.0f, -2.0f), glm::vec3(2.8f, 0.0f, -2.0f));
    addGhoul(5, 4, glm::vec3(2.5f, 0.0f, -2.2f));

    // Castle Halls
    addSkel (3, 3, glm::vec3(-3.8f, 0.0f, 0.5f), glm::vec3(3.8f, 0.0f, 0.5f));
    addGhoul(4, 3, glm::vec3(-2.2f, 0.0f, -2.0f));
    addGhost(2, 2, glm::vec3(0.0f, 0.0f, -1.5f));
    addGhost(5, 2, glm::vec3(-1.5f, 0.0f, -1.2f));
    addSkel (2, 1, glm::vec3(-3.0f, 0.0f, -1.6f), glm::vec3(3.0f, 0.0f, -1.6f));
    addGhoul(4, 1, glm::vec3(2.2f, 0.0f, 1.6f));

    // Dark Crypts
    addGhoul(0, 3, glm::vec3(1.8f, 0.0f, -1.8f));
    addSkel (1, 3, glm::vec3(-2.8f, 0.0f, 1.4f), glm::vec3(2.8f, 0.0f, 1.4f));
    addSkel (0, 2, glm::vec3(-3.2f, 0.0f, 1.2f), glm::vec3(1.0f, 0.0f, 1.2f));
    addGhost(1, 2, glm::vec3(2.2f, 0.0f, -2.0f));
    addGhoul(1, 1, glm::vec3(-2.8f, 0.0f, -1.5f));
    addGhost(1, 1, glm::vec3(2.6f, 0.0f, 1.5f));

    // Upper Tower approach
    addGhost(2, 0, glm::vec3(-1.0f, 0.0f, -1.4f));
    addSkel (0, 0, glm::vec3(-2.8f, 0.0f, 1.6f), glm::vec3(2.8f, 0.0f, 1.6f));
    addGhoul(0, 0, glm::vec3(0.0f, 0.0f, -2.8f));
    addGhost(3, 0, glm::vec3(0.0f, 0.0f, -1.8f));

    populateRoomAtmosphere();
}

void WorldData::populateRoomAtmosphere() {
    for (int i = 0; i < ROOM_COUNT; ++i) {
        RoomData& r = rooms[i];

        if (r.zone == ZoneType::Graveyard && !r.hasSanctuary) {
            // Twisted gnarled trees in far corners + wet reflective puddles + braziers + rubble + broken crosses
            r.props.push_back({ PropType::DeadTree, glm::vec3(-5.1f, 0.0f, -4.0f), 0.4f * (i % 7), glm::vec3(1.12f), true, 0.55f });
            if (i % 2 == 0) {
                r.props.push_back({ PropType::DeadTree, glm::vec3(5.2f, 0.0f, -3.8f), -0.6f * (i % 5), glm::vec3(0.95f), true, 0.5f });
            }
            r.props.push_back({ PropType::Puddle, glm::vec3(-1.6f + (i % 3) * 0.8f, 0.012f, 1.3f), 0.0f, glm::vec3(3.1f, 1.0f, 2.2f), false, 0.0f });
            if (i % 3 != 0) {
                r.props.push_back({ PropType::Puddle, glm::vec3(2.8f, 0.012f, -1.5f), 0.4f, glm::vec3(2.3f, 1.0f, 1.8f), false, 0.0f });
            }
            // Warm flickering iron brazier casting real dancing shadows & golden reflections!
            r.props.push_back({ PropType::Brazier, glm::vec3(3.4f, 0.0f, -3.5f), 0.0f, glm::vec3(1.0f), true, 0.45f });
            r.lights.push_back({ glm::vec3(3.4f, 1.55f, -3.5f), glm::vec3(1.0f, 0.56f, 0.16f), 5.8f, 11.5f, 2.6f });
            r.props.push_back({ PropType::Candelabra, glm::vec3(-3.3f, 0.0f, -3.9f), 0.0f, glm::vec3(1.0f), true, 0.35f });
            r.lights.push_back({ glm::vec3(-3.3f, 2.05f, -3.9f), glm::vec3(1.0f, 0.62f, 0.24f), 3.2f, 8.5f, 1.8f });
            // Dense graveyard set dressing
            r.props.push_back({ PropType::Rubble, glm::vec3(-4.2f, 0.0f, 3.6f), 0.8f * (i % 4), glm::vec3(1.1f), false, 0.0f });
            r.props.push_back({ PropType::CrossBroken, glm::vec3(4.6f, 0.0f, 2.6f), -0.35f, glm::vec3(1.0f), true, 0.35f });
            if (i % 2 == 1) {
                r.props.push_back({ PropType::SkullPile, glm::vec3(-3.6f, 0.0f, -2.5f), 0.5f, glm::vec3(1.0f), false, 0.0f });
            }
            r.props.push_back({ PropType::Moonbeam, glm::vec3(-0.8f, 0.0f, -0.4f), 0.0f, glm::vec3(1.05f), false, 0.0f });
        } else if (r.zone == ZoneType::Castle) {
            r.props.push_back({ PropType::Pillar, glm::vec3(-5.0f, 0.0f, -4.0f), 0.0f, glm::vec3(1.0f), true, 0.5f });
            r.props.push_back({ PropType::Pillar, glm::vec3( 5.0f, 0.0f, -4.0f), 0.0f, glm::vec3(1.0f), true, 0.5f });
            r.props.push_back({ PropType::Torch, glm::vec3(-4.0f, 2.0f, ROOM_MIN_Z + 0.36f), 0.0f, glm::vec3(1.0f), false, 0.0f });
            r.props.push_back({ PropType::Torch, glm::vec3( 4.0f, 2.0f, ROOM_MIN_Z + 0.36f), 0.0f, glm::vec3(1.0f), false, 0.0f });
            r.lights.push_back({ glm::vec3(-4.0f, 2.55f, ROOM_MIN_Z + 0.85f), glm::vec3(1.0f, 0.54f, 0.16f), 4.8f, 10.5f, 2.4f });
            r.lights.push_back({ glm::vec3( 4.0f, 2.55f, ROOM_MIN_Z + 0.85f), glm::vec3(1.0f, 0.54f, 0.16f), 4.8f, 10.5f, 2.7f });
            r.props.push_back({ PropType::Candelabra, glm::vec3(0.0f, 0.0f, -4.2f), 0.0f, glm::vec3(1.05f), true, 0.35f });
            r.lights.push_back({ glm::vec3(0.0f, 2.15f, -4.2f), glm::vec3(1.0f, 0.62f, 0.24f), 4.2f, 9.5f, 2.0f });
            r.props.push_back({ PropType::Bookshelf, glm::vec3(-5.8f, 0.0f, -2.0f), glm::half_pi<float>(), glm::vec3(1.0f), true, 0.65f });
            r.props.push_back({ PropType::Rubble, glm::vec3(5.2f, 0.0f, 3.6f), 1.1f, glm::vec3(0.95f), false, 0.0f });
            if (i % 2 == 0) {
                r.props.push_back({ PropType::Brazier, glm::vec3(-3.6f, 0.0f, 3.2f), 0.0f, glm::vec3(0.92f), true, 0.42f });
                r.lights.push_back({ glm::vec3(-3.6f, 1.48f, 3.2f), glm::vec3(1.0f, 0.52f, 0.14f), 4.4f, 9.5f, 2.8f });
            }
            if (r.id == roomId(3, 2) || r.id == roomId(4, 2) || r.id == roomId(3, 1)) {
                r.props.push_back({ PropType::Crate, glm::vec3(-4.8f, 0.0f, 3.0f), 0.1f, glm::vec3(1.05f), true, 0.55f });
                r.props.push_back({ PropType::Bookshelf, glm::vec3(5.8f, 0.0f, -2.0f), -glm::half_pi<float>(), glm::vec3(1.0f), true, 0.65f });
            }
        } else if (r.zone == ZoneType::Crypt) {
            r.props.push_back({ PropType::Pillar, glm::vec3(-4.9f, 0.0f, -3.9f), 0.0f, glm::vec3(1.0f), true, 0.5f });
            r.props.push_back({ PropType::Sarcophagus, glm::vec3(4.5f, 0.0f, -3.4f), 0.0f, glm::vec3(0.95f), true, 0.95f });
            r.props.push_back({ PropType::ChainHang, glm::vec3(-3.2f, 0.0f, -4.6f), 0.0f, glm::vec3(1.0f), false, 0.0f });
            r.props.push_back({ PropType::ChainHang, glm::vec3( 2.8f, 0.0f, -4.6f), 0.4f, glm::vec3(1.0f), false, 0.0f });
            r.props.push_back({ PropType::SkullPile, glm::vec3(-4.2f, 0.0f, 2.8f), 0.3f, glm::vec3(1.1f), false, 0.0f });
            r.props.push_back({ PropType::Torch, glm::vec3(-3.5f, 1.9f, ROOM_MIN_Z + 0.36f), 0.0f, glm::vec3(0.95f), false, 0.0f });
            r.lights.push_back({ glm::vec3(-3.5f, 2.40f, ROOM_MIN_Z + 0.85f), glm::vec3(0.28f, 0.72f, 0.62f), 1.9f, 6.2f, 1.8f });
            r.props.push_back({ PropType::Puddle, glm::vec3(-0.8f, 0.012f, 0.8f), 0.3f, glm::vec3(2.8f, 1.0f, 2.0f), false, 0.0f });
        } else if (r.zone == ZoneType::TowerLab) {
            if (r.hasFrankieSlab) {
                r.lights.push_back({ glm::vec3(-4.4f, 3.2f, -3.2f), glm::vec3(0.62f, 0.42f, 1.0f), 6.2f, 12.0f, 5.2f });
                r.lights.push_back({ glm::vec3( 4.4f, 3.2f, -3.2f), glm::vec3(0.45f, 0.72f, 1.0f), 6.2f, 12.0f, 4.8f });
                r.lights.push_back({ glm::vec3( 0.0f, 3.0f, -1.0f), glm::vec3(0.75f, 0.88f, 1.0f), 4.2f, 10.0f, 0.8f });
                r.props.push_back({ PropType::Moonbeam, glm::vec3(0.0f, 0.0f, -1.0f), 0.0f, glm::vec3(1.25f), false, 0.0f });
                r.props.push_back({ PropType::Puddle, glm::vec3(0.0f, 0.012f, 2.2f), 0.0f, glm::vec3(3.4f, 1.0f, 1.9f), false, 0.0f });
            } else {
                r.props.push_back({ PropType::Buttress, glm::vec3(-5.2f, 0.0f, -4.1f), 0.0f, glm::vec3(1.0f), true, 0.55f });
                r.props.push_back({ PropType::Buttress, glm::vec3( 5.2f, 0.0f, -4.1f), 0.0f, glm::vec3(1.0f), true, 0.55f });
                r.props.push_back({ PropType::Brazier, glm::vec3(-3.2f, 0.0f, -2.5f), 0.0f, glm::vec3(0.95f), true, 0.44f });
                r.lights.push_back({ glm::vec3(-3.2f, 1.50f, -2.5f), glm::vec3(1.0f, 0.55f, 0.18f), 4.5f, 10.0f, 2.5f });
                r.lights.push_back({ glm::vec3(0.0f, 3.0f, -2.5f), glm::vec3(0.55f, 0.48f, 0.98f), 4.2f, 11.0f, 3.2f });
                if (r.outdoor) {
                    r.props.push_back({ PropType::Puddle, glm::vec3(0.0f, 0.012f, 0.4f), 0.0f, glm::vec3(3.2f, 1.0f, 2.1f), false, 0.0f });
                }
            }
        } else if (r.zone == ZoneType::Sanctuary) {
            r.props.push_back({ PropType::Pillar, glm::vec3(-4.8f, 0.0f, -3.8f), 0.0f, glm::vec3(1.0f), true, 0.5f });
            r.props.push_back({ PropType::Pillar, glm::vec3( 4.8f, 0.0f, -3.8f), 0.0f, glm::vec3(1.0f), true, 0.5f });
            r.props.push_back({ PropType::Candelabra, glm::vec3(-2.6f, 0.0f, -2.8f), 0.0f, glm::vec3(1.05f), true, 0.35f });
            r.props.push_back({ PropType::Candelabra, glm::vec3( 2.6f, 0.0f, -2.8f), 0.0f, glm::vec3(1.05f), true, 0.35f });
            r.lights.push_back({ glm::vec3(-2.6f, 2.10f, -2.8f), glm::vec3(1.0f, 0.72f, 0.38f), 3.6f, 8.5f, 1.2f });
            r.lights.push_back({ glm::vec3( 2.6f, 2.10f, -2.8f), glm::vec3(1.0f, 0.72f, 0.38f), 3.6f, 8.5f, 1.2f });
            r.props.push_back({ PropType::Puddle, glm::vec3(0.0f, 0.012f, 1.8f), 0.0f, glm::vec3(3.0f, 1.0f, 1.8f), false, 0.0f });
            r.props.push_back({ PropType::Moonbeam, glm::vec3(0.0f, 0.0f, -0.5f), 0.0f, glm::vec3(1.15f), false, 0.0f });
        }
    }
}

} // namespace fk
