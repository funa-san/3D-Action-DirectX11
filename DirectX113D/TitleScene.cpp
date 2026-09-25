#include "TitleScene.h"
#include "Input.h"
#include "SceneManager.h"
#include "SkyBoxComponent.h"
#include "LobbyScene.h"
#include "ModelFactory.h"
#include "SpriteManager.h"
#include "GameConfig.h"
#include "SceneTransitionData.h"
#include "ShowcaseCarComponent.h"
#include "Sound.h"
#include "TimeManager.h"
#include "LightingManager.h"
#include "PostProcess.h"
#include "GraphicsConfig.h"

#include <algorithm>
#include <imgui.h>
#include <fstream>
#include <iomanip>
#include <nlohmann/json.hpp>
using json = nlohmann::json;

void TitleScene::Init(ID3D11Device* device)
{
    m_pDevice = device;

    // 背景(SkyBox)とマップ(StageManager)の初期化
    auto skyBox = std::make_unique<GameObject>();
    skyBox->AddComponent<SkyBoxComponent>()->InitSkyBox(device, L"Asset/Texture/Sky.dds");
    m_skyBoxObject = skyBox.get(); // ポインタを保存
    m_gameObjects.push_back(std::move(skyBox)); // 実家へ登録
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

    auto titleCar = std::make_unique<GameObject>(carModel);
    m_titleCar = titleCar.get();

    auto showcaseComp = m_titleCar->AddComponent<ShowcaseCarComponent>();
    showcaseComp->Setup(m_allOffset);
    showcaseComp->AddPart(m_titleCar, *m_pTransCar);

    m_gameObjects.push_back(std::move(titleCar));

    auto wheelFL = std::make_unique<GameObject>(wheelModel);
    m_wheelFL = wheelFL.get();
    showcaseComp->AddPart(m_wheelFL, *m_pTransFL); // タイヤを登録
    m_gameObjects.push_back(std::move(wheelFL));

    auto wheelFR = std::make_unique<GameObject>(wheelModel);
    m_wheelFR = wheelFR.get();
    showcaseComp->AddPart(m_wheelFR, *m_pTransFR); // タイヤを登録
    m_gameObjects.push_back(std::move(wheelFR));

    auto wheelRL = std::make_unique<GameObject>(wheelModel);
    m_wheelRL = wheelRL.get();
    showcaseComp->AddPart(m_wheelRL, *m_pTransRL); // タイヤを登録
    m_gameObjects.push_back(std::move(wheelRL));

    auto wheelRR = std::make_unique<GameObject>(wheelModel);
    m_wheelRR = wheelRR.get();
    showcaseComp->AddPart(m_wheelRR, *m_pTransRR); // タイヤを登録
    m_gameObjects.push_back(std::move(wheelRR));

    auto cameraObj = std::make_unique<GameObject>();
    m_cameraComp = cameraObj->AddComponent<CameraComponent>();
    m_cameraComp->InitCamera(1280.0f, 720.0f);
    m_cameraObject = cameraObj.get();
    m_gameObjects.push_back(std::move(cameraObj));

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

    // タイトルBGMが鳴っていなければ再生
    if (!Sound::Instance().IsPlaying(SOUND_LABEL::TitleBGM))
    {
        Sound::Instance().Play(SOUND_LABEL::TitleBGM);
    }
}

void TitleScene::Update()
{
    Input::Update();

    const float dt = TimeManager::Instance().GetDeltaTime();

    if (m_waitTime > 0.0f)
    {
        m_waitTime -= dt;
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
            // 決定音を鳴らす
            Sound::Instance().Play(SOUND_LABEL::DecisionSE);
        }
    }
    m_stageManager->Update();

    // 車の回転とUIの移動
    if (m_isTransitioning)
    {
        // UIを左へ加速させながら移動する
        m_transitionUiSpeed += 5400.0f * dt; // 加速度（px/秒^2）
        // 遷移の加速に合わせてラジアルブラーを立ち上げ、発進する感覚を作る
        if (auto* pp = PostProcessAccess::Get())
        {
            pp->SetSpeed(std::min(m_transitionUiSpeed / 3000.0f, 1.0f));
        }
        m_logoPos.x -= m_transitionUiSpeed * dt;   // 左へ動かす
        m_buttonPos.x -= m_transitionUiSpeed * dt; // 左へ動かす

        // 車を回転させる
        auto showcaseComp = m_titleCar->GetComponent<ShowcaseCarComponent>();
        if (showcaseComp)
        {
            float currentSpeed = showcaseComp->GetSpinSpeed() + 1080.0f * dt;
            if (currentSpeed > 720.0f) currentSpeed = 360.0f;
            showcaseComp->SetSpinSpeed(currentSpeed);
        }

        // UIが画面左端へ完全に消えたらシーン遷移
        if (m_logoPos.x < -1000.0f) // マイナスの彼方へ消えたら遷移
        {
            // 引き継ぎ用のデータ箱（構造体）を作り、全部詰める
            TitleToLobbyData data;

            data.gameObjects = std::move(m_gameObjects);

            data.cameraObject = m_cameraObject;
            data.cameraComp = m_cameraComp;
            data.skyBoxObject = m_skyBoxObject;
            data.stageManager = std::move(m_stageManager);

            data.titleCar = m_titleCar;
            data.wheelFL = m_wheelFL;
            data.wheelFR = m_wheelFR;
            data.wheelRL = m_wheelRL;
            data.wheelRR = m_wheelRR;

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

    // ImGuiでのパラメータ調整（右側に固定したパネルに出し、ゲーム画面の下にコンソールを置く）
#ifdef _DEBUG
    m_editorPanels.BeginInspector("タイトル画面の設定");

    if (ImGui::CollapsingHeader("ライティング", ImGuiTreeNodeFlags_DefaultOpen))
    {
        LightingManager::Instance().DrawDebugGUI();
    }

    if (ImGui::CollapsingHeader("ポストプロセス", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (auto* pp = PostProcessAccess::Get())
        {
            pp->DrawDebugGUI();
        }
    }

    // ライティングとポストプロセスは graphics.json にまとめて保存する
    if (ImGui::Button("グラフィックの設定をJSONに保存", ImVec2(-1, 30)))
    {
        GraphicsConfig::Save("Asset/Config/graphics.json");
    }

    // 名前が切れないよう、スライダーは幅の55%にして残りを名前に使う
    // 同じ名前は ## の後ろで区別する（画面には ## より前だけが出る）
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);

    if (ImGui::CollapsingHeader("カメラ", ImGuiTreeNodeFlags_DefaultOpen))
    {
        DirectX::XMFLOAT3& eye = m_cameraComp->GetEye();
        DirectX::XMFLOAT3& target = m_cameraComp->GetTarget();
        ImGui::DragFloat3("視点##TitleCamera", &eye.x, 1.0f);
        ImGui::DragFloat3("注視点##TitleCamera", &target.x, 1.0f);
    }

    if (ImGui::CollapsingHeader("ロゴ", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("位置 (X, Y)##Logo", &m_logoPos.x, 1.0f);
        ImGui::DragFloat2("拡大率##Logo", &m_logoScale.x, 0.01f);
    }

    if (ImGui::CollapsingHeader("「PRESS A BUTTON」の表示", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("位置 (X, Y)##PressButton", &m_buttonPos.x, 1.0f);
        ImGui::DragFloat2("拡大率##PressButton", &m_buttonScale.x, 0.01f);
    }

    ImGui::PopItemWidth();

    ImGui::Separator();

    // カメラとロゴの配置は title_config.json に保存する
    if (ImGui::Button("タイトル画面の配置をJSONに保存", ImVec2(-1, 30)))
    {
        SaveConfig();
    }

    m_editorPanels.EndInspector();
    m_editorPanels.DrawConsole();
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
    // スペキュラの計算に視点座標が必要なので毎フレーム渡す
    LightingManager::Instance().SetCameraPos(m_cameraComp->GetEye());
    for (auto& obj : m_gameObjects)
    {
        obj->Update();
    }

    // 行列の取得
    m_view = m_cameraComp->GetView();
    m_proj = m_cameraComp->GetProj();

    if (m_skyBoxObject) m_skyBoxObject->Update();
}

void TitleScene::Draw(ID3D11DeviceContext* context)
{
    // 3D描画（ポストプロセスの対象）
    for (auto& obj : m_gameObjects)
    {
        obj->Draw(context, m_view, m_proj);
    }
    m_stageManager->Draw(context, m_view, m_proj);
}

void TitleScene::DrawUI(ID3D11DeviceContext* context)
{
    // 2D描画（UI・ロゴ）
    // ポストプロセスの後に描くため、ブラーや色収差の影響を受けない
    SpriteManager::Instance().Begin();

    if (m_titleLogo)   m_titleLogo->Draw();
    if (m_pressButton) m_pressButton->Draw();

    SpriteManager::Instance().End();
}

// JSONへのセーブ処理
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