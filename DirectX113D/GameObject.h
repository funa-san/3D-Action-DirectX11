#pragma once
#include "ModelType.h"
#include "Component.h"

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

	// 合成済みの回転をそのまま受け取るためのクォータニオン
	DirectX::XMFLOAT4 m_rotQuat = { 0.0f, 0.0f, 0.0f, 1.0f };
	bool m_useQuaternion = false;

	DirectX::XMFLOAT2 m_uvScale = { 1.0f, 1.0f };

	float m_alpha = 1.0f;

	// コンポーネントを管理するリスト
	std::vector<std::shared_ptr<Component>> m_components;

public:
	GameObject(ModelType* type = nullptr);

	// コンポーネントシステムのテンプレート関数
	template<class T>
	std::shared_ptr<T> AddComponent()
	{
		auto comp = std::make_shared<T>();
		comp->SetOwner(this);
		comp->Init();
		m_components.push_back(comp);
		return comp;
	}

	template<class T>
	std::shared_ptr<T> GetComponent()
	{
		for (auto& comp : m_components)
		{
			auto castedComp = std::dynamic_pointer_cast<T>(comp);
			if (castedComp) return castedComp;
		}
		return nullptr;
	}

	void Update();

	void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);

	// セッター
	void SetPos(float x, float y, float z);
	void SetRot(float x, float y, float z);
	void SetScale(float x, float y, float z);
	void SetUVScale(float u, float v) { m_uvScale = { u, v }; }
	void SetAlpha(float alpha) { m_alpha = alpha; }

	/**
	 * @brief 合成済みの回転をクォータニオンで直接指定する
	 * @details
	 * SetRot（オイラー角）を後から呼べば、そちらが優先されます。
	 */
	void SetRotQuaternion(const DirectX::XMFLOAT4& q);

	DirectX::XMFLOAT2 GetUVScale() const { return m_uvScale; }

	void AddRot(float x, float y, float z);

	DirectX::XMFLOAT3 GetPos() const { return m_pos; }
	DirectX::XMFLOAT3 GetRot() const { return m_rot; }
	DirectX::XMFLOAT3 GetScale() const { return m_scale; }
};

