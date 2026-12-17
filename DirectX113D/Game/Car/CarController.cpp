#include "Game/Car/CarController.h"
#include "Engine/Platform/NetworkClock.h"
#include "Engine/Utility/MathUtility.h"
#include "Game/Car/CarWheelAnimator.h"
#include "Engine/Core/FixedStepTimer.h"

#include <imgui.h>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <iostream>

CarController::CarController(TransformData* pose, uint8_t clientId)
    : m_pAllOffset(pose)
    , m_clientId(clientId)
{
    // 最初のフレームで車が飛ばないよう、補間の起点も今の姿勢から始める
    if (m_pAllOffset) m_prevPose = *m_pAllOffset;

    m_raceData.Init();

    // 物理コンポーネントの初期化
    m_physics = std::make_unique<CarPhysics>();
    m_physics->Init();

    // 操作の戦略（プレイヤー・AI）は作る側が SetInputStrategy で渡す（このクラスは入力の機器を知らない）
    m_currentInput = CarInputState();

    LoadConfig();
}

void CarController::FixedUpdate(const FixedStepInfo& step)
{
    // 描く姿勢の補間の起点として、このステップの前の姿勢を残す
    if (m_pAllOffset) m_prevPose = *m_pAllOffset;

    UpdateInvincibleTimer(step.sec);

    // 操作は、GO の時刻から始まるステップから受け付ける
    // （フレームの区切りで決めると、FPS によってステップ1〜2個ぶん早く・遅く動き出してしまう）
    const bool isAfterStart = IsStepAfterControlStart(step);
    if (m_inputStrategy && m_isControlEnabled && isAfterStart)
    {
        m_currentInput = m_inputStrategy->GetInput(m_pAllOffset);

        // ダッシュは使った時から終わりの時刻まで（このステップの時刻で決める）
        m_currentInput.boost = m_boostEndMs && static_cast<int32_t>(step.timeMs - *m_boostEndMs) < 0;

        // スピン中は、ほかの操作もダッシュも効かない（物理が回して減速させる）
        if (m_spinEndMs && static_cast<int32_t>(step.timeMs - *m_spinEndMs) < 0)
        {
            m_currentInput = CarInputState();
            m_currentInput.spin = true;
        }
    }
    else
    {
        // カウントダウン中などは入力をゼロにする
        m_currentInput = CarInputState();
    }

    // 動き出したステップが GO からどれだけずれていたかを1回だけ出す（どの端末も 0 前後になるのが正しい）
    if (isAfterStart && !m_hasLoggedControlStart)
    {
        m_hasLoggedControlStart = true;

        const float stepStartSinceGoMs =
            static_cast<float>(static_cast<int32_t>(step.timeMs - *m_controlStartMs)) - step.sec * 1000.0f;
        char text[32];
        std::snprintf(text, sizeof(text), "%+.1f", stepStartSinceGoMs);
        std::cout << "[Race] Input started at GO " << text << " ms" << std::endl;
    }

    if (m_physics)
    {
        m_physics->Update(step.sec, m_currentInput, m_pAllOffset, m_isOnRoad);

        // この位置が表す時刻を残す（ゴールの瞬間の補間と、送信時刻に使う）
        m_physicsTimeMs = step.timeMs;
    }
}

bool CarController::IsStepAfterControlStart(const FixedStepInfo& step) const
{
    if (!m_controlStartMs) return false;

    // このステップが始まる時刻と GO の差（32bit の時刻は一周するので、引き算してから符号付きにする）
    const int32_t stepStartSinceGoMs =
        static_cast<int32_t>(step.timeMs - *m_controlStartMs) - static_cast<int32_t>(FixedStepTimer::STEP_MS);

    // GO から始まるステップは、丸めのずれで −1〜0 ms になる。1つ前のステップは約 −17 ms なので、半ステップで分ける
    return stepStartSinceGoMs >= -static_cast<int32_t>(FixedStepTimer::STEP_MS / 2);
}

TransformData CarController::GetRenderPose() const
{
    if (!m_pAllOffset) return TransformData{};

    // 物理は60Hz、描画はフレームごとなので、2つのステップの間を補間して描く
    return MathUtility::LerpTransform(m_prevPose, *m_pAllOffset, m_renderAlpha);
}

CarMotionState CarController::GetMotionState() const
{
    // 物理で確定した入力を使う（ここで入力を読み直すと、操作不可の間もタイヤが動いてしまう）
    CarMotionState state;
    state.pose = GetRenderPose();
    state.velocityX = GetVelocityX();
    state.velocityZ = GetVelocityZ();
    state.steerDeg = CarWheelAnimator::ToSteerDeg(m_currentInput.turn);
    state.isHandbrake = m_currentInput.handbrake;
    return state;
}

DirectX::XMFLOAT3 CarController::GetFrontBumperPos() const
{
    if (!m_pAllOffset) return { 0.0f, 0.0f, 0.0f };

    // 車の前の向き（車のモデルは yaw の向き (sin, cos) に後ろを向けているので、前はその逆。CarPhysics と同じ軸）
    const float radY = DirectX::XMConvertToRadians(m_pAllOffset->rotY);
    const float forwardX = -std::sin(radY);
    const float forwardZ = -std::cos(radY);

    // 中心座標からバンパーのオフセット分だけ前方に進めた座標を返す
    DirectX::XMFLOAT3 bumperPos;
    bumperPos.x = m_pAllOffset->posX + (forwardX * BUMPER_OFFSET_Z);
    bumperPos.y = m_pAllOffset->posY;
    bumperPos.z = m_pAllOffset->posZ + (forwardZ * BUMPER_OFFSET_Z);

    return bumperPos;
}

void CarController::DrawDebugGUI()
{
    // 見出しは呼び出し側（DebugUIManager の「車の挙動」）が付ける
    if (!m_physics) return;

    // 名前が切れないよう、スライダーは幅の55%にして残りを名前に使う
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);

    ImGui::DragFloat("加速の強さ", m_physics->GetAccelPtr(), 0.01f);
    ImGui::DragFloat("最高速度", m_physics->GetMaxSpeedPtr(), 0.5f);
    ImGui::DragFloat("曲がる速さ", m_physics->GetTurnSpeedPtr(), 0.1f);

    ImGui::SeparatorText("ドリフトと横滑り");
    ImGui::TextDisabled("横滑りの残り方: 1 に近いほど滑り続ける");
    ImGui::SliderFloat("通常時", m_physics->GetNormalFricPtr(), 0.0f, 1.0f);
    ImGui::SliderFloat("滑り出した後", m_physics->GetDriftFricPtr(), 0.0f, 1.0f);
    ImGui::SliderFloat("サイドブレーキ中", m_physics->GetHandbrakeFricPtr(), 0.0f, 1.0f);
    ImGui::DragFloat("サイドブレーキ中の曲がり(倍)", m_physics->GetDriftOversteerPtr(), 0.1f);
    ImGui::SliderFloat("サイドブレーキの減速(1で減速なし)", m_physics->GetHandbrakeDragPtr(), 0.95f, 1.0f, "%.4f");

    ImGui::PopItemWidth();

    if (ImGui::Button("車の設定を保存"))
    {
        m_physics->SaveConfig("Asset/Config/car_physics.json");
    }
}

DirectX::XMFLOAT3 CarController::GetPosition() const
{
    return m_pAllOffset ? DirectX::XMFLOAT3{ m_pAllOffset->posX, m_pAllOffset->posY, m_pAllOffset->posZ } : DirectX::XMFLOAT3{ 0.0f, 0.0f, 0.0f };
}

float CarController::GetForwardDriveSpeed() const
{
    const float driveSpeed = GetForwardSpeed();
    return (driveSpeed > 0.0f) ? driveSpeed : 0.0f;
}
