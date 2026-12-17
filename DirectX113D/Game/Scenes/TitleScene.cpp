#include "Game/Scenes/TitleScene.h"
#include "Engine/Input/IInputDevice.h"
#include "Engine/Scene/SceneManager.h"
#include "Game/Scenes/LobbyScene.h"
#include "Engine/Resource/ModelFactory.h"
#include "Game/Config/GameConfig.h"
#include "Game/Scenes/SceneTransitionData.h"
#include "Game/Car/CarFactory.h"
#include "Game/Car/TurntableComponent.h"
#include "Engine/Audio/ISoundPlayer.h"
#include "Engine/Graphics/LightingManager.h"
#include "Engine/Utility/JsonRead.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <nlohmann/json.hpp>
using json = nlohmann::json;

namespace
{
    // 長さの目安：車は前後のタイヤの間が約 230、全長が約 300（transform.json の大きさで）

    // --- 登場（後ろからドリフトしながら滑り込み、まっすぐに戻って止まる） ---
    constexpr float INTRO_SEC = 1.5f;              ///< 滑り込んで止まるまでの時間
    constexpr float INTRO_DISTANCE = 1400.0f;      ///< 走り出す位置（置き場所から、車の後ろへ）。画面の外から来る
    constexpr float INTRO_DRIFT_DEG = 38.0f;       ///< 走り出す時の車体の横向きの角度（ドリフトの角度）
    constexpr float INTRO_ROLL_DEG = 3.0f;         ///< ドリフト中に車体が外へ傾く角度
    constexpr float INTRO_MAX_STEER_DEG = 30.0f;   ///< カウンターを当てる前輪の角度の上限
    constexpr float BRAKE_DIVE_DEG = 2.2f;         ///< 止まる時に前が沈む角度
    constexpr float BRAKE_DIVE_FROM = 0.55f;       ///< 登場のどこから前が沈み始めるか（0〜1）
    constexpr float SETTLE_DAMP = 5.0f;            ///< 止まった後の揺れが収まる速さ（1/秒）
    constexpr float SETTLE_FREQ = 13.0f;           ///< その揺れの速さ（ラジアン/秒）
    constexpr float SKIP_INTRO_SPEED = 4.0f;       ///< 登場の途中で決定したら、残りを何倍速で進めるか

    // --- 待機（回転台でゆっくり回り始める。細かい揺れは付けない：回りながらだとガタついて見える） ---
    constexpr float IDLE_SPIN_RESPONSE = 1.0f;     ///< 回転台が普段の速さになるまでの速さ（1/秒）

    // --- 決定（お尻を沈めてタイヤを空転 → 前輪を切って、回転台が速く回る） ---
    constexpr float REV_SEC = 0.3f;                ///< 空転してから回り出すまで
    constexpr float SQUAT_DEG = 2.5f;              ///< 空転の間、後ろが沈んで前が上がる角度
    constexpr float SQUAT_IN_SEC = 0.08f;          ///< その角度になるまでの時間
    constexpr float SQUAT_OUT_DAMP = 8.0f;         ///< 回り出した後、その角度が戻る速さ（1/秒）
    constexpr float BURNOUT_WHEEL_SPEED = 12.0f;   ///< 空転するタイヤの速さ（1/60秒あたりの移動量に換算した値）。速すぎるとホイールがコマ送りのように見える
    constexpr float DONUT_STEER_DEG = 32.0f;       ///< 回る時の前輪の角度
    constexpr float DONUT_SPIN = 300.0f;           ///< 回転台を回す速さ（度/秒）。速すぎると1コマごとの角度が大きく、カクついて見える
    constexpr float DONUT_RESPONSE = 4.0f;         ///< その速さまで上がる速さ（1/秒）

    float Clamp01(float t) { return std::clamp(t, 0.0f, 1.0f); }

    /// @brief 速く動き出して、ゆっくり止まる（t=0 で 0、t=1 で 1）
    float EaseOutCubic(float t)
    {
        const float u = 1.0f - t;
        return 1.0f - u * u * u;
    }

    /// @brief 少し行き過ぎてから戻る（t=0 で 0、t=1 で 1。途中で 1 を少し超える）
    float EaseOutBack(float t)
    {
        constexpr float c1 = 1.70158f;
        constexpr float c3 = c1 + 1.0f;
        const float u = t - 1.0f;
        return 1.0f + c3 * u * u * u + c1 * u * u;
    }

    /// @brief a から b の間で、なめらかに 0 から 1 になる
    float SmoothStep(float a, float b, float x)
    {
        const float t = Clamp01((x - a) / (b - a));
        return t * t * (3.0f - 2.0f * t);
    }

    /// @brief 車の向き（度）から、車の前の向き（XZ）を返す。車のモデルは yaw の向き (sin, cos) に後ろを向けている
    void CarForward(float yawDeg, float& outX, float& outZ)
    {
        const float rad = DirectX::XMConvertToRadians(yawDeg);
        outX = -std::sin(rad);
        outZ = -std::cos(rad);
    }
}

void TitleScene::Init(ID3D11Device* device)
{
    m_pDevice = device;

    // 背景(SkyBox)とマップ(StageManager)の初期化
    m_skyBox = std::make_unique<SkyBox>();
    m_skyBox->Init(device);
    m_stageManager = std::make_unique<StageManager>();
    m_stageManager->Init(device, "Asset/Config/map.json");
    ModelFactory::Instance().GetType(m_pDevice, "#Plane");

    // JSON設定の読み込み
    DirectX::XMFLOAT3 dummyEye, dummyTarget;
    float dummyDist, dummyHeight;
    GameConfig::LoadTransformConfig("Asset/Config/transform.json", dummyEye, dummyTarget, dummyDist, dummyHeight, m_allOffset, m_objectTransforms);

    // 展示の車（1台 = 1つの GameObject。組み立ては CarFactory に任せる）
    auto titleCar = CarFactory::CreateShowroomCar(device, m_allOffset, m_objectTransforms);
    m_titleCar = titleCar.get();
    m_gameObjects.push_back(std::move(titleCar));

    // 登場の間は回転台を止めておく（止まってから回り始める）
    if (auto* turntable = m_titleCar->GetComponent<TurntableComponent>())
    {
        turntable->SetSpinSpeed(0.0f);
    }

    m_camera = std::make_unique<Camera>(1280.0f, 720.0f);

    // カメラを固定配置
    m_camera->GetEye() = { 57.0f, 200.0f, -600.0f };
    m_camera->GetTarget() = { -157.0f, 22.0f, -94.0f };

    // 2D UIの初期化
    // タイトルロゴ
    m_titleLogo = std::make_unique<Sprite2D>();
    m_titleLogo->Load(device, "Asset/Texture/TitleUI.png"); // パスは環境に合わせて調整してください
    m_titleLogo->SetOriginCenter();       // 中心を基準にする
    m_titleLogo->SetPos(640.0f, 180.0f);  // 画面上部の中央付近に配置
    m_titleLogo->SetScale(0.6f, 0.6f);    // 大きさ調整（必要に応じて変更）

    // PRESS A BUTTON
    m_pressButton = std::make_unique<Sprite2D>();
    m_pressButton->Load(device, "Asset/Texture/PressAbutton.png");
    m_pressButton->SetOriginCenter();
    m_pressButton->SetPos(640.0f, 580.0f); // 画面下部の中央付近に配置
    m_pressButton->SetScale(0.5f, 0.5f);

    // JSONを読み込み
    LoadConfig();

    // 開発用の画面に、動かしてよいものを渡す（保存は private なので、ここで包んで渡す）
    TitleDebugTargets debugTargets;
    debugTargets.camera = m_camera.get();
    debugTargets.logoPos = &m_logoPos;
    debugTargets.logoScale = &m_logoScale;
    debugTargets.buttonPos = &m_buttonPos;
    debugTargets.buttonScale = &m_buttonScale;
    debugTargets.saveLayout = [this] { SaveConfig(); };
    m_devOverlay = TitleDebugOverlay::Create(debugTargets);

    // タイトルBGMが鳴っていなければ再生
    if (!SoundPlayer().IsPlaying(SOUND_LABEL::TitleBGM))
    {
        SoundPlayer().Play(SOUND_LABEL::TitleBGM);
    }
}

void TitleScene::Update(float dt)
{
    InputDevice().Update(dt);

    if (m_waitTime > 0.0f)
    {
        m_waitTime -= dt;
    }
    // 演出中でなければ入力を受け付ける
    else if (!m_isTransitioning)
    {
        if (InputDevice().GetKeyPress(VK_RETURN) || InputDevice().GetButtonPress(XINPUT_A))
        {
            m_isEnterPressed = true;
        }

        // エンターを離した瞬間に演出スタートのフラグを立てる！
        if (m_isEnterPressed && (InputDevice().GetKeyRelease(VK_RETURN) || InputDevice().GetButtonRelease(XINPUT_A)))
        {
            m_isTransitioning = true;
            // 決定音を鳴らす
            SoundPlayer().Play(SOUND_LABEL::DecisionSE);
        }
    }
    m_stageManager->Update(dt);

    // 車の回転とUIの移動
    if (m_isTransitioning)
    {
        // UIを左へ加速させながら移動する
        // 置き場所（m_logoPos・m_buttonPos）は設定ファイルに保存する値なので書き換えず、ずらす量だけを持つ
        // （書き換えると、遷移の途中で保存した時に画面の外の位置が残り、次に起動した時にロゴが出ない）
        m_transitionUiSpeed += 5400.0f * dt; // 加速度（px/秒^2）
        m_transitionSlideX -= m_transitionUiSpeed * dt; // 左へ動かす

        // 車の動き（空転して回り出す）は UpdateCarShow で、決定してからの時間をもとに決める
        m_transitionTime += dt;

        // UIが画面左端へ完全に消えたらシーン遷移
        if (m_logoPos.x + m_transitionSlideX < -1000.0f) // マイナスの彼方へ消えたら遷移
        {
            // 引き継ぎ用のデータ箱（構造体）を作り、全部詰める
            TitleToLobbyData data;

            data.gameObjects = std::move(m_gameObjects);

            data.camera = std::move(m_camera);
            data.skyBox = std::move(m_skyBox);
            data.stageManager = std::move(m_stageManager);

            data.titleCar = m_titleCar;

            data.objectTransforms = m_objectTransforms;
            data.allOffset = m_allOffset;

            // 箱ごとムーブしてシーン遷移
            SceneManager::Instance().ChangeScene(std::make_unique<LobbyScene>(std::move(data)), m_pDevice);

            return;
        }
    }

    // PRESS A BUTTON を点滅させるアニメーション
    m_alphaTimer += 3.0f * dt;
    float alpha = (std::sin(m_alphaTimer) + 1.0f) * 0.5f; // 0.0 ~ 1.0
    if (m_pressButton)
    {
        // 透明度を 0.3 ~ 1.0 の間で滑らかに変化させる
        m_pressButton->SetColor(1.0f, 1.0f, 1.0f, 0.3f + (alpha * 0.7f));
    }

    // 開発用の画面（右側の設定パネルと、ゲーム画面の下のコンソール。中身は Tools/TitleDevPanel）
    // 開発ツールを入れないビルドでは作られないので、何も出さない
    if (m_devOverlay)
    {
        m_devOverlay->Draw();
    }

    // 現在のUI変数をスプライトに適用する
    if (m_titleLogo)
    {
        m_titleLogo->SetPos(m_logoPos.x + m_transitionSlideX, m_logoPos.y);
        m_titleLogo->SetScale(m_logoScale.x, m_logoScale.y);
    }
    if (m_pressButton)
    {
        m_pressButton->SetPos(m_buttonPos.x + m_transitionSlideX, m_buttonPos.y);
        m_pressButton->SetScale(m_buttonScale.x, m_buttonScale.y);
    }

    m_camera->UpdateForEditor(m_camera->GetEye(), m_camera->GetTarget());
    // スペキュラの計算に視点座標が必要なので毎フレーム渡す
    LightingManager::Instance().SetCameraPos(m_camera->GetEye());

    // 車の演出のずれを回転台に入れてから、車を更新する
    UpdateCarShow(dt);
    for (auto& obj : m_gameObjects)
    {
        obj->Update(dt);
    }

    // 行列の取得
    m_view = m_camera->GetView();
    m_proj = m_camera->GetProj();

}

void TitleScene::Draw(ID3D11DeviceContext* context)
{
    // 3D描画
    m_stageManager->Draw(context, m_view, m_proj);

    // 空と車
    m_skyBox->Draw(context, m_view, m_proj);
    for (auto& obj : m_gameObjects)
    {
        obj->Draw(context, m_view, m_proj);
    }
}

void TitleScene::DrawUI(ID3D11DeviceContext* context)
{
    // 2D描画（UI・ロゴ）
    // ポストプロセスの後に描くため、ブラーや色収差の影響を受けない
    if (m_titleLogo)   m_titleLogo->Draw();
    if (m_pressButton) m_pressButton->Draw();
}

// JSONへのセーブ処理
void TitleScene::SaveConfig()
{
    json j;

    // カメラの保存
    j["camera"]["eye"] = { m_camera->GetEye().x, m_camera->GetEye().y, m_camera->GetEye().z };
    j["camera"]["target"] = { m_camera->GetTarget().x, m_camera->GetTarget().y, m_camera->GetTarget().z };

    // ロゴの保存
    j["logo"]["pos"] = { m_logoPos.x, m_logoPos.y };
    j["logo"]["scale"] = { m_logoScale.x, m_logoScale.y };

    // ボタンの保存
    j["button"]["pos"] = { m_buttonPos.x, m_buttonPos.y };
    j["button"]["scale"] = { m_buttonScale.x, m_buttonScale.y };

    std::ofstream file(m_titleConfigPath);
    if (file.is_open())
    {
        file << std::setw(4) << j << std::endl;
    }
}

// JSONからのロード処理
void TitleScene::LoadConfig()
{
    // ファイルが無い・壊れている時は、既定値のまま起動する
    json j;
    if (!JsonRead::LoadFile(m_titleConfigPath, j)) return;

    // 形の違う項目は読み飛ばす（手で書き換えたファイルでも落ちない）
    const json& camera = JsonRead::Child(j, "camera");
    JsonRead::Float3(JsonRead::Child(camera, "eye"), m_camera->GetEye());
    JsonRead::Float3(JsonRead::Child(camera, "target"), m_camera->GetTarget());

    const json& logo = JsonRead::Child(j, "logo");
    JsonRead::Float2(JsonRead::Child(logo, "pos"), m_logoPos);
    JsonRead::Float2(JsonRead::Child(logo, "scale"), m_logoScale);

    const json& button = JsonRead::Child(j, "button");
    JsonRead::Float2(JsonRead::Child(button, "pos"), m_buttonPos);
    JsonRead::Float2(JsonRead::Child(button, "scale"), m_buttonScale);
}
// 展示の車の動き。どれも時間だけで決まる（乱数なし）ので、毎回同じ動きになる
void TitleScene::UpdateCarShow(float dt)
{
    TurntableComponent* turntable = m_titleCar ? m_titleCar->GetComponent<TurntableComponent>() : nullptr;
    if (!turntable) return;

    // 登場の途中で決定したら、残りを速く進めて、ロビーへ移る前に止まり終える
    m_carIntroTime += dt * (m_isTransitioning ? SKIP_INTRO_SPEED : 1.0f);

    CarMotionState offset;

    // --- 登場：後ろからドリフトしながら滑り込み、まっすぐに戻って止まる ---
    const float u = Clamp01(m_carIntroTime / INTRO_SEC);
    const float moved = EaseOutCubic(u); // 0（走り出し）→ 1（止まった）

    // 走る向きは、止まった時の車の前（回転台は登場の間止まっているので、置き場所の向き）
    float travelX = 0.0f, travelZ = 0.0f;
    CarForward(m_allOffset.rotY, travelX, travelZ);
    const float behind = INTRO_DISTANCE * (1.0f - moved);
    offset.pose.posX = -travelX * behind;
    offset.pose.posZ = -travelZ * behind;

    // タイヤの回転用の速さ（1/60秒あたりの移動量）。位置の変わり方をそのまま使う
    const float speedPerFrame = INTRO_DISTANCE * 3.0f * (1.0f - u) * (1.0f - u) / INTRO_SEC / 60.0f;
    offset.velocityX = travelX * speedPerFrame;
    offset.velocityZ = travelZ * speedPerFrame;

    // 車体は走る向きから横を向いて滑り、止まる手前でまっすぐに戻る（少し行き過ぎてから戻る）
    const float driftDeg = INTRO_DRIFT_DEG * (1.0f - EaseOutBack(u));
    offset.pose.rotY = driftDeg;
    // 前輪は走る向きを向く（車体が横を向いた分だけ逆に切る＝カウンター）
    offset.steerDeg = std::clamp(-driftDeg, -INTRO_MAX_STEER_DEG, INTRO_MAX_STEER_DEG);
    offset.pose.rotZ = INTRO_ROLL_DEG * (1.0f - moved);

    // 止まる手前から前が沈み、止まった後は揺れながら戻る（rotX は前が上がる向きが正）
    if (u < 1.0f)
    {
        offset.pose.rotX = -BRAKE_DIVE_DEG * SmoothStep(BRAKE_DIVE_FROM, 1.0f, u);
    }
    else
    {
        const float s = m_carIntroTime - INTRO_SEC;
        offset.pose.rotX = -BRAKE_DIVE_DEG * std::exp(-SETTLE_DAMP * s) * std::cos(SETTLE_FREQ * s);
    }

    // --- 待機：止まったら回転台がゆっくり回り始める ---
    if (u >= 1.0f && !m_carIntroDone)
    {
        m_carIntroDone = true;
        if (!m_isTransitioning)
        {
            turntable->SetTargetSpinSpeed(TurntableComponent::DEFAULT_SPIN_SPEED, IDLE_SPIN_RESPONSE);
        }
    }

    // --- 決定：お尻を沈めてタイヤを空転させ、前輪を切って回転台が速く回る ---
    if (m_isTransitioning)
    {
        const float d = m_transitionTime;

        // 後ろが沈んで前が上がる。回り出したら戻す
        const float squat = (d < REV_SEC)
            ? SmoothStep(0.0f, SQUAT_IN_SEC, d)
            : std::exp(-SQUAT_OUT_DAMP * (d - REV_SEC));
        offset.pose.rotX += SQUAT_DEG * squat;

        // タイヤは前へ空転させる（車は進めない）。向きは今の車の前
        float frontX = 0.0f, frontZ = 0.0f;
        CarForward(m_allOffset.rotY + turntable->GetAngleDeg() + offset.pose.rotY, frontX, frontZ);
        offset.velocityX = frontX * BURNOUT_WHEEL_SPEED;
        offset.velocityZ = frontZ * BURNOUT_WHEEL_SPEED;

        if (d >= REV_SEC)
        {
            offset.steerDeg = DONUT_STEER_DEG;
            if (!m_carDonutStarted)
            {
                m_carDonutStarted = true;
                turntable->SetTargetSpinSpeed(DONUT_SPIN, DONUT_RESPONSE);
            }
        }
    }

    turntable->SetOffset(offset);
}
