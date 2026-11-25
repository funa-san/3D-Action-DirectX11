/**
 * @file HudPainter.h
 * @brief レース画面の2D UI（HUD）の部品が共通で使う画像・文字・色
 * @details
 * 板・帯の白い画像に色を掛けて描く道具と、いくつもの部品で使い回す画像（板・白い四角・小さな文字・
 * 速度の数字・P の札）と UI2 の文字をここにまとめる。部品ごとに同じ画像を読み込まないようにするため。
 * 画像の中身（切り出す位置や色）は描く直前に部品が決める
 */
#pragma once
#include "Engine/Graphics/Sprite/Sprite2D.h"
#include "Game/UI/UI2Text.h"

#include <d3d11.h>
#include <memory>

/// @brief 色（r, g, b）
struct HudRgb { float r, g, b; };

/// @brief HUD で使う色（画像と同じ値。部品ごとにばらばらに決めないよう、ここにまとめる）
namespace HudColors
{
    /// 何位か（金・銀・銅・灰）の色。画像（ui2_player / ui2_rank）と同じ値
    inline constexpr HudRgb RANK[4] = { { 0.94f, 0.77f, 0.23f }, { 0.83f, 0.85f, 0.87f }, { 0.82f, 0.52f, 0.28f }, { 0.55f, 0.58f, 0.64f } };
    inline constexpr HudRgb PLATE = { 0.04f, 0.05f, 0.06f };     ///< 黒い板（ほぼ黒）
    inline constexpr HudRgb INK = { 0.04f, 0.05f, 0.06f };       ///< 白い板の上の文字
    inline constexpr HudRgb SPEED_HOT = { 0.85f, 0.15f, 0.17f }; ///< 赤（選んでいる行の線）

    // 回線の様子・お知らせの文字の色：良い（白）・少し悪い（黄）・悪い（赤）。黄と赤は 3P と 1P の色と同じ
    inline constexpr UI2Text::Color GOOD = { 1.0f, 1.0f, 1.0f, 0.9f };
    inline constexpr UI2Text::Color FAIR = { 0.95f, 0.76f, 0.19f, 1.0f };
    inline constexpr UI2Text::Color BAD = { 0.90f, 0.22f, 0.23f, 1.0f };
    inline constexpr UI2Text::Color DIM = { 1.0f, 1.0f, 1.0f, 0.8f };  ///< 薄すぎると後ろのコースに負けて読めない
    inline constexpr UI2Text::Color OIL = { 0.72f, 0.56f, 1.0f, 1.0f }; ///< オイル（ダッシュの黄・1P の赤と見分けられる紫）
}

/// @brief 小さな文字の種類（ui2_labels の上からの並び）
enum class HudLabel { Lap = 1, KmH = 2, You = 3 };

class HudPainter
{
public:
    /// @brief 共通の画像と文字を読み込む
    void Init(ID3D11Device* device);

    /// @brief 白い画像に色を掛けて、位置と大きさを決めて描く（板・目盛り・四角に使う）
    static void DrawTinted(Sprite2D* sprite, float x, float y, float sx, float sy, float r, float g, float b, float a);

    /// @brief 小さな文字（LAP / km/h / YOU）を描く
    void DrawLabel(HudLabel label, float x, float y, float scale, float r, float g, float b, float a);

    /// @brief 速度の数字（1〜9, 0 が横に並ぶ）の1マスを切り出す
    static void SetSpeedDigit(Sprite2D* sprite, int number);

    /// @brief P の札（縦に 1P〜4P）の1つを切り出す
    static void SetPlayerChip(Sprite2D* sprite, int playerIndex);

    Sprite2D* Plate() const { return m_plate.get(); }         ///< 両側が斜めの板（白。色を掛けて使う）
    Sprite2D* PlateLeft() const { return m_plateLeft.get(); } ///< 左だけ斜めの板（画面の右端に付ける）
    Sprite2D* White() const { return m_white.get(); }         ///< 白い四角（8x8。伸ばして暗幕やゲージにする）
    Sprite2D* Edge() const { return m_edge.get(); }           ///< 板の左の斜めの辺に沿う線
    Sprite2D* Labels() const { return m_labels.get(); }       ///< LAP / km/h / YOU（縦に3つ）
    Sprite2D* SpeedDigits() const { return m_speedDigits.get(); } ///< 速度の数字（スピードメーターと順位表で使う）
    Sprite2D* PlayerChips() const { return m_playerChips.get(); } ///< P の札（順位表・お知らせ・リザルトで使う）
    UI2Text& Text() { return m_text; }                        ///< 短いことばと数字

private:
    std::unique_ptr<Sprite2D> m_plate;
    std::unique_ptr<Sprite2D> m_plateLeft;
    std::unique_ptr<Sprite2D> m_white;
    std::unique_ptr<Sprite2D> m_edge;
    std::unique_ptr<Sprite2D> m_labels;
    std::unique_ptr<Sprite2D> m_speedDigits;
    std::unique_ptr<Sprite2D> m_playerChips;
    UI2Text m_text;
};
