/**
 * @file RaceItemController.h
 * @brief レース中のアイテム（箱・持ち物・ダッシュ）とオイルをまとめて動かす
 * @details
 * 前は GameScene が直接持っていた処理を、1つの責任（アイテムとオイル）としてここに分けた（単一責任の原則）。
 * 箱に触れたか・オイルを踏んだかは物理の1ステップごとに、結果の反映と使う操作はフレームごとに行う。
 * 取ったかを決めるのは、オンラインならサーバー（触れた時刻で決める）、ソロならこのクラス（その場で確定）。
 * 通信は IRaceNetwork だけを知る（具体的な通信のクラスには依存しない）
 */
#pragma once
#include "ItemBoxField.h"
#include "ItemSlot.h"
#include "OilSpots.h"
#include "OilRenderer.h"
#include "ItemOutcome.h"
#include "Component.h"

#include <d3d11.h>
#include <DirectXMath.h>
#include <cstdint>
#include <optional>
#include <random>

class IRaceNetwork;
class ReplayRecorder;
class CarController;
class StageManager;
class GameSceneUI;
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
     * @param recorder リプレイの記録（触れた・取った出来事を残す）
     * @param car 自車（操作できるか・ダッシュ・スピンを読む・始める）
     * @param pose 物理が動かす自車の姿勢（触れた・踏んだの判定と、オイルを置く場所に使う）
     * @param input アイテムを使う操作を読む入力の窓口
     */
    void Init(ID3D11Device* device, const StageManager& stage, IRaceNetwork& network,
        ReplayRecorder& recorder, CarController& car, const TransformData& pose, const IInputDevice& input);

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

    /// @brief 箱と置かれたオイルを描く（どちらも少し透けるので、不透明な物を描いた後に呼ぶ）
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, uint32_t nowMs);

    /**
     * @brief 左下の持ち物と、お知らせ（スピン・取った人）を UI に渡す
     * @param ui レースの UI
     * @param isRacing 走っている間か（GO の表示中とレース中。それ以外では出さない）
     * @param nowMs 今の時刻（ゲージとお知らせを出しておく時間に使う）
     */
    void UpdateHud(GameSceneUI& ui, bool isRacing, uint32_t nowMs) const;

private:
    static constexpr uint32_t ITEM_NOTICE_SHOW_MS = 2500; ///< 「届いた順なら○P、触った時刻で○P」を出しておく時間
    static constexpr uint32_t OIL_NOTICE_SHOW_MS = 1500;  ///< 「スピン！」「○P がスピン！」を出しておく時間

    IRaceNetwork* m_network = nullptr;
    ReplayRecorder* m_recorder = nullptr;
    CarController* m_car = nullptr;
    const TransformData* m_pose = nullptr;
    const IInputDevice* m_input = nullptr;

    ItemBoxField m_itemBoxes;  ///< コースに置いた箱（置き場所・見えているか・触れたか）
    ItemSlot m_itemSlot;       ///< 自車の持ち物（取得中・持っている・取られた）
    OilSpots m_oils;           ///< コースに置かれたオイル（自分が置いたもの・届いたもの。踏んだかもここで調べる）
    OilRenderer m_oilRenderer; ///< オイルの見た目
    uint8_t m_oilPlaceSeq = 0; ///< 自分が置いたオイルに付ける番号（サーバーの返事と結び付ける）
    std::mt19937 m_soloDice{ std::random_device{}() }; ///< ソロで箱から何が出るかを決める（オンラインはサーバーが決める）

    /// @brief 「届いた順なら○P、触った時刻で○P」のお知らせ（時刻で決めたことで、取った人が変わった時だけ出す）
    struct ItemDecisionNotice
    {
        int winnerSlot = 0;        ///< 取った人（何P。1始まり）
        int firstArrivedSlot = 0;  ///< 届いた順なら取っていた人（何P。1始まり）
        uint32_t untilLocalMs = 0; ///< 出しておく時刻
    };
    std::optional<ItemDecisionNotice> m_itemNotice;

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
