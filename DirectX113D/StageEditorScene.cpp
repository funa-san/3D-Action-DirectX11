#include "StageEditorScene.h"
#include "SceneManager.h"
#include "GameScene.h"
#include "Input.h"
#include <imgui.h>
#include <cmath>

StageEditorScene::~StageEditorScene()
{
    Input::Release();
    m_stageManager.Save();
}

void StageEditorScene::Init(ID3D11Device* device)
{
    Input::Create();
    m_pDevice = device;

    // カメラの初期化
    m_camera = std::make_unique<Camera>(1280.0f, 720.0f);
    DirectX::XMFLOAT3 eye = { 0.0f, 300.0f, -600.0f };
    DirectX::XMFLOAT3 target = { 0.0f, 0.0f, 0.0f };
    m_camera->UpdateForEditor(eye, target);

    // スカイボックスの初期化
    m_pSkyBox = std::make_unique<SkyBox>();
    m_pSkyBox->Init(device);
    m_pSkyBox->LoadTexture(device, L"Asset/Texture/blueskay.dds");

    // マップマネージャーの初期化
    m_stageManager.Init(device, "Asset/Config/map.json");
}

void StageEditorScene::Update()
{
    Input::Update();
    // カメラ更新
    UpdateCamera();

    // カメラ操作用のImGui
    ImGui::Begin("Camera Control");
    ImGui::DragFloat3("Camera Pos (Eye)", &m_camera->GetEye().x, 1.0f);
    ImGui::DragFloat3("Camera Target", &m_camera->GetTarget().x, 1.0f);
    ImGui::DragFloat("Camera Distance", &m_camera->GetDistance(), 5.0f);
    ImGui::DragFloat("Camera Height", &m_camera->GetHeight(), 5.0f);
    if (ImGui::Button("Reset Camera"))
    {
        m_camera->GetEye() = { 0.0f, 300.0f, -600.0f };
        m_camera->GetTarget() = { 0.0f, 0.0f, 0.0f };
    }
    ImGui::End();

    // ImGui シーン切り替えUI
    ImGui::Begin("Scene Selector");
    bool changeToGame = false;
    if (ImGui::Button("Go to Game Scene"))
    {
        changeToGame = true;
    }
    ImGui::End();

    if (changeToGame)
    {
        SceneManager::Instance().ChangeScene(new GameScene(), m_pDevice);
        return;
    }

    // ステージエディタの更新
    DirectX::XMFLOAT3 playerPos = { 0.0f, 0.0f, 0.0f };
    m_stageManager.Update(m_pDevice, playerPos);
}

void StageEditorScene::Draw(ID3D11DeviceContext* context)
{
    // スカイドームを一番最初に描画する
    m_pSkyBox->Draw(context, m_camera->GetView(), m_camera->GetProj());

    m_stageManager.Draw(context, m_camera->GetView(), m_camera->GetProj());
}

void StageEditorScene::UpdateCamera()
{
    DirectX::XMFLOAT3& eye = m_camera->GetEye();
    DirectX::XMFLOAT3& target = m_camera->GetTarget();

    float speed = 5.0f;
    DirectX::XMFLOAT3 dir = { target.x - eye.x, target.y - eye.y, target.z - eye.z };
    float length = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);

    if (length > 0.0001f)
    {
        dir.x /= length;
        dir.y /= length;
        dir.z /= length;
    }

    DirectX::XMFLOAT3 right = { -dir.z, 0.0f, dir.x };
    float lenRight = std::sqrt(right.x * right.x + right.z * right.z);
    if (lenRight > 0.0001f)
    {
        right.x /= lenRight;
        right.z /= lenRight;
    }

    // WASDでカメラを移動
    if (Input::GetKeyPress(VK_W))
    {
        eye.x += dir.x * speed;
        eye.y += dir.y * speed;
        eye.z += dir.z * speed;
        target.x += dir.x * speed;
        target.y += dir.y * speed;
        target.z += dir.z * speed;
    }
    if (Input::GetKeyPress(VK_S))
    {
        eye.x -= dir.x * speed;
        eye.y -= dir.y * speed;
        eye.z -= dir.z * speed;
        target.x -= dir.x * speed;
        target.y -= dir.y * speed;
        target.z -= dir.z * speed;
    }
    if (Input::GetKeyPress(VK_A))
    {
        eye.x -= right.x * speed;
        eye.z -= right.z * speed;
        target.x -= right.x * speed;
        target.z -= right.z * speed;
    }
    if (Input::GetKeyPress(VK_D))
    {
        eye.x += right.x * speed;
        eye.z += right.z * speed;
        target.x += right.x * speed;
        target.z += right.z * speed;
    }

    // カメラの行列再計算
    m_camera->UpdateForEditor(eye, target);
}