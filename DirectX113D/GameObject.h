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

public:
	GameObject(ModelType* type);
	void Update();

	void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);

	// セッター
	void SetPos(float x, float y, float z);
	void SetRot(float x, float y, float z);
	void SetScale(float x, float y, float z);

	void AddRot(float x, float y, float z);
};

