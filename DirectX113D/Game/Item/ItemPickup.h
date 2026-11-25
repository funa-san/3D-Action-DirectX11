/**
 * @file ItemPickup.h
 * @brief アイテムの箱を取ったかを決める（オンラインはサーバーに頼み、ソロはその場で決める）
 * @details
 * RaceItemController から「決める」所だけを分けたもの。描画・車・コースを知らないので、
 * 偽物の通信の窓口（IRaceNetwork）を渡せば、ゲームを起動せずにテストで動かせる。
 * 箱そのもの（隠す・出す）は呼ぶ側が持ち、このクラスは「箱をどうするか」を返す
 */
#pragma once
#include "Game/Item/ItemSlot.h"
#include "Domain/Item/ItemOutcome.h"

#include <cstdint>
#include <optional>
#include <random>

class IRaceNetwork;

/// @brief 結果を受けて、箱をどうするか
struct ItemBoxChange
{
    bool isTaken = false;        ///< true: 戻る時刻まで隠す　false: 出し直す（誰も取っていなかった）
    uint32_t respawnLocalMs = 0; ///< 戻るローカル時刻（isTaken の時だけ意味がある）
};

/// @brief 「届いた順なら○P、触った時刻で○P」のお知らせ
struct ItemDecisionNotice
{
    int winnerSlot = 0;        ///< 取った人（何P。1始まり）
    int firstArrivedSlot = 0;  ///< 届いた順なら取っていた人（何P。1始まり）
    uint32_t untilLocalMs = 0; ///< 出しておく時刻
};

class ItemPickup
{
public:
    static constexpr uint32_t NOTICE_SHOW_MS = 2500; ///< 「届いた順なら○P、触った時刻で○P」を出しておく時間

    /**
     * @brief 使う通信の窓口と、ソロで何が出るかを決める乱数の種を受け取る
     * @param network レース中の通信の窓口
     * @param diceSeed ソロで箱から何が出るかを決める乱数の種（テストでは決めた値を渡すと、毎回同じ結果になる）
     */
    void Init(IRaceNetwork& network, uint32_t diceSeed);

    /// @brief アイテムを使えるか（オンラインは、時計合わせが済んでから。触れた時刻をサーバー時刻に直せないため）
    bool IsEnabled() const;

    /// @brief 箱を取りにいけるか（持っている間と、取得中は取れない）
    bool CanPickUp() const { return m_slot.CanPickUp(); }

    /**
     * @brief 箱に触れた（取得中のゲージを始める。呼ぶ側は箱をすぐ隠す）
     * @details オンラインは、取ったかをサーバーに「触れた時刻」で決めてもらうので、請求を送って待つ。
     *          ソロは取り合う相手がいないので、その場で決める
     * @return ソロでその場で決めた結果（呼ぶ側は箱を戻る時刻まで隠し、記録に残す）。オンラインなら nullopt
     */
    std::optional<ItemOutcome> Touch(uint8_t boxId, uint32_t touchLocalMs);

    /**
     * @brief サーバーが決めた取り合いの結果を、持ち物に反映する
     * @return 箱をどうするか
     */
    ItemBoxChange ApplyOutcome(const ItemOutcome& outcome, uint32_t nowLocalMs);

    /**
     * @brief ゲージを進める（終わったら持ち物に入れる・確定が来なければあきらめる）
     * @return あきらめた箱（呼ぶ側が出し直す。なければ nullopt）
     */
    std::optional<uint8_t> Update(uint32_t nowLocalMs) { return m_slot.Update(nowLocalMs); }

    /// @brief 持っているアイテムを使う（持っていなければ nullopt）
    std::optional<ItemKind> TryUse() { return m_slot.TryUse(); }

    /// @brief 持ち物（左下の表示に使う）
    const ItemSlot& GetSlot() const { return m_slot; }

    /// @brief 今出しておくお知らせ（出す時間が過ぎていれば nullopt）
    std::optional<ItemDecisionNotice> GetNotice(uint32_t nowLocalMs) const;

private:
    IRaceNetwork* m_network = nullptr;
    ItemSlot m_slot;                                ///< 自車の持ち物（取得中・持っている・取られた）
    std::mt19937 m_soloDice;                        ///< ソロで箱から何が出るかを決める（オンラインはサーバーが決める）
    std::optional<ItemDecisionNotice> m_notice;     ///< 時刻で決めたことで、取った人が変わった時のお知らせ
};
