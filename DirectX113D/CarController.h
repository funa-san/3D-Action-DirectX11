#pragma once
#include "Component.h"
#include "GameScene.h"
#include "GameObject.h"

#include <PxPhysicsAPI.h>

struct TransformData;

class CarController : public Component
{
private:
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
    void Init(physx::PxRigidDynamic* actor, TransformData* allOffset);
    void Update() override;

    // 外部から操作対象を登録してもらう関数
    void SetCarObjects(
        GameObject* car, TransformData* baseCar,
        GameObject* fl, TransformData* baseFL,
        GameObject* fr, TransformData* baseFR,
        GameObject* rl, TransformData* baseRL,
        GameObject* rr, TransformData* baseRR
    );

    void DrawDebugGUI();

	// 車のパラメーターをJSONに保存・読み込みする関数
    void SaveConfig();
    void LoadConfig();

    // 外部からアニメーションの値を取得するためのゲッター
    float GetFrontSpin() const { return m_frontSpinAngle; }
    float GetRearSpin() const { return m_rearSpinAngle; }
    float GetSteer() const { return m_steerAngle; }
};