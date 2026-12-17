#include "Item/ItemArbiter.h"

#include <algorithm>

void ItemArbiter::Start(uint64_t goTimeMs)
{
    m_isActive = true;
    m_goTimeMs = goTimeMs;
    m_stats = ItemArbiterStats{};
    m_pending.clear();

    // 前のレースの箱の状態を消し、GO から取れるようにする
    for (Box& box : m_boxes)
    {
        box = Box{};
        box.availableFromMs = goTimeMs;
    }
}

void ItemArbiter::Stop()
{
    m_isActive = false;
    m_pending.clear();
}

ItemClaimStatus ItemArbiter::Claim(uint8_t clientId, uint8_t boxId, uint32_t touchServerMs, const ProgressTrail& trail, uint64_t nowMs)
{
    if (!m_isActive || nowMs < m_goTimeMs) return ItemClaimStatus::NotStarted;
    if (boxId >= ITEM_BOXES.size()) return ItemClaimStatus::UnknownBox;

    const uint64_t touchMs = ClampTouchTime(touchServerMs, nowMs);

    for (const PendingClaim& pending : m_pending)
    {
        if (pending.clientId == clientId && pending.boxId == boxId) return ItemClaimStatus::Duplicate;
    }

    // 触った時刻の座標がまだ届いていなければ、最後に届いた古い座標で判定せず、届くのを待つ
    // （請求は TCP、座標は UDP。回線によっては座標の方が遅れて届く）
    if (!trail.HasStateAtOrAfter(clientId, touchMs))
    {
        m_pending.push_back(PendingClaim{ clientId, boxId, touchMs, nowMs });
        ++m_stats.waited;
        return ItemClaimStatus::Pending;
    }

    return Judge(clientId, boxId, touchMs, trail, nowMs);
}

ItemClaimStatus ItemArbiter::Judge(uint8_t clientId, uint8_t boxId, uint64_t touchMs, const ProgressTrail& trail, uint64_t nowMs)
{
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
        box.decideAtMs = nowMs + m_config.decisionWindowMs;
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

void ItemArbiter::Update(uint64_t nowMs, const ProgressTrail& trail,
    std::vector<ItemDecision>& outDecisions, std::vector<ItemDeferredClaim>& outDeferred)
{
    if (!m_isActive) return;

    // 先に、待っていた請求を窓に入れる（窓が閉じる前に間に合えば、その請求も取り合いに加わる）
    ResolvePending(nowMs, trail, outDeferred);

    for (size_t i = 0; i < m_boxes.size(); ++i)
    {
        Box& box = m_boxes[i];
        RespawnIfDue(box, nowMs);

        if (box.phase != BoxPhase::Deciding || nowMs < box.decideAtMs) continue;

        // 座標を待っている請求は、一番早く触った人のものかもしれない。待つ上限までは決めない
        if (HasPending(static_cast<uint8_t>(i))) continue;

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

void ItemArbiter::ResolvePending(uint64_t nowMs, const ProgressTrail& trail, std::vector<ItemDeferredClaim>& outDeferred)
{
    // 届いた順に判定する（同じ箱の窓に入る順番が、請求が届いた順のままになる）
    std::erase_if(m_pending, [&](const PendingClaim& pending)
        {
            const bool hasArrived = trail.HasStateAtOrAfter(pending.clientId, pending.touchMs);
            const uint64_t waitedMs = nowMs - pending.receivedMs;
            if (!hasArrived && waitedMs < m_config.positionWaitMs) return false;

            // 待つ上限を過ぎた時は、それまでに届いた座標で判定する（少し前の値で答えられる範囲なら判定でき、無ければ断る）
            const ItemClaimStatus status = Judge(pending.clientId, pending.boxId, pending.touchMs, trail, nowMs);
            outDeferred.push_back(ItemDeferredClaim{ pending.clientId, pending.boxId, status, waitedMs });
            return true;
        });
}

bool ItemArbiter::HasPending(uint8_t boxId) const
{
    return std::any_of(m_pending.begin(), m_pending.end(), [boxId](const PendingClaim& p) { return p.boxId == boxId; });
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