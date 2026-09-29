#pragma once
#include "Component.h"
#include "GameObject.h"
#include "TransformData.h"
#include "RaceData.h"
#include "ICarInput.h"
#include "IRaceVehicle.h"
#include "CarPhysics.h"

#include <memory>
#include <array>

/**
 * @class CarController
 * @brief 自車の状態管理と各コンポーネントへの処理委譲を行うメインクラス
 * @details Fat Controllerを避けるため、実際の物理演算は CarPhysics に、
 * 描画計算は CarVisualComponent に委譲し、本クラスは進行役に徹します。
 */
class CarController : public Component, public IRaceVehicle
{
private:
    // 多段ヒット防止の残り無敵時間
    float m_hitCooldown = 0.0f;

    bool m_isOnRoad = true;
    DirectX::XMFLOAT3 m_oldPos = { 0.0f, 0.0f, 0.0f };
    DirectX::XMFLOAT3 m_oldBumperPos = { 0.0f, 0.0f, 0.0f };

    RaceData m_raceData;
    std::unique_ptr<ICarInput> m_inputStrategy;
    std::unique_ptr<CarPhysics> m_physics;

    TransformData* m_pAllOffset = nullptr;

    CarInputState m_currentInput;

    bool m_isControlEnabled = false; ///< プレイヤーの操作を受け付けるかどうかのフラグ
    uint32_t m_physicsTimeMs = 0;    ///< 今の位置を計算した時刻（ゴールした瞬間の補間に使う）

    // サウンドの音量を滑らかに変化させるための変数
    float m_accelVolume = 0.0f;
    float m_curveVolume = 0.0f;
    // 音がスタートしたかどうかを記録するフラグ
    bool m_isEngineSoundStarted = false;

    void UpdateSound(float dt);

public:
    static constexpr float CAR_HALF_LENGTH = 140.0f;
    static constexpr float CAR_HALF_WIDTH = 70.0f;
    static constexpr float BUMPER_OFFSET_Z = 140.0f;

    /**
     * @brief コントローラーの初期化とコンポーネントの生成を行う
     * @param allOffset 車両のルートとなるトランスフォームデータ
     */
    void Init(TransformData* allOffset);

    /**
     * @brief 操作戦略（プレイヤー操作/AI操作）を動的に切り替える
     * @param strategy 適用する入力インターフェース
     */
    void SetInputStrategy(std::unique_ptr<ICarInput> strategy) {
        m_inputStrategy = std::move(strategy);
    }
    ICarInput* GetInputStrategy() const { return m_inputStrategy.get(); }

    RaceData& GetRaceData() { return m_raceData; }
    const RaceData& GetRaceData() const { return m_raceData; }

    /**
     * @brief 入力と物理を1ステップ進める（固定間隔で呼ぶ）
     * @param stepSec 1ステップの時間（秒）
     * @param stepTimeMs このステップが表す時刻（ゴールの補間と送信時刻に使う）
     */
    void FixedUpdate(float stepSec, uint32_t stepTimeMs);
    void DrawDebugGUI();

    void SaveConfig() { if (m_physics) m_physics->SaveConfig("Asset/Config/car_physics.json"); }
    void LoadConfig() { if (m_physics) m_physics->LoadConfig("Asset/Config/car_physics.json"); }

    void SetIsOnRoad(bool flag) { m_isOnRoad = flag; }

    bool IsInvincible() const { return m_hitCooldown > 0.0f; }

    /**
     * @brief 多段ヒット防止の無敵時間をセットする
     * @param seconds 無敵にする秒数
     */
    void SetInvincibleTimer(float seconds) { m_hitCooldown = seconds; }

    void UpdateInvincibleTimer(float dt) { if (m_hitCooldown > 0.0f) m_hitCooldown -= dt; }

    void AddKnockback(float pushX, float pushZ) {
        if (m_physics) m_physics->AddKnockback(pushX, pushZ);
    }
    void ShiftPosition(float shiftX, float shiftZ) {
        if (m_pAllOffset) { m_pAllOffset->posX += shiftX; m_pAllOffset->posZ += shiftZ; }
    }

    void SetOldPos(DirectX::XMFLOAT3 pos) { m_oldPos = pos; }
    DirectX::XMFLOAT3 GetOldPos() const { return m_oldPos; }
    void SetOldBumperPos(DirectX::XMFLOAT3 pos) { m_oldBumperPos = pos; }
    DirectX::XMFLOAT3 GetOldBumperPos() const { return m_oldBumperPos; }

    std::array<DirectX::XMFLOAT3, 4> GetCarCorners() const;

    /// @brief フロントバンパーの位置（ゴールラインの判定に使う）
    DirectX::XMFLOAT3 GetFrontBumperPos() const;

    /// @brief 今の位置を計算した時刻
    uint32_t GetPhysicsTimeMs() const { return m_physicsTimeMs; }

    // --- IRaceVehicle の実装 ---
    float GetRaceProgress() const override { return m_raceData.GetTotalProgress(); } ///< スタートからの進行度
    uint8_t GetId() const override;                                                  ///< 自分のID

    // --- 外部取得用ゲッター ---
    float GetForwardSpeed() const { return m_physics ? m_physics->GetForwardSpeed() : 0.0f; }
    float GetVelocityX() const { return m_physics ? m_physics->GetVelocityX() : 0.0f; }
    float GetVelocityZ() const { return m_physics ? m_physics->GetVelocityZ() : 0.0f; }
    
    /**
     * @brief 車体の向きに沿って前進している速さを返す（バック中・停止中は0）
     */
    float GetForwardDriveSpeed() const
    {
        const float driveSpeed = -GetForwardSpeed();
        return (driveSpeed > 0.0f) ? driveSpeed : 0.0f;
    }

    /**
     * @brief タイヤが滑っているか（スモークの発生判定用）
     */
    bool IsDrifting() const { return m_physics ? m_physics->IsDrifting() : false; }
    float GetLateralSpeed() const { return m_physics ? m_physics->GetLateralSpeed() : 0.0f; }

    /// @brief 最後の物理ステップで使った操作（車輪の見た目と、他車への送信に使う）
    const CarInputState& GetCurrentInput() const { return m_currentInput; }

    /**
     * @brief サイドブレーキが引かれているか（他車へ同期して後輪をロックさせるため）
     */
    bool IsHandbrake() const { return m_currentInput.handbrake; }
    void SetControlEnabled(bool enabled) { m_isControlEnabled = enabled; }
    bool IsControlEnabled() const { return m_isControlEnabled; }
};