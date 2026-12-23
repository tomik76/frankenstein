#pragma once

#include "GameTypes.h"
#include <array>

namespace fk {

class WorldData {
public:
    std::array<RoomData, ROOM_COUNT> rooms{};

    void build();
    const RoomData& getRoom(int id) const { return rooms[id]; }
    RoomData& getRoomMut(int id) { return rooms[id]; }

    static int roomId(int gx, int gy) { return gy * GRID_W + gx; }
    static glm::vec3 doorPosition(Direction d);
    static glm::vec3 spawnPosForEntry(Direction fromDoor);

private:
    void connect(int a, Direction dirA, int b, DoorState state, KeyColor lock = KeyColor::None);
    void populateRoomAtmosphere();
};

} // namespace fk
