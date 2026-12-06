/**
 * @file Component.h
 * @brief GameObject に付けて機能を足す部品（コンポーネント）の基底クラス
 * @details
 * 物を部品の組み合わせで作るための仕組み。
 * 同じ種類の物を、部品の組み合わせを変えて何通りも作る所で使う。
 * 1つしか無い仕組みや、順番に意味がある処理はコンポーネントにしない。
 *
 * 決まり
 * - 持ち主は GameObject だけ。外からは持ち主にならないポインタで触る
 * - 必要なものはコンストラクタで受け取る
 * - m_ownerを使う準備は OnAttach で行う
 */
#pragma once
#include <d3d11.h>
#include <DirectXMath.h>
#include <cstdint>

class GameObject;

/// @brief 固定間隔（60Hz）の1ステップの情報
struct FixedStepInfo
{
    float sec = 0.0f;    ///< 1ステップの時間（秒）
    uint32_t timeMs = 0; ///< このステップが表す時刻（ローカル時計。通信で送る状態の時刻に使う）
};

/**
 * @class Component
 * @brief GameObject に付けて機能を足す部品の基底クラス（使う関数だけを派生クラスで上書きする）
 */
class Component
{
    friend class GameObject; // 持ち主を設定できるのは GameObject だけ

public:
    Component() = default;

    /// @brief 派生クラスを基底クラスの unique_ptr で持つので、仮想にする（派生クラスのデストラクタも呼ばれるように）
    virtual ~Component() = default;

    // 持ち主へのポインタを持つので、コピーすると2つの部品が同じ持ち主を指してしまう
    Component(const Component&) = delete;
    Component& operator=(const Component&) = delete;

    /// @brief GameObject に付いた直後に1回呼ばれる（ここからは m_owner が使える）
    virtual void OnAttach() {}

    /**
     * @brief 固定間隔（60Hz）で呼ばれる更新
     * @details 物理など、フレームレートで結果が変わってはいけない処理はここに書く
     * @param step 1ステップの時間と、そのステップが表す時刻
     */
    virtual void FixedUpdate(const FixedStepInfo& step) {}

    /**
     * @brief 毎フレーム呼ばれる更新（見た目・カメラなど）
     * @param dt 前のフレームからの経過時間（秒）。時計を直接読まず、ここで受け取る（テストで時間を進められるように）
     */
    virtual void Update(float dt) {}

    /**
     * @brief 描画処理が必要なコンポーネントでオーバーライドする関数
     * @param context DirectXのデバイスコンテキスト
     * @param view カメラのビュー行列
     * @param proj カメラのプロジェクション行列
     */
    virtual void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj) {}

    /// @brief 付いている GameObject
    GameObject* GetOwner() const { return m_owner; }

protected:
    GameObject* m_owner = nullptr; ///< このコンポーネントが付いている GameObject

private:
    /// @brief 持ち主を覚える（GameObject::AddComponent だけが、OnAttach の前に呼ぶ）
    void SetOwner(GameObject* owner) { m_owner = owner; }
};