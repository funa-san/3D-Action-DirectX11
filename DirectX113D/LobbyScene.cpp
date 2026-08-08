#include "LobbyScene.h"
#include "Input.h"
#include "SceneManager.h"
#include "GameScene.h"
#include "MultiplayerManager.h"
#include "SpriteManager.h"

#include <imgui.h>
#include <fstream>
#include <iomanip>
#include <nlohmann/json.hpp>
using json = nlohmann::json;

LobbyScene::LobbyScene(TitleToLobbyData&& data)
{
    // std::move を使って、箱の中から安全に所有権を受け取る
    m_cameraObject = std::move(data.cameraObject);
    m_cameraComp = data.cameraComp;

    m_pSkyBox = std::move(data.skyBox);
    m_stageManager = std::move(data.stageManager);

    m_titleCar = std::move(data.titleCar);
    m_wheelFL = std::move(data.wheelFL);
    m_wheelFR = std::move(data.wheelFR);
    m_wheelRL = std::move(data.wheelRL);
    m_wheelRR = std::move(data.wheelRR);

    m_objectTransforms = data.objectTransforms;
    m_allOffset = data.allOffset;
    m_carRotation = data.carRotation;

    // 遷移直後の1フレーム目のチラつき防止
    if (m_cameraComp) {
        m_view = m_cameraComp->GetView();
        m_proj = m_cameraComp->GetProj();
    }
}

void LobbyScene::Init(ID3D11Device* device)
{
    Input::Create();
    // 初期化時に渡されたデバイスを記憶しておく
    m_pDevice = device;

    // ネットワークを初期化
    MultiplayerManager::Instance().Init();

    // Ready状態をリセットしておく
    MultiplayerManager::Instance().ResetLobbyState();

    // 2D UIの初期化
    m_soloLogo = std::make_unique<Sprite2D>();
    m_soloLogo->Load(device, "Asset/Texture/SolomodeUI.png");
    m_soloLogo->SetOriginCenter();

    m_multiLogo = std::make_unique<Sprite2D>();
    m_multiLogo->Load(device, "Asset/Texture/MultimodeUI.png");
    m_multiLogo->SetOriginCenter();

    // ログレスバーUIの初期化
    m_lobbyBar = std::make_unique<Sprite2D>();
    m_lobbyBar->Load(device, "Asset/Texture/Lobbyber.png"); // 画像パス
    m_lobbyBar->SetOriginCenter();
    m_lobbyBar->SetUV(0.0f, 0.0f, 1.0f, 0.25f); // 最初は1段目(1/4)を表示

    // 設定をロードして最終目標位置とスケールを決定
    LoadConfig();

    // 初期位置を画面の右外に設定し、ここから目標位置へ向かって飛ばす
    m_soloCurrentPos = { 4000.0f, m_soloTargetPos.y };
    m_multiCurrentPos = { 4000.0f, m_multiTargetPos.y };
    m_lobbyBarCurrentPos = { 4000.0f, m_lobbyBarTargetPos.y };

    m_state = LobbyState::ModeSelect; // 初期状態はモード選択
}

void LobbyScene::Update()
{
    Input::Update();

    // シーンに入ってから30フレーム（約0.5秒）は入力を受け付けない
    if (m_waitTime > 0)
    {
        m_waitTime--;
    }

    // ロビー画面でも車を回転させ続ける
    if (m_stageManager) m_stageManager->Update();

    m_carRotation += 0.3f;
    if (m_carRotation > 360.0f) m_carRotation -= 360.0f;

    if (m_objectTransforms.count("Car"))      ApplyTransform(m_titleCar.get(), m_objectTransforms["Car"], m_carRotation);
    if (m_objectTransforms.count("Wheel_FL")) ApplyTransform(m_wheelFL.get(), m_objectTransforms["Wheel_FL"], m_carRotation);
    if (m_objectTransforms.count("Wheel_FR")) ApplyTransform(m_wheelFR.get(), m_objectTransforms["Wheel_FR"], m_carRotation);
    if (m_objectTransforms.count("Wheel_RL")) ApplyTransform(m_wheelRL.get(), m_objectTransforms["Wheel_RL"], m_carRotation);
    if (m_objectTransforms.count("Wheel_RR")) ApplyTransform(m_wheelRR.get(), m_objectTransforms["Wheel_RR"], m_carRotation);

    if (m_cameraObject) m_cameraObject->Update();
    if (m_titleCar) m_titleCar->Update();
    if (m_wheelFL) m_wheelFL->Update();
    if (m_wheelFR) m_wheelFR->Update();
    if (m_wheelRL) m_wheelRL->Update();
    if (m_wheelRR) m_wheelRR->Update();

    if (m_cameraComp) {
        m_view = m_cameraComp->GetView();
        m_proj = m_cameraComp->GetProj();
    }

    // 状態に応じたUIのアニメーション（目標位置の切り替え）
    if (m_state == LobbyState::ModeSelect)
    {
        // 【モード選択中】
        // ソロ・マルチのロゴは目標位置へ。バーは右外で待機。
        m_soloCurrentPos.x += (m_soloTargetPos.x - m_soloCurrentPos.x) * m_uiLerpSpeed;
        m_soloCurrentPos.y += (m_soloTargetPos.y - m_soloCurrentPos.y) * m_uiLerpSpeed;
        m_multiCurrentPos.x += (m_multiTargetPos.x - m_multiCurrentPos.x) * m_uiLerpSpeed;
        m_multiCurrentPos.y += (m_multiTargetPos.y - m_multiCurrentPos.y) * m_uiLerpSpeed;

        m_lobbyBarCurrentPos.x = 4000.0f; // バーは右外で固定
    }
    else if (m_state == LobbyState::TransitionToMulti || m_state == LobbyState::WaitingForMatch)
    {
        // 【マルチ選択後 ＆ 待機中】
        // ソロ・マルチのロゴは左画面外（-1000など）へ退場させる
        m_soloCurrentPos.x += (-1000.0f - m_soloCurrentPos.x) * m_uiLerpSpeed;
        m_multiCurrentPos.x += (-1000.0f - m_multiCurrentPos.x) * m_uiLerpSpeed;

        // 代わりにプログレスバーを右から目標位置へ入場させる
        m_lobbyBarCurrentPos.x += (m_lobbyBarTargetPos.x - m_lobbyBarCurrentPos.x) * m_uiLerpSpeed;
        m_lobbyBarCurrentPos.y += (m_lobbyBarTargetPos.y - m_lobbyBarCurrentPos.y) * m_uiLerpSpeed;

        // ロゴが左へ完全に消えたら、状態を「マッチング待機中」へ完全に移行する
        if (m_state == LobbyState::TransitionToMulti && m_soloCurrentPos.x < -800.0f)
        {
            m_state = LobbyState::WaitingForMatch;
        }
    }

    // スプライトに現在の位置とスケールを適用
    if (m_soloLogo)
    {
        m_soloLogo->SetPos(m_soloCurrentPos.x, m_soloCurrentPos.y);
        m_soloLogo->SetScale(m_soloScale.x, m_soloScale.y);
    }
    if (m_multiLogo)
    {
        m_multiLogo->SetPos(m_multiCurrentPos.x, m_multiCurrentPos.y);
        m_multiLogo->SetScale(m_multiScale.x, m_multiScale.y);
    }
    if (m_lobbyBar)
    {
        m_lobbyBar->SetPos(m_lobbyBarCurrentPos.x, m_lobbyBarCurrentPos.y);
        m_lobbyBar->SetScale(m_lobbyBarScale.x, m_lobbyBarScale.y);
    }

    // ImGuiでのパラメータ調整＆保存ボタン
#ifdef _DEBUG
    ImGui::Begin("Lobby UI Setup");

    if (ImGui::CollapsingHeader("Solo Mode UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Solo Target Pos", &m_soloTargetPos.x, 1.0f);
        ImGui::DragFloat2("Solo Scale", &m_soloScale.x, 0.01f);
    }

    if (ImGui::CollapsingHeader("Multi Mode UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Multi Target Pos", &m_multiTargetPos.x, 1.0f);
        ImGui::DragFloat2("Multi Scale", &m_multiScale.x, 0.01f);
    }
    if (ImGui::CollapsingHeader("Lobby Bar UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Bar Target Pos", &m_lobbyBarTargetPos.x, 1.0f);
        ImGui::DragFloat2("Bar Scale", &m_lobbyBarScale.x, 0.01f);
    }

    ImGui::DragFloat("Animation Speed", &m_uiLerpSpeed, 0.01f, 0.01f, 1.0f);

    ImGui::Separator();
    // セーブボタン
    if (ImGui::Button("Save Config to JSON", ImVec2(200, 30)))
    {
        SaveConfig();
    }

    // アニメーションを最初から再生するテストボタン
    if (ImGui::Button("Replay Animation", ImVec2(200, 30)))
    {
        m_soloCurrentPos = { 4000.0f, m_soloTargetPos.y };
        m_multiCurrentPos = { 4000.0f, m_multiTargetPos.y };
    }

    ImGui::End();
#endif

    if (m_waitTime > 0) return;

     // 態に応じた入力処理とネットワーク処理
    if (m_state == LobbyState::ModeSelect)
    {
        // モード選択中のみキー入力を受け付ける
 
        // ソロプレイでの開始
        if (Input::GetKeyRelease(VK_RETURN) && !m_isReady) // Enterキー
        {
            MultiplayerManager::Instance().SetOnlineMode(false);
            SceneManager::Instance().ChangeScene(new GameScene(), m_pDevice);
            return;
        }

        // オンライン対戦の選択
        if (Input::GetKeyRelease(VK_SPACE) && !m_isReady)
        {
            MultiplayerManager::Instance().SetOnlineMode(true);
            MultiplayerManager::Instance().SendReadySignal();
            m_isReady = true;

            // ▼ アニメーション状態を「マルチ移行（退場＆入場演出）」に切り替える
            m_state = LobbyState::TransitionToMulti;
        }
    }
    else // (m_state == TransitionToMulti または WaitingForMatch)
    {
        // マルチモード選択後の処理

        // 待機中は毎フレーム、相手に向かってReadyを送り続ける
        MultiplayerManager::Instance().SendReadySignal();
        MultiplayerManager::Instance().UpdateLobby();
        UpdateLobbyBarUV(); // 人数に応じてバーのUVを更新

        // アニメーションが完了し「待機中」状態になったら、強制スタート(Enter)を受け付ける
        if (m_state == LobbyState::WaitingForMatch)
        {
            if (Input::GetKeyPress(VK_RETURN))
            {
                MultiplayerManager::Instance().SendGameStartSignal();
            }
        }

        // 自分も相手もReadyになったか？
        if (MultiplayerManager::Instance().IsGameStarted())
        {
            SceneManager::Instance().ChangeScene(new GameScene(), m_pDevice);
        }
    }
}

void LobbyScene::Draw(ID3D11DeviceContext* context)
{
    // 背景と車を描画す
    if (m_pSkyBox) m_pSkyBox->Draw(context, m_view, m_proj);
    if (m_stageManager) m_stageManager->Draw(context, m_view, m_proj);

    if (m_titleCar) m_titleCar->Draw(context, m_view, m_proj);
    if (m_wheelFL)  m_wheelFL->Draw(context, m_view, m_proj);
    if (m_wheelFR)  m_wheelFR->Draw(context, m_view, m_proj);
    if (m_wheelRL)  m_wheelRL->Draw(context, m_view, m_proj);
    if (m_wheelRR)  m_wheelRR->Draw(context, m_view, m_proj);

    // 2D描画
    SpriteManager::Instance().Begin();

    // ロゴは、モード選択中か、画面外へ退場中のときだけ描画
    if (m_state == LobbyState::ModeSelect || m_state == LobbyState::TransitionToMulti)
    {
        if (m_soloLogo)  m_soloLogo->Draw();
        if (m_multiLogo) m_multiLogo->Draw();
    }

    // プログレスバーは、マルチ選択後の入場中か、待機中のときだけ描画
    if (m_state == LobbyState::TransitionToMulti || m_state == LobbyState::WaitingForMatch)
    {
        if (m_lobbyBar) m_lobbyBar->Draw();
    }

    SpriteManager::Instance().End();

    // ==========================================
    // ImGuiによるロビー画面のUI描画
    // ==========================================
#ifdef _DEBUG
    // ウィンドウを画面の中央付近に配置（1280x720の画面を想定）
    ImGui::SetNextWindowPos(ImVec2(1280.0f / 2.0f - 150.0f, 720.0f / 2.0f - 100.0f), ImGuiCond_Once);
    ImGui::SetNextWindowSize(ImVec2(300.0f, 200.0f), ImGuiCond_Once);

    // タイトルバーやリサイズ機能などを消して、ゲームUIっぽくする
    ImGui::Begin("Lobby Menu", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize);

    if (!m_isReady)
    {
        // ----------------------------------------
        // 待機前：モード選択画面
        // ----------------------------------------
        ImGui::Text("--- Select Game Mode ---");
        ImGui::Spacing(); ImGui::Spacing();

        ImGui::Text("[Enter] Solo Play (Offline)");
        ImGui::Text("[Space] Online Match");
    }
    else
    {
        // ----------------------------------------
        // 待機中：マッチング待機画面
        // ----------------------------------------
        ImGui::Text("--- Waiting for Players ---");
        ImGui::Spacing(); ImGui::Spacing();

        // MultiplayerManagerから人数を取得
        int current = MultiplayerManager::Instance().GetReadyPlayerCount();
        int max = MultiplayerManager::Instance().GetTargetPlayerCount();

        // 「現在 〇人 / 最大 4人 準備完了」
        ImGui::Text("Ready: %d / %d", current, max);

        ImGui::Spacing(); ImGui::Spacing();

        // 溜まっていくプログレスバーを表示（視覚的にかっこよくするテクニック）
        float progress = static_cast<float>(current) / static_cast<float>(max);
        ImGui::ProgressBar(progress, ImVec2(-1, 0), "Loading...");
   
        ImGui::Spacing(); ImGui::Spacing();

        // Enterで開始できることをユーザーに教えるUI
        ImGui::TextColored(ImVec4(1.0f, 1.0f, 0.0f, 1.0f), "[Enter] Press to FORCE START!");
    }

    ImGui::End();
#endif
}

void LobbyScene::ApplyTransform(GameObject* obj, const TransformData& local, float rotY)
{
    if (!obj) return;

    DirectX::XMMATRIX mLocal =
        DirectX::XMMatrixScaling(local.scale, local.scale, local.scale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(local.rotX),
            DirectX::XMConvertToRadians(local.rotY),
            DirectX::XMConvertToRadians(local.rotZ)) *
        DirectX::XMMatrixTranslation(local.posX, local.posY, local.posZ);

    DirectX::XMMATRIX mAll =
        DirectX::XMMatrixScaling(m_allOffset.scale, m_allOffset.scale, m_allOffset.scale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(m_allOffset.rotX),
            DirectX::XMConvertToRadians(m_allOffset.rotY + rotY),
            DirectX::XMConvertToRadians(m_allOffset.rotZ));

    DirectX::XMMATRIX finalWorld = mLocal * mAll;

    DirectX::XMVECTOR s, r, t;
    DirectX::XMMatrixDecompose(&s, &r, &t, finalWorld);

    DirectX::XMFLOAT3 fPos, fScale;
    DirectX::XMStoreFloat3(&fPos, t);
    DirectX::XMStoreFloat3(&fScale, s);

    obj->SetPos(fPos.x, fPos.y, fPos.z);
    obj->SetScale(fScale.x, fScale.y, fScale.z);

    obj->SetRot(DirectX::XMConvertToRadians(local.rotX + m_allOffset.rotX),
        DirectX::XMConvertToRadians(local.rotY + m_allOffset.rotY + rotY),
        DirectX::XMConvertToRadians(local.rotZ + m_allOffset.rotZ));
}

// 人数に応じてUVを切り替える関数
void LobbyScene::UpdateLobbyBarUV()
{
    if (!m_lobbyBar) return;

    // 現在の準備完了人数を取得
    int current = MultiplayerManager::Instance().GetReadyPlayerCount();

    // 0人の場合は便宜上1人目（左上）を表示しておく
    if (current <= 0) current = 1;
    // 4人以上なら4人目（右下）
    if (current > 4)  current = 4;

    // 田の字（2x2）なので、幅(U)も高さ(V)も半分の 0.5f になります
    const float FRAME_WIDTH = 0.5f;
    const float FRAME_HEIGHT = 0.5f;

    // 現在の人数から「何列目(X)」と「何行目(Y)」かを計算する
    // (current - 1) を使うことで、0, 1, 2, 3 という連番になります
    int index = current - 1;
    int col = index % 2; // 余りを求める（0なら左列、1なら右列）
    int row = index / 2; // 割り算（0なら上段、1なら下段）

    // UVの開始位置を計算
    float uLeft = col * FRAME_WIDTH;
    float vTop = row * FRAME_HEIGHT;

    // UVの終了位置を計算
    float uRight = uLeft + FRAME_WIDTH;
    float vBottom = vTop + FRAME_HEIGHT;

    // 切り取り実行
    m_lobbyBar->SetUV(uLeft, vTop, uRight, vBottom);
}
// JSONへのセーブ処理
void LobbyScene::SaveConfig()
{
    json j;

    // Solo UIの保存
    j["solo"]["targetPos"] = { m_soloTargetPos.x, m_soloTargetPos.y };
    j["solo"]["scale"] = { m_soloScale.x, m_soloScale.y };

    // Multi UIの保存
    j["multi"]["targetPos"] = { m_multiTargetPos.x, m_multiTargetPos.y };
    j["multi"]["scale"] = { m_multiScale.x, m_multiScale.y };

    j["lobbyBar"]["targetPos"] = { m_lobbyBarTargetPos.x, m_lobbyBarTargetPos.y };
    j["lobbyBar"]["scale"] = { m_lobbyBarScale.x, m_lobbyBarScale.y };

    std::ofstream file(m_lobbyConfigPath);
    if (file.is_open())
    {
        file << std::setw(4) << j << std::endl;
    }
}

// JSONからのロード処理
void LobbyScene::LoadConfig()
{
    std::ifstream file(m_lobbyConfigPath);
    if (!file.is_open()) return;

    json j;
    try {
        file >> j;
    }
    catch (...) {
        return;
    }

    if (j.contains("solo")) {
        m_soloTargetPos = { j["solo"]["targetPos"][0], j["solo"]["targetPos"][1] };
        m_soloScale = { j["solo"]["scale"][0], j["solo"]["scale"][1] };
    }

    if (j.contains("multi")) {
        m_multiTargetPos = { j["multi"]["targetPos"][0], j["multi"]["targetPos"][1] };
        m_multiScale = { j["multi"]["scale"][0], j["multi"]["scale"][1] };
    }

    if (j.contains("lobbyBar")) {
        m_lobbyBarTargetPos = { j["lobbyBar"]["targetPos"][0], j["lobbyBar"]["targetPos"][1] };
        m_lobbyBarScale = { j["lobbyBar"]["scale"][0], j["lobbyBar"]["scale"][1] };
    }
}