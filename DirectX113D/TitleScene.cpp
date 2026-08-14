#include "TitleScene.h"
#include "Input.h"
#include "SceneManager.h"
#include "LobbyScene.h"
#include "ModelFactory.h"
#include "SpriteManager.h"
#include "GameConfig.h"
#include "SceneTransitionData.h"

#include <imgui.h>
#include <fstream>
#include <iomanip>
#include <nlohmann/json.hpp>
using json = nlohmann::json;

void TitleScene::Init(ID3D11Device* device)
{
    Input::Create();
    m_pDevice = device;

    // 背景(SkyBox)とマップ(StageManager)の初期化
    m_pSkyBox = std::make_unique<SkyBox>();
    m_pSkyBox->Init(device);
    m_pSkyBox->LoadTexture(device, L"Asset/Texture/Sky.dds");

    m_stageManager = std::make_unique<StageManager>();
    m_stageManager->Init(device, "Asset/Config/map.json");
    ModelFactory::Instance().GetType(m_pDevice, "#Plane");

    // JSON設定の読み込み
    DirectX::XMFLOAT3 dummyEye, dummyTarget;
    float dummyDist, dummyHeight;
    GameConfig::LoadTransformConfig("Asset/Config/transform.json", dummyEye, dummyTarget, dummyDist, dummyHeight, m_allOffset, m_objectTransforms);

    // ロード直後に、mapのメモリアドレスを取得しておく（O(1)アクセスの準備）
    m_pTransCar = &m_objectTransforms["Car"];
    m_pTransFL = &m_objectTransforms["Wheel_FL"];
    m_pTransFR = &m_objectTransforms["Wheel_FR"];
    m_pTransRL = &m_objectTransforms["Wheel_RL"];
    m_pTransRR = &m_objectTransforms["Wheel_RR"];

    //  3Dモデルの初期化
    ModelType* carModel = ModelFactory::Instance().GetType(device, "Asset/Model/Carbody.mymesh");
    ModelType* wheelModel = ModelFactory::Instance().GetType(device, "Asset/Model/wheel.mymesh");

    m_titleCar = std::make_unique<GameObject>(carModel);
    m_wheelFL = std::make_unique<GameObject>(wheelModel);
    m_wheelFR = std::make_unique<GameObject>(wheelModel);
    m_wheelRL = std::make_unique<GameObject>(wheelModel);
    m_wheelRR = std::make_unique<GameObject>(wheelModel);

    // カメラの初期化
    m_cameraObject = std::make_unique<GameObject>();
    m_cameraComp = m_cameraObject->AddComponent<CameraComponent>();
    m_cameraComp->InitCamera(1280.0f, 720.0f);

    // カメラを固定配置
    m_cameraComp->GetEye() = { 57.0f, 200.0f, -600.0f };
    m_cameraComp->GetTarget() = { -157.0f, 22.0f, -94.0f };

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
}

void TitleScene::Update()
{
    Input::Update();

    if (m_waitTime > 0)
    {
        m_waitTime--;
    }
    // 演出中でなければ入力を受け付ける
    else if (!m_isTransitioning)
    {
        if (Input::GetKeyPress(VK_RETURN) || Input::GetButtonPress(XINPUT_A))
        {
            m_isEnterPressed = true;
        }

        // エンターを離した瞬間に演出スタートのフラグを立てる！
        if (m_isEnterPressed && (Input::GetKeyRelease(VK_RETURN) || Input::GetButtonRelease(XINPUT_A)))
        {
            m_isTransitioning = true;
        }
    }
    m_stageManager->Update();

    // 車の回転とUIの移動
    if (m_isTransitioning)
    {
        // UIを左へ加速させながら移動する
        m_transitionUiSpeed += 1.5f; // 加速度
        m_logoPos.x -= m_transitionUiSpeed;   // 左へ動かす
        m_buttonPos.x -= m_transitionUiSpeed; // 左へ動かす

        // 車を回転させる
        m_transitionSpinSpeed += 0.3f; // 加速度
        if (m_transitionSpinSpeed > 12.0f) m_transitionSpinSpeed = 6.0f; // 最高速度
        m_carRotation += m_transitionSpinSpeed;

        // UIが画面左端へ完全に消えたらシーン遷移！
        if (m_logoPos.x < -1000.0f) // マイナスの彼方へ消えたら遷移
        {
            // 引き継ぎ用のデータ箱（構造体）を作り、全部詰める
            TitleToLobbyData data;

            data.cameraObject = std::move(m_cameraObject);
            data.cameraComp = m_cameraComp;
            data.skyBox = std::move(m_pSkyBox);
            data.stageManager = std::move(m_stageManager);

            data.titleCar = std::move(m_titleCar);
            data.wheelFL = std::move(m_wheelFL);
            data.wheelFR = std::move(m_wheelFR);
            data.wheelRL = std::move(m_wheelRL);
            data.wheelRR = std::move(m_wheelRR);

            data.objectTransforms = m_objectTransforms;
            data.allOffset = m_allOffset;
            data.carRotation = m_carRotation;

            // 箱を丸ごとムーブしてシーン遷移！
            SceneManager::Instance().ChangeScene(new LobbyScene(std::move(data)), m_pDevice);

            return;
        }
    }
    else
    {
        // 通常時（待機中）はゆっくり回転
        m_carRotation += 0.3f;
    }

    // 高速回転に対応するため、whileを使って360度の範囲に安全に収める
    while (m_carRotation >= 360.0f) m_carRotation -= 360.0f;

    // 各パーツに適用
    if (m_pTransCar) ApplyTransform(m_titleCar.get(), *m_pTransCar, m_carRotation);
    if (m_pTransFL)  ApplyTransform(m_wheelFL.get(), *m_pTransFL, m_carRotation);
    if (m_pTransFR)  ApplyTransform(m_wheelFR.get(), *m_pTransFR, m_carRotation);
    if (m_pTransRL)  ApplyTransform(m_wheelRL.get(), *m_pTransRL, m_carRotation);
    if (m_pTransRR)  ApplyTransform(m_wheelRR.get(), *m_pTransRR, m_carRotation);

    // PRESS A BUTTON を点滅させるアニメーション
    m_alphaTimer += 0.05f;
    float alpha = (std::sin(m_alphaTimer) + 1.0f) * 0.5f; // 0.0 ~ 1.0
    if (m_pressButton)
    {
        // 透明度を 0.3 ~ 1.0 の間で滑らかに変化させる
        m_pressButton->SetColor(1.0f, 1.0f, 1.0f, 0.3f + (alpha * 0.7f));
    }

    // ImGuiでのパラメータ調整
#ifdef _DEBUG
    ImGui::Begin("Title Scene Setup");

    if (ImGui::CollapsingHeader("Camera Setup", ImGuiTreeNodeFlags_DefaultOpen))
    {
        DirectX::XMFLOAT3& eye = m_cameraComp->GetEye();
        DirectX::XMFLOAT3& target = m_cameraComp->GetTarget();
        ImGui::DragFloat3("Camera Eye", &eye.x, 1.0f);
        ImGui::DragFloat3("Camera Target", &target.x, 1.0f);
    }

    if (ImGui::CollapsingHeader("UI Setup (Logo)", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Logo Pos (X, Y)", &m_logoPos.x, 1.0f);
        ImGui::DragFloat2("Logo Scale", &m_logoScale.x, 0.01f);
    }

    if (ImGui::CollapsingHeader("UI Setup (Button)", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Button Pos (X, Y)", &m_buttonPos.x, 1.0f);
        ImGui::DragFloat2("Button Scale", &m_buttonScale.x, 0.01f);
    }

    ImGui::Separator();
    // セーブボタン

    if (ImGui::Button("Save Config to JSON", ImVec2(200, 30)))
    {
        SaveConfig();
    }

    ImGui::End();
#endif

    // 現在のUI変数をスプライトに適用する
    if (m_titleLogo)
    {
        m_titleLogo->SetPos(m_logoPos.x, m_logoPos.y);
        m_titleLogo->SetScale(m_logoScale.x, m_logoScale.y);
    }
    if (m_pressButton)
    {
        m_pressButton->SetPos(m_buttonPos.x, m_buttonPos.y);
        m_pressButton->SetScale(m_buttonScale.x, m_buttonScale.y);
    }

    m_cameraComp->UpdateForEditor(m_cameraComp->GetEye(), m_cameraComp->GetTarget());
    m_titleCar->Update();
    if (m_wheelFL) m_wheelFL->Update();
    if (m_wheelFR) m_wheelFR->Update();
    if (m_wheelRL) m_wheelRL->Update();
    if (m_wheelRR) m_wheelRR->Update();

    // 行列の取得
    m_view = m_cameraComp->GetView();
    m_proj = m_cameraComp->GetProj();
}

void TitleScene::Draw(ID3D11DeviceContext* context)
{
    // 3D描画
    if (m_pSkyBox) m_pSkyBox->Draw(context, m_view, m_proj);
    m_stageManager->Draw(context, m_view, m_proj);

    if (m_titleCar) m_titleCar->Draw(context, m_view, m_proj);
    if (m_wheelFL)  m_wheelFL->Draw(context, m_view, m_proj);
    if (m_wheelFR)  m_wheelFR->Draw(context, m_view, m_proj);
    if (m_wheelRL)  m_wheelRL->Draw(context, m_view, m_proj);
    if (m_wheelRR)  m_wheelRR->Draw(context, m_view, m_proj);

    // 2D描画（UI・ロゴ）
    SpriteManager::Instance().Begin(); // 2D描画モード開始

    if (m_titleLogo)   m_titleLogo->Draw();
    if (m_pressButton) m_pressButton->Draw();

    SpriteManager::Instance().End();
}

// パーツのローカル行列と全体回転を合成する関数
void TitleScene::ApplyTransform(GameObject* obj, const TransformData& local, float rotY)
{
    if (!obj) return;

    // パーツのスケール・回転・位置（JSONの値そのまま）
    DirectX::XMMATRIX mLocal =
        DirectX::XMMatrixScaling(local.scale, local.scale, local.scale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(local.rotX),
            DirectX::XMConvertToRadians(local.rotY),
            DirectX::XMConvertToRadians(local.rotZ)
        ) *
        DirectX::XMMatrixTranslation(local.posX, local.posY, local.posZ);

    // マップの遠くに飛ばすのをやめ、原点で回転させるだけにする
    DirectX::XMMATRIX mAll =
        DirectX::XMMatrixScaling(m_allOffset.scale, m_allOffset.scale, m_allOffset.scale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(m_allOffset.rotX),
            DirectX::XMConvertToRadians(m_allOffset.rotY + rotY),
            DirectX::XMConvertToRadians(m_allOffset.rotZ)
        );

    // 合成
    DirectX::XMMATRIX finalWorld = mLocal * mAll;

    // 分解して GameObject にセット
    DirectX::XMVECTOR s, r, t;
    DirectX::XMMatrixDecompose(&s, &r, &t, finalWorld);

    DirectX::XMFLOAT3 fPos, fScale;
    DirectX::XMStoreFloat3(&fPos, t);
    DirectX::XMStoreFloat3(&fScale, s);

    obj->SetPos(fPos.x, fPos.y, fPos.z);
    obj->SetScale(fScale.x, fScale.y, fScale.z);

    // 回転は簡易加算
    obj->SetRot(DirectX::XMConvertToRadians(local.rotX + m_allOffset.rotX),
        DirectX::XMConvertToRadians(local.rotY + m_allOffset.rotY + rotY),
        DirectX::XMConvertToRadians(local.rotZ + m_allOffset.rotZ));
}

// JSONへのセーブ処理 ▼
void TitleScene::SaveConfig()
{
    json j;

    // カメラの保存
    j["camera"]["eye"] = { m_cameraComp->GetEye().x, m_cameraComp->GetEye().y, m_cameraComp->GetEye().z };
    j["camera"]["target"] = { m_cameraComp->GetTarget().x, m_cameraComp->GetTarget().y, m_cameraComp->GetTarget().z };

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

// 追加：JSONからのロード処理 
void TitleScene::LoadConfig()
{
    std::ifstream file(m_titleConfigPath);
    if (!file.is_open()) return; // ファイルがなければ何もしない（デフォルト値が使われる）

    json j;
    try {
        file >> j;
    }
    catch (...) {
        return; // パースエラー時も安全にスルー
    }

    // カメラの復元
    if (j.contains("camera")) {
        m_cameraComp->GetEye() = { j["camera"]["eye"][0], j["camera"]["eye"][1], j["camera"]["eye"][2] };
        m_cameraComp->GetTarget() = { j["camera"]["target"][0], j["camera"]["target"][1], j["camera"]["target"][2] };
    }

    // ロゴの復元
    if (j.contains("logo")) {
        m_logoPos = { j["logo"]["pos"][0], j["logo"]["pos"][1] };
        m_logoScale = { j["logo"]["scale"][0], j["logo"]["scale"][1] };
    }

    // ボタンの復元
    if (j.contains("button")) {
        m_buttonPos = { j["button"]["pos"][0], j["button"]["pos"][1] };
        m_buttonScale = { j["button"]["scale"][0], j["button"]["scale"][1] };
    }
}