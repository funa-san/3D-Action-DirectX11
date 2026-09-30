/**
 * @brief 車輪の回転・ステアリングの計算と、パーツの行列合成を担当するクラス
 */
#pragma once
#include "TransformData.h"
#include <DirectXMath.h>

class GameObject;

class CarWheelAnimator
{
public:
    /**
     * @brief 車輪の種類
     * @details 左右のホイールはモデルが反転配置されているため区別が必要です。
     */
    enum class Wheel { FrontLeft, FrontRight, RearLeft, RearRight };

    /// @brief ハンドルを切りきった時の前輪の角度（度）
    static constexpr float MAX_STEER_DEG = 30.0f;

    /**
     * @brief ハンドル操作（-1〜1）を前輪の目標角度にする
     * @details 他車は操作だけを受け取るので、自車と同じこの換算で角度を作る
     * @param turnInput ハンドル操作（+1 で左）
     * @return 目標のステアリング角（度）
     */
    static float ToSteerDeg(float turnInput) { return turnInput * -MAX_STEER_DEG; }

private:
    // 60FPS時に毎フレーム目標へ寄せるステアリングの補間係数
    static constexpr float STEER_LERP_SPEED = 0.2f;

    // 速度に対するタイヤの回転係数
    static constexpr float SPIN_COEF = 1.0f;

    // 前進・後退の向きを更新すると判断する最低速度
    static constexpr float ROLL_DIR_THRESHOLD = 1.0f;

    float m_steerAngle = 0.0f;   ///< 補間後のステアリング角（度）
    float m_frontSpin = 0.0f;    ///< 前輪の回転角（度）
    float m_rearSpin = 0.0f;     ///< 後輪の回転角（度）

    // 前輪が転がる向き
    float m_rollDirection = -1.0f;

    // 1秒あたりの最大回転量（度）
    static constexpr float MAX_SPIN_DEG_PER_SEC = 1200.0f;

public:
    /**
     * @brief アニメーションを1フレーム進める
     * @param dt デルタタイム（秒）
     * @param velocityX ワールド空間の速度X（1/60秒あたりの移動量）
     * @param velocityZ ワールド空間の速度Z
     * @param bodyYawDeg 車体の向き（度）
     * @param targetSteerDeg 目標のステアリング角（度）
     * @param isHandbrake サイドブレーキ中か（後輪をロックする）
     */
    void Update(float dt, float velocityX, float velocityZ,
        float bodyYawDeg, float targetSteerDeg, bool isHandbrake);

    /**
     * @brief 指定した車輪へ適用するホイール回転角（度）を返す
     */
    float GetSpinAngle(Wheel wheel) const;

    /**
     * @brief 指定した車輪へ適用するステアリング角（度）を返す（後輪は常に0）
     */
    float GetSteerAngle(Wheel wheel) const;

    /**
     * @brief パーツのローカル姿勢と車体のワールド姿勢を合成した行列を作る
     * @param local パーツのローカル姿勢
     * @param world 車体全体のワールド姿勢
     * @param animRotXDeg ホイール回転（度）
     * @param animRotYDeg ステアリング（度）
     * @return パーツのワールド行列
     */
    static DirectX::XMMATRIX ComposePartMatrix(
        const TransformData& local, const TransformData& world,
        float animRotXDeg, float animRotYDeg);

    /**
     * @brief パーツのローカル姿勢と車体のワールド姿勢を合成し、GameObjectへ適用する
     * @details
     * 合成行列から取り出したクォータニオンをそのまま渡します。
     * オイラー角を単純加算すると回転の合成にならず、
     * 車体の向きによって前輪の傾き方が変わってしまいます。
     * @param obj 適用先のGameObject
     * @param local パーツのローカル姿勢
     * @param world 車体全体のワールド姿勢
     * @param animRotXDeg ホイール回転（度）
     * @param animRotYDeg ステアリング（度）
     */
    static void ApplyPartTransform(GameObject* obj,
        const TransformData& local, const TransformData& world,
        float animRotXDeg, float animRotYDeg);
};