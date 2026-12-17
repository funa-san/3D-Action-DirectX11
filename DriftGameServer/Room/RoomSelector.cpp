#include "Room/RoomSelector.h"

std::optional<uint8_t> RoomSelector::Pick(const RoomArray& rooms, uint8_t requestedRoomId, uint32_t carParamsHash, JoinRejectReason& outReason)
{
    // 番号を指定された時は、その部屋だけを見る
    if (requestedRoomId != NO_ROOM)
    {
        // ありえない番号は、入れる部屋が無いのと同じに扱う
        if (requestedRoomId >= rooms.size())
        {
            outReason = JoinRejectReason::RoomFull;
            return std::nullopt;
        }

        if (!rooms[requestedRoomId].CanJoin(carParamsHash, outReason)) return std::nullopt;
        return requestedRoomId;
    }

    // おまかせ：入れる部屋のうち一番人の多い部屋（同じなら番号の小さい方）
    std::optional<uint8_t> best;
    std::optional<JoinRejectReason> commonReason;
    bool hasDifferentReasons = false;

    for (size_t i = 0; i < rooms.size(); ++i)
    {
        JoinRejectReason reason;
        if (!rooms[i].CanJoin(carParamsHash, reason))
        {
            if (commonReason && *commonReason != reason) hasDifferentReasons = true;
            commonReason = reason;
            continue;
        }

        if (!best || rooms[i].GetMembers().size() > rooms[*best].GetMembers().size())
        {
            best = static_cast<uint8_t>(i);
        }
    }

    if (best) return best;

    // 全部の部屋がレース中なら「レース中」と分かる方が、待てばいいと伝わる
    outReason = (commonReason && !hasDifferentReasons) ? *commonReason : JoinRejectReason::RoomFull;
    return std::nullopt;
}

PacketRoomList RoomSelector::BuildList(const RoomArray& rooms)
{
    PacketRoomList list = {};
    for (size_t i = 0; i < rooms.size(); ++i)
    {
        list.rooms[i].memberCount = static_cast<uint8_t>(rooms[i].GetMembers().size());
        list.rooms[i].isRacing = (rooms[i].GetPhase() == MatchPhase::InRace) ? 1 : 0;
    }
    return list;
}

bool RoomSelector::IsSameList(const PacketRoomList& a, const PacketRoomList& b)
{
    for (int i = 0; i < ROOM_COUNT; ++i)
    {
        if (a.rooms[i].memberCount != b.rooms[i].memberCount || a.rooms[i].isRacing != b.rooms[i].isRacing) return false;
    }
    return true;
}
