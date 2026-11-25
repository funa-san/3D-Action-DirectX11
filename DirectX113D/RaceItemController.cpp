#include "RaceItemController.h"
#include "IRaceNetwork.h"
#include "ReplayRecorder.h"
#include "CarController.h"
#include "StageManager.h"
#include "GameSceneUI.h"
#include "TransformData.h"
#include "FixedStepTimer.h"
#include "IInputDevice.h"

#include <cmath>

void RaceItemController::Init(ID3D11Device* device, const StageManager& stage, IRaceNetwork& network,
    ReplayRecorder& recorder, CarController& car, const TransformData& pose, const IInputDevice& input)
{
    m_network = &network;
    m_recorder = &recorder;
    m_car = &car;
    m_pose = &pose;
    m_input = &input;

    // アイテムの箱は、コースの中心線をもとに置く（コースを読み込んだ後）
    m_itemBoxes.Init(device, stage);
    m_oilRenderer.Init(device);
}

bool RaceItemController::IsEnabled() const
{
    if (!m_network) return false;

    // オンラインは、時計合わせが済んでから（触れた時刻をサーバー時刻に直して送るため）
    return !m_network->IsOnlineMode() || m_network->IsClockSynced();
}

void RaceItemController::Update(uint32_t frameNowMs)
{
    if (!m_car || !m_input || !IsEnabled()) return;

    // サーバーが決めた取り合いの結果を反映する（受信は済んでいる）。リプレイにも残す
    for (const ItemOutcome& outcome : m_network->GetItemOutcomes())
    {
        ApplyItemOutcome(outcome, frameNowMs);
        m_recorder->RecordItemResult(outcome, frameNowMs);
    }

    // 届いたオイルを出し、消える時刻が来たオイルを消す
    ApplyOilUpdates(frameNowMs);
    m_oils.RemoveExpired(frameNowMs);

    // 戻る時刻が来た箱を出す
    m_itemBoxes.Update(frameNowMs);

    // 取得中のゲージを進める。確定が来ないまま時間切れになった箱は、出し直す
    if (const std::optional<uint8_t> timedOutBox = m_itemSlot.Update(frameNowMs))
    {
        m_itemBoxes.MarkAvailable(*timedOutBox);
    }

    // 持っているアイテムを使う（操作できる間だけ。スピン中は使えない。ダッシュはこのフレームの物理から効く）
    const bool isUsePressed = m_input->GetKeyTrigger(VK_E) || m_input->GetButtonTrigger(XINPUT_LEFT_SHOULDER);
    if (!isUsePressed || !m_car->IsControlEnabled() || m_car->IsSpinning()) return;

    if (const std::optional<ItemKind> used = m_itemSlot.TryUse())
    {
        if (*used == ItemKind::Oil) PlaceOil(frameNowMs);
        else m_car->StartBoost(frameNowMs + BOOST_DURATION_MS);
    }
}

void RaceItemController::OnPhysicsStep(const DirectX::XMFLOAT2& posBeforeStep, const FixedStepInfo& step)
{
    if (!m_car) return;

    // 押し戻しまで終わった位置で、箱に触れたかを調べる（触れた瞬間の時刻はステップの中で補間する）
    CheckItemTouch(posBeforeStep, step);

    // オイルを踏んだかも、同じ位置と時刻で調べる（踏んだかは自分の画面で決める）
    CheckOilHit(step);
}

void RaceItemController::PlaceOil(uint32_t nowLocalMs)
{
    // 車の真後ろに置く。車のモデルは (sin(向き), cos(向き)) に後ろを向けているので、後ろは +(sin, cos) の側
    // （置いた瞬間に自分で踏まない距離）
    const float yawRad = DirectX::XMConvertToRadians(m_pose->rotY);
    const DirectX::XMFLOAT3 pos = {
        m_pose->posX + std::sin(yawRad) * OIL_DROP_BEHIND,
        m_pose->posY,
        m_pose->posZ + std::cos(yawRad) * OIL_DROP_BEHIND };

    // 自分の画面には、サーバーの返事を待たずにすぐ出す（手応えを遅らせない）。オンラインならサーバーに伝える
    const uint8_t placeSeq = ++m_oilPlaceSeq;
    m_oils.AddOwn(m_network->GetMyClientId(), placeSeq, pos, nowLocalMs);
    m_network->SendOilPlace(placeSeq, pos, nowLocalMs);
}

void RaceItemController::CheckOilHit(const FixedStepInfo& step)
{
    if (!m_car->IsControlEnabled() || m_car->IsFinished() || m_car->IsSpinning()) return;

    // 踏んだかは自分の画面で決める（オイルは動かないので先読みが要らず、自分の車の位置がいちばん正確なのはこの画面）
    const std::optional<OilHit> hit = m_oils.FindHit(m_pose->posX, m_pose->posZ, step.timeMs);
    if (!hit) return;

    m_car->StartSpin(step.timeMs + OIL_SPIN_MS);
    m_oilNotice = OilNotice{ 0, step.timeMs + OIL_NOTICE_SHOW_MS };

    // サーバーに伝えて、置いた人にも知らせてもらう（自分が置いたばかりで、まだ番号の無いオイルは伝えない）
    if (hit->oilId) m_network->SendOilHit(*hit->oilId, step.timeMs);
}

void RaceItemController::ApplyOilUpdates(uint32_t nowLocalMs)
{
    const uint8_t myId = m_network->GetMyClientId();

    for (const OilPlacement& placement : m_network->GetOilPlacements())
    {
        m_oils.Apply(placement, myId, nowLocalMs);
    }

    // 自分のオイルで誰かが滑ったら知らせる（滑った車の動きそのものは、その人の車の状態で届く）
    for (const OilHitNotice& hit : m_network->GetOilHits())
    {
        if (hit.victimId == myId) continue;
        if (m_oils.FindOwner(hit.oilId) != std::optional<uint8_t>(myId)) continue;
        m_oilNotice = OilNotice{ m_network->GetRaceSlot(hit.victimId) + 1, nowLocalMs + OIL_NOTICE_SHOW_MS };
    }
}

void RaceItemController::CheckItemTouch(const DirectX::XMFLOAT2& from, const FixedStepInfo& step)
{
    if (!IsEnabled() || !m_car->IsControlEnabled() || m_car->IsFinished()) return;

    // 持っている間と、取得中は、箱を素通りする（箱も消えない）
    if (!m_itemSlot.CanPickUp()) return;

    const DirectX::XMFLOAT2 to = { m_pose->posX, m_pose->posZ };
    const std::optional<ItemBoxTouch> touch =
        m_itemBoxes.FindTouch(from, to, step.timeMs - FixedStepTimer::STEP_MS, step.timeMs);
    if (!touch) return;

    // 触れたらすぐ、仮に取った表示にする（箱を隠して、取得中のゲージを出す）。リプレイにも残す
    m_itemBoxes.MarkPending(touch->boxId);
    m_itemSlot.BeginPickup(touch->boxId, touch->touchLocalMs);
    m_recorder->RecordItemTouch(touch->boxId, touch->touchLocalMs);

    if (m_network->IsOnlineMode())
    {
        // オンラインは、取ったかをサーバーが「触れた時刻」で決める。確定か取り消しが届くまで、ゲージで待つ
        m_network->SendItemClaim(touch->boxId, touch->touchLocalMs);
        return;
    }

    // ソロは取り合う相手がいないので、その場で確定する（箱は触れた時刻から決まった時間で戻る）
    ItemOutcome soloOutcome;
    soloOutcome.boxId = touch->boxId;
    soloOutcome.winnerId = m_network->GetMyClientId();
    soloOutcome.firstArrivedId = m_network->GetMyClientId();
    soloOutcome.respawnLocalMs = touch->touchLocalMs + ITEM_RESPAWN_MS;

    // 何が出るかは、ソロでは自分で決める（オンラインと同じ割合）
    std::uniform_int_distribution<int> percent(0, 99);
    soloOutcome.itemKind = (percent(m_soloDice) < OIL_CHANCE_PERCENT) ? ItemKind::Oil : ItemKind::Dash;

    m_itemBoxes.MarkTaken(soloOutcome.boxId, soloOutcome.respawnLocalMs);
    m_itemSlot.Confirm(soloOutcome.boxId, soloOutcome.itemKind);
    m_recorder->RecordItemResult(soloOutcome, touch->touchLocalMs);
}

void RaceItemController::ApplyItemOutcome(const ItemOutcome& outcome, uint32_t nowLocalMs)
{
    // 誰も取っていない（自分の請求を受け付けなかった）。仮に取った表示だけを取り消す
    if (!outcome.winnerId)
    {
        m_itemSlot.Cancel(outcome.boxId, false, nowLocalMs);
        m_itemBoxes.MarkAvailable(outcome.boxId);
        return;
    }

    // 箱は、サーバーが決めた時刻まで全員の画面で隠す
    m_itemBoxes.MarkTaken(outcome.boxId, outcome.respawnLocalMs);

    // 自分が取ったなら確定（ゲージが終わったら持ち物に入る）、取られたなら「取られた！」
    // 取得中の箱でなければ、どちらも何もしない
    if (*outcome.winnerId == m_network->GetMyClientId())
    {
        m_itemSlot.Confirm(outcome.boxId, outcome.itemKind);
    }
    else
    {
        m_itemSlot.Cancel(outcome.boxId, true, nowLocalMs);
    }

    // 時刻で決めたことで、届いた順とは違う人が取った時は、画面で知らせる
    if (outcome.firstArrivedId != *outcome.winnerId)
    {
        m_itemNotice = ItemDecisionNotice{
            m_network->GetRaceSlot(*outcome.winnerId) + 1,
            m_network->GetRaceSlot(outcome.firstArrivedId) + 1,
            nowLocalMs + ITEM_NOTICE_SHOW_MS };
    }
}

void RaceItemController::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, uint32_t nowMs)
{
    if (!IsEnabled()) return;

    // アイテムの箱（少し透けるので、不透明な物体の後に描く）
    m_itemBoxes.Draw(context, view, proj, nowMs);

    // 置かれたオイル（半透明。道の少し上に平たく描く）
    m_oilRenderer.Draw(context, view, proj, m_oils, nowMs);
}

void RaceItemController::UpdateHud(GameSceneUI& ui, bool isRacing, uint32_t nowMs) const
{
    // 走っている間は、持ち物を左下に出す（2D の HUD と同じ画像の作りで描く）
    const bool showItem = IsEnabled() && m_car && isRacing;
    ItemView item;
    if (showItem)
    {
        item.state = m_itemSlot.GetState();
        item.pickupRate = m_itemSlot.GetPickupRate(nowMs);
        item.isBoosting = m_car->IsBoosting();
        item.kind = m_itemSlot.GetKind();
    }
    ui.UpdateItem(showItem, item);

    // 「スピン！」「○P がスピン！」は、少しの間だけ出す
    std::optional<OilNoticeView> oilNotice;
    if (showItem && m_oilNotice && static_cast<int32_t>(nowMs - m_oilNotice->untilLocalMs) < 0)
    {
        oilNotice = OilNoticeView{ m_oilNotice->victimSlot };
    }
    ui.UpdateOilNotice(oilNotice);

    // 「届いた順なら○P、触った時刻で○P」は、少しの間だけ出す
    std::optional<ItemNoticeView> notice;
    if (showItem && m_itemNotice && static_cast<int32_t>(nowMs - m_itemNotice->untilLocalMs) < 0)
    {
        notice = ItemNoticeView{ m_itemNotice->winnerSlot, m_itemNotice->firstArrivedSlot };
    }
    ui.UpdateItemNotice(notice);
}
