#include "StageManager.h"
#include "ModelFactory.h"
#include <imgui.h>
#include <fstream>
#include <iomanip>

using json = nlohmann::json;

void StageManager::Init(ID3D11Device* device, const std::string& path, std::vector<DirectX::XMFLOAT3>* outRoadPoints, bool generateRoadMesh)
{
    m_configPath = path;
    Load(device, outRoadPoints, generateRoadMesh);
}

void StageManager::Update()
{
    for (auto& t : m_tiles) t->Update();
}

void StageManager::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj) 
{
    // 自動生成した道があれば、地面のタイルより先に描画する
    if (m_dynamicRoadModel) 
    {
        DirectX::XMMATRIX world = DirectX::XMMatrixIdentity();
        m_dynamicRoadModel->Draw(context, world, view, proj, { 1.0f, 1.0f });
    }
    for (auto& t : m_tiles) 
    {
        t->Draw(context, view, proj);
    }
}

void StageManager::Save(const std::vector<DirectX::XMFLOAT3>& roadPoints)
{
    json out;

    // オブジェクトの保存
    json tiles = json::array();
    for (auto& t : m_tiles) 
    {
        json item;
        item["model"] = t->GetModelPath();
        item["pos"] = { t->GetPos().x, t->GetPos().y, t->GetPos().z };
        item["rot"] = { t->GetRot().x, t->GetRot().y, t->GetRot().z };
        item["scale"] = { t->GetScale().x, t->GetScale().y, t->GetScale().z };
        item["uvScale"] = { t->GetUVScale().x, t->GetUVScale().y };
        tiles.push_back(item);
    }
    out["tiles"] = tiles; // "tiles" という名前で配列を保存

    // 道の保存
    json points = json::array();
    for (auto& p : roadPoints) 
    {
        points.push_back({ p.x, p.y, p.z });
    }
    out["roadPoints"] = points; // "roadPoints" という名前で保存

    std::ofstream f(m_configPath);
    if (f.is_open()) f << std::setw(4) << out << std::endl;
}

void StageManager::Load(ID3D11Device* device, std::vector<DirectX::XMFLOAT3>* outRoadPoints, bool generateRoadMesh) 
{
    std::ifstream f(m_configPath);
    if (!f.is_open()) return;

    json data;
    try
    {
        f >> data;
    }
    catch (...)
    {
        return; // ファイルが壊れていたら読み込まない
    }

    m_tiles.clear();
    json tilesArray = json::array();

    // 古いセーブデータと新しいセーブデータの両方に対応するセーフガード
    if (data.is_array()) 
    {
        tilesArray = data; // 古いデータ形式の場合はそのままタイルとして読み込む
    }
    else if (data.is_object()) 
    {
        if (data.contains("tiles"))
        {
            tilesArray = data["tiles"];
        }
        // 道のデータが含まれていたら復元して返す
        if (outRoadPoints && data.contains("roadPoints")) {
            outRoadPoints->clear();
            for (auto& p : data["roadPoints"]) {
                outRoadPoints->push_back({ p[0], p[1], p[2] });
            }
        }
    }

    // JSON配列をループしてオブジェクトを復元する
    for (auto& item : tilesArray)
    {
        if (!item.is_object() || !item.contains("model")) continue;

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

    m_roadSpline.Clear();
    if (data.is_object() && data.contains("roadPoints"))
    {
        for (auto& p : data["roadPoints"]) 
        {
            m_roadSpline.AddPoint({ p[0], p[1], p[2] });
        }
    }

    // フラグがON ＆＆ 点が2つ以上あれば、ここでメッシュを自動生成してしまう
    if (generateRoadMesh && m_roadSpline.GetPoints().size() >= 2)
    {
        m_roadGenerator.Generate(m_roadSpline, 4000.0f, 10);
        if (!m_dynamicRoadModel) m_dynamicRoadModel = std::make_unique<Model>();

        m_dynamicRoadModel->CreateFromDynamicMesh(
            device,
            m_roadGenerator.GetVertices(),
            m_roadGenerator.GetIndices(),
            "Asset/Texture/road3.jpg"
        );
    }
}

void StageManager::DrawEditorGUI(ID3D11Device* device, DirectX::XMFLOAT3 playerPos, const std::vector<DirectX::XMFLOAT3>& roadPoints)
{
    ImGui::Begin("Stage Editor");

    static char texPath[256] = "Asset/Texture/siba1.jpg";
    ImGui::InputText("Texture Path", texPath, IM_ARRAYSIZE(texPath));

    if (ImGui::Button("Add Plane with Texture"))
    {
        // 識別子を作成
        std::string fullID = "#Plane:" + std::string(texPath);

        ModelType* type = ModelFactory::Instance().GetType(device, fullID);
        if (type)
        {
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

    if (ImGui::Button("Save Map")) Save(roadPoints);
    ImGui::End();
}