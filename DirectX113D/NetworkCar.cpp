#include "NetworkCar.h"
#include "GameObject.h"
#include "ModelFactory.h"
#include "PhysicsManager.h"

#include <cmath>

NetworkCar::~NetworkCar()
{
    // 削除処理
    if (m_kinematicActor)
    {
        if (auto scene = m_kinematicActor->getScene()) {
            scene->removeActor(*m_kinematicActor);
        }
        m_kinematicActor->release();
        m_kinematicActor = nullptr;
    }
}

void NetworkCar::Init(ID3D11Device* device, uint8_t clientId, float allScale,
    const TransformData& carTransform,
    const TransformData& wheelFL, const TransformData& wheelFR,
    const TransformData& wheelRL, const TransformData& wheelRR)
{
    m_clientId = clientId;
    m_allScale = allScale;

    // 構造体ごと丸っとコピーして保存
    m_baseCar = carTransform;
    m_baseFL = wheelFL;
    m_baseFR = wheelFR;
    m_baseRL = wheelRL;
    m_baseRR = wheelRR;

    // モデルデータの取得
    ModelType* bodyModel = ModelFactory::Instance().GetType(device, "Asset/Model/Carbody.mymesh");
    ModelType* wheelModel = ModelFactory::Instance().GetType(device, "Asset/Model/wheel.mymesh");

    // GameObjectの生成
    m_bodyObj = std::make_unique<GameObject>(bodyModel);
    m_wheelFL = std::make_unique<GameObject>(wheelModel);
    m_wheelFR = std::make_unique<GameObject>(wheelModel);
    m_wheelRL = std::make_unique<GameObject>(wheelModel);
    m_wheelRR = std::make_unique<GameObject>(wheelModel);

    // キネマティックアクターの生成
    //physx::PxPhysics* physics = PhysicsManager::Instance().GetPhysics();
    //physx::PxScene* scene = PhysicsManager::Instance().GetScene();

    //if (physics && scene)
    //{
    //    // 当たり判定のサイズ
    //    physx::PxBoxGeometry boxGeom(70.0f, 30.0f, 140.0f);
    //    physx::PxMaterial* material = physics->createMaterial(0.5f, 0.5f, 0.5f);

    //    // 初期位置を設定
    //    physx::PxTransform pose(physx::PxVec3(0.0f, -5000.0f, 0.0f));
    //    m_kinematicActor = physics->createRigidDynamic(pose);

    //    // 形をアクターにセット
    //    physx::PxRigidActorExt::createExclusiveShape(*m_kinematicActor, boxGeom, *material);

    //    // このアクターをキネマティックに設定する！
    //    m_kinematicActor->setRigidBodyFlag(physx::PxRigidBodyFlag::eKINEMATIC, true);

    //    // シーンに追加
    //    scene->addActor(*m_kinematicActor);
    //}
}

void NetworkCar::UpdateFromPacket(const PacketCarUpdate& packet)
{
    // 目標地点としてパケットの座標を記憶する
    m_targetPosX = packet.posX;
    m_targetPosY = packet.posY;
    m_targetPosZ = packet.posZ;
    m_targetRotY = packet.rotY;
    m_targetSteerAngle = packet.steerAngle;

	// 速度ベクトルも記憶しておく
    m_targetVelX = packet.velX;
    m_targetVelY = packet.velY;
    m_targetVelZ = packet.velZ;

    // XとZの回転は直接代入
    m_rotX = packet.rotX;
    m_rotZ = packet.rotZ;

    // もし現在の位置が 0.0f だったら
    // 遠くから飛んでこないように、初回だけはワープさせる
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
    // デッドレコニングで予測移動
    m_targetPosX += m_targetVelX;
    m_targetPosY += m_targetVelY;
    m_targetPosZ += m_targetVelZ;

    // ノックバック速度の減衰と適用
    // 毎フレーム減衰させる
    m_knockbackVelX *= 0.85f;
    m_knockbackVelZ *= 0.85f;

    m_posX += m_knockbackVelX;
    m_posZ += m_knockbackVelZ;
    m_targetPosX += m_knockbackVelX;
    m_targetPosZ += m_knockbackVelZ;

    // Lerp係数の計算
    // 追従の鋭さ
    float lerpSharpness = 15.0f;
    float blend = 1.0f - std::exp(-lerpSharpness * dt);

    // 現在地 += (目標地点 - 現在地) * blend
    m_posX += (m_targetPosX - m_posX) * blend;
    m_posY += (m_targetPosY - m_posY) * blend;
    m_posZ += (m_targetPosZ - m_posZ) * blend;

    m_steerAngle += (m_targetSteerAngle - m_steerAngle) * blend;
    m_rotY += (m_targetRotY - m_rotY) * blend;

    // タイヤの回転アニメーション
    m_wheelSpin += 15.0f;
    if (m_wheelSpin > 360.0f) m_wheelSpin -= 360.0f;

    // 行列を計算して GameObject に適用
    ApplyTransform(m_bodyObj.get(), m_baseCar, 0.0f, 0.0f);
    ApplyTransform(m_wheelFL.get(), m_baseFL, -m_wheelSpin, m_steerAngle);
    ApplyTransform(m_wheelFR.get(), m_baseFR, m_wheelSpin, m_steerAngle);
    ApplyTransform(m_wheelRL.get(), m_baseRL, -m_wheelSpin, 0.0f);
    ApplyTransform(m_wheelRR.get(), m_baseRR, m_wheelSpin, 0.0f);

    m_bodyObj->Update();
}

void NetworkCar::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj)
{
    // 各パーツを描画
    m_bodyObj->Draw(context, view, proj);
    m_wheelFL->Draw(context, view, proj);
    m_wheelFR->Draw(context, view, proj);
    m_wheelRL->Draw(context, view, proj);
    m_wheelRR->Draw(context, view, proj);
}

void NetworkCar::ApplyTransform(GameObject* obj, const TransformData& local, float animRotX, float animRotY)
{
    // パーツのローカル行列
    DirectX::XMMATRIX mLocal =
        DirectX::XMMatrixScaling(local.scale, local.scale, local.scale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(local.rotX + animRotX),
            DirectX::XMConvertToRadians(local.rotY + animRotY),
            DirectX::XMConvertToRadians(local.rotZ)) *
        DirectX::XMMatrixTranslation(local.posX, local.posY, local.posZ);

    // 車体全体のワールド行列
    DirectX::XMMATRIX mAll =
        DirectX::XMMatrixScaling(m_allScale, m_allScale, m_allScale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(m_rotX),
            DirectX::XMConvertToRadians(m_rotY),
            DirectX::XMConvertToRadians(m_rotZ)) *
        DirectX::XMMatrixTranslation(m_posX, m_posY, m_posZ);

    // 合成して分解
    DirectX::XMMATRIX finalWorld = mLocal * mAll;
    DirectX::XMVECTOR s, r, t;
    DirectX::XMMatrixDecompose(&s, &r, &t, finalWorld);

    DirectX::XMFLOAT3 fPos, fScale;
    DirectX::XMStoreFloat3(&fPos, t);
    DirectX::XMStoreFloat3(&fScale, s);

    obj->SetPos(fPos.x, fPos.y, fPos.z);
    obj->SetScale(fScale.x, fScale.y, fScale.z);

    // 回転は簡易加算
    obj->SetRot(
        DirectX::XMConvertToRadians(m_rotX + local.rotX + animRotX),
        DirectX::XMConvertToRadians(m_rotY + local.rotY + animRotY),
        DirectX::XMConvertToRadians(m_rotZ + local.rotZ));
}