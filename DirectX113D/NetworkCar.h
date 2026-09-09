/**
 * @file NetworkCar.h
 * @brief ネットワーク経由で受信した他プレイヤーの車両モデルを制御するクラス
 * @details
 * ローカルでの物理演算を行わず、サーバーから届くパケットに忠実に従います。
 * パケットロスや通信遅延を隠蔽するため、受信した速度ベクトルを用いた予測移動と、
 * 指数関数的減衰を用いたLerp補間により、カクつきのない滑らかな同期を実現します。
 */
#pragma once
#include <memory>
#include <cstdint>
#include <d3d11.h>
#include <DirectXMath.h>

#include "NetworkPacket.h"
#include "TransformData.h"
#include "IRaceVehicle.h" 

class GameObject;

class NetworkCar : public IRaceVehicle
{
public:
    static constexpr float BUMPER_OFFSET_Z = 70.0f;

private:
    uint8_t m_clientId = 0;

    std::unique_ptr<GameObject> m_bodyObj;
    std::unique_ptr<GameObject> m_wheelFL;
    std::unique_ptr<GameObject> m_wheelFR;
    std::unique_ptr<GameObject> m_wheelRL;
    std::unique_ptr<GameObject> m_wheelRR;

    float m_posX = 0.0f, m_posY = 0.0f, m_posZ = 0.0f;
    float m_rotX = 0.0f, m_rotY = 0.0f, m_rotZ = 0.0f;

    // パケットから受け取った最新の目標座標
    float m_targetPosX = 0.0f, m_targetPosY = 0.0f, m_targetPosZ = 0.0f;
    float m_targetRotY = 0.0f;
    float m_targetSteerAngle = 0.0f;

    // 予測補間(デッドレコニング)用の速度ベクトル
    float m_targetVelX = 0.0f, m_targetVelY = 0.0f, m_targetVelZ = 0.0f;

    float m_allScale = 1.0f;
    TransformData m_baseCar;
    TransformData m_baseFL;
    TransformData m_baseFR;
    TransformData m_baseRL;
    TransformData m_baseRR;

    float m_steerAngle = 0.0f;
    float m_wheelSpin = 0.0f;
    float m_knockbackVelX = 0.0f;
    float m_knockbackVelZ = 0.0f;

    bool m_isFinished = false;
    uint8_t m_rawLapData = 2;

    // 回線落ち対策：最後にパケットを受け取ってからの経過時間
    float m_timeSinceLastPacket = 0.0f;

    // 初回パケットを受け取ったかどうか
    bool m_hasReceivedPacket = false;

    float m_finishTime = 0.0f;

    /**
     * @brief 親の行列と子の行列を合成し、GameObjectに適用する
     * @details 階層構造（タイヤが車体と一緒に回る挙動）を再現するための行列計算です。
     */
    void ApplyTransform(GameObject* obj, const TransformData& local, float animRotX, float animRotY);

public:
    NetworkCar() = default;
    ~NetworkCar() = default;

    /**
     * @brief 初期化とモデルのロード
     */
    void Init(ID3D11Device* device, uint8_t clientId, float allScale,
        const TransformData& carTransform,
        const TransformData& wheelFL, const TransformData& wheelFR,
        const TransformData& wheelRL, const TransformData& wheelRR);

    /**
     * @brief 受信したパケット情報を元に目標座標（ターゲット）と予測用速度を更新する
     * @param packet 検証に合格した最新のUDPパケット
     */
    void UpdateFromPacket(const PacketCarUpdate& packet);

    /**
     * @brief デッドレコニングによる予測移動と、目標座標への滑らかな追従補間（Lerp）を行う
     * @param dt デルタタイム（フレームレート非依存にするための時間係数）
     */
    void Update(float dt);

    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);

    /**
     * @brief デバッグ用：補間（Lerp）される前の、サーバーから届いた生のターゲット座標を可視化する
     * @details
     * 人工レイテンシ環境下において、「実際にはこの位置の判定になっている」ことを証明するために、
     * 一時的に座標をターゲット座標に退避し、半透明のゴーストとして描画を行います。
     * カプセル化を維持するため、外部から座標をハックせずクラス内部で完結させています。
     * @param context デバイスコンテキスト
     * @param view ビュー行列
     * @param proj プロジェクション行列
     */
    void DrawGhost(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);

    /**
     * @brief 他車から衝突された際のノックバック速度を加算する
     */
    void AddKnockback(float pushX, float pushZ) {
        m_knockbackVelX += pushX;
        m_knockbackVelZ += pushZ;
    }

    /**
     * @brief 衝突時のめり込みを強制的に解消するため、座標を直接移動させる
     */
    void ShiftPosition(float shiftX, float shiftZ) {
        m_posX += shiftX;
        m_posZ += shiftZ;
        m_targetPosX += shiftX;
        m_targetPosZ += shiftZ;
    }

    float GetPosX() const { return m_posX; }
    float GetPosZ() const { return m_posZ; }
    float GetRotY() const { return m_rotY; }
    float GetVelX() const { return m_targetVelX; }
    float GetVelZ() const { return m_targetVelZ; }
    uint8_t GetClientId() const { return m_clientId; }
    bool IsFinished() const { return m_isFinished; }

    float GetFinishTime() const { return m_finishTime; }

    // 一定時間パケットが届いていない完全な回線落ちかどうかの判定
    bool IsTimeout() const { return m_timeSinceLastPacket > 2.0f; }

    // --- IRaceVehicle の実装 ---
    DirectX::XMFLOAT3 GetFrontBumperPos() const override;
    int GetVirtualLap() const override { return static_cast<int>(m_rawLapData) - 2; }
    uint8_t GetId() const override { return m_clientId; }
};