#include "Tools/StageEditorUI.h"
#include "Game/Stage/StageManager.h"
#include "Game/Stage/StageObject.h"
#include "Engine/Resource/ModelFactory.h"

#include <imgui.h>
#include <cmath>
#include <memory>
#include <string>

void StageEditorUI::DrawStageEditor(StageManager& stage, ID3D11Device* device,
    const DirectX::XMFLOAT3& playerPos,
    const std::vector<DirectX::XMFLOAT3>& roadPoints,
    const std::vector<DirectX::XMFLOAT3>& centerPoints)
{
    ImGui::Begin("ステージエディタ###Stage Editor");

    // 名前が切れないよう、スライダーは幅の55%にして残りを名前に使う
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);

    ImGui::InputText("テクスチャのパス", m_texturePath, IM_ARRAYSIZE(m_texturePath));

    if (ImGui::Button("テクスチャ付きの板を追加"))
    {
        const std::string fullID = "#Plane:" + std::string(m_texturePath);
        if (ModelType* type = ModelFactory::Instance().GetType(device, fullID))
        {
            auto obj = std::make_unique<StageObject>(type, fullID);
            obj->SetPos(playerPos.x, 0.0f, playerPos.z);
            stage.AddTile(std::move(obj));
        }
    }

    const char* modelFiles[] = { "Asset/Model/Road.mymesh", "#Plane" };
    ImGui::Combo("追加するモデル", &m_selectedModelIndex, modelFiles, IM_ARRAYSIZE(modelFiles));

    if (ImGui::Button("選んだモデルを追加"))
    {
        const std::string selectedPath = modelFiles[m_selectedModelIndex];
        if (ModelType* type = ModelFactory::Instance().GetType(device, selectedPath))
        {
            auto obj = std::make_unique<StageObject>(type, selectedPath);

            // 10単位のグリッドへ吸着させ、タイルを隙間なく並べやすくする
            const float snapX = std::floor(playerPos.x / 10.0f + 0.5f) * 10.0f;
            const float snapZ = std::floor(playerPos.z / 10.0f + 0.5f) * 10.0f;
            obj->SetPos(snapX, 0.0f, snapZ);
            obj->SetScale(1.0f, 1.0f, 1.0f);
            stage.AddTile(std::move(obj));
        }
    }

    ImGui::Separator();

    // 一覧を描画し、削除要求だけを受け取る
    const int itemToDelete = DrawTileList(stage);

    // 走査中に消すとインデックスがずれるため、ループを抜けてから削除する
    if (itemToDelete >= 0)
    {
        stage.RemoveTile(itemToDelete);
    }

    ImGui::Spacing();
    ImGui::Separator();

    if (!centerPoints.empty())
    {
        ImGui::TextUnformatted("ゴールラインの設定");

        int goalIndex = stage.GetGoalLineIndex();
        const int maxIdx = static_cast<int>(centerPoints.size()) - 1;
        if (ImGui::SliderInt("位置（道の点の番号）##GoalLine", &goalIndex, 0, maxIdx))
        {
            stage.SetGoalLineIndex(goalIndex);
        }
    }

    ImGui::PopItemWidth();

    ImGui::Spacing();
    if (ImGui::Button("マップを保存")) stage.Save(roadPoints);

    ImGui::End();
}

int StageEditorUI::DrawTileList(StageManager& stage)
{
    int itemToDelete = -1;

    for (int i = 0; i < stage.GetTileCount(); ++i)
    {
        StageObject* tile = stage.GetTile(i);

        // モデルパスが空でもImGuiが壊れないよう、必ず有効なラベルを作る
        std::string label = "Obj[" + std::to_string(i) + "] （モデル不明）";
        if (tile != nullptr)
        {
            const std::string path = tile->GetModelPath();
            if (!path.empty()) label = "Obj[" + std::to_string(i) + "] " + path;
        }

        // TreeNode の中は配置物ごとに区別されるので、同じ名前を使ってよい
        if (!ImGui::TreeNode(label.c_str())) continue;

        if (tile != nullptr)
        {
            float pos[3] = { tile->GetPos().x, tile->GetPos().y, tile->GetPos().z };
            if (ImGui::DragFloat3("位置", pos, 0.1f)) tile->SetPos(pos[0], pos[1], pos[2]);

            float rot[3] = { tile->GetRot().x, tile->GetRot().y, tile->GetRot().z };
            if (ImGui::DragFloat3("回転", rot, 0.01f)) tile->SetRot(rot[0], rot[1], rot[2]);

            float sc[3] = { tile->GetScale().x, tile->GetScale().y, tile->GetScale().z };
            if (ImGui::DragFloat3("拡大率", sc, 0.1f, 0.01f, 10000.0f))
            {
                tile->SetScale(sc[0], sc[1], sc[2]);
                tile->SetUVScale(sc[0], sc[2]);
            }

            float uvs[2] = { tile->GetUVScale().x, tile->GetUVScale().y };
            if (ImGui::DragFloat2("テクスチャの繰り返し", uvs, 0.1f, 0.1f, 100.0f))
            {
                tile->SetUVScale(uvs[0], uvs[1]);
            }
        }

        if (ImGui::Button("削除")) itemToDelete = i; // 予約だけする

        ImGui::TreePop();
    }

    return itemToDelete;
}

void StageEditorUI::DrawSpawnEditor(StageManager& stage)
{
    if (!ImGui::CollapsingHeader("スタート位置（1P〜4P）", ImGuiTreeNodeFlags_DefaultOpen)) return;

    // 名前が切れないよう、スライダーは幅の55%にして残りを名前に使う
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);

    for (int i = 0; i < 4; ++i)
    {
        // PushID で区切っているので、この中は4人とも同じ名前でよい
        ImGui::PushID(i);

        ImGui::Text("%dP のスタート位置", i + 1);

        SpawnPoint& spawn = stage.GetSpawnPointRef(i);

        // X, Y, Z の座標設定
        ImGui::DragFloat3("位置", &spawn.pos.x, 1.0f);
        // 車の向き（Y軸回転）の設定
        ImGui::DragFloat("向き（Y軸・度）", &spawn.rotY, 1.0f);

        ImGui::Separator();
        ImGui::PopID();
    }

    ImGui::PopItemWidth();
}