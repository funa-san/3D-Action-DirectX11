/**
 * @file FakeRaceNetwork.h
 * @brief テスト用の偽物のレースの通信（IRaceNetwork）
 * @details
 * ソケットもサーバーも使わない。オンラインかどうか・時計合わせ・自分のID・並び順はテストが決め、
 * 送った請求は記録して、テストが中身を確かめられるようにする。
 * レースの部品が IRaceNetwork だけに依存しているので、本物の代わりにこれを渡せる（依存性逆転の原則）
 */
#pragma once
#include "IRaceNetwork.h"

#include <map>
#include <stdexcept>
#include <vector>

class FakeRaceNetwork : public IRaceNetwork
{
public:
    // ---- テストが決める状態 ----
    bool isOnline = false;              ///< オンラインか
    bool isClockSynced = true;          ///< 時計合わせが済んだか
    uint8_t myClientId = 1;             ///< 自分のID
    std::map<uint8_t, int> raceSlots;   ///< ID → 何P（0始まり）。無い ID は -1

    /// @brief 送ったアイテムの請求
    struct ItemClaim
    {
        uint8_t boxId = 0;
        uint32_t touchLocalMs = 0;
    };
    std::vector<ItemClaim> sentItemClaims; ///< 送った請求（送った順）

    // ---- 接続 ----
    bool IsOnlineMode() const override { return isOnline; }
    ConnectionState GetConnectionState() const override { throw std::logic_error("テストでは使わない"); }
    JoinRejectReason GetRejectReason() const override { return JoinRejectReason{}; }
    void LeaveOnline() override { isOnline = false; }

    // ---- 自分と部屋の人 ----
    uint8_t GetMyClientId() const override { return myClientId; }
    int GetMyGridIndex() const override { return GetRaceSlot(myClientId); }
    int GetRaceSlot(uint8_t id) const override
    {
        const auto it = raceSlots.find(id);
        return (it != raceSlots.end()) ? it->second : -1;
    }
    const std::vector<uint8_t>& GetPlayersInRoom() const override { return m_players; }

    // ---- 他車の受信 ----
    void ReceiveGameState() override {}
    const std::vector<RemoteCarState>& GetArrivedCarStates() const override { return m_arrivedCars; }
    const std::vector<CapturedCarPacket>& GetCapturedCarPackets() const override { return m_capturedPackets; }
    PeerLinkStats GetPeerLinkStats(uint8_t) const override { return PeerLinkStats{}; }

    // ---- 自車の送信 ----
    void SetCarParams(const CarPhysicsParams&) override {}
    void SendLocalCar(const LocalCarSnapshot&) override {}
    const std::vector<SentCarPacket>& GetSentCarPackets() const override { return m_sentPackets; }

    // ---- レースの進行 ----
    void NotifyLoadComplete() override {}
    std::optional<uint32_t> GetGoLocalTime() const override { return std::nullopt; }
    std::optional<uint32_t> GetGoServerTime() const override { return std::nullopt; }
    void ReportFinish(uint32_t) override {}
    const std::optional<RaceResult>& GetRaceResult() const override { return m_raceResult; }

    // ---- 時計 ----
    bool IsClockSynced() const override { return isClockSynced; }
    uint32_t GetBestRttMs() const override { return 0; }

    // ---- アイテム ----
    void SendItemClaim(uint8_t boxId, uint32_t touchLocalMs) override { sentItemClaims.push_back({ boxId, touchLocalMs }); }
    const std::vector<ItemOutcome>& GetItemOutcomes() const override { return m_itemOutcomes; }
    void SendOilPlace(uint8_t, const DirectX::XMFLOAT3&, uint32_t) override {}
    void SendOilHit(uint16_t, uint32_t) override {}
    const std::vector<OilPlacement>& GetOilPlacements() const override { return m_oilPlacements; }
    const std::vector<OilHitNotice>& GetOilHits() const override { return m_oilHits; }

    // ---- 計測 ----
    // 計測は開発用の数字で、レースの判定には使わない。呼ばれたらテストの作りの誤りなので止める
    const NetworkDiagnostics& GetDiagnostics() const override { throw std::logic_error("テストでは使わない"); }

private:
    std::vector<uint8_t> m_players;
    std::vector<RemoteCarState> m_arrivedCars;
    std::vector<CapturedCarPacket> m_capturedPackets;
    std::vector<SentCarPacket> m_sentPackets;
    std::optional<RaceResult> m_raceResult;
    std::vector<ItemOutcome> m_itemOutcomes;
    std::vector<OilPlacement> m_oilPlacements;
    std::vector<OilHitNotice> m_oilHits;
};
