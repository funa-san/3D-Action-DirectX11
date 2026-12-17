/**
 * @file ItemHud.h
 * @brief 左下のアイテムの枠と、その上のお知らせ（取った人が変わった・スピン）
 */
#pragma once
#include "Game/UI/HudPainter.h"
#include "Game/UI/GameSceneUILayout.h"
#include "Game/Item/ItemHudState.h" // 出す中身（ItemView など）はアイテムの側が決める

#include <memory>
#include <optional>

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
