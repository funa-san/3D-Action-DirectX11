/**
 * @file ItemHud.h
 * @brief 左下のアイテムの枠と、その上のお知らせ（取った人が変わった・スピン）
 */
#pragma once
#include "Game/UI/HudPainter.h"
#include "Game/UI/GameSceneUILayout.h"
#include "Game/Item/ItemSlot.h"

#include <memory>
#include <optional>

/// @brief 左下のアイテムの枠に出すもの
struct ItemView
{
    ItemSlotState state = ItemSlotState::Empty;
    float pickupRate = 0.0f; ///< 取得中のゲージ（0〜1）
    bool isBoosting = false; ///< ダッシュ中か
    ItemKind kind = ItemKind::Dash; ///< 持っているアイテム（Holding の時に使う）
};

/// @brief 「スピン！」「○P がスピン！」
struct OilNoticeView
{
    int victimSlot = 0; ///< 滑った人（何P。1始まり。0 なら自分）
};

/// @brief 「届いた順なら○P、触った時刻で○P の勝ち」
struct ItemNoticeView
{
    int winnerSlot = 0;       ///< 取った人（何P。1始まり）
    int firstArrivedSlot = 0; ///< 届いた順なら取っていた人（何P。1始まり）
};

class ItemHud
{
public:
    /// @brief 枠と印の画像を読み込む
    void Init(ID3D11Device* device);

    /// @brief 枠の中身を更新する（出すか・持ち物の様子）
    void SetItem(bool isVisible, const ItemView& item) { m_isVisible = isVisible; m_item = item; }

    /// @brief 取った人が変わったお知らせ（nullopt なら消す）
    void SetItemNotice(const std::optional<ItemNoticeView>& notice) { m_itemNotice = notice; }

    /// @brief オイルで滑ったお知らせ（nullopt なら消す）
    void SetOilNotice(const std::optional<OilNoticeView>& notice) { m_oilNotice = notice; }

    /// @brief 描く（出さない時は何もしない）
    void Draw(HudPainter& painter, const GameSceneUILayout& layout);

private:
    std::unique_ptr<Sprite2D> m_icons; ///< アイテムの枠・？・ダッシュ・オイルの印（横に並ぶ）

    ItemView m_item;
    bool m_isVisible = false;
    std::optional<ItemNoticeView> m_itemNotice;
    std::optional<OilNoticeView> m_oilNotice;
};
