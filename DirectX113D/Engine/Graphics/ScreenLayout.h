/**
 * @brief 内部解像度(1280x720)を実際のウィンドウサイズへ引き伸ばすための計算
 * @details
 * 3Dシーンは常に1280x720のオフスクリーンへ描画し、最終出力だけを拡大します。
 * こうすることで解像度が変わっても、カメラのアスペクト比やUIの座標系が
 * 一切影響を受けません。画面比が合わない場合は黒帯を入れて縦横比を保ちます。
 */
#pragma once
#include <windows.h>

struct ScreenLayout
{
    // ゲームが想定する内部解像度。UIの座標はすべてこの空間で指定される
    static constexpr float VIRTUAL_WIDTH = 1280.0f;
    static constexpr float VIRTUAL_HEIGHT = 720.0f;

    float scale = 1.0f;            ///< 内部解像度に掛ける倍率
    float offsetX = 0.0f;          ///< 黒帯を除いた描画領域の左上X
    float offsetY = 0.0f;          ///< 黒帯を除いた描画領域の左上Y
    float width = VIRTUAL_WIDTH;   ///< 実際に描画する幅
    float height = VIRTUAL_HEIGHT; ///< 実際に描画する高さ

    /**
     * @brief 出力先のサイズから、縦横比を保った描画領域を求める
     */
    static ScreenLayout Calculate(UINT backBufferWidth, UINT backBufferHeight);

    /**
     * @brief 右側にエディタのパネルがある時の配置（パネルの左側に、上へ詰めて収める）
     * @details 下に空いた所はコンソールに使う（Unity の Game ビューと Console の並び）。
     * ゲーム画面の描画とコンソールの置き場所の両方がこの関数を使うので、2つがずれない
     * @param backBufferWidth 画面全体の幅
     * @param backBufferHeight 画面全体の高さ
     * @param panelWidth 右側のパネルの幅（0 なら Calculate と同じ）
     */
    static ScreenLayout CalculateBesidePanel(UINT backBufferWidth, UINT backBufferHeight, float panelWidth);
};