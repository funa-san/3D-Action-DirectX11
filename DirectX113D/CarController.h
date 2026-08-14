#pragma once
#include "Component.h"
#include "GameScene.h"
#include "GameObject.h"

#include <PxPhysicsAPI.h>

struct TransformData;

class CarController : public Component
{
private:
    int m_hitCooldown = 0; // 多段ヒット防止用タイマー
    float m_carAcceleration = 0.6f;
    float m_carMaxSpeed = 30.0f;

    float m_turnSpeed = 2.5f;           // 基本の曲がりやすさ
    float m_normalFriction = 0.85f;     // 通常時のグリップ（横滑りしにくさ）
    float m_driftFriction = 0.96f;      // ドリフト中の滑りやすさ
    float m_handbrakeFriction = 0.99f;  // サイドブレーキ時の滑りやすさ
    float m_driftOversteer = 1.5f;      // ドリフト中の曲がりやすさ倍率

    float m_velocityX = 0.0f;
    float m_velocityZ = 0.0f;

    float m_frontSpinAngle = 0.0f;
    float m_rearSpinAngle = 0.0f;
    float m_steerAngle = 0.0f;

    // 道の上いるかどうかのフラグ
    bool m_isOnRoad = true;

    int m_currentLap = 1;
    float m_currentLapTime = 0.0f;
    float m_bestLapTime = 9999.9f;
    bool m_passedHalfway = false; // 中間地点を通ったかどうかのズル防止フラグ
    bool m_hasStartedRace = false;

    // 順位判定用の変数群
    // 現在通過した最新のコースポイント（チェックポイント）のインデックス
    int m_currentPointIndex = 0;
    // 現在の順位（1〜4位
    int m_currentRank = 1;

    // 1フレーム前の座標を保存する変数
    DirectX::XMFLOAT3 m_oldPos = { 0.0f, 0.0f, 0.0f };

    DirectX::XMFLOAT3 m_oldBumperPos = { 0.0f, 0.0f, 0.0f };

    // 操作対象のポインタを保持
    physx::PxRigidDynamic* m_carActor = nullptr;
    TransformData* m_pAllOffset = nullptr; // 値を直接書き換えるためポインタで持つ

    // 操作するモデルとその基準座標
    GameObject* m_carObj = nullptr;   TransformData* m_baseCar = nullptr;
    GameObject* m_wheelFL = nullptr;  TransformData* m_baseFL = nullptr;
    GameObject* m_wheelFR = nullptr;  TransformData* m_baseFR = nullptr;
    GameObject* m_wheelRL = nullptr;  TransformData* m_baseRL = nullptr;
    GameObject* m_wheelRR = nullptr;  TransformData* m_baseRR = nullptr;

    // 合成関数
    void ApplyTransform(GameObject* obj, TransformData* local, float animRotX, float animRotY);

public:
    static constexpr float CAR_HALF_LENGTH = 70.0f;
    static constexpr float CAR_HALF_WIDTH = 35.0f;

    void Init(physx::PxRigidDynamic* actor, TransformData* allOffset);

    /**
      * @brief プレイヤー入力に基づく車の挙動を更新する
      * @param dt 前フレームからの経過時間
      * @note Component::Update() と引数が異なるため override は外しています。
      */
    void Update(float dt);

    void UpdateLap(bool isCrossingGoal, int currentIndex, int goalIndex, int maxIndex, float deltaTime);

    void DrawDebugGUI();

    // 車のパラメーターをJSONに保存・読み込みする関数
    void SaveConfig();
    void LoadConfig();

    // 外部から道の上にいるかどうかを設定するセッター
    void SetIsOnRoad(bool flag) { m_isOnRoad = flag; }

    // 外部から操作対象を登録してもらう関数
    void SetCarObjects(
        GameObject* car, TransformData* baseCar,
        GameObject* fl, TransformData* baseFL,
        GameObject* fr, TransformData* baseFR,
        GameObject* rl, TransformData* baseRL,
        GameObject* rr, TransformData* baseRR
    );

    /**
     * @brief 現在、車が無敵状態（ヒットクールダウン中）かどうかを判定する
     */
    bool IsInvincible() const { return m_hitCooldown > 0; }

    /**
     * @brief 無敵時間（クールダウン）を設定する
     * @param frames 無敵にするフレーム数
     */
    void SetInvincibleTimer(int frames) { m_hitCooldown = frames; }

    /**
     * @brief 無敵時間のタイマーを消費させる（毎フレーム呼ぶ）
     */
    void UpdateInvincibleTimer() { if (m_hitCooldown > 0) m_hitCooldown--; }

    /**
     * @brief 外部から車体に押し出しの力（ノックバック）を加える
     *
     * 他車との衝突判定時などに呼び出し、現在の速度ベクトルに強制的に力を加算します。
     * @param pushX X軸方向へ加える力の大きさ
     * @param pushZ Z軸方向へ加える力の大きさ
     */
    void AddKnockback(float pushX, float pushZ) {
        m_velocityX += pushX;
        m_velocityZ += pushZ;
    }

    /**
     * @brief めり込み解消のため、速度（勢い）ではなく座標のみを強制的に移動させる
     *
     * 他車との衝突判定時に、お互いのオブジェクトが重なっている（めり込んでいる）場合、
     * 物理的な反発（ノックバック）とは別に、座標を直接ズラしてめり込みを即座に解消します。
     * @param shiftX X軸方向への強制移動量
     * @param shiftZ Z軸方向への強制移動量
     */
    void ShiftPosition(float shiftX, float shiftZ) {
        if (m_pAllOffset) {
            m_pAllOffset->posX += shiftX;
            m_pAllOffset->posZ += shiftZ;
        }
    }

    // 過去の座標のゲッター・セッター
    void SetOldPos(DirectX::XMFLOAT3 pos) { m_oldPos = pos; }
    DirectX::XMFLOAT3 GetOldPos() const { return m_oldPos; }

    /**
     * @brief 車体の先端（フロントバンパー）のワールド座標を取得する
     * @details
     * ゴール判定やチェックポイント通過判定において、車の中心ではなく
     * 先端がラインを越えた瞬間を正確に判定するために使用します。
     * @return DirectX::XMFLOAT3 車体先端のワールド座標
     */
    DirectX::XMFLOAT3 GetFrontBumperPos() const;

    /**
     * @brief 車の四隅（左前・右前・左後・右後）のワールド座標を取得する
     * @details レース進行方向に対して最も進んでいる点を判定するために使用します。
     * @note 毎フレームのヒープ確保を避けるため、std::vector ではなく std::array を使用
     */
    std::array<DirectX::XMFLOAT3, 4> GetCarCorners() const;

    /**
     * @brief 現在のコース進捗ポイント（インデックス）を設定する
     * @param index コースの中心点リストにおけるインデックス
     */
    void SetCurrentPointIndex(int index) { m_currentPointIndex = index; }

    /**
     * @brief 現在のコース進捗ポイント（インデックス）を取得する
     * @return int コースの中心点リストにおけるインデックス
     */
    int GetCurrentPointIndex() const { return m_currentPointIndex; }

    /**
     * @brief 現在の順位を設定する
     * @param rank 最新の順位（1〜4）
     */
    void SetCurrentRank(int rank) { m_currentRank = rank; }

    /**
     * @brief 現在の順位を取得する
     * @return int 現在の順位（1〜4）
     */
    int GetCurrentRank() const { return m_currentRank; }

    void SetOldBumperPos(DirectX::XMFLOAT3 pos) { m_oldBumperPos = pos; }
    DirectX::XMFLOAT3 GetOldBumperPos() const { return m_oldBumperPos; }

    // 外部からアニメーションの値を取得するためのゲッター
    float GetFrontSpin() const { return m_frontSpinAngle; }
    float GetRearSpin() const { return m_rearSpinAngle; }
    float GetSteer() const { return m_steerAngle; }

    // 外部から速度を取得するためのゲッター
    float GetVelocityX() const { return m_velocityX; }
    float GetVelocityZ() const { return m_velocityZ; }

    int GetCurrentLap() const { return m_currentLap; }
    float GetCurrentLapTime() const { return m_currentLapTime; }
    float GetBestLapTime() const { return m_bestLapTime; }
};