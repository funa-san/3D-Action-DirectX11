/**
 * @file ItemSlot.h
 * @brief 自車の持ち物（取っている途中・持っている・取られた）
 * @details
 * 箱に触れたら、すぐに「取得中」のゲージを出す（仮の表示。楽観的な先行表示）。
 * 持ち物に入るのは「取ったことが確定した」かつ「ゲージが終わった」時。
 * 確定が早く届いても、ゲージは必ず PICKUP_SHOW_MS だけ見せる。回線の速さで、アイテムが出るはやさが変わらないようにするため
 * （決まるまでの時間を演出で隠す。レイテンシ・ハイディング）。
 * 確定が CLAIM_TIMEOUT_MS たっても来なければあきらめる。通信は知らない（確定・取り消しはシーンが伝える）
 */
#pragma once
#include "ItemRules.h"

#include <cstdint>
#include <optional>

 /// @brief 持ち物の状態
enum class ItemSlotState : uint8_t
{
    Empty,   ///< 何も持っていない
    Picking, ///< 箱に触れて、取得中のゲージを出している（確定待ち、またはゲージの途中）
    Holding, ///< 持っている（使える）
    Lost,    ///< 取れなかった（「取られた！」を少しの間だけ出す。次の箱は取れる）
};

class ItemSlot
{
public:
    static constexpr uint32_t PICKUP_SHOW_MS = 500;    ///< 取得中のゲージを見せる時間（結果が早く来ても、これだけは見せる）
    static constexpr uint32_t CLAIM_TIMEOUT_MS = 2000; ///< これだけ待っても確定が来なければ、あきらめる
    static constexpr uint32_t LOST_SHOW_MS = 1200;     ///< 「取られた！」を見せる時間

    /// @brief 何も持っていない状態に戻す（レースの始めに呼ぶ）
    void Reset();

    /// @brief 箱を取りにいけるか（持っている間と、取得中は取れない）
    bool CanPickUp() const { return m_state == ItemSlotState::Empty || m_state == ItemSlotState::Lost; }

    /**
     * @brief 箱に触れた（取得中のゲージを始める）
     * @param boxId 触れた箱
     * @param touchLocalMs 触れたローカル時刻（ゲージはここから数える）
     */
    void BeginPickup(uint8_t boxId, uint32_t touchLocalMs);

    /**
     * @brief 取ったことが確定した
     * @param boxId 確定した箱（取得中の箱と違えば何もしない）
     * @param kind 手に入れたアイテム（サーバーが決めたもの）
     */
    void Confirm(uint8_t boxId, ItemKind kind);

    /**
     * @brief 取れなかった
     * @param boxId 取れなかった箱（取得中の箱と違えば何もしない）
     * @param takenByOther 誰かに取られた（true なら「取られた！」を出す。false なら何も出さずに戻す）
     * @param nowLocalMs 今のローカル時刻
     */
    void Cancel(uint8_t boxId, bool takenByOther, uint32_t nowLocalMs);

    /**
     * @brief 時間で進む処理（ゲージが終わったら持ち物に入れる・確定が来なければあきらめる）
     * @param nowLocalMs 今のローカル時刻
     * @return あきらめた箱（シーンが箱を出し直すのに使う。なければ nullopt）
     */
    std::optional<uint8_t> Update(uint32_t nowLocalMs);

    /**
     * @brief 持っているアイテムを使う
     * @return 使ったアイテム（持っていなければ nullopt）
     */
    std::optional<ItemKind> TryUse();

    /// @brief 手に入れた（入れようとしている）アイテム。取得中・持っている時に意味がある
    ItemKind GetKind() const { return m_kind; }

    ItemSlotState GetState() const { return m_state; } ///< 今の状態

    /// @brief 取得中の箱（取得中でなければ nullopt）
    std::optional<uint8_t> GetPickingBox() const;

    /// @brief 取得中のゲージの進み具合（0〜1）
    float GetPickupRate(uint32_t nowLocalMs) const;

private:
    ItemSlotState m_state = ItemSlotState::Empty;
    uint8_t m_boxId = 0;          ///< 取得中の箱
    uint32_t m_pickupStartMs = 0; ///< ゲージを始めた時刻
    bool m_isConfirmed = false;   ///< 取ったことが確定したか
    ItemKind m_kind = ItemKind::Dash; ///< 手に入れたアイテム
    uint32_t m_lostStartMs = 0;   ///< 「取られた！」を出し始めた時刻

    /// @brief from から今までの経過時間（32bit の時刻が一周しても正しい。from が少し先なら 0）
    static uint32_t Elapsed(uint32_t fromMs, uint32_t nowMs)
    {
        const int32_t diffMs = static_cast<int32_t>(nowMs - fromMs);
        return diffMs > 0 ? static_cast<uint32_t>(diffMs) : 0;
    }
};