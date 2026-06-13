#pragma once
#include "ModelType.h"
#include <DirectXMath.h>

class GameObject
{
private:
	// 共有データへのポインタ
	ModelType* m_ptype;

	// 各々のトランスフォーム
	DirectX::XMFLOAT3 m_pos;
	DirectX::XMFLOAT3 m_rot;
	DirectX::XMFLOAT3 m_scale;

	DirectX::XMFLOAT2 m_uvScale = { 1.0f, 1.0f };

public:
	GameObject(ModelType* type);
	void Update();

	void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);

	// セッター
	void SetPos(float x, float y, float z);
	void SetRot(float x, float y, float z);
	void SetScale(float x, float y, float z);
	void SetUVScale(float u, float v) { m_uvScale = { u, v }; }
	DirectX::XMFLOAT2 GetUVScale() const { return m_uvScale; }

	void AddRot(float x, float y, float z);

	DirectX::XMFLOAT3 GetPos() const { return m_pos; }
	DirectX::XMFLOAT3 GetRot() const { return m_rot; }
	DirectX::XMFLOAT3 GetScale() const { return m_scale; }
};

