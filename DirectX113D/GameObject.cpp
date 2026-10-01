#include "GameObject.h"

GameObject::GameObject(ModelType* type) : m_ptype(type)
{
    m_pos = { 0.0f, 0.0f, 0.0f };
    m_rot = { 0.0f, 0.0f, 0.0f };
    m_scale = { 1.0f, 1.0f, 1.0f };
}

void GameObject::FixedUpdate(const FixedStepInfo& step)
{
    for (auto& comp : m_components)
    {
        comp->FixedUpdate(step);
    }
}

void GameObject::Update()
{
    for (auto& comp : m_components)
    {
        comp->Update();
    }
}

void GameObject::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj)
{
    if (m_ptype)
    {
        // オブジェクト専用のワールド行列
        DirectX::XMMATRIX mscale = DirectX::XMMatrixScaling(m_scale.x, m_scale.y, m_scale.z);
        // 合成済みの回転が指定されていればそちらを優先する
        DirectX::XMMATRIX mrot = m_useQuaternion
            ? DirectX::XMMatrixRotationQuaternion(DirectX::XMLoadFloat4(&m_rotQuat))
            : DirectX::XMMatrixRotationRollPitchYaw(m_rot.x, m_rot.y, m_rot.z);
        DirectX::XMMATRIX mtrans = DirectX::XMMatrixTranslation(m_pos.x, m_pos.y, m_pos.z);
        DirectX::XMMATRIX world = mscale * mrot * mtrans;

        // 共有されているモデルデータに、描画を依頼
        Model* model = m_ptype->GetModelData();
        if (model)
        {
            model->Draw(context, world, view, proj, m_uvScale, m_alpha);
        }
    }
    // 全コンポーネントの描画
    for (auto& comp : m_components)
    {
        comp->Draw(context, view, proj);
    }
}

void GameObject::SetPos(float x, float y, float z)
{
    m_pos = { x, y, z };
}

void GameObject::SetRot(float x, float y, float z)
{
    m_rot = { x, y, z };

    // オイラー角で明示的に指定されたので、クォータニオン経路を解除する
    m_useQuaternion = false;
}

void GameObject::SetScale(float x, float y, float z)
{
    m_scale = { x, y, z };
}

void GameObject::SetRotQuaternion(const DirectX::XMFLOAT4& q)
{
    m_rotQuat = q;
    m_useQuaternion = true;
}

void GameObject::AddRot(float x, float y, float z)
{
    m_rot.x += x;
    m_rot.y += y;
    m_rot.z += z;
}