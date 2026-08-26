/**
 * @file Component.h
 * @brief UnityのComponentシステムを模倣した、全コンポーネントの基底クラス
 * @details
 * 仮想デストラクタを定義し、ポリモーフィズムを用いた安全な破棄を保証します。
 */
#pragma once
#include <d3d11.h>
#include <DirectXMath.h>

class GameObject; // 循環参照を防ぐための前方宣言

class Component
{
protected:
    GameObject* m_owner = nullptr; ///< このコンポーネントがアタッチされている親オブジェクト

public:
    virtual ~Component() = default;

    virtual void Init() {}
    virtual void Update() {}

    /**
     * @brief 描画処理が必要なコンポーネントでオーバーライドする関数
     * @param context DirectXのデバイスコンテキスト
     * @param view カメラのビュー行列
     * @param proj カメラのプロジェクション行列
     */
    virtual void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj) {}

    // 2D UI描画用の仮想関数
    virtual void DrawUI() {}

    void SetOwner(GameObject* owner) { m_owner = owner; }
    GameObject* GetOwner() const { return m_owner; }
};