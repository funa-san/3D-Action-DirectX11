#pragma once
#include "Engine/Object/Component.h"
#include "Game/Car/CarMotion.h"
#include "Engine/Object/GameObject.h"
#include "Engine/Utility/TransformData.h"
#include "Game/Race/RaceData.h"
#include "Game/Car/ICarInput.h"
#include "Game/Race/IRaceCar.h"
#include "Domain/Car/CarPhysics.h"

#include <memory>
#include <array>
#include <optional>

/**
 * @class CarController
 * @brief 自車を「入力と物理」で動かすコンポーネント（自車の GameObject に付ける）
 * @details
 * 物理演算は CarPhysics に任せ、このクラスは入力・物理・レースの記録の進行役に徹する。
 * 見た目は同じ GameObject に付いた CarModelComponent が、ICarMotionSource を通して姿勢を読んで描く。
 * 音は CarSoundComponent が、このクラスの状態を読んで鳴らす。
 * 物理は固定間隔（FixedUpdate）で進め、描く姿勢は直前のステップとの間を補間して渡す。
 */
class CarController : public Component, public ICarMotionSource, public IRaceCar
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

    TransformData* m_pAllOffset = nullptr; ///< 物理が動かす姿勢（判定・通信はこちらを使う）
    TransformData m_prevPose;              ///< 直前の物理ステップの姿勢（描く姿勢の補間の起点）
    float m_renderAlpha = 1.0f;            ///< 直前のステップから今のステップまでの、どこを描くか（0〜1）

    uint8_t m_clientId = 0; ///< 持ち主のID（同じ進行度の時に順位を決めるのに使う）

    CarInputState m_currentInput;

    bool m_isControlEnabled = false;          ///< プレイヤーの操作を受け付けるかどうかのフラグ
    std::optional<uint32_t> m_controlStartMs; ///< 操作が効き始める時刻（GO）。まだ決まっていなければ空
    bool m_hasLoggedControlStart = false;     ///< 動き出したステップの時刻をログに出したか
    uint32_t m_physicsTimeMs = 0;             ///< 今の位置を計算した時刻（ゴールした瞬間の補間に使う）
    std::optional<uint32_t> m_boostEndMs;     ///< ダッシュが終わる時刻（使っていなければ空）
    std::optional<uint32_t> m_spinEndMs;      ///< スピンが終わる時刻（踏んでいなければ空）

    /**
     * @brief このステップで操作を受け付けるか（GO の時刻から始まるステップか）
     * @details
     * ステップは「1ステップ前からこの時刻まで」を進めるので、始まりの時刻が GO 以降なら受け付ける。
     * 刻みは GO にそろえてあるが、ms に丸める分の 1〜2ms のずれがあるので、半ステップの幅で見分ける
     * @param step このステップの時間と、表す時刻
     * @return 受け付けるなら true
     */
    bool IsStepAfterControlStart(const FixedStepInfo& step) const;
public:
    static constexpr float CAR_HALF_LENGTH = 140.0f;
    static constexpr float CAR_HALF_WIDTH = 70.0f;
    static constexpr float BUMPER_OFFSET_Z = 140.0f;

    /**
     * @brief 物理・入力・レースの記録を準備する
     * @param pose 物理が動かす姿勢（持ち主はシーン。スタート位置に置いてから渡す）
     * @param clientId 持ち主のID（通信の窓口に聞きに行かずに済むよう、作る時にもらう）
     */
    CarController(TransformData* pose, uint8_t clientId);

    /**
     * @brief 操作戦略（プレイヤー操作/AI操作）を動的に切り替える
     * @param strategy 適用する入力インターフェース
     */
    void SetInputStrategy(std::unique_ptr<ICarInput> strategy) {
        m_inputStrategy = std::move(strategy);
    }

    RaceData& GetRaceData() override { return m_raceData; }
    const RaceData& GetRaceData() const override { return m_raceData; }

    /**
     * @brief 入力と物理を1ステップ進める（固定間隔で呼ばれる）
     * @param step 1ステップの時間と、このステップが表す時刻（ゴールの補間と送信時刻に使う）
     */
    void FixedUpdate(const FixedStepInfo& step) override;

    /**
     * @brief 描く姿勢を、直前のステップと今のステップの間のどこにするかを決める
     * @param alpha 0 で直前のステップ、1 で今のステップ（FixedStepTimer::GetAlpha の値）
     */
    void SetRenderAlpha(float alpha) { m_renderAlpha = alpha; }

    /// @brief 描く姿勢（2つの物理ステップの間を補間したもの）
    TransformData GetRenderPose() const;

    /// @brief 見た目の部品へ渡す状態（ICarMotionSource の実装）
    CarMotionState GetMotionState() const override;

    void DrawDebugGUI();

    void SaveConfig() { if (m_physics) m_physics->SaveConfig("Asset/Config/car_physics.json"); }
    void LoadConfig() { if (m_physics) m_physics->LoadConfig("Asset/Config/car_physics.json"); }

    void SetIsOnRoad(bool flag) override { m_isOnRoad = flag; }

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

    void SetOldPos(DirectX::XMFLOAT3 pos) override { m_oldPos = pos; }
    DirectX::XMFLOAT3 GetOldPos() const { return m_oldPos; }
    void SetOldBumperPos(DirectX::XMFLOAT3 pos) override { m_oldBumperPos = pos; }
    DirectX::XMFLOAT3 GetOldBumperPos() const override { return m_oldBumperPos; }

    /// @brief フロントバンパーの位置（ゴールラインの判定に使う）
    DirectX::XMFLOAT3 GetFrontBumperPos() const override;

    /// @brief 車の中心（物理が動かす姿勢の位置。道路の上かを調べるのに使う）
    DirectX::XMFLOAT3 GetPosition() const override
    {
        return m_pAllOffset ? DirectX::XMFLOAT3{ m_pAllOffset->posX, m_pAllOffset->posY, m_pAllOffset->posZ } : DirectX::XMFLOAT3{ 0.0f, 0.0f, 0.0f };
    }

    /// @brief 今の位置を計算した時刻
    uint32_t GetPhysicsTimeMs() const override { return m_physicsTimeMs; }

    // --- IRaceVehicle の実装（IRaceCar の元） ---
    float GetRaceProgress() const override { return m_raceData.GetTotalProgress(); } ///< スタートからの進行度
    uint8_t GetId() const override { return m_clientId; }                            ///< 自分のID
    bool IsFinished() const override { return m_raceData.IsFinished(); }             ///< 完走したか

    // --- 外部取得用ゲッター ---
    float GetForwardSpeed() const { return m_physics ? m_physics->GetForwardSpeed() : 0.0f; }
    float GetVelocityX() const { return m_physics ? m_physics->GetVelocityX() : 0.0f; }
    float GetVelocityZ() const { return m_physics ? m_physics->GetVelocityZ() : 0.0f; }
    float GetMaxSpeed() const { return m_physics ? m_physics->GetParams().maxSpeed : 0.0f; } ///< 最高速

    /**
     * @brief 車体の向きに沿って前進している速さを返す（バック中・停止中は0）
     */
    float GetForwardDriveSpeed() const
    {
        const float driveSpeed = GetForwardSpeed();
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

    /**
     * @brief 操作が効き始める時刻を決める（GO の時刻）
     * @details フレームの区切りではなく、物理のステップの時刻で判定する（FPS に関係なく、全員同じ時刻から動き出す）
     * @param localMs GO のローカル時刻
     */
    void SetControlStartTime(uint32_t localMs) { m_controlStartMs = localMs; }

    /**
     * @brief ダッシュを始める（アイテムを使った時）
     * @details 物理のステップの時刻で終わりを決めるので、FPS に関係なく同じ長さになる
     * @param endLocalMs ダッシュが終わるローカル時刻
     */
    void StartBoost(uint32_t endLocalMs) { m_boostEndMs = endLocalMs; }

    /// @brief 最後の物理ステップでダッシュしていたか（表示用）
    bool IsBoosting() const { return m_currentInput.boost; }

    /**
     * @brief オイルでスピンを始める（踏んだ時。自分の画面で決める）
     * @details スピン中は操作もダッシュも効かない。終わりは物理のステップの時刻で決める（ダッシュと同じ）
     * @param endLocalMs スピンが終わるローカル時刻
     */
    void StartSpin(uint32_t endLocalMs) { m_spinEndMs = endLocalMs; }

    /// @brief 最後の物理ステップでスピンしていたか
    bool IsSpinning() const { return m_currentInput.spin; }
};