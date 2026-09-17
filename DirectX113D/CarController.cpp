#include "CarController.h"
#include "MultiplayerManager.h"
#include "Sound.h"
#include "NetworkClock.h"

#include <imgui.h>
#include <cmath>
#include <algorithm>

void CarController::Init(TransformData* allOffset)
{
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

void CarController::FixedUpdate(float stepSec, uint32_t stepTimeMs)
{
    UpdateInvincibleTimer(stepSec);

    // 操作できる時だけ入力を受け付ける
    if (m_inputStrategy && m_isControlEnabled)
    {
        m_currentInput = m_inputStrategy->GetInput(m_pAllOffset);
    }
    else
    {
        // カウントダウン中などは入力をゼロにする
        m_currentInput = CarInputState();
    }

    if (m_physics)
    {
        m_physics->Update(stepSec, m_currentInput, m_pAllOffset, m_isOnRoad);

        // この位置が表す時刻を残す（ゴールの瞬間の補間と、送信時刻に使う）
        m_physicsTimeMs = stepTimeMs;
    }

    UpdateSound(stepSec);
}

void CarController::UpdateSound(float dt)
{
    // 最初の1回だけ再生を開始
    if (!m_isEngineSoundStarted)
    {
        Sound::Instance().Play(SOUND_LABEL::AcceleratorSE);
        Sound::Instance().Play(SOUND_LABEL::CurveSE);

        // 初期音量はゼロにしておく
        Sound::Instance().SetVolume(SOUND_LABEL::AcceleratorSE, 0.0f);
        Sound::Instance().SetVolume(SOUND_LABEL::CurveSE, 0.0f);

        m_isEngineSoundStarted = true;
    }

    // プレイヤーが操作可能な時だけ音を鳴らす
    if (m_isControlEnabled && !m_raceData.IsFinished())
    {
        // アクセル音
        if (m_currentInput.accel < -0.1f) 
        {
            m_accelVolume += dt * 3.0f; // 踏んだらすぐ鳴る
        }
        else {
            m_accelVolume -= dt * 2.0f; // 離したら少しずつ余韻を残して消える
        }

        bool isSpeedEnough = (std::abs(GetForwardSpeed()) > 5.0f);
        bool isSteering = (std::abs(m_currentInput.turn) > 0.05f);

        // ドリフト中か
        bool isDrifting = isSpeedEnough && isSteering && m_currentInput.handbrake;

        // ドリフト中だけカーブ音
        if (isDrifting)
        {
            m_curveVolume += dt * 10.0f;
        }
        else
        {
            m_curveVolume -= dt * 6.0f;
        }
    }
    else
    {
        m_accelVolume -= dt * 5.0f;
        m_curveVolume -= dt * 5.0f;
    }

    // ボリュームを 0.0f ～ 1.0f に制限
    m_accelVolume = std::clamp(m_accelVolume, 0.0f, 1.0f);
    m_curveVolume = std::clamp(m_curveVolume, 0.0f, 1.0f);

    // 実際の音量に適用 (全体的に音が大きすぎないように最大音量を調整)
    Sound::Instance().SetVolume(SOUND_LABEL::AcceleratorSE, m_accelVolume * 0.6f);
    Sound::Instance().SetVolume(SOUND_LABEL::CurveSE, m_curveVolume * 1.0f);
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