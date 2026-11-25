#pragma once
#include "Engine/Utility/TransformData.h"
#include <DirectXMath.h>
#include <functional>

class IInputDevice;

/**
 * @struct CarInputState
 * @brief 車体（CarController）に渡す操作命令の構造体
 */
struct CarInputState
{
    float accel = 0.0f;      // アクセル量（1.0で前進、-1.0で後退）
    float turn = 0.0f;       // ハンドル操作量（-1.0で右、1.0で左）
    bool handbrake = false;  // サイドブレーキのON/OFF
    bool boost = false;      // ダッシュ中か（アイテムを使った時。操作と同じように送り、受け手も同じ式で予想する）
    bool spin = false;       // オイルでスピン中か（ほかの操作は効かない。ダッシュと同じく送り、受け手も同じ式で回す）
};

/**
 * @class ICarInput
 * @brief 車の入力戦略を抽象化するインターフェース（Strategyパターン）
 */
class ICarInput
{
public:
    virtual ~ICarInput() = default;

    /**
     * @brief 現在の車の状態から操作命令を生成して返す
     * @param carTransform 車の現在のトランスフォーム（座標や向き）
     * @return CarInputState 決定された操作命令
     */
    virtual CarInputState GetInput(const TransformData* carTransform) = 0;
};

/**
 * @class PlayerInput
 * @brief プレイヤーのキーボード/コントローラー入力を処理する具象戦略クラス
 * @details 入力は IInputDevice から読む（具体的な入力のクラスは知らない）
 */
class PlayerInput : public ICarInput
{
public:
    /// @param input 操作を読む入力の窓口（この戦略より長く生きるもの）
    explicit PlayerInput(const IInputDevice& input) : m_input(input) {}

    CarInputState GetInput(const TransformData* carTransform) override;

private:
    const IInputDevice& m_input; ///< 操作を読む入力の窓口
};

/**
 * @class AIInput
 * @brief 目標座標に向かって自動でハンドルを切るAIの具象戦略クラス
 * @details 目指す地点は、作る時に渡した関数に毎回聞く（外から目標を入れてもらう窓口を
 *          インターフェースに持たせると、目標を使わないプレイヤーの入力まで、その窓口を持たされるため）
 */
class AIInput : public ICarInput
{
public:
    /// @brief AIが目指す地点（ワールド座標の X と Z）を返す関数
    using TargetProvider = std::function<DirectX::XMFLOAT2()>;

    /**
     * @param targetProvider 目指す地点を返す関数（GetInput のたびに呼ぶ）
     */
    explicit AIInput(TargetProvider targetProvider) : m_targetProvider(std::move(targetProvider)) {}

    CarInputState GetInput(const TransformData* carTransform) override;

private:
    TargetProvider m_targetProvider;
};