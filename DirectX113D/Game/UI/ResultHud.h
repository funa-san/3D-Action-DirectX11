/**
 * @file ResultHud.h
 * @brief リザルトの画面（順位のバーとタイム・その後の選択）
 * @details 順位のバーは1位から順に右から滑り込み、そのたびに音を鳴らす
 */
#pragma once
#include "Game/UI/HudPainter.h"
#include "Game/UI/GameSceneUILayout.h"

#include <array>
#include <memory>

class ISoundPlayer;

/// @brief その人（1P〜4P）の名前の出し方（自分は YOU、bot は BOT 1 など）
struct PlayerName
{
    bool isBot = false; ///< ゲームの中の bot か
    int botNumber = 0;  ///< bot の番号（BOT の後ろに出す）
};

class ResultHud
{
public:
    /// @brief バー・タイムの数字・選択肢の画像を読み込み、音の窓口を受け取る
    void Init(ID3D11Device* device, ISoundPlayer& sound);

    /// @brief 順位のバーを出すアニメーションの時間を進める（ランキングに入った瞬間に最初から）
    void UpdateTimer(float dt, bool isRanking);

    /// @brief 自分が何Pか（-1 なら分からない。「YOU」を出す行）
    void SetLocalSlot(int localSlot) { m_localSlot = localSlot; }

    /// @brief 1P〜4P の名前
    void SetPlayerNames(const std::array<PlayerName, 4>& names) { m_names = names; }

    /**
     * @brief 順位のバーとタイムを描く
     * @param painter HUD の共通の描き方
     * @param layout HUD の配置
     * @param finalRanking 1位〜4位のプレイヤーインデックス(0〜3)の配列（いなければ -1）
     * @param finalTimes   1位〜4位のゴールタイムの配列（未完走は -1）
     */
    void DrawRanking(HudPainter& painter, const GameSceneUILayout& layout,
        const std::array<int, 4>& finalRanking, const std::array<float, 4>& finalTimes);

    /// @brief リザルトの後の選択肢（タイトル・ロビー・再戦）を描く
    void DrawSelect(HudPainter& painter, const GameSceneUILayout& layout, int cursorIndex);

    /// @brief プレビュー中なら、決まった並びで順位のバーを描く
    void DrawPreview(HudPainter& painter, const GameSceneUILayout& layout);

    void TogglePreview();                                       ///< 順位のバーのプレビューを切り替える
    bool IsPreviewActive() const { return m_isPreview; }        ///< プレビュー中か

private:
    ISoundPlayer* m_sound = nullptr;
    std::unique_ptr<Sprite2D> m_rankingBar; ///< 縦に 1位〜4位の帯
    std::unique_ptr<Sprite2D> m_timeDigits; ///< タイムの数字（7×2。「.」と「+」を足した）
    std::unique_ptr<Sprite2D> m_select;     ///< 文字だけ（縦に3つ）。板は描く時に敷く

    float m_animTimer = 0.0f;
    bool m_wasRanking = false;
    std::array<bool, 4> m_sePlayed{}; ///< 各順位のバーのSEを鳴らしたか（ランキングに入るたびに戻す）
    bool m_isPreview = false;

    int m_localSlot = -1;                ///< 「YOU」を出す行（自分が何Pか）
    std::array<PlayerName, 4> m_names{}; ///< 1P〜4P の名前

    /// @brief ランキングバー(1位〜4位)の1つを切り出す
    static void SetRankingBarUV(Sprite2D* sprite, int rankIndex);

    /// @brief タイムの文字(0〜9, コロン・点・ハイフン)の1つを切り出す
    static void SetTimeUV(Sprite2D* sprite, char character);
};
