#include "NetworkCar.h"
#include "GameObject.h"
#include "ModelFactory.h"
#include "PhysicsManager.h"
#include <cmath>

namespace {
    constexpr float LERP_SHARPNESS = 15.0f;    // 予測地点への追従の鋭さ
    constexpr float KNOCKBACK_DECAY = 10.0f;   // ノックバックの減衰係数
    constexpr float WHEEL_SPIN_COEF = 2.0f;    // 速度に応じたタイヤ回転係数
}

void NetworkCar::Init(ID3D11Device* device, uint8_t clientId, float allScale,
    const TransformData& carTransform,
    const TransformData& wheelFL, const TransformData& wheelFR,
    const TransformData& wheelRL, const TransformData& wheelRR)
{
    m_clientId = clientId;
    m_allScale = allScale;

    m_baseCar = carTransform;
    m_baseFL = wheelFL;
    m_baseFR = wheelFR;
    m_baseRL = wheelRL;
    m_baseRR = wheelRR;

    ModelType* bodyModel = ModelFactory::Instance().GetType(device, "Asset/Model/Carbody.mymesh");
    ModelType* wheelModel = ModelFactory::Instance().GetType(device, "Asset/Model/wheel.mymesh");

    m_bodyObj = std::make_unique<GameObject>(bodyModel);
    m_wheelFL = std::make_unique<GameObject>(wheelModel);
    m_wheelFR = std::make_unique<GameObject>(wheelModel);
    m_wheelRL = std::make_unique<GameObject>(wheelModel);
    m_wheelRR = std::make_unique<GameObject>(wheelModel);
}

void NetworkCar::UpdateFromPacket(const PacketCarUpdate& packet)
{
    // パケットから取得した最新の目標地点と速度を記憶
    // ※この時点では自分の座標を即座に上書きせず、Update関数で滑らかに近づける
    m_targetPosX = packet.posX;
    m_targetPosY = packet.posY;
    m_targetPosZ = packet.posZ;
    m_targetRotY = packet.rotY;
    m_targetSteerAngle = packet.steerAngle;

    m_targetVelX = packet.velX;
    m_targetVelY = packet.velY;
    m_targetVelZ = packet.velZ;

    m_rotX = packet.rotX;
    m_rotZ = packet.rotZ;

    m_isFinished = (packet.flags.isFinished == 1);
    m_rawLapData = packet.flags.lap;

    // 接続直後に遠くから飛んでくる視覚的バグを防ぐため、初回のみワープさせる
    if (m_posX == 0.0f && m_posZ == 0.0f)
    {
        m_posX = m_targetPosX;
        m_posY = m_targetPosY;
        m_posZ = m_targetPosZ;
        m_rotY = m_targetRotY;
    }
}

void NetworkCar::Update(float dt)
{
    // デッドレコニング
    m_targetPosX += m_targetVelX;
    m_targetPosY += m_targetVelY;
    m_targetPosZ += m_targetVelZ;

    // ノックバックのフレームレート非依存な減衰
    float knockbackDecay = std::exp(-KNOCKBACK_DECAY * dt);
    m_knockbackVelX *= knockbackDecay;
    m_knockbackVelZ *= knockbackDecay;

    m_posX += m_knockbackVelX;
    m_posZ += m_knockbackVelZ;
    m_targetPosX += m_knockbackVelX;
    m_targetPosZ += m_knockbackVelZ;

    // Lerpによる滑らかな追従
    float blend = 1.0f - std::exp(-LERP_SHARPNESS * dt);

    m_posX += (m_targetPosX - m_posX) * blend;
    m_posY += (m_targetPosY - m_posY) * blend;
    m_posZ += (m_targetPosZ - m_posZ) * blend;

    m_steerAngle += (m_targetSteerAngle - m_steerAngle) * blend;
    m_rotY += (m_targetRotY - m_rotY) * blend;

    // 車輪の回転アニメーション（速度依存・フレームレート非依存）
    float currentSpeed = std::sqrt(m_targetVelX * m_targetVelX + m_targetVelZ * m_targetVelZ);
    m_wheelSpin += currentSpeed * WHEEL_SPIN_COEF * (dt * 60.0f); // 60FPS基準での回転量に正規化
    if (m_wheelSpin > 360.0f) m_wheelSpin -= 360.0f;

    // 行列の適用
    ApplyTransform(m_bodyObj.get(), m_baseCar, 0.0f, 0.0f);
    ApplyTransform(m_wheelFL.get(), m_baseFL, -m_wheelSpin, m_steerAngle);
    ApplyTransform(m_wheelFR.get(), m_baseFR, m_wheelSpin, m_steerAngle);
    ApplyTransform(m_wheelRL.get(), m_baseRL, -m_wheelSpin, 0.0f);
    ApplyTransform(m_wheelRR.get(), m_baseRR, m_wheelSpin, 0.0f);

    m_bodyObj->Update();
}

void NetworkCar::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj)
{
    float alpha = m_isFinished ? 0.2f : 1.0f;

    m_bodyObj->SetAlpha(alpha);
    m_wheelFL->SetAlpha(alpha);
    m_wheelFR->SetAlpha(alpha);
    m_wheelRL->SetAlpha(alpha);
    m_wheelRR->SetAlpha(alpha);

    m_bodyObj->Draw(context, view, proj);
    m_wheelFL->Draw(context, view, proj);
    m_wheelFR->Draw(context, view, proj);
    m_wheelRL->Draw(context, view, proj);
    m_wheelRR->Draw(context, view, proj);
}

void NetworkCar::ApplyTransform(GameObject* obj, const TransformData& local, float animRotX, float animRotY)
{
    // パーツのローカル行列と車体全体のワールド行列をそれぞれ作成して合成する。
    DirectX::XMMATRIX mLocal =
        DirectX::XMMatrixScaling(local.scale, local.scale, local.scale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(local.rotX + animRotX),
            DirectX::XMConvertToRadians(local.rotY + animRotY),
            DirectX::XMConvertToRadians(local.rotZ)) *
        DirectX::XMMatrixTranslation(local.posX, local.posY, local.posZ);

    DirectX::XMMATRIX mAll =
        DirectX::XMMatrixScaling(m_allScale, m_allScale, m_allScale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(m_rotX),
            DirectX::XMConvertToRadians(m_rotY),
            DirectX::XMConvertToRadians(m_rotZ)) *
        DirectX::XMMatrixTranslation(m_posX, m_posY, m_posZ);

    DirectX::XMMATRIX finalWorld = mLocal * mAll;

    // 合成した行列を再度位置・回転・スケールに分解してGameObjectに流し込む
    DirectX::XMVECTOR s, r, t;
    DirectX::XMMatrixDecompose(&s, &r, &t, finalWorld);

    DirectX::XMFLOAT3 fPos, fScale;
    DirectX::XMStoreFloat3(&fPos, t);
    DirectX::XMStoreFloat3(&fScale, s);

    obj->SetPos(fPos.x, fPos.y, fPos.z);
    obj->SetScale(fScale.x, fScale.y, fScale.z);

    // 回転は分解されたクォータニオンからではなく単純加算で疑似的に再現する
    obj->SetRot(
        DirectX::XMConvertToRadians(m_rotX + local.rotX + animRotX),
        DirectX::XMConvertToRadians(m_rotY + local.rotY + animRotY),
        DirectX::XMConvertToRadians(m_rotZ + local.rotZ));
}

// --- IRaceVehicleの実装 ---
DirectX::XMFLOAT3 NetworkCar::GetFrontBumperPos() const
{
    float radY = DirectX::XMConvertToRadians(m_rotY);
    DirectX::XMFLOAT3 bumperPos;
    bumperPos.x = m_posX + (std::sin(radY) * BUMPER_OFFSET_Z);
    bumperPos.y = m_posY;
    bumperPos.z = m_posZ + (std::cos(radY) * BUMPER_OFFSET_Z);
    return bumperPos;
}