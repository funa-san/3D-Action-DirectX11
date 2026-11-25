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
 */
class SpriteManager
{
private:
    std::unique_ptr<DirectX::SpriteBatch> m_spriteBatch;
    std::unique_ptr<DirectX::CommonStates> m_states;

    // 内部解像度(1280x720)を実画面へ変換するための情報
    ScreenLayout m_layout;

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
     * @brief 2D描画モードの開始
     * @details 3D描画がすべて終わった後、UIを描画する直前に呼び出します。
     */
    void Begin();

    /**
     * @brief 2D描画モードの終了
     * @details UIの描画がすべて終わった後に呼び出します。
     */
    void End();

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