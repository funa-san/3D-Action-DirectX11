#include "Game/Item/RaceItemController.h"
#include "Network/Session/IRaceNetwork.h"
#include "Game/Car/CarController.h"
#include "Game/Stage/StageManager.h"
#include "Engine/Utility/TransformData.h"
#include "Engine/Core/FixedStepTimer.h"
#include "Engine/Input/IInputDevice.h"

#include <cmath>
#include <random>

void RaceItemController::Init(ID3D11Device* device, const StageManager& stage, IRaceNetwork& network,
    ItemEventQueue& events, CarController& car, const TransformData& pose, const IInputDevice& input)
{
    m_network = &network;
    m_events = &events;
    m_car = &car;
    m_pose = &pose;
    m_input = &input;

    // 取ったかを決める部品（ソロで何が出るかは、レースごとに違う乱数で決める）
    m_pickup.Init(network, std::random_device{}());
    m_otherCars.Reset();

    // アイテムの箱は、コースの中心線をもとに置く（コースを読み込んだ後）
    m_itemBoxes.Init(device, stage);
    m_oilRenderer.Init(device);
}

bool RaceItemController::IsEnabled() const
{
    return m_pickup.IsEnabled();
}

void RaceItemController::Update(uint32_t frameNowMs)
{
    if (!m_car || !m_input || !IsEnabled()) return;

    // サーバーが決めた取り合いの結果を反映する（受信は済んでいる）。決まったことを知らせる（リプレイの記録などが受け取る）
    for (const ItemOutcome& outcome : m_network->GetItemOutcomes())
    {
        ApplyItemOutcome(outcome, frameNowMs);
        m_events->Post(ItemOutcomeDecided{ outcome, frameNowMs });
    }

    // 届いたオイルを出し、消える時刻が来たオイルを消す
    ApplyOilUpdates(frameNowMs);
    m_oils.RemoveExpired(frameNowMs);

    // 戻る時刻が来た箱を出す
    m_itemBoxes.Update(frameNowMs);

    // 取得中のゲージを進める。確定が来ないまま時間切れになった箱は、出し直す
    if (const std::optional<uint8_t> timedOutBox = m_pickup.Update(frameNowMs))
    {
        m_itemBoxes.MarkAvailable(*timedOutBox);
    }

    // 持っているアイテムを使う（操作できる間だけ。スピン中は使えない。ダッシュはこのフレームの物理から効く）
    const bool isUsePressed = m_input->GetKeyTrigger(VK_E) || m_input->GetButtonTrigger(XINPUT_LEFT_SHOULDER);
    if (!isUsePressed || !m_car->IsControlEnabled() || m_car->IsSpinning()) return;

    if (const std::optional<ItemKind> used = m_pickup.TryUse())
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

void RaceItemController::UpdateOtherCars(const std::vector<OtherCarSample>& cars, uint32_t frameNowMs)
{
    if (!IsEnabled() || !m_network->IsOnlineMode()) return;

    m_otherCars.Update(cars, m_otherMoves);
    for (const OtherCarMove& move : m_otherMoves)
    {
        // 時刻はサーバーに送らないので使わない（触れた箱が分かればいい）
        const std::optional<ItemBoxTouch> touch = m_itemBoxes.FindTouch(move.from, move.to, frameNowMs, frameNowMs);
        if (!touch) continue;

        // 見た目だけ先に隠す。取ったかはサーバーが決め、結果が届けば戻る時刻まで隠し直す
        m_itemBoxes.MarkHiddenByOther(touch->boxId, frameNowMs + OTHER_TOUCH_HIDE_MS);
    }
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

        // 他車がオイルを置いた＝持っていたアイテムを使った（これからは箱を通れば取れる）
        if (placement.ownerId != myId) m_otherCars.OnItemUsed(placement.ownerId);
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
    if (!m_pickup.CanPickUp()) return;

    const DirectX::XMFLOAT2 to = { m_pose->posX, m_pose->posZ };
    const std::optional<ItemBoxTouch> touch =
        m_itemBoxes.FindTouch(from, to, step.timeMs - FixedStepTimer::STEP_MS, step.timeMs);
    if (!touch) return;

    // 触れたらすぐ、仮に取った表示にする（箱を隠して、取得中のゲージを出す）。触れたことを知らせる
    m_itemBoxes.MarkPending(touch->boxId);
    m_events->Post(ItemBoxTouched{ touch->boxId, touch->touchLocalMs });

    // 取ったかを決める（オンラインはサーバーに頼む。ソロはその場で決まるので、箱を戻る時刻まで隠して、決まったことを知らせる）
    if (const std::optional<ItemOutcome> soloOutcome = m_pickup.Touch(touch->boxId, touch->touchLocalMs))
    {
        m_itemBoxes.MarkTaken(soloOutcome->boxId, soloOutcome->respawnLocalMs);
        m_events->Post(ItemOutcomeDecided{ *soloOutcome, touch->touchLocalMs });
    }
}

void RaceItemController::ApplyItemOutcome(const ItemOutcome& outcome, uint32_t nowLocalMs)
{
    // 持ち物とお知らせは ItemPickup が決める。箱は返ってきた指示どおりに隠す・出す
    const ItemBoxChange change = m_pickup.ApplyOutcome(outcome, nowLocalMs);

    // 他車が取ったら、使うまでは箱を通っても取れない（その車の画面では箱が消えないので、こちらでも隠さない）
    if (outcome.winnerId && *outcome.winnerId != m_network->GetMyClientId())
    {
        m_otherCars.OnItemWon(*outcome.winnerId);
    }

    if (change.isTaken)
    {
        m_itemBoxes.MarkTaken(outcome.boxId, change.respawnLocalMs);
    }
    else
    {
        m_itemBoxes.MarkAvailable(outcome.boxId);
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

ItemHudState RaceItemController::GetHudState(bool isRacing, uint32_t nowMs) const
{
    ItemHudState hud;

    // 走っている間は、持ち物を左下に出す（2D の HUD と同じ画像の作りで描く）
    hud.isVisible = IsEnabled() && m_car && isRacing;
    if (!hud.isVisible) return hud;

    hud.item.state = m_pickup.GetSlot().GetState();
    hud.item.pickupRate = m_pickup.GetSlot().GetPickupRate(nowMs);
    hud.item.isBoosting = m_car->IsBoosting();
    hud.item.kind = m_pickup.GetSlot().GetKind();

    // 「スピン！」「○P がスピン！」は、少しの間だけ出す
    if (m_oilNotice && static_cast<int32_t>(nowMs - m_oilNotice->untilLocalMs) < 0)
    {
        hud.oilNotice = OilNoticeView{ m_oilNotice->victimSlot };
    }

    // 「届いた順なら○P、触った時刻で○P」は、少しの間だけ出す
    if (const std::optional<ItemDecisionNotice> active = m_pickup.GetNotice(nowMs))
    {
        hud.notice = ItemNoticeView{ active->winnerSlot, active->firstArrivedSlot };
    }
    return hud;
}
