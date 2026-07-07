#pragma once
#include <d3d11.h>
#include <DirectXMath.h>

class GameObject; // 循環参照を防ぐため前方宣言

class Component
{
protected:
    GameObject* m_owner = nullptr; // アタッチされた親

public:
    virtual ~Component() = default;

    // オーバーライドして使う仮想関数
    virtual void Init() {}
    virtual void Update() {}
    virtual void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj) {}

    // 親のセット・取得
    void SetOwner(GameObject* owner) { m_owner = owner; }
    GameObject* GetOwner() const { return m_owner; }
};