#pragma once
#include "Engine/Resource/ModelType.h"
#include "Engine/Object/Component.h"

#include <DirectXMath.h>
#include <concepts>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

/**
 * @class GameObject
 * @brief 位置・回転・拡大率とモデルを持ち、コンポーネントを付けて機能を足す入れ物
 * @details 付けたコンポーネントは、付けた順に FixedUpdate・Update・Draw が呼ばれる
 *
 * 使うのは、部品の組み合わせが変わる物（車：動かし方4種類 × 共通の見た目、音は自車だけ）に限る。
 * カメラや空のように部品がいつも1つの物は、GameObject で包まず普通のクラスにする。
 */
class GameObject
{
private:
	ModelType* m_ptype; ///< 描くモデル（持ち主は ModelFactory。同じモデルの物どうしで共有する。nullptr なら何も描かない）

	DirectX::XMFLOAT3 m_pos;   ///< 位置（ワールド座標）
	DirectX::XMFLOAT3 m_rot;   ///< 回転（ラジアン。x = ピッチ、y = ヨー、z = ロール）
	DirectX::XMFLOAT3 m_scale; ///< 拡大率

	DirectX::XMFLOAT2 m_uvScale = { 1.0f, 1.0f }; ///< テクスチャの繰り返し回数（道路のように長い物で使う）

	float m_alpha = 1.0f; ///< 不透明度（0 で透明、1 で不透明）

	std::vector<std::unique_ptr<Component>> m_components; ///< 付いているコンポーネント（持ち主はこの GameObject だけ。付けた順に呼ぶ）

public:
	/**
	 * @brief 位置 0・回転 0・拡大率 1 で作る
	 * @param type 描くモデル（持ち主は ModelFactory。描かない物なら nullptr）
	 */
	explicit GameObject(ModelType* type = nullptr);

	// コンポーネントが持ち主へのポインタを持つので、コピーで持ち主が増えないようにする
	GameObject(const GameObject&) = delete;
	GameObject& operator=(const GameObject&) = delete;

	/**
	 * @brief コンポーネントを作って付ける
	 * @details
	 * 引数はそのままコンポーネントのコンストラクタに渡す。
	 * Component の派生でない型や、その引数では作れない型を渡すと、呼んだ行でコンパイルエラーになる（コンセプト）
	 * @return 付けたコンポーネント（持ち主はこの GameObject。外で delete しない）
	 */
	template<class T, class... Args>
		requires std::derived_from<T, Component> && std::constructible_from<T, Args...>
	T* AddComponent(Args&&... args)
	{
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
	 * @details
	 * コンポーネントの型のほか、コンポーネントが実装しているインターフェース（ICarMotionSource など）でも探せる。
	 * dynamic_cast で探すので、T は仮想関数を持つクラスに限る（違う型を渡すとコンパイルエラー）
	 * @return 見つからなければ nullptr（持ち主はこの GameObject なので、外で delete しない）
	 */
	template<class T>
		requires std::is_polymorphic_v<T>
	T* GetComponent() const
	{
		for (const auto& comp : m_components)
		{
			if (T* found = dynamic_cast<T*>(comp.get())) return found;
		}
		return nullptr;
	}

	/// @brief 60Hzの更新（付いているコンポーネントの FixedUpdate を呼ぶ）
	void FixedUpdate(const FixedStepInfo& step);

	/**
	 * @brief 毎フレームの更新（付いているコンポーネントの Update を呼ぶ）
	 * @param dt 前のフレームからの経過時間（秒）
	 */
	void Update(float dt);

	/**
	 * @brief モデルを描き、続けて付いているコンポーネントの Draw を呼ぶ
	 * @param context DirectX のデバイスコンテキスト
	 * @param view カメラのビュー行列
	 * @param proj カメラのプロジェクション行列
	 */
	void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);

	//! @name 姿勢と見た目
	//! @{

	/// @brief 位置を決める（ワールド座標）
	void SetPos(float x, float y, float z);

	/// @brief 回転を決める（ラジアン。x = ピッチ、y = ヨー、z = ロール）
	void SetRot(float x, float y, float z);

	/// @brief 拡大率を決める
	void SetScale(float x, float y, float z);

	/// @brief テクスチャの繰り返し回数を決める
	void SetUVScale(float u, float v) { m_uvScale = { u, v }; }

	/// @brief 不透明度を決める（0 で透明、1 で不透明）
	void SetAlpha(float alpha) { m_alpha = alpha; }

	/// @brief 回転に足す（ラジアン）
	void AddRot(float x, float y, float z);

	/// @brief テクスチャの繰り返し回数
	DirectX::XMFLOAT2 GetUVScale() const { return m_uvScale; }

	/// @brief 位置（ワールド座標）
	DirectX::XMFLOAT3 GetPos() const { return m_pos; }

	/// @brief 回転（ラジアン）
	DirectX::XMFLOAT3 GetRot() const { return m_rot; }

	/// @brief 拡大率
	DirectX::XMFLOAT3 GetScale() const { return m_scale; }

	//! @}
};