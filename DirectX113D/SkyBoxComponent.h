#pragma once
#include "Component.h"
#include "SkyBox.h"
#include "LightingManager.h"
#include <memory>
#include <string>

/**
 * @class SkyBoxComponent
 * @brief 既存のSkyBoxクラスをラップし、GameObjectにアタッチできるようにするコンポーネント
 */
class SkyBoxComponent : public Component
{
private:
    std::unique_ptr<SkyBox> m_skyBox; ///< 実際の描画処理を行うSkyBoxインスタンス

public:
    SkyBoxComponent()
    {
        m_skyBox = std::make_unique<SkyBox>();
    }

    virtual ~SkyBoxComponent() = default;

    /**
     * @brief デバイスを受け取ってSkyBoxを初期化し、テクスチャをロードする
     * @param device DirectX11デバイス
     * @param texturePath テクスチャのファイルパス
     */
    void InitSkyBox(ID3D11Device* device, const std::wstring& texturePath)
    {
        m_skyBox->Init(device);
        m_skyBox->LoadTexture(device, texturePath);
    }

    /**
     * @brief 毎フレームの更新
     */
    void Update() override
    {
        // 空と3Dモデルのライティングで時間帯がズレないよう、光源管理から取得する
        m_skyBox->Update(LightingManager::Instance().GetTimeOfDay());
    }

    /**
     * @brief 描画処理 (Component.h の仮想関数をオーバーライド)
     * @param context デバイスコンテキスト
     * @param view ビュー行列
     * @param proj プロジェクション行列
     */
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj) override
    {
        // Component.hの定義に合わせて描画を委譲する
        m_skyBox->Draw(context, view, proj);
    }
};