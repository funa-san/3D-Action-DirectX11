#pragma once
#include <memory>
#include <cstdint>
#include <d3d11.h>
#include <DirectXMath.h>
#include <PxPhysicsAPI.h>

#include "NetworkPacket.h"
#include "TransformData.h"

// GameObjectはポインタで持つため前方宣言
class GameObject;

/**
 * @brief ネットワーク経由で受信した他プレイヤーの車を管理するクラス
 *
 * パケットから受信した座標と角度をもとに、車体と4つのタイヤの3Dモデルを動的に制御します。
 * 自車(CarController)とは異なり、入力処理や物理演算は行わず、
 * 送られてきたデータに忠実にビジュアルだけを同期させます。
 */
class NetworkCar
{
private:
    uint8_t m_clientId; // この車を操作しているプレイヤーのID

    // 描画用モデル  車体＋タイヤ4つ
    std::unique_ptr<GameObject> m_bodyObj;
    std::unique_ptr<GameObject> m_wheelFL;
    std::unique_ptr<GameObject> m_wheelFR;
    std::unique_ptr<GameObject> m_wheelRL;
    std::unique_ptr<GameObject> m_wheelRR;

    // パケットから受け取った最新のワールドトランスフォーム
    float m_posX = 0.0f, m_posY = 0.0f, m_posZ = 0.0f;
    float m_rotX = 0.0f, m_rotY = 0.0f, m_rotZ = 0.0f;

    // パケットから受け取った最新の目標座標
    float m_targetPosX = 0.0f, m_targetPosY = 0.0f, m_targetPosZ = 0.0f;
    float m_targetRotY = 0.0f;
    float m_targetSteerAngle = 0.0f;

    // パケットから受け取った相手の最新速度
    float m_targetVelX = 0.0f, m_targetVelY = 0.0f, m_targetVelZ = 0.0f;

    // スケールを記憶しておく変数
    float m_allScale = 1.0f;
    TransformData m_baseCar;
    TransformData m_baseFL;
    TransformData m_baseFR;
    TransformData m_baseRL;
    TransformData m_baseRR;

    // アニメーション用変数
    float m_steerAngle = 0.0f;
    float m_wheelSpin = 0.0f;

    // 弾き飛ばされたときの速度
    float m_knockbackVelX = 0.0f;
    float m_knockbackVelZ = 0.0f;

    // 相手の車の当たり判定（キネマティックアクター）
    physx::PxRigidDynamic* m_kinematicActor = nullptr;

    /**
     * @brief 個別パーツの行列を計算してGameObjectに適用する内部関数
     */
    void ApplyTransform(GameObject* obj, const TransformData& local, float animRotX, float animRotY);

public:
    NetworkCar() = default;
    ~NetworkCar();

    /**
     * @brief 他車の3Dモデルをメモリに読み込んで初期化する
     *
     * @param device D3D11デバイス
     * @param clientId 割り当てられたクライアントID
     */
    void Init(ID3D11Device* device, uint8_t clientId, float allScale,
        const TransformData& carTransform,
        const TransformData& wheelFL, const TransformData& wheelFR,
        const TransformData& wheelRL, const TransformData& wheelRR);
    
    /**
     * @brief ネットワークから届いたパケット情報で座標と状態を上書きする
     *
     * @param packet 受信した最新のパケット
     */
    void UpdateFromPacket(const PacketCarUpdate& packet);

    /**
     * @brief パケットで受信した目標座標に向かって、滑らかに車を補間させる
     *
     * 毎フレーム呼び出されることを想定しています。通信の遅延によるカクつきを防ぐため、
     * 線形補間（Lerp）を用いて現在地から目標地点へスムーズに追従させます。
     */
    void Update(float dt);

    /**
     * @brief 他車のモデルを描画する
     */
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);

    /**
     * @brief 外部から見た目上のノックバックを加える
     *
     * 衝突時に相手の車も強制的に移動させることで、自分が過剰に吹っ飛ぶのを防ぐ
     */
    void AddKnockback(float pushX, float pushZ) {
        m_knockbackVelX += pushX;
        m_knockbackVelZ += pushZ;
    }

    /**
     * @brief めり込み解消のため、速度（勢い）ではなく座標のみを強制的に移動させる
     *
     * 衝突判定時に、お互いのオブジェクトが重なっている（めり込んでいる）場合、
     * 物理的な反発とは別に、見た目の座標を直接ズラして引き離すために使用します。
     * @param shiftX X軸方向への強制移動量
     * @param shiftZ Z軸方向への強制移動量
     */
    void ShiftPosition(float shiftX, float shiftZ) {
        m_posX += shiftX;
        m_posZ += shiftZ;
        m_targetPosX += shiftX;
        m_targetPosZ += shiftZ;
    }

    /**
     * @brief 他車の現在のX座標を取得する
     * @return float ワールドX座標
     */
    float GetPosX() const { return m_posX; }

    /**
     * @brief 他車の現在のZ座標を取得する
     * @return float ワールドZ座標
     */
    float GetPosZ() const { return m_posZ; }

    /**
     * @brief 他車の現在のY軸回転角度（向き）を取得する
     * @return float Y軸の回転角度（度数法）
     */
    float GetRotY() const { return m_rotY; }

    /**
     * @brief 他車の現在のX軸方向の速度（予測移動用）を取得する
     * @return float X軸方向の速度ベクトル
     */
    float GetVelX() const { return m_targetVelX; }

    /**
     * @brief 他車の現在のZ軸方向の速度（予測移動用）を取得する
     * @return float Z軸方向の速度ベクトル
     */
    float GetVelZ() const { return m_targetVelZ; }

    uint8_t GetClientId() const { return m_clientId; }
};