#pragma once
#include <d3d11.h>
#include <SpriteBatch.h>
#include <CommonStates.h>
#include <memory>

#include "Engine/Graphics/ScreenLayout.h"

/**
 * @brief 2D描画（スプライト）を管理するシングルトンクラス
 * @details DirectX Tool KitのSpriteBatchを利用し、高速かつアルファブレンド（透過）に
 * 対応した2D描画基盤を提供します。
 *
 * Begin と End は SceneManager がシーンの DrawUI の前後で呼ぶ。
 * シーンは DrawUI の中で Sprite2D::Draw を呼ぶだけで、1280x720 の画面の座標の平行投影で描かれる
 * （シーンが Begin と End を書く必要はない）
 */
class SpriteManager
{
private:
    std::unique_ptr<DirectX::SpriteBatch> m_spriteBatch;
    std::unique_ptr<DirectX::CommonStates> m_states;

    // 内部解像度(1280x720)を実画面へ変換するための情報
    ScreenLayout m_layout;

    bool m_isDrawing = false; ///< Begin と End の間か（SpriteBatch は2回続けて Begin すると例外を投げるため）

    // シングルトンのためコンストラクタを隠蔽
    SpriteManager() = default;

public:
    static SpriteManager& Instance()
    {
        static SpriteManager instance;
        return instance;
    }

    /**
     * @brief スプライトバッチとステートの初期化
     */
    void Init(ID3D11Device* device, ID3D11DeviceContext* context);

    /**
     * @brief 2D描画モードの開始（SceneManager が DrawUI の直前に呼ぶ）
     * @details 1280x720 で書いた座標を、黒帯を除いた実際の画面へ合わせる。もう始まっていれば何もしない
     */
    void Begin();

    /**
     * @brief 2D描画モードの終了（SceneManager が DrawUI の直後に呼ぶ）
     * @details ためた絵をまとめて描く。始まっていなければ何もしない
     */
    void End();

    /// @brief Begin と End の間か（Sprite2D は、この間でだけ描く）
    bool IsDrawing() const { return m_isDrawing; }

    /**
     * @brief Sprite2Dクラスが描画時にバッチを受け取るためのゲッター
     */
    DirectX::SpriteBatch* GetSpriteBatch() const { return m_spriteBatch.get(); }

    /**
     * @brief 描画領域を設定する（ウィンドウサイズが変わったときに呼ぶ）
     */
    void SetScreenLayout(const ScreenLayout& layout) { m_layout = layout; }

    /**
     * @brief 今の描画領域（黒帯を除いたゲーム画面の位置と倍率）
     * @details ImGui で HUD を出す時も、2D の絵と同じ場所・同じ大きさにそろえるために使う
     */
    const ScreenLayout& GetScreenLayout() const { return m_layout; }
};