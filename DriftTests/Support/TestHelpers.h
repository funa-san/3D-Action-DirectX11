/**
 * @file TestHelpers.h
 * @brief テストで使うパケットの組み立てと、時刻の決まり
 * @details
 * テストは本物の時計を使わない。時刻はすべて引数で渡す作りなので、
 * 「20秒後」「32bit が一周する直前」のような場面も、待たずにその場で作れる
 */
#pragma once
#include <CppUnitTest.h>

#include <cstdint>
#include "Connection/Packet.h"
#include "Item/ItemArbiter.h"
#include "Room/MatchRoom.h"

namespace TestHelpers
{
    /// @brief テストの時計の起点（0 から始めると「まだ何も無い」の 0 と区別できないので、適当にずらす）
    constexpr uint64_t T0 = 1'000'000;

    /**
     * @brief 車の状態のパケットを作る
     * @param clientId 送った人
     * @param x, z 位置
     * @param velX, velZ 速度（1/60秒あたり。パケットと同じ単位）
     * @details 本物のクライアントと同じく 16bit に詰める（範囲の外の値は端に寄り、NaN は 0 になる）
     */
    PacketCarUpdate MakeCarUpdate(uint8_t clientId, float x, float z, float velX = 0.0f, float velZ = 0.0f);

    /**
     * @brief 往復してきた Ping を作る
     * @param clientSendMs クライアントが送った時刻（クライアントの時計）
     * @param serverMs サーバーが受け取った時刻（サーバーの時計）
     */
    PacketPing MakePingReply(uint32_t clientSendMs, uint32_t serverMs);
}

// Assert::AreEqual で enum class を比べた時に、失敗メッセージへ値を出せるようにする
namespace Microsoft::VisualStudio::CppUnitTestFramework
{
    template <> inline std::wstring ToString<ItemClaimStatus>(const ItemClaimStatus& status)
    {
        return std::to_wstring(static_cast<int>(status));
    }

    template <> inline std::wstring ToString<MatchPhase>(const MatchPhase& phase)
    {
        return std::to_wstring(static_cast<int>(phase));
    }
}
