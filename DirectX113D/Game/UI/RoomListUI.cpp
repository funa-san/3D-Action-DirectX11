#include "Game/UI/RoomListUI.h"

uint8_t RoomListUI::ToRoomId(int row)
{
    return (row == AUTO_ROW) ? NO_ROOM : static_cast<uint8_t>(row - 1);
}

bool RoomListUI::CanEnter(const RoomSummary& room)
{
    return !room.isRacing && room.memberCount < ILobbyNetwork::ROOM_CAPACITY;
}
