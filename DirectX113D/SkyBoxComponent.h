#pragma once
#include "Component.h"
#include "SkyBox.h"

/**
 * @class SkyBoxComponent
 * @brief SkyBoxクラスをラップし、GameObjectにアタッチできるようにするコンポーネント
 * @details 空は毎フレーム LightingManager の値で描くので、Update でやることはない
 */
class SkyBoxComponent : public Component
{
private:
    SkyBox m_skyBox; ///< 実際の描画処理を行うSkyBox

public:
    /**
     * @brief 空を描く準備をする
     * @param device 空のキューブ・シェーダー・雲のノイズを作るのに使う
     */
    explicit SkyBoxComponent(ID3D11Device* device)
    {
        m_skyBox.Init(device);
    }

    /**
     * @brief 描画処理 (Component.h の仮想関数をオーバーライド)
     * @param context デバイスコンテキスト
     * @param view ビュー行列
     * @param proj プロジェクション行列
     */
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj) override
    {
        m_skyBox.Draw(context, view, proj);
    }
};