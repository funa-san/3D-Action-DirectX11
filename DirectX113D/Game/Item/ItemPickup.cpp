#include "Game/Item/ItemPickup.h"
#include "Network/Session/IRaceNetwork.h"

void ItemPickup::Init(IRaceNetwork& network, uint32_t diceSeed)
{
    m_network = &network;
    m_soloDice.seed(diceSeed);
    m_slot.Reset();
    m_notice.reset();
}

bool ItemPickup::IsEnabled() const
{
    if (!m_network) return false;

    // オンラインは、時計合わせが済んでから（触れた時刻をサーバー時刻に直して送るため）
    return !m_network->IsOnlineMode() || m_network->IsClockSynced();
}

std::optional<ItemOutcome> ItemPickup::Touch(uint8_t boxId, uint32_t touchLocalMs)
{
    // 触れたらすぐ、仮に取った表示にする（取得中のゲージを出す）
    m_slot.BeginPickup(boxId, touchLocalMs);

    if (m_network->IsOnlineMode())
    {
        // オンラインは、取ったかをサーバーが「触れた時刻」で決める。確定か取り消しが届くまで、ゲージで待つ
        m_network->SendItemClaim(boxId, touchLocalMs);
        return std::nullopt;
    }

    // ソロは取り合う相手がいないので、その場で確定する（箱は触れた時刻から決まった時間で戻る）
    ItemOutcome soloOutcome;
    soloOutcome.boxId = boxId;
    soloOutcome.winnerId = m_network->GetMyClientId();
    soloOutcome.firstArrivedId = m_network->GetMyClientId();
    soloOutcome.respawnLocalMs = touchLocalMs + ITEM_RESPAWN_MS;

    // 何が出るかは、ソロでは自分で決める（オンラインと同じ割合）
    std::uniform_int_distribution<int> percent(0, 99);
    soloOutcome.itemKind = (percent(m_soloDice) < OIL_CHANCE_PERCENT) ? ItemKind::Oil : ItemKind::Dash;

    m_slot.Confirm(soloOutcome.boxId, soloOutcome.itemKind);
    return soloOutcome;
}

ItemBoxChange ItemPickup::ApplyOutcome(const ItemOutcome& outcome, uint32_t nowLocalMs)
{
    // 誰も取っていない（自分の請求を受け付けなかった）。仮に取った表示だけを取り消し、箱を出し直す
    if (!outcome.winnerId)
    {
        m_slot.Cancel(outcome.boxId, false, nowLocalMs);
        return ItemBoxChange{ false, 0 };
    }

    // 自分が取ったなら確定（ゲージが終わったら持ち物に入る）、取られたなら「取られた！」
    // 取得中の箱でなければ、どちらも何もしない
    if (*outcome.winnerId == m_network->GetMyClientId())
    {
        m_slot.Confirm(outcome.boxId, outcome.itemKind);
    }
    else
    {
        m_slot.Cancel(outcome.boxId, true, nowLocalMs);
    }

    // 時刻で決めたことで、届いた順とは違う人が取った時は、画面で知らせる
    if (outcome.firstArrivedId != *outcome.winnerId)
    {
        m_notice = ItemDecisionNotice{
            m_network->GetRaceSlot(*outcome.winnerId) + 1,
            m_network->GetRaceSlot(outcome.firstArrivedId) + 1,
            nowLocalMs + NOTICE_SHOW_MS };
    }

    // 箱は、サーバーが決めた時刻まで全員の画面で隠す
    return ItemBoxChange{ true, outcome.respawnLocalMs };
}

std::optional<ItemDecisionNotice> ItemPickup::GetNotice(uint32_t nowLocalMs) const
{
    if (m_notice && static_cast<int32_t>(nowLocalMs - m_notice->untilLocalMs) < 0)
    {
        return m_notice;
    }
    return std::nullopt;
}
