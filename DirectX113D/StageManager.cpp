#include "StageManager.h"
#include "ModelFactory.h"
#include <imgui.h>
#include <fstream>
#include <iomanip>

using json = nlohmann::json;

void StageManager::Init(ID3D11Device* device, const std::string& path) 
{
    m_configPath = path;
    Load(device);
}

void StageManager::Update(ID3D11Device* device, DirectX::XMFLOAT3 playerPos)
{
    ImGui::Begin("Stage Editor");

    static char texPath[256] = "Asset/Texture/Concrete.png";
    ImGui::InputText("Texture Path", texPath, IM_ARRAYSIZE(texPath));

    if (ImGui::Button("Add Plane with Texture"))
    {
        // 識別子を作成 例: "#Plane:Asset/Texture/sample.png"
        std::string fullID = "#Plane:" + std::string(texPath);

        ModelType* type = ModelFactory::Instance().GetType(device, fullID);
        if (type) {
            auto obj = std::make_unique<StageObject>(type, fullID);
            // プレイヤーの足元に置くなどの初期化
            obj->SetPos(playerPos.x, 0, playerPos.z);
            m_tiles.push_back(std::move(obj));
        }
    }

    // モデル選択用コンボボックス
    static const char* modelFiles[] = { "Asset/Model/Road.mymesh", "#Plane" };
    static int currentModelIdx = 0;
    ImGui::Combo("Select Model", &currentModelIdx, modelFiles, IM_ARRAYSIZE(modelFiles));

    if (ImGui::Button("Add Selected Model"))
    {
        std::string selectedPath = modelFiles[currentModelIdx];
        ModelType* type = ModelFactory::Instance().GetType(device, selectedPath);
        if (type)
        {
            auto obj = std::make_unique<StageObject>(type, selectedPath);
            float snapX = floor(playerPos.x / 10.0f + 0.5f) * 10.0f;
            float snapZ = floor(playerPos.z / 10.0f + 0.5f) * 10.0f;
            obj->SetPos(snapX, 0.0f, snapZ);
            obj->SetScale(1.0f, 1.0f, 1.0f); // 最初は1倍で追加
            m_tiles.push_back(std::move(obj));
        }
    }

    ImGui::Separator();

    // リスト表示
    for (int i = 0; i < (int)m_tiles.size(); i++) {
        // ID付きのラベルにして、同じモデルを複数出しても区別できるようにする
        std::string label = "Obj[" + std::to_string(i) + "] " + m_tiles[i]->GetModelPath();

        if (ImGui::TreeNode(label.c_str())) {

            // 座標調整
            float pos[3] = { m_tiles[i]->GetPos().x, m_tiles[i]->GetPos().y, m_tiles[i]->GetPos().z };
            if (ImGui::DragFloat3("Pos", pos, 0.1f)) m_tiles[i]->SetPos(pos[0], pos[1], pos[2]);

            // 回転調整
            float rot[3] = { m_tiles[i]->GetRot().x, m_tiles[i]->GetRot().y, m_tiles[i]->GetRot().z };
            if (ImGui::DragFloat3("Rot", rot, 0.01f)) m_tiles[i]->SetRot(rot[0], rot[1], rot[2]);

            // サイズ調整 
            float sc[3] = { m_tiles[i]->GetScale().x, m_tiles[i]->GetScale().y, m_tiles[i]->GetScale().z };
            if (ImGui::DragFloat3("Scale", sc, 0.1f, 0.01f, 10000.0f)) 
            {
                m_tiles[i]->SetScale(sc[0], sc[1], sc[2]);
                m_tiles[i]->SetUVScale(sc[0], sc[2]);
            }

            // 手動でテクスチャの密度を変えるスライダー
            float uvs[2] = { m_tiles[i]->GetUVScale().x, m_tiles[i]->GetUVScale().y };
            if (ImGui::DragFloat2("Texture Repeat", uvs, 0.1f, 0.1f, 100.0f)) {
                m_tiles[i]->SetUVScale(uvs[0], uvs[1]);
            }

            if (ImGui::Button("Delete"))
            {
                m_tiles.erase(m_tiles.begin() + i);
                i--;
            }
            ImGui::TreePop();
        }
    }

    if (ImGui::Button("Save Map")) Save();
    ImGui::End();

    for (auto& t : m_tiles) t->Update();
}

void StageManager::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj) 
{
    for (auto& t : m_tiles) {
        t->Draw(context, view, proj);
    }
}

void StageManager::Save() 
{
    json out = json::array();
    for (auto& t : m_tiles) {
        json item;
        item["model"] = t->GetModelPath();
        item["pos"] = { t->GetPos().x, t->GetPos().y, t->GetPos().z };
        item["rot"] = { t->GetRot().x, t->GetRot().y, t->GetRot().z };
        item["scale"] = { t->GetScale().x, t->GetScale().y, t->GetScale().z };
        item["uvScale"] = { t->GetUVScale().x, t->GetUVScale().y };
        out.push_back(item);
    }
    std::ofstream f(m_configPath);
    if (f.is_open()) f << std::setw(4) << out << std::endl;
}

void StageManager::Load(ID3D11Device* device)
{
    std::ifstream f(m_configPath);
    if (!f.is_open()) return;

    json data;
    try {
        f >> data;
    }
    catch (...) {
        return; // ファイルが壊れていたら読み込まない
    }

    m_tiles.clear();

    // JSON配列をループしてオブジェクトを復元する
    for (auto& item : data)
    {
        std::string modelPath = item["model"];
        ModelType* type = ModelFactory::Instance().GetType(device, modelPath);

        if (type)
        {
            auto obj = std::make_unique<StageObject>(type, modelPath);

            // 座標の復元
            obj->SetPos(item["pos"][0], item["pos"][1], item["pos"][2]);
            // 回転の復元
            obj->SetRot(item["rot"][0], item["rot"][1], item["rot"][2]);
            // スケールの復元
            obj->SetScale(item["scale"][0], item["scale"][1], item["scale"][2]);
            // UVスケールの復元
            if (item.contains("uvScale"))
            {
                obj->SetUVScale(item["uvScale"][0], item["uvScale"][1]);
            }
            else 
            {
                // 項目がない場合はデフォルト値にする処理
                obj->SetUVScale(1.0f, 1.0f);
            }

            m_tiles.push_back(std::move(obj));
        }
    }
}