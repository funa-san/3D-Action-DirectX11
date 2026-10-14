/**
 * @file ItemSlotUI.h
 * @brief 自車の持ち物を画面の下に出す（取得中のゲージ・持っているアイテム・取られた）
 * @details 絵を用意しなくても出せるよう ImGui で描く。持ち物の状態は ItemSlot から読むだけ
 */
#pragma once
#include <cstdint>

class ItemSlot;

namespace ItemSlotUI
{
    /**
     * @brief 持ち物の枠を描く（ImGuiのフレーム内で呼ぶこと）
     * @param slot 持ち物
     * @param nowLocalMs 今のローカル時刻（取得中のゲージに使う）
     * @param isBoosting ダッシュ中か
     */
    void Draw(const ItemSlot& slot, uint32_t nowLocalMs, bool isBoosting);
}