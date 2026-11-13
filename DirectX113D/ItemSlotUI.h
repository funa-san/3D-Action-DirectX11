/**
 * @file ItemSlotUI.h
 * @brief 自車の持ち物を画面の下に出す（取得中のゲージ・持っているアイテム・取られた）
 * @details 絵を用意しなくても出せるよう ImGui で描く。持ち物の状態は ItemSlot から読むだけ
 */
#pragma once
#include <cstdint>

class ItemSlot;
struct ScreenLayout;

namespace ItemSlotUI
{
    /**
     * @brief 持ち物の枠を描く（ImGuiのフレーム内で呼ぶこと）
     * @details 位置と大きさは内部解像度（1280x720）で決め、layout でゲーム画面に合わせる。
     * ウィンドウの大きさや縦横比が変わっても、ゲーム画面の中では同じ場所・同じ大きさに出る
     * @param slot 持ち物
     * @param nowLocalMs 今のローカル時刻（取得中のゲージに使う）
     * @param isBoosting ダッシュ中か
     * @param layout 黒帯を除いたゲーム画面の位置と倍率
     */
    void Draw(const ItemSlot& slot, uint32_t nowLocalMs, bool isBoosting, const ScreenLayout& layout);

    /**
     * @brief 「届いた順なら○P、触った時刻で○P」を持ち物の枠の上に出す（ImGuiのフレーム内で呼ぶこと）
     * @details 時刻で決めたことで、届いた順とは違う人が取った時だけ出す
     * @param winnerSlot 取った人（何P。1始まり）
     * @param firstArrivedSlot 届いた順なら取っていた人（何P。1始まり）
     * @param layout 黒帯を除いたゲーム画面の位置と倍率
     */
    void DrawDecisionNotice(int winnerSlot, int firstArrivedSlot, const ScreenLayout& layout);
}