#pragma once
#include "TransformData.h"

/**
 * @struct CarInputState
 * @brief 車体（CarController）に渡す操作命令の構造体
 */
struct CarInputState
{
    float accel = 0.0f;      // アクセル量（-1.0で前進、1.0で後退）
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
   
    // ダウンキャストを使わずにAIへ目標を渡すための仮想関数
    virtual void SetTarget(float targetX, float targetZ) {}
};

/**
 * @class PlayerInput
 * @brief プレイヤーのキーボード/コントローラー入力を処理する具象戦略クラス
 */
class PlayerInput : public ICarInput
{
public:
    CarInputState GetInput(const TransformData* carTransform) override;
};

/**
 * @class AIInput
 * @brief 目標座標に向かって自動でハンドルを切るAIの具象戦略クラス
 */
class AIInput : public ICarInput
{
private:
    float m_targetX = 0.0f; // AIが目指す目標ワールド座標X
    float m_targetZ = 0.0f; // AIが目指す目標ワールド座標Z

public:
    /**
     * @brief AIの向かうべき目標地点を更新する
     * @param targetX 目標のワールドX座標
     * @param targetZ 目標のワールドZ座標
     */
    void SetTarget(float targetX, float targetZ) { m_targetX = targetX; m_targetZ = targetZ; }

    CarInputState GetInput(const TransformData* carTransform) override;
};