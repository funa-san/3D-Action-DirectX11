#include "Game/Stage/StageManager.h"
#include "Engine/Resource/ModelFactory.h"
#include "Engine/Utility/MathUtility.h"
#include "Engine/Utility/JsonRead.h"
#include "CourseRoad.h"

#include <fstream>
#include <iomanip>
#include <algorithm>
#include <iostream>
#include <nlohmann/json.hpp>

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
    if (!m_roadMarkDepthState)
    {
        CD3D11_DEPTH_STENCIL_DESC desc(D3D11_DEFAULT);
        desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        device->CreateDepthStencilState(&desc, m_roadMarkDepthState.GetAddressOf());
    }
    if (!m_spawnMarkerModel)
    {
        m_spawnMarkerModel = ModelFactory::Instance().GetType(device, "#Plane");
    }
}

void StageManager::Update(float dt)
{
    for (auto& t : m_tiles) t->Update(dt);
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

    // ここからの印は深度を書かない（浮かせた分の高さで、後から描く車のタイヤを隠さないように）
    context->OMSetDepthStencilState(m_roadMarkDepthState.Get(), 0);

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
        for (int i = 0; i < MAX_RACE_PLAYERS; ++i)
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

    context->OMSetDepthStencilState(nullptr, 0);

    for (auto& t : m_tiles)
    {
        t->Draw(context, view, proj);
    }
}

bool StageManager::IsOnRoad(DirectX::XMFLOAT3 pos)
{
    // 毎フレーム呼ばれるので、コピーせず参照で受ける
    const auto& points = m_roadGenerator.GetCenterPoints();
    if (points.size() < 2) return false;

    // 道の半分の幅に、外側の縁石の幅を足した所までを道とする（縁石の上はダートにしない）
    constexpr float ROAD_HALF_WIDTH = 4000.0f * 0.5f;
    constexpr float KERB_WIDTH = 150.0f;
    const float roadHalfWidth = ROAD_HALF_WIDTH + KERB_WIDTH;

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
    for (int i = 0; i < MAX_RACE_PLAYERS; ++i)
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
    json data;
    if (!JsonRead::LoadFile(m_configPath, data))
    {
        // 読めなかったことを必ず知らせる（気づかずにエディタで保存すると、元のマップを空で上書きするため）
        std::cout << "[Stage Error] Failed to load " << m_configPath << ". The stage will be empty." << std::endl;
        return;
    }

    // 古い形式（タイルの配列だけ）と、今の形式（tiles・roadPoints などを持つオブジェクト）の両方を読む
    // 古い形式の時は、Child が空の値を返すので、道・ゴール・スポーン地点は既定のままになる
    const json& tiles = data.is_array() ? data : JsonRead::Child(data, "tiles");
    const json& roadPoints = JsonRead::Child(data, "roadPoints");
    const json& spawnPoints = JsonRead::Child(data, "spawnPoints");

    // 道の点（形の違う点は飛ばす）
    std::vector<DirectX::XMFLOAT3> points;
    if (roadPoints.is_array())
    {
        points.reserve(roadPoints.size());
        for (const json& p : roadPoints)
        {
            DirectX::XMFLOAT3 point;
            if (JsonRead::Float3(p, point)) points.push_back(point);
        }
    }
    if (outRoadPoints && roadPoints.is_array())
    {
        *outRoadPoints = points;
    }

    m_roadSpline.Clear();
    for (const DirectX::XMFLOAT3& point : points)
    {
        m_roadSpline.AddPoint(point);
    }

    // 道の形のハッシュ（高さはサーバーが使わないので入れない）
    std::vector<CourseRoad::RoadPoint> roadXZ;
    roadXZ.reserve(points.size());
    for (const DirectX::XMFLOAT3& point : points) roadXZ.push_back({ point.x, point.z });
    m_courseHash = CourseRoad::HashPoints(roadXZ.data(), roadXZ.size());

    // ゴールラインの位置（無い・整数でない時は 0。道の点の数を超える値は、描画の時に丸める）
    m_goalLineIndex = 0;
    JsonRead::Int(JsonRead::Child(data, "goalLineIndex"), m_goalLineIndex);

    // スポーン地点（書かれている地点だけ読み、無い項目は既定値にする）
    for (size_t i = 0; i < std::size(m_spawnPoints); ++i)
    {
        const json& item = JsonRead::Element(spawnPoints, i);
        if (!item.is_object()) continue;

        SpawnPoint spawn;
        JsonRead::Float(JsonRead::Child(item, "posX"), spawn.pos.x);
        JsonRead::Float(JsonRead::Child(item, "posY"), spawn.pos.y);
        JsonRead::Float(JsonRead::Child(item, "posZ"), spawn.pos.z);
        JsonRead::Float(JsonRead::Child(item, "rotY"), spawn.rotY);
        m_spawnPoints[i] = spawn;
    }

    // 地面のタイル（モデルのパスが無いものは飛ばし、形の違う値は既定値にする）
    m_tiles.clear();
    if (tiles.is_array())
    {
        for (const json& item : tiles)
        {
            std::string modelPath;
            if (!JsonRead::String(JsonRead::Child(item, "model"), modelPath)) continue;

            ModelType* type = ModelFactory::Instance().GetType(device, modelPath);
            if (!type) continue;

            DirectX::XMFLOAT3 pos = { 0.0f, 0.0f, 0.0f };
            DirectX::XMFLOAT3 rot = { 0.0f, 0.0f, 0.0f };
            DirectX::XMFLOAT3 scale = { 1.0f, 1.0f, 1.0f };
            DirectX::XMFLOAT2 uvScale = { 1.0f, 1.0f };
            JsonRead::Float3(JsonRead::Child(item, "pos"), pos);
            JsonRead::Float3(JsonRead::Child(item, "rot"), rot);
            JsonRead::Float3(JsonRead::Child(item, "scale"), scale);
            JsonRead::Float2(JsonRead::Child(item, "uvScale"), uvScale);

            auto obj = std::make_unique<StageObject>(type, modelPath);
            obj->SetPos(pos.x, pos.y, pos.z);
            obj->SetRot(rot.x, rot.y, rot.z);
            obj->SetScale(scale.x, scale.y, scale.z);
            obj->SetUVScale(uvScale.x, uvScale.y);
            m_tiles.push_back(std::move(obj));
        }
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
    }
}

void StageManager::GetStartPosition(int playerId, DirectX::XMFLOAT3& outPos, DirectX::XMFLOAT3& outRot) const
{
    int safeId = std::clamp(playerId, 0, MAX_RACE_PLAYERS - 1);
    outPos = m_spawnPoints[safeId].pos;
    outRot = { 0.0f, m_spawnPoints[safeId].rotY, 0.0f };
}

void StageManager::AddTile(std::unique_ptr<StageObject> tile)
{
    if (!tile) return;
    m_tiles.push_back(std::move(tile));
}

void StageManager::RemoveTile(int index)
{
    if (index < 0 || index >= static_cast<int>(m_tiles.size())) return;
    m_tiles.erase(m_tiles.begin() + index);
}

StageObject* StageManager::GetTile(int index)
{
    if (index < 0 || index >= static_cast<int>(m_tiles.size())) return nullptr;
    return m_tiles[index].get();
}

SpawnPoint& StageManager::GetSpawnPointRef(int index)
{
    // 範囲外を渡されても必ず有効な参照を返す
    const int safeIndex = std::clamp(index, 0, MAX_RACE_PLAYERS - 1);
    return m_spawnPoints[safeIndex];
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

    // 範囲外の番号は、コースを1周回して読む（-1 なら最後の点）
    const int count = static_cast<int>(pts.size());
    const int safeIdx = ((index % count) + count) % count;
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