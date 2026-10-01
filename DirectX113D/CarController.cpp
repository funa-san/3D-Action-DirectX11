#include "CarController.h"
#include "MultiplayerManager.h"
#include "Sound.h"
#include "NetworkClock.h"
#include "MathUtility.h"
#include "CarWheelAnimator.h"
#include "FixedStepTimer.h"

#include <imgui.h>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <iostream>

CarController::CarController(TransformData* pose)
    : m_pAllOffset(pose)
{
    // 最初のフレームで車が飛ばないよう、補間の起点も今の姿勢から始める
    if (m_pAllOffset) m_prevPose = *m_pAllOffset;

    m_raceData.Init();

    // 物理コンポーネントの初期化
    m_physics = std::make_unique<CarPhysics>();
    m_physics->Init();

    // デフォルト戦略としてプレイヤー操作を割り当て
    m_inputStrategy = std::make_unique<PlayerInput>();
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

    UpdateSound(step.sec);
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

    ImGui::PopItemWidth();

    if (ImGui::Button("車の設定を保存"))
    {
        m_physics->SaveConfig("Asset/Config/car_physics.json");
    }
}