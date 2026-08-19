#include "StageManager.h"
#include "ModelFactory.h"
#include "MathUtility.h"

#include <imgui.h>
#include <fstream>
#include <iomanip>
#include <algorithm>

using json = nlohmann::json;

void StageManager::Init(ID3D11Device* device, const std::string& path, std::vector<DirectX::XMFLOAT3>* outRoadPoints, bool generateRoadMesh)
{
    m_configPath = path;
    Load(device, outRoadPoints, generateRoadMesh);
    if (!m_goalLineModel)
    {
        m_goalLineModel = std::make_unique<Model>();
        m_goalLineModel->CreatePlane(device, "Asset/Texture/goalline.jpg");
    }
    if (!m_spawnMarkerModel)
    {
        m_spawnMarkerModel = ModelFactory::Instance().GetType(device, "#Plane");
    }
}

void StageManager::Update()
{
    for (auto& t : m_tiles) t->Update();
}

void StageManager::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, const std::vector<DirectX::XMFLOAT3>* pEditorCenterPoints)
{
    // 自動生成した道があれば、地面のタイルより先に描画する
    if (m_dynamicRoadModel)
    {
        DirectX::XMMATRIX world = DirectX::XMMatrixIdentity();
        m_dynamicRoadModel->Draw(context, world, view, proj, { 1.0f, 1.0f });
    }
    if (m_dynamicKerbModel)
    {
        DirectX::XMMATRIX world = DirectX::XMMatrixIdentity();
        m_dynamicKerbModel->Draw(context, world, view, proj, { 1.0f, 1.0f });
    }

    const std::vector<DirectX::XMFLOAT3>& pts =
        (pEditorCenterPoints && pEditorCenterPoints->size() > 1) ?
        *pEditorCenterPoints : m_roadGenerator.GetCenterPoints();

    // ゴールラインの描画計算
    if (m_goalLineModel && pts.size() > 1)
    {
        if (m_goalLineIndex < 0) m_goalLineIndex = 0;
        if (m_goalLineIndex >= static_cast<int>(pts.size())) m_goalLineIndex = static_cast<int>(pts.size()) - 1;

        DirectX::XMFLOAT3 pos = pts[m_goalLineIndex];

        DirectX::XMFLOAT3 nextPos = pts[(m_goalLineIndex + 1) % pts.size()];
        if (m_goalLineIndex == pts.size() - 1) nextPos = pts[m_goalLineIndex - 1];

        DirectX::XMVECTOR vPos = DirectX::XMLoadFloat3(&pos);
        DirectX::XMVECTOR vNext = DirectX::XMLoadFloat3(&nextPos);
        DirectX::XMVECTOR vDir = DirectX::XMVector3Normalize(DirectX::XMVectorSubtract(vNext, vPos));
        if (m_goalLineIndex == pts.size() - 1) vDir = DirectX::XMVectorNegate(vDir);

        DirectX::XMVECTOR vUp = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
        DirectX::XMVECTOR vRight = DirectX::XMVector3Normalize(DirectX::XMVector3Cross(vUp, vDir));
        vUp = DirectX::XMVector3Normalize(DirectX::XMVector3Cross(vDir, vRight));

        DirectX::XMFLOAT3 fDir, fRight, fUp;
        DirectX::XMStoreFloat3(&fDir, vDir);
        DirectX::XMStoreFloat3(&fRight, vRight);
        DirectX::XMStoreFloat3(&fUp, vUp);

        DirectX::XMMATRIX mRot(
            fRight.x, fRight.y, fRight.z, 0.0f,
            fUp.x, fUp.y, fUp.z, 0.0f,
            fDir.x, fDir.y, fDir.z, 0.0f,
            0.0f, 0.0f, 0.0f, 1.0f
        );

        DirectX::XMMATRIX mTrans = DirectX::XMMatrixTranslation(pos.x, pos.y + 3.0f, pos.z);
        DirectX::XMMATRIX mScale = DirectX::XMMatrixScaling(2000.0f, 1.0f, 150.0f);
        DirectX::XMMATRIX world = mScale * mRot * mTrans;

        m_goalLineModel->Draw(context, world, view, proj, { 10.0f, 1.0f });
    }

    if (m_spawnMarkerModel && m_spawnMarkerModel->GetModelData())
    {
        for (int i = 0; i < 4; ++i)
        {
            const auto& sp = m_spawnPoints[i];

            DirectX::XMMATRIX mRot = DirectX::XMMatrixRotationY(DirectX::XMConvertToRadians(sp.rotY));
            DirectX::XMMATRIX mTrans = DirectX::XMMatrixTranslation(sp.pos.x, sp.pos.y + 1.0f, sp.pos.z);

            // スポーン位置を示す点
            DirectX::XMMATRIX mMarkerScale = DirectX::XMMatrixScaling(40.0f, 1.0f, 40.0f);
            DirectX::XMMATRIX markerWorld = mMarkerScale * mRot * mTrans;
            m_spawnMarkerModel->GetModelData()->Draw(context, markerWorld, view, proj, { 1.0f, 1.0f });

            // 進行方向を示すライン
            DirectX::XMMATRIX mLineScale = DirectX::XMMatrixScaling(12.0f, 1.0f, 80.0f);
            DirectX::XMMATRIX mLineOffset = DirectX::XMMatrixTranslation(0.0f, 0.0f, 40.0f);
            DirectX::XMMATRIX lineWorld = mLineScale * mLineOffset * mRot * mTrans;
            m_spawnMarkerModel->GetModelData()->Draw(context, lineWorld, view, proj, { 1.0f, 1.0f });
        }
    }

    for (auto& t : m_tiles)
    {
        t->Draw(context, view, proj);
    }
}

bool StageManager::IsOnRoad(DirectX::XMFLOAT3 pos)
{
    auto points = m_roadGenerator.GetCenterPoints();
    if (points.size() < 2) return false;

    float roadHalfWidth = 2000.0f;

    for (size_t i = 0; i < points.size() - 1; i++)
    {
        float dist = MathUtility::GetDistanceToSegmentXZ(pos, points[i], points[i + 1]);
        if (dist < roadHalfWidth) return true;
    }
    return false;
}

void StageManager::Save(const std::vector<DirectX::XMFLOAT3>& roadPoints)
{
    json out;

    // タイルの保存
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
    out["tiles"] = tiles;

    // 道の保存
    json points = json::array();
    for (auto& p : roadPoints)
    {
        points.push_back({ p.x, p.y, p.z });
    }
    out["roadPoints"] = points;

    // ゴールラインのインデックスを保存
    out["goalLineIndex"] = m_goalLineIndex;

    // ★追加：スポーン地点の保存
    json spawnArray = json::array();
    for (int i = 0; i < 4; ++i)
    {
        json p;
        p["posX"] = m_spawnPoints[i].pos.x;
        p["posY"] = m_spawnPoints[i].pos.y;
        p["posZ"] = m_spawnPoints[i].pos.z;
        p["rotY"] = m_spawnPoints[i].rotY;
        spawnArray.push_back(p);
    }
    out["spawnPoints"] = spawnArray;

    std::ofstream f(m_configPath);
    if (f.is_open()) f << std::setw(4) << out << std::endl;
}

void StageManager::Load(ID3D11Device* device, std::vector<DirectX::XMFLOAT3>* outRoadPoints, bool generateRoadMesh)
{
    std::ifstream f(m_configPath);
    if (!f.is_open()) return;

    json data;
    try { f >> data; }
    catch (...) { return; }

    m_tiles.clear();
    json tilesArray = json::array();

    if (data.is_array())
    {
        tilesArray = data;
    }
    else if (data.is_object())
    {
        if (data.contains("tiles")) {
            tilesArray = data["tiles"];
        }
        if (outRoadPoints && data.contains("roadPoints")) {
            outRoadPoints->clear();
            for (auto& p : data["roadPoints"]) {
                outRoadPoints->push_back({ p[0], p[1], p[2] });
            }
        }
        if (data.contains("goalLineIndex")) {
            m_goalLineIndex = data["goalLineIndex"];
        }

        // スポーン地点の読み込み
        if (data.contains("spawnPoints") && data["spawnPoints"].is_array())
        {
            for (int i = 0; i < 4 && i < data["spawnPoints"].size(); ++i)
            {
                m_spawnPoints[i].pos.x = data["spawnPoints"][i].value("posX", 0.0f);
                m_spawnPoints[i].pos.y = data["spawnPoints"][i].value("posY", 1.0f);
                m_spawnPoints[i].pos.z = data["spawnPoints"][i].value("posZ", 0.0f);
                m_spawnPoints[i].rotY = data["spawnPoints"][i].value("rotY", 0.0f);
            }
        }
    }

    for (auto& item : tilesArray)
    {
        if (!item.is_object() || !item.contains("model")) continue;

        std::string modelPath = item["model"];
        ModelType* type = ModelFactory::Instance().GetType(device, modelPath);

        if (type)
        {
            auto obj = std::make_unique<StageObject>(type, modelPath);
            obj->SetPos(item["pos"][0], item["pos"][1], item["pos"][2]);
            obj->SetRot(item["rot"][0], item["rot"][1], item["rot"][2]);
            obj->SetScale(item["scale"][0], item["scale"][1], item["scale"][2]);
            if (item.contains("uvScale")) {
                obj->SetUVScale(item["uvScale"][0], item["uvScale"][1]);
            }
            else {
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

    if (!data.is_object() || !data.contains("goalLineIndex"))
    {
        m_goalLineIndex = 0;
    }

    if (generateRoadMesh && m_roadSpline.GetPoints().size() >= 2)
    {
        m_roadGenerator.Generate(m_roadSpline, 4000.0f, 150.0f, 10);
        if (!m_dynamicRoadModel) m_dynamicRoadModel = std::make_unique<Model>();

        m_dynamicRoadModel->CreateFromDynamicMesh(
            device,
            m_roadGenerator.GetVertices(),
            m_roadGenerator.GetIndices(),
            "Asset/Texture/road3.jpg"
        );

        if (!m_dynamicKerbModel) m_dynamicKerbModel = std::make_unique<Model>();
        m_dynamicKerbModel->CreateFromDynamicMesh(
            device,
            m_roadGenerator.GetKerbVertices(),
            m_roadGenerator.GetKerbIndices(),
            "Asset/Texture/kerbtop.jpg"
        );

        if (!m_goalLineModel) m_goalLineModel = std::make_unique<Model>();
        m_goalLineModel->CreatePlane(device, "Asset/Texture/goalline.jpg");
    }
}

void StageManager::DrawEditorGUI(ID3D11Device* device, DirectX::XMFLOAT3 playerPos, const std::vector<DirectX::XMFLOAT3>& roadPoints, const std::vector<DirectX::XMFLOAT3>& centerPoints)
{
    ImGui::Begin("Stage Editor");

    static char texPath[256] = "Asset/Texture/siba1.jpg";
    ImGui::InputText("Texture Path", texPath, IM_ARRAYSIZE(texPath));

    if (ImGui::Button("Add Plane with Texture"))
    {
        std::string fullID = "#Plane:" + std::string(texPath);
        ModelType* type = ModelFactory::Instance().GetType(device, fullID);
        if (type)
        {
            auto obj = std::make_unique<StageObject>(type, fullID);
            obj->SetPos(playerPos.x, 0, playerPos.z);
            m_tiles.push_back(std::move(obj));
        }
    }

    const char* modelFiles[] = { "Asset/Model/Road.mymesh", "#Plane" };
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
            obj->SetScale(1.0f, 1.0f, 1.0f);
            m_tiles.push_back(std::move(obj));
        }
    }

    ImGui::Separator();

    // 削除処理
    int itemToDelete = -1;

    for (int i = 0; i < (int)m_tiles.size(); i++) {

        // ModelPathが空文字列だった場合にImGuiがクラッシュするのを防ぐ
        std::string label = "Obj[" + std::to_string(i) + "] Unknown";
        if (m_tiles[i] != nullptr)
        {
            std::string path = m_tiles[i]->GetModelPath();
            if (!path.empty()) {
                label = "Obj[" + std::to_string(i) + "] " + path;
            }
        }

        if (ImGui::TreeNode(label.c_str())) {

            if (m_tiles[i] != nullptr)
            {
                float pos[3] = { m_tiles[i]->GetPos().x, m_tiles[i]->GetPos().y, m_tiles[i]->GetPos().z };
                if (ImGui::DragFloat3("Pos", pos, 0.1f)) m_tiles[i]->SetPos(pos[0], pos[1], pos[2]);

                float rot[3] = { m_tiles[i]->GetRot().x, m_tiles[i]->GetRot().y, m_tiles[i]->GetRot().z };
                if (ImGui::DragFloat3("Rot", rot, 0.01f)) m_tiles[i]->SetRot(rot[0], rot[1], rot[2]);

                float sc[3] = { m_tiles[i]->GetScale().x, m_tiles[i]->GetScale().y, m_tiles[i]->GetScale().z };
                if (ImGui::DragFloat3("Scale", sc, 0.1f, 0.01f, 10000.0f))
                {
                    m_tiles[i]->SetScale(sc[0], sc[1], sc[2]);
                    m_tiles[i]->SetUVScale(sc[0], sc[2]);
                }

                float uvs[2] = { m_tiles[i]->GetUVScale().x, m_tiles[i]->GetUVScale().y };
                if (ImGui::DragFloat2("Texture Repeat", uvs, 0.1f, 0.1f, 100.0f)) {
                    m_tiles[i]->SetUVScale(uvs[0], uvs[1]);
                }
            }

            if (ImGui::Button("Delete"))
            {
                itemToDelete = i; // 予約だけする
            }
            ImGui::TreePop();
        }
    }

    // ループを抜けたここで安全に削除
    if (itemToDelete >= 0 && itemToDelete < (int)m_tiles.size())
    {
        m_tiles.erase(m_tiles.begin() + itemToDelete);
    }

    ImGui::Spacing();
    ImGui::Separator();

    if (centerPoints.size() > 0)
    {
        ImGui::Text("Goal Line Settings");
        int maxIdx = (int)centerPoints.size() - 1;
        ImGui::SliderInt("Position", &m_goalLineIndex, 0, maxIdx);
    }

    ImGui::Spacing();
    if (ImGui::Button("Save Map")) Save(roadPoints);
    ImGui::End();
}

// ImGui描画関数
void StageManager::DrawSpawnEditorImGui()
{
    if (ImGui::CollapsingHeader("Spawn Points (1P - 4P)", ImGuiTreeNodeFlags_DefaultOpen))
    {
        for (int i = 0; i < 4; ++i)
        {
            ImGui::PushID(i);
            std::string labelStr = std::to_string(i + 1) + "P Spawn";
            ImGui::Text("%s", labelStr.c_str());

            // X, Y, Z の座標設定
            ImGui::DragFloat3("Position", &m_spawnPoints[i].pos.x, 1.0f);
            // 車の向き（Y軸回転）の設定
            ImGui::DragFloat("Rotation Y", &m_spawnPoints[i].rotY, 1.0f);

            ImGui::Separator();
            ImGui::PopID();
        }
    }
}

void StageManager::GetStartPosition(int playerId, DirectX::XMFLOAT3& outPos, DirectX::XMFLOAT3& outRot) const
{
    int safeId = std::clamp(playerId, 0, 3);
    outPos = m_spawnPoints[safeId].pos;
    outRot = { 0.0f, m_spawnPoints[safeId].rotY, 0.0f };
}

int StageManager::GetClosestPointIndex(DirectX::XMFLOAT3 pos, int hintIndex, int searchRange) const
{
    const auto& pts = m_roadGenerator.GetCenterPoints();
    int N = static_cast<int>(pts.size());
    if (N == 0) return 0;

    int bestIdx = 0;
    float minDistSq = 99999999.0f;

    // ヒントが有効なら局所探索、無効(-1など)なら全探索 O(N)
    int startIdx = 0;
    int endIdx = N - 1;
    if (hintIndex >= 0 && hintIndex < N)
    {
        startIdx = hintIndex - searchRange;
        endIdx = hintIndex + searchRange;
    }

    for (int i = startIdx; i <= endIdx; ++i)
    {
        // 負の値や最大値超えをラップアラウンドさせる
        int checkIdx = (i % N + N) % N;

        float dx = pos.x - pts[checkIdx].x;
        float dz = pos.z - pts[checkIdx].z;
        float distSq = dx * dx + dz * dz;

        if (distSq < minDistSq)
        {
            minDistSq = distSq;
            bestIdx = checkIdx;
        }
    }
    return bestIdx;
}

float StageManager::GetRaceProgress(DirectX::XMFLOAT3 pos, int hintIndex, int searchRange) const
{
    const auto& pts = m_roadGenerator.GetCenterPoints();
    int N = static_cast<int>(pts.size());
    if (N == 0) return 0.0f;

    float minDistSq = 99999999.0f;
    float bestProgress = 0.0f;

    int startIdx = 0;
    int endIdx = N - 1;
    if (hintIndex >= 0 && hintIndex < N)
    {
        startIdx = hintIndex - searchRange;
        endIdx = hintIndex + searchRange;
    }

    for (int i = startIdx; i <= endIdx; ++i)
    {
        int currIdx = (i % N + N) % N;
        int nextIdx = (currIdx + 1) % N;

        DirectX::XMFLOAT3 p0 = pts[currIdx];
        DirectX::XMFLOAT3 p1 = pts[nextIdx];

        float dx = p1.x - p0.x;
        float dy = p1.y - p0.y;
        float dz = p1.z - p0.z;
        float lenSq = dx * dx + dy * dy + dz * dz;

        if (lenSq < 0.0001f) continue;

        float cx = pos.x - p0.x;
        float cy = pos.y - p0.y;
        float cz = pos.z - p0.z;

        float t = (cx * dx + cy * dy + cz * dz) / lenSq;
        t = std::clamp(t, 0.0f, 1.0f);

        float projX = p0.x + t * dx;
        float projY = p0.y + t * dy;
        float projZ = p0.z + t * dz;

        float distSq = (pos.x - projX) * (pos.x - projX) +
            (pos.y - projY) * (pos.y - projY) +
            (pos.z - projZ) * (pos.z - projZ);

        if (distSq < minDistSq)
        {
            minDistSq = distSq;
            bestProgress = static_cast<float>(currIdx) + t;
        }
    }
    return bestProgress;
}

DirectX::XMFLOAT3 StageManager::GetCenterPoint(int index) const
{
    const auto& pts = m_roadGenerator.GetCenterPoints();
    if (pts.empty()) return { 0.0f, 0.0f, 0.0f };

    // 配列の範囲外アクセスでクラッシュしないように、安全にループ（モジュロ演算）させる
    int safeIdx = (index % pts.size() + pts.size()) % pts.size();
    return pts[safeIdx];
}

bool StageManager::CheckGoalLineCrossing(DirectX::XMFLOAT3 oldPos, DirectX::XMFLOAT3 newPos) const
{
    auto pts = m_roadGenerator.GetCenterPoints();
    if (pts.size() < 2) return false;

    int gIdx = m_goalLineIndex;
    if (gIdx < 0) gIdx = 0;
    if (gIdx >= pts.size()) gIdx = (int)pts.size() - 1;

    DirectX::XMFLOAT3 gPos = pts[gIdx];
    DirectX::XMFLOAT3 nextPos = pts[(gIdx + 1) % pts.size()];
    if (gIdx == pts.size() - 1) nextPos = pts[gIdx - 1];

    float dx = nextPos.x - gPos.x;
    float dz = nextPos.z - gPos.z;
    if (gIdx == pts.size() - 1) { dx = -dx; dz = -dz; }

    float dotOld = (oldPos.x - gPos.x) * dx + (oldPos.z - gPos.z) * dz;
    float dotNew = (newPos.x - gPos.x) * dx + (newPos.z - gPos.z) * dz;

    if (dotOld <= 0.0f && dotNew > 0.0f)
    {
        float distSq = (newPos.x - gPos.x) * (newPos.x - gPos.x) + (newPos.z - gPos.z) * (newPos.z - gPos.z);
        if (distSq < 10000.0f * 10000.0f)
        {
            return true;
        }
    }
    return false;
}