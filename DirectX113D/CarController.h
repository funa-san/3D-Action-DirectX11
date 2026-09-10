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
    int m_hitCooldown = 0;
    bool m_isOnRoad = true;
    DirectX::XMFLOAT3 m_oldPos = { 0.0f, 0.0f, 0.0f };
    DirectX::XMFLOAT3 m_oldBumperPos = { 0.0f, 0.0f, 0.0f };

    RaceData m_raceData;
    std::unique_ptr<ICarInput> m_inputStrategy;
    std::unique_ptr<CarPhysics> m_physics;

    TransformData* m_pAllOffset = nullptr;

    CarInputState m_currentInput;

    bool m_isControlEnabled = false; ///< プレイヤーの操作を受け付けるかどうかのフラグ

    // サウンドの音量を滑らかに変化させるための変数
    float m_accelVolume = 0.0f;
    float m_curveVolume = 0.0f;
    // 音がスタートしたかどうかを記録するフラグ
    bool m_isEngineSoundStarted = false;

    void UpdateSound(float dt);

public:
    static constexpr float CAR_HALF_LENGTH = 70.0f;
    static constexpr float CAR_HALF_WIDTH = 35.0f;
    static constexpr float BUMPER_OFFSET_Z = 70.0f;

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

    void Update(float dt);
    void DrawDebugGUI();

    void SaveConfig() { if (m_physics) m_physics->SaveConfig("Asset/Config/car_physics.json"); }
    void LoadConfig() { if (m_physics) m_physics->LoadConfig("Asset/Config/car_physics.json"); }

    void SetIsOnRoad(bool flag) { m_isOnRoad = flag; }

    void SetCarObjects(
        GameObject* car, TransformData* baseCar,
        GameObject* fl, TransformData* baseFL,
        GameObject* fr, TransformData* baseFR,
        GameObject* rl, TransformData* baseRL,
        GameObject* rr, TransformData* baseRR
    ) {
    }

    bool IsInvincible() const { return m_hitCooldown > 0; }
    void SetInvincibleTimer(int frames) { m_hitCooldown = frames; }
    void UpdateInvincibleTimer() { if (m_hitCooldown > 0) m_hitCooldown--; }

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

    // --- IRaceVehicle の実装 ---
    DirectX::XMFLOAT3 GetFrontBumperPos() const override;
    int GetVirtualLap() const override { return m_raceData.GetVirtualLap(); }
    uint8_t GetId() const override;

    // --- 外部取得用ゲッター ---
    float GetForwardSpeed() const { return m_physics ? m_physics->GetForwardSpeed() : 0.0f; }
    float GetVelocityX() const { return m_physics ? m_physics->GetVelocityX() : 0.0f; }
    float GetVelocityZ() const { return m_physics ? m_physics->GetVelocityZ() : 0.0f; }
    /**
     * @brief タイヤが滑っているか（スモークの発生判定用）
     */
    bool IsDrifting() const { return m_physics ? m_physics->IsDrifting() : false; }
    float GetLateralSpeed() const { return m_physics ? m_physics->GetLateralSpeed() : 0.0f; }

    float GetSteer() const { return m_currentInput.turn * -30.0f; }
    void SetControlEnabled(bool enabled) { m_isControlEnabled = enabled; }
    bool IsControlEnabled() const { return m_isControlEnabled; }
};