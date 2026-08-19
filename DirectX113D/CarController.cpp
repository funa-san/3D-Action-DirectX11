#include "CarController.h"
#include "MultiplayerManager.h"
#include <imgui.h>
#include <cmath>

void CarController::Init(physx::PxRigidDynamic* actor, TransformData* allOffset)
{
    m_carActor = actor;
    m_pAllOffset = allOffset;

    m_raceData.Init();

    // 物理コンポーネントの初期化
    m_physics = std::make_unique<CarPhysics>();
    m_physics->Init();

    // デフォルト戦略としてプレイヤー操作を割り当て
    m_inputStrategy = std::make_unique<PlayerInput>();
    m_currentInput = CarInputState();

    LoadConfig();
}

void CarController::Update(float dt)
{
    UpdateInvincibleTimer();

    // 作可能フラグがtrueの時だけ入力を受け付ける
    // 入力の取得とキャッシュ
    if (m_inputStrategy && m_isControlEnabled)
    {
        m_currentInput = m_inputStrategy->GetInput(m_pAllOffset);
    }
    else
    {
        // カウントダウン中などは強制的に入力をゼロにする
        m_currentInput = CarInputState();
    }

    // 理演算の更新
    if (m_physics)
    {
        m_physics->Update(dt, m_currentInput, m_pAllOffset, m_isOnRoad);
    }

    // 物理エンジン(PhysX)のアクター座標を同期
    if (m_carActor && m_pAllOffset)
    {
        physx::PxTransform pose = m_carActor->getGlobalPose();
        pose.p.x = m_pAllOffset->posX;
        pose.p.z = m_pAllOffset->posZ;
        pose.q = physx::PxQuat(DirectX::XMConvertToRadians(m_pAllOffset->rotY), physx::PxVec3(0.0f, 1.0f, 0.0f));
        m_carActor->setGlobalPose(pose);
    }
}

DirectX::XMFLOAT3 CarController::GetFrontBumperPos() const
{
    if (!m_pAllOffset) return { 0.0f, 0.0f, 0.0f };

    // 車の向いている方向ベクトルを算出
    float radY = DirectX::XMConvertToRadians(m_pAllOffset->rotY);
    float forwardX = std::sin(radY);
    float forwardZ = std::cos(radY);

    // 中心座標からバンパーのオフセット分だけ前方に進めた座標を返す
    DirectX::XMFLOAT3 bumperPos;
    bumperPos.x = m_pAllOffset->posX + (forwardX * BUMPER_OFFSET_Z);
    bumperPos.y = m_pAllOffset->posY;
    bumperPos.z = m_pAllOffset->posZ + (forwardZ * BUMPER_OFFSET_Z);

    return bumperPos;
}

std::array<DirectX::XMFLOAT3, 4> CarController::GetCarCorners() const
{
    std::array<DirectX::XMFLOAT3, 4> corners{};
    if (!m_pAllOffset) return corners;

    float radY = DirectX::XMConvertToRadians(m_pAllOffset->rotY);
    float s, c;
    DirectX::XMScalarSinCos(&s, &c, radY);

    float forwardX = s, forwardZ = c;
    float rightX = c, rightZ = -s;

    float cx = m_pAllOffset->posX;
    float cy = m_pAllOffset->posY;
    float cz = m_pAllOffset->posZ;

    float fl = forwardX * CAR_HALF_LENGTH;
    float fz = forwardZ * CAR_HALF_LENGTH;
    float rl = rightX * CAR_HALF_WIDTH;
    float rz = rightZ * CAR_HALF_WIDTH;

    corners[0] = { cx + fl - rl, cy, cz + fz - rz }; // 左前
    corners[1] = { cx + fl + rl, cy, cz + fz + rz }; // 右前
    corners[2] = { cx - fl - rl, cy, cz - fz - rz }; // 左後
    corners[3] = { cx - fl + rl, cy, cz - fz + rz }; // 右後

    return corners;
}

uint8_t CarController::GetId() const
{
    return MultiplayerManager::Instance().GetMyClientId();
}

void CarController::DrawDebugGUI()
{
    if (ImGui::CollapsingHeader("Car Physics (Speed & Drift)", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (m_physics)
        {
            ImGui::DragFloat("Acceleration", m_physics->GetAccelPtr(), 0.01f);
            ImGui::DragFloat("Max Speed", m_physics->GetMaxSpeedPtr(), 0.5f);
            ImGui::DragFloat("Turn Speed (Base)", m_physics->GetTurnSpeedPtr(), 0.1f);

            ImGui::Separator();
            ImGui::Text("Drift & Friction Settings");
            ImGui::SliderFloat("Normal Grip", m_physics->GetNormalFricPtr(), 0.0f, 1.0f);
            ImGui::SliderFloat("Drift Slide", m_physics->GetDriftFricPtr(), 0.0f, 1.0f);
            ImGui::SliderFloat("Handbrake Slide", m_physics->GetHandbrakeFricPtr(), 0.0f, 1.0f);
            ImGui::DragFloat("Drift Turn Multiplier", m_physics->GetDriftOversteerPtr(), 0.1f);

            if (ImGui::Button("Save Config"))
            {
                m_physics->SaveConfig("Asset/Config/car_physics.json");
            }
        }
    }
}