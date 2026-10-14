#include "ItemArbiter.h"

#include <algorithm>

void ItemArbiter::Start(uint64_t goTimeMs)
{
    m_isActive = true;
    m_goTimeMs = goTimeMs;
    m_stats = ItemArbiterStats{};

    // 前のレースの箱の状態を消し、GO から取れるようにする
    for (Box& box : m_boxes)
    {
        box = Box{};
        box.availableFromMs = goTimeMs;
    }
}

ItemClaimStatus ItemArbiter::Claim(uint8_t clientId, uint8_t boxId, uint32_t touchServerMs, const ProgressTrail& trail, uint64_t nowMs)
{
    if (!m_isActive || nowMs < m_goTimeMs) return ItemClaimStatus::NotStarted;
    if (boxId >= ITEM_BOXES.size()) return ItemClaimStatus::UnknownBox;

    const uint64_t touchMs = ClampTouchTime(touchServerMs, nowMs);

    // 触った時刻は申告なので、その時刻にその車が箱の近くを走っていたかを、本人が送ってきた座標の履歴で確かめる
    // （今の位置だけを見ると、箱に着いてから「少し前に触った」と嘘をつけてしまう）
    const std::optional<float> progressAtTouch = trail.GetProgressAt(clientId, touchMs);
    if (!progressAtTouch)
    {
        ++m_stats.noTrail;
        return ItemClaimStatus::NoTrail;
    }
    if (GetLapGap(*progressAtTouch, ITEM_BOXES[boxId].lapPoint) > ITEM_PROGRESS_TOLERANCE)
    {
        ++m_stats.tooFar;
        return ItemClaimStatus::TooFar;
    }

    Box& box = m_boxes[boxId];
    RespawnIfDue(box, nowMs);

    // 空きになる前に触ったことになっている（戻る前の箱を、自分の画面では取ったつもりだった）
    // または、もう決まった箱。どちらも、勝った人より早く触っていたら「窓に遅れた」として数える
    if (touchMs < box.availableFromMs || box.phase == BoxPhase::Taken)
    {
        if (box.winnerTouchMs != 0 && touchMs < box.winnerTouchMs)
        {
            ++m_stats.tooLate;
            return ItemClaimStatus::TooLate;
        }
        return ItemClaimStatus::AlreadyTaken;
    }

    if (box.phase == BoxPhase::Available)
    {
        // 最初の請求が届いた時から窓を開く（届くのを待つのは、ここから決まった時間だけ）
        box.phase = BoxPhase::Deciding;
        box.decideAtMs = nowMs + ITEM_DECISION_WINDOW_MS;
        box.claimCount = 0;
    }

    for (int i = 0; i < box.claimCount; ++i)
    {
        if (box.claims[i].clientId == clientId) return ItemClaimStatus::Duplicate;
    }
    if (box.claimCount >= MAX_CLAIMS_PER_BOX) return ItemClaimStatus::Duplicate;

    // 届いた順に並べる（先頭が「届いた順なら勝っていた人」）
    box.claims[box.claimCount++] = ClaimEntry{ clientId, touchMs };
    return ItemClaimStatus::Accepted;
}

void ItemArbiter::Update(uint64_t nowMs, std::vector<ItemDecision>& outDecisions)
{
    if (!m_isActive) return;

    for (size_t i = 0; i < m_boxes.size(); ++i)
    {
        Box& box = m_boxes[i];
        RespawnIfDue(box, nowMs);

        if (box.phase != BoxPhase::Deciding || nowMs < box.decideAtMs) continue;

        const ItemDecision decision = Decide(static_cast<uint8_t>(i), box);

        box.phase = BoxPhase::Taken;
        box.winnerTouchMs = decision.winnerTouchMs;
        box.respawnMs = decision.respawnMs;

        ++m_stats.decided;
        if (decision.claimCount >= 2) ++m_stats.contested;
        if (decision.winnerId != decision.firstArrivedId) ++m_stats.reordered;

        outDecisions.push_back(decision);
    }
}

bool ItemArbiter::IsDeciding(uint8_t boxId) const
{
    return boxId < m_boxes.size() && m_boxes[boxId].phase == BoxPhase::Deciding;
}

uint64_t ItemArbiter::ClampTouchTime(uint32_t touchServerMs, uint64_t nowMs)
{
    // 申告はサーバー時計の下位32bit。今との差を符号付きで取れば、32bit が一周する所でも正しく比べられる
    const int64_t ageMs = static_cast<int32_t>(static_cast<uint32_t>(nowMs) - touchServerMs);

    // 未来の時刻は今に、古すぎる時刻は上限までに、GO より前は GO にする（届くのを遅らせても、早く触ったことにはできない）
    // Claim で nowMs >= m_goTimeMs を確かめてあるので、GO からの経過は負にならない
    const int64_t maxAgeMs = static_cast<int64_t>(std::min<uint64_t>(ITEM_MAX_CLAIM_AGE_MS, nowMs - m_goTimeMs));
    const int64_t clampedAgeMs = std::clamp<int64_t>(ageMs, 0, maxAgeMs);

    if (clampedAgeMs != ageMs) ++m_stats.clamped;
    return nowMs - static_cast<uint64_t>(clampedAgeMs);
}

void ItemArbiter::RespawnIfDue(Box& box, uint64_t nowMs)
{
    if (box.phase != BoxPhase::Taken || nowMs < box.respawnMs) return;

    box.phase = BoxPhase::Available;
    box.availableFromMs = box.respawnMs;
    box.claimCount = 0;
}

ItemDecision ItemArbiter::Decide(uint8_t boxId, const Box& box)
{
    const ClaimEntry* winner = &box.claims[0];
    for (int i = 1; i < box.claimCount; ++i)
    {
        const ClaimEntry& claim = box.claims[i];
        if (claim.touchMs < winner->touchMs ||
            (claim.touchMs == winner->touchMs && claim.clientId < winner->clientId))
        {
            winner = &claim;
        }
    }

    ItemDecision decision;
    decision.boxId = boxId;
    decision.winnerId = winner->clientId;
    decision.firstArrivedId = box.claims[0].clientId;
    decision.claimCount = static_cast<uint8_t>(box.claimCount);
    decision.winnerTouchMs = winner->touchMs;
    decision.respawnMs = winner->touchMs + ITEM_RESPAWN_MS;
    return decision;
}