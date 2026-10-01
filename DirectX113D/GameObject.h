#pragma once
#include "ModelType.h"
#include "Component.h"

#include <DirectXMath.h>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

/**
 * @class GameObject
 * @brief 位置・回転・拡大率とモデルを持ち、コンポーネントを付けて機能を足す入れ物
 * @details 付けたコンポーネントは、付けた順に FixedUpdate・Update・Draw が呼ばれる
 */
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

	// 付いているコンポーネント（持ち主はこの GameObject だけ）
	std::vector<std::unique_ptr<Component>> m_components;

public:
	GameObject(ModelType* type = nullptr);

	// コンポーネントが持ち主へのポインタを持つので、コピーで持ち主が増えないようにする
	GameObject(const GameObject&) = delete;
	GameObject& operator=(const GameObject&) = delete;

	/**
	 * @brief コンポーネントを作って付ける
	 * @details 引数はそのままコンポーネントのコンストラクタに渡す（作った後に別の初期化関数を呼ばなくてよい）
	 * @return 付けたコンポーネント（持ち主はこの GameObject なので、外で delete しない）
	 */
	template<class T, class... Args>
	T* AddComponent(Args&&... args)
	{
		static_assert(std::is_base_of_v<Component, T>, "T must derive from Component.");

		auto comp = std::make_unique<T>(std::forward<Args>(args)...);
		T* added = comp.get();

		Component* base = added;
		base->SetOwner(this);
		m_components.push_back(std::move(comp));

		base->OnAttach();
		return added;
	}

	/**
	 * @brief 付いているコンポーネントを型で探す
	 * @return 見つからなければ nullptr（持ち主はこの GameObject なので、外で delete しない）
	 */
	template<class T>
	T* GetComponent() const
	{
		for (const auto& comp : m_components)
		{
			if (T* found = dynamic_cast<T*>(comp.get())) return found;
		}
		return nullptr;
	}

	/// @brief 固定間隔（60Hz）の更新（付いているコンポーネントの FixedUpdate を呼ぶ）
	void FixedUpdate(const FixedStepInfo& step);

	/// @brief 毎フレームの更新（付いているコンポーネントの Update を呼ぶ）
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