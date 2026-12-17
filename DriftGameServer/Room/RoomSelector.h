/**
 * @file RoomSelector.h
 * @brief 入る部屋を選ぶ・部屋の一覧を作る
 * @details ソケットもセッションも知らないので、部屋の状態を並べるだけでテストできる
 */
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include "Room/MatchRoom.h"
#include "Connection/Packet.h"

/// @brief サーバーにある部屋の全部（添字が部屋の番号）
using RoomArray = std::array<MatchRoom, ROOM_COUNT>;

namespace RoomSelector
{
    /**
     * @brief 入る部屋を決める
     * @details
     * 番号を指定されたら、その部屋に入れるかだけを確かめる。
     * おまかせ（NO_ROOM）なら、入れる部屋のうち一番人の多い部屋にする（同じなら番号の小さい方）。
     * 人の多い部屋から埋めるので、ばらばらの部屋に1人ずつ入って誰も始められない、ということが起きにくい
     * @param rooms 全部の部屋
     * @param requestedRoomId 入りたい部屋（NO_ROOM ならおまかせ）
     * @param carParamsHash 入る人の車の性能のハッシュ
     * @param outReason 入れない時の理由（おまかせで入れる部屋が無い時は、全部の部屋の理由が同じならその理由、違えば満員）
     * @return 入る部屋の番号（入れなければ空）
     */
    std::optional<uint8_t> Pick(const RoomArray& rooms, uint8_t requestedRoomId, uint32_t carParamsHash, JoinRejectReason& outReason);

    /**
     * @brief 部屋の一覧をパケットの中身にする（ヘッダーは呼ぶ側が付ける）
     * @param rooms 全部の部屋
     */
    PacketRoomList BuildList(const RoomArray& rooms);

    /// @brief 2つの一覧の中身が同じか（変わった時だけ配るため。ヘッダーは比べない）
    bool IsSameList(const PacketRoomList& a, const PacketRoomList& b);
}
