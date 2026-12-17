/**
 * @file RaceItemController.h
 * @brief レース中のアイテム（箱・持ち物・ダッシュ）とオイルをまとめて動かす
 * @details
 * 前は GameScene が直接持っていた処理を、1つの責任（アイテムとオイル）としてここに分けた（単一責任の原則）。
 * 箱に触れたか・オイルを踏んだかは物理の1ステップごとに、結果の反映と使う操作はフレームごとに行う。
 * 取ったかを決めるのは、オンラインならサーバー（触れた時刻で決める）、ソロならこのクラス（その場で確定）。
 * 通信は IRaceNetwork だけを知る（具体的な通信のクラスには依存しない）。
 *
 * リプレイと UI は知らない（ゲームの層の中で、アイテムはリプレイと UI より下にある）
 * - 触れた・取ったは ItemEventQueue に知らせるだけ。リプレイの記録は受け手の側で登録する
 * - HUD に出す中身は GetHudState で見せるだけ。UI に渡すのはシーン
 */
#pragma once
#include "Game/Item/ItemBoxField.h"
#include "Game/Item/ItemPickup.h"
#include "Game/Item/OilSpots.h"
#include "Game/Item/OilRenderer.h"
#include "Game/Item/ItemEvents.h"
#include "Game/Item/ItemHudState.h"
#include "Game/Item/OtherCarTouchTracker.h"
#include "Domain/Item/ItemOutcome.h"
#include "Engine/Object/Component.h"

#include <d3d11.h>
#include <DirectXMath.h>
#include <cstdint>
#include <optional>
#include <vector>

class IRaceNetwork;
class CarController;
class StageManager;
class IInputDevice;
struct TransformData;

class RaceItemController
{
public:
    /**
     * @brief 箱とオイルの見た目を作り、使う部品を受け取る（コースと自車を作った後に呼ぶ）
     * @param device D3D11デバイス
     * @param stage コース（箱はコースの中心線をもとに置く）
     * @param network レース中の通信の窓口
     * @param events 触れた・取ったを知らせる先（誰が受け取るかは知らない）
     * @param car 自車（操作できるか・ダッシュ・スピンを読む・始める）
     * @param pose 物理が動かす自車の姿勢（触れた・踏んだの判定と、オイルを置く場所に使う）
     * @param input アイテムを使う操作を読む入力の窓口
     */
    void Init(ID3D11Device* device, const StageManager& stage, IRaceNetwork& network,
        ItemEventQueue& events, CarController& car, const TransformData& pose, const IInputDevice& input);

    /// @brief アイテムを使えるか（オンラインは、時計合わせが済んでから。触れた時刻をサーバー時刻に直せないため）
    bool IsEnabled() const;

    /**
     * @brief 届いた結果とオイルを反映し、箱を戻し、持っているアイテムを使う（受信の後、物理の前に毎フレーム呼ぶ）
     * @param frameNowMs このフレームの現在時刻
     */
    void Update(uint32_t frameNowMs);

    /**
     * @brief 物理の1ステップの後に、箱に触れたか・オイルを踏んだかを調べる（衝突の押し戻しの後に呼ぶ）
     * @param posBeforeStep ステップの前の自車の位置（XZ。このステップで動いた線分で箱に触れたかを調べる）
     * @param step このステップの時間と、表す時刻
     */
    void OnPhysicsStep(const DirectX::XMFLOAT2& posBeforeStep, const FixedStepInfo& step);

    /**
     * @brief 他車が箱を通ったら、見た目だけ先に隠す（他車を描く位置を決めた後に毎フレーム呼ぶ。オンラインだけ）
     * @details 取ったかを決めるのは今までどおりサーバー。結果が届けば確定し、届かなければ OTHER_TOUCH_HIDE_MS で出し直す
     * @param cars 描いている他車の位置と様子
     * @param frameNowMs このフレームの現在時刻
     */
    void UpdateOtherCars(const std::vector<OtherCarSample>& cars, uint32_t frameNowMs);

    /// @brief 箱と置かれたオイルを描く（どちらも少し透けるので、不透明な物を描いた後に呼ぶ）
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, uint32_t nowMs);

    /**
     * @brief 左下の持ち物と、お知らせ（スピン・取った人）に出す中身を決める（描くのは UI）
     * @param isRacing 走っている間か（GO の表示中とレース中。それ以外では出さない）
     * @param nowMs 今の時刻（ゲージとお知らせを出しておく時間に使う）
     * @return このフレームに HUD へ出すもの
     */
    ItemHudState GetHudState(bool isRacing, uint32_t nowMs) const;

private:
    static constexpr uint32_t OIL_NOTICE_SHOW_MS = 1500;  ///< 「スピン！」「○P がスピン！」を出しておく時間

    /// 他車が通って隠した箱を、結果が届かないまま出し直すまでの時間
    /// （サーバーが座標を待つ上限 500ms ＋ 取り合いの窓 100ms ＋ 往復の分。請求が断られた時は本人にしか知らせが来ない）
    static constexpr uint32_t OTHER_TOUCH_HIDE_MS = 1000;

    IRaceNetwork* m_network = nullptr;
    ItemEventQueue* m_events = nullptr; ///< 触れた・取ったの知らせ先（持ち主は GameScene）
    CarController* m_car = nullptr;
    const TransformData* m_pose = nullptr;
    const IInputDevice* m_input = nullptr;

    ItemBoxField m_itemBoxes;  ///< コースに置いた箱（置き場所・見えているか・触れたか）
    ItemPickup m_pickup;       ///< 取ったかを決める（持ち物・ソロの乱数・取った人のお知らせ。描画を知らないのでテストできる）
    OilSpots m_oils;           ///< コースに置かれたオイル（自分が置いたもの・届いたもの。踏んだかもここで調べる）
    OilRenderer m_oilRenderer; ///< オイルの見た目
    uint8_t m_oilPlaceSeq = 0; ///< 自分が置いたオイルに付ける番号（サーバーの返事と結び付ける）
    OtherCarTouchTracker m_otherCars;        ///< 他車が動いた線分と、アイテムを持っているか
    std::vector<OtherCarMove> m_otherMoves;  ///< このフレームの他車の線分（毎フレーム使い回す）

    /// @brief 「スピン！」「○P がスピン！」のお知らせ
    struct OilNotice
    {
        int victimSlot = 0;        ///< 滑った人（何P。1始まり。0 なら自分）
        uint32_t untilLocalMs = 0; ///< 出しておく時刻
    };
    std::optional<OilNotice> m_oilNotice;

    /// @brief 物理の1ステップで箱に触れたかを調べ、触れたら仮に取った表示にする
    void CheckItemTouch(const DirectX::XMFLOAT2& from, const FixedStepInfo& step);

    /// @brief サーバーが決めた取り合いの結果を、箱と持ち物に反映する（仮に取った表示を確定、または取り消す）
    void ApplyItemOutcome(const ItemOutcome& outcome, uint32_t nowLocalMs);

    /// @brief 持っているオイルを車の後ろに置く（自分の画面にはすぐ出し、オンラインならサーバーに伝える）
    void PlaceOil(uint32_t nowLocalMs);

    /// @brief 物理の1ステップでオイルを踏んだかを調べ、踏んだらスピンを始める（自分の画面で決める）
    void CheckOilHit(const FixedStepInfo& step);

    /// @brief 届いたオイルの知らせを反映する（置かれたオイルを出す・自分のオイルで誰かが滑ったら知らせる）
    void ApplyOilUpdates(uint32_t nowLocalMs);
};
