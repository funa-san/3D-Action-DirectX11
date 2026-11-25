#include "Network/Sync/ItemSync.h"
#include "Network/Session/ClockSync.h"

#include <algorithm>

void ItemSync::Reset()
{
    m_queue.clear();
    m_pending.reset();
    m_stats = Stats{};
}

void ItemSync::QueueClaim(uint8_t myId, uint8_t boxId, uint32_t touchLocalMs, const ClockSync& clock, uint32_t sendLocalMs)
{
    PacketItemClaim packet = {};
    packet.header = MakeHeader<PacketItemClaim>(PacketType::ItemClaim, myId);
    packet.boxId = boxId;

    // 座標の sendTimeMs と同じ直し方にする（サーバーはこの時刻の進行度を、座標の履歴から探す）
    packet.touchServerMs = clock.ToServerMs(touchLocalMs);

    m_queue.push_back({ packet, sendLocalMs });
    m_pending = PendingClaim{ boxId, touchLocalMs };
}

void ItemSync::TakeDueClaims(uint32_t nowLocalMs, std::vector<PacketItemClaim>& out)
{
    out.clear();

    // 送る時刻が来たものを、預けた順に取り出す（32bit の時刻は一周するので、引き算してから符号付きで比べる）
    const auto isDue = [nowLocalMs](const QueuedClaim& claim) { return static_cast<int32_t>(nowLocalMs - claim.sendLocalMs) >= 0; };
    for (const QueuedClaim& claim : m_queue)
    {
        if (isDue(claim)) out.push_back(claim.packet);
    }
    std::erase_if(m_queue, isDue);

    // 実際に送った数を数える（預けただけで、切断などで送らなかったものは数えない）
    m_stats.claimsSent += static_cast<int>(out.size());
}

ItemOutcome ItemSync::OnResult(const PacketItemResult& result, uint8_t myId, const ClockSync& clock, uint32_t nowLocalMs)
{
    ItemOutcome outcome;
    outcome.boxId = result.boxId;
    outcome.firstArrivedId = result.firstArrivedId;
    outcome.itemKind = result.itemKind; // 何が出たかはサーバーが決めている

    if (result.winnerId != NO_ITEM_WINNER)
    {
        outcome.winnerId = result.winnerId;

        // 戻る時刻は GO と同じく1回だけ変換する時刻なので、寄せている途中ではない一番正しい推定を使う
        outcome.respawnLocalMs = clock.ToLocalMsUnsmoothed(result.respawnServerMs);

        if (result.winnerId != result.firstArrivedId) ++m_stats.decidedByTime;
    }

    // 自分の請求への答えなら、結果ごとに数える
    if (m_pending && m_pending->boxId == result.boxId)
    {
        if (!outcome.winnerId)
        {
            ++m_stats.rejected;
        }
        else if (*outcome.winnerId == myId)
        {
            // 触れてから確定が届くまでの時間（取得中のゲージで隠せているかの目安）
            const int32_t confirmMs = static_cast<int32_t>(nowLocalMs - m_pending->touchLocalMs);
            const uint32_t safeConfirmMs = static_cast<uint32_t>((std::max)(confirmMs, 0));
            ++m_stats.won;
            m_stats.lastConfirmMs = safeConfirmMs;
            m_stats.maxConfirmMs = (std::max)(m_stats.maxConfirmMs, safeConfirmMs);
            m_stats.totalConfirmMs += safeConfirmMs;
        }
        else
        {
            ++m_stats.lost;
        }
        m_pending.reset();
    }
    return outcome;
}