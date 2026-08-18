#include "DebugUIManager.h"
#include "CarController.h"
#include "CameraComponent.h"
#include "MultiplayerManager.h"
#include "GameConfig.h"
#include "SceneManager.h"
#include "StageEditorScene.h"
#include "PhysicsManager.h"
#include <imgui.h>

void DebugUIManager::Init(
    ID3D11Device* device,
    std::shared_ptr<CarController> carController,
    std::shared_ptr<CameraComponent> cameraComp,
    TransformData* allOffset,
    std::map<std::string, TransformData>* objectTransforms,
    const std::string& savePath,
    MultiplayerManager* multiplayerManager)
{
    m_pDevice = device;
    m_carController = carController;
    m_cameraComp = cameraComp;
    m_pAllOffset = allOffset;
    m_pObjectTransforms = objectTransforms;
    m_savePath = savePath;
    m_multiplayerManager = multiplayerManager;
}

bool DebugUIManager::Draw()
{
    if (m_carController)
    {
        ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver); // 左上に配置
        ImGui::SetNextWindowSize(ImVec2(250, 120), ImGuiCond_FirstUseEver);
        ImGui::Begin("RACE INFO", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize);

        ImGui::SetWindowFontScale(1.5f);
        ImGui::TextColored(ImVec4(1, 1, 0, 1), "LAP: %d", m_carController->GetRaceData().GetCurrentLap());
        ImGui::Text("TIME: %.2f", m_carController->GetRaceData().GetCurrentLapTime());

        if (m_carController->GetRaceData().GetBestLapTime() < 9000.0f) 
        {
            ImGui::TextColored(ImVec4(0, 1, 1, 1), "BEST: %.2f", m_carController->GetRaceData().GetBestLapTime());
        }
        else
        {
            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1), "BEST: --.--");
        }

        ImGui::SetWindowFontScale(1.0f); // 戻す
        ImGui::End();
    }

    ImGui::Begin("Object Control");

    // ==========================================
    // PhysX レイキャスト（当たり判定）テスト
    // ==========================================
    if (ImGui::CollapsingHeader("PhysX Raycast Test", ImGuiTreeNodeFlags_DefaultOpen))
    {
        physx::PxScene* scene = PhysicsManager::Instance().GetScene();
        if (scene && m_pAllOffset)
        {
            physx::PxVec3 origin(m_pAllOffset->posX, m_pAllOffset->posY + 100.0f, m_pAllOffset->posZ);
            physx::PxVec3 unitDir(0.0f, -1.0f, 0.0f);
            physx::PxReal maxDistance = 200.0f;

            physx::PxRaycastBuffer hit;
            bool isHit = scene->raycast(origin, unitDir, maxDistance, hit);

            if (isHit)
            {
                physx::PxVec3 hitPos = hit.block.position;
                ImGui::TextColored(ImVec4(0, 1, 0, 1), "HIT! Ground Pos: (%.1f, %.1f, %.1f)", hitPos.x, hitPos.y, hitPos.z);
                ImGui::Text("Distance to Ground: %.2f", hit.block.distance);
            }
            else
            {
                ImGui::TextColored(ImVec4(1, 0, 0, 1), "NO HIT (In the air...)");
            }
        }
    }

    // カメラ操作セクション
    if (m_cameraComp && ImGui::CollapsingHeader("Camera Control", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat3("Camera Pos", &m_cameraComp->GetEye().x, 1.0f);
        ImGui::DragFloat3("Camera Target", &m_cameraComp->GetTarget().x, 1.0f);
        ImGui::DragFloat("Camera Distance", &m_cameraComp->GetDistance(), 5.0f);
        ImGui::DragFloat("Camera Height", &m_cameraComp->GetHeight(), 5.0f);

        if (m_pAllOffset) {
            float carYawRad = DirectX::XMConvertToRadians(m_pAllOffset->rotY);
            float carYawDeg = DirectX::XMConvertToDegrees(carYawRad);
            ImGui::Text("Camera Yaw (Deg): %.2f", carYawDeg);
        }
    }

    if (m_cameraComp && ImGui::Button("Reset Camera"))
    {
        m_cameraComp->GetEye() = { 0.0f, 200.0f, -600.0f };
        m_cameraComp->GetTarget() = { 0.0f,   0.0f,    0.0f };
    }

    // 全体操作セクション
    if (m_pAllOffset && ImGui::CollapsingHeader("All Objects", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat3("All Pos", &m_pAllOffset->posX, 0.1f);
        ImGui::DragFloat3("All Rot", &m_pAllOffset->rotX, 0.5f);
        ImGui::DragFloat("All Scale", &m_pAllOffset->scale, 0.01f);
    }
    ImGui::Separator();

    //車のパラメーター調整UIを呼び出す
    if (m_carController)
    {
        m_carController->DrawDebugGUI();
    }

    if (ImGui::Button("Save Config"))
    {
        // 座標の保存（ポインタ経由で渡す）
        if (m_cameraComp && m_pAllOffset && m_pObjectTransforms)
        {
            GameConfig::SaveTransformConfig(m_savePath, m_cameraComp, *m_pAllOffset, *m_pObjectTransforms);
        }
        if (m_carController) m_carController->SaveConfig(); // 車パラメーターの保存
    }

    ImGui::End();

    ImGui::Begin("Scene Selector");
    bool changeToStageEditor = false;
    if (ImGui::Button("Go to Stage Editor Scene"))
    {
        changeToStageEditor = true;
    }
    ImGui::End();

    if (changeToStageEditor && m_pDevice)
    {
        SceneManager::Instance().ChangeScene(new StageEditorScene(), m_pDevice);
        return true;
    }

    if (m_multiplayerManager) {
        m_multiplayerManager->DrawDebugGUI();
    }

    return false;
}