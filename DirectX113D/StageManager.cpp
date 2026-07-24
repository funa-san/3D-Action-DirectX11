#include "StageManager.h"
#include "ModelFactory.h"
#include "MathUtility.h"

#include <imgui.h>
#include <fstream>
#include <iomanip>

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
        // インデックスが範囲外にならないよう安全対策
        if (m_goalLineIndex < 0) m_goalLineIndex = 0;
        if (m_goalLineIndex >= static_cast<int>(pts.size())) m_goalLineIndex = static_cast<int>(pts.size()) - 1;

        DirectX::XMFLOAT3 pos = pts[m_goalLineIndex];

        // 前後の点を使って、道が向いている方向（Tangent）を計算
        DirectX::XMFLOAT3 nextPos = pts[(m_goalLineIndex + 1) % pts.size()];
        if (m_goalLineIndex == pts.size() - 1) nextPos = pts[m_goalLineIndex - 1]; // 終点の場合は1つ前を使う

        DirectX::XMVECTOR vPos = DirectX::XMLoadFloat3(&pos);
        DirectX::XMVECTOR vNext = DirectX::XMLoadFloat3(&nextPos);
        DirectX::XMVECTOR vDir = DirectX::XMVector3Normalize(DirectX::XMVectorSubtract(vNext, vPos));
        if (m_goalLineIndex == pts.size() - 1) vDir = DirectX::XMVectorNegate(vDir);

        // 路面の傾きに合わせるためのアップベクトル計算
        DirectX::XMVECTOR vUp = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
        DirectX::XMVECTOR vRight = DirectX::XMVector3Normalize(DirectX::XMVector3Cross(vUp, vDir));
        vUp = DirectX::XMVector3Normalize(DirectX::XMVector3Cross(vDir, vRight));

        // XMVECTORを一度FLOAT3に戻して、W成分のゴミを完全に排除する
        DirectX::XMFLOAT3 fDir, fRight, fUp;
        DirectX::XMStoreFloat3(&fDir, vDir);
        DirectX::XMStoreFloat3(&fRight, vRight);
        DirectX::XMStoreFloat3(&fUp, vUp);

        // クリーンな行列の作成
        DirectX::XMMATRIX mRot(
            fRight.x, fRight.y, fRight.z, 0.0f,
            fUp.x, fUp.y, fUp.z, 0.0f,
            fDir.x, fDir.y, fDir.z, 0.0f,
            0.0f, 0.0f, 0.0f, 1.0f
        );

        // 道路より少し上(3.0f)に浮かせて、道に埋まるのを防ぐ
        DirectX::XMMATRIX mTrans = DirectX::XMMatrixTranslation(pos.x, pos.y + 3.0f, pos.z);

        // サイズ調整: 横幅は道路に合わせる(2000*2=4000)、縦幅(線の太さ)は150
        DirectX::XMMATRIX mScale = DirectX::XMMatrixScaling(2000.0f, 1.0f, 150.0f);

        DirectX::XMMATRIX world = mScale * mRot * mTrans;

        // UVスケールを {10.0f, 1.0f} にして、チェッカーボードを横に10回リピートさせる
        m_goalLineModel->Draw(context, world, view, proj, { 10.0f, 1.0f });
    }

    for (auto& t : m_tiles) 
    {
        t->Draw(context, view, proj);
    }
}

/**
 * @brief 指定した座礁がコースの上にいるかを判定
 * * RoadMeshGeneratorで生成された細かい中心点のリストを使用し、
 * 車両などの座標が指定した道幅の範囲内に収まっているかをチェック.
 * @param pos 判定したい対象のワールド座標
 * @return true 指定座標が道の上である場合
 * @return false 指定座礁が道から外れている（ダート）の場合
 */
bool StageManager::IsOnRoad(DirectX::XMFLOAT3 pos)
{
    auto points = m_roadGenerator.GetCenterPoints();
    if (points.size() < 2) return false;

    float roadHalfWidth = 2000.0f;

    for (size_t i = 0; i < points.size() - 1; i++)
    {
        float dist = MathUtility::GetDistanceToSegmentXZ(pos, points[i], points[i + 1]);

        if (dist < roadHalfWidth)
        {
            return true;
        }
    }
    return false;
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

	// ゴールラインのインデックスを保存
    out["goalLineIndex"] = m_goalLineIndex;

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

    if (data.is_object() && data.contains("goalLineIndex"))
    {
        m_goalLineIndex = data["goalLineIndex"];
    }
    else
    {
        m_goalLineIndex = 0; // セーブデータが無い時は初期位置
    }

    // フラグがON ＆＆ 点が2つ以上あれば、ここでメッシュを自動生成してしまう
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
        if (!m_goalLineModel)
        {
            m_goalLineModel = std::make_unique<Model>();
        }
        m_goalLineModel->CreatePlane(
            device, 
            "Asset/Texture/goalline.jpg");
    }
}

void StageManager::DrawEditorGUI(ID3D11Device* device, DirectX::XMFLOAT3 playerPos, const std::vector<DirectX::XMFLOAT3>& roadPoints, const std::vector<DirectX::XMFLOAT3>& centerPoints) 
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

    ImGui::Spacing();
    ImGui::Separator();

    // ゴールラインの配置スライダー
    if (centerPoints.size() > 0)
    {
        ImGui::Text("Goal Line Settings");
        int maxIdx = (int)centerPoints.size() - 1;

        // スライダーを動かすと、即座に道に沿ってゴールラインがスルスル移動する！
        ImGui::SliderInt("Position", &m_goalLineIndex, 0, maxIdx);
    }

    ImGui::Spacing();
    if (ImGui::Button("Save Map")) Save(roadPoints);
    ImGui::End();
}

// 車から一番近いコース中心点のインデックスを探す
int StageManager::GetClosestPointIndex(DirectX::XMFLOAT3 pos) const
{
    const auto& pts = m_roadGenerator.GetCenterPoints();
    if (pts.empty()) return 0;

    int bestIdx = 0;
    float minDistSq = 99999999.0f; // 非常に大きな値で初期化

    // 全ての点との距離を比較して、一番近いものを探す
    for (int i = 0; i < (int)pts.size(); ++i)
    {
        float dx = pos.x - pts[i].x;
        float dz = pos.z - pts[i].z;
        float distSq = dx * dx + dz * dz; // 平方根は重いので、二乗のまま比較！

        if (distSq < minDistSq)
        {
            minDistSq = distSq;
            bestIdx = i;
        }
    }
    return bestIdx;
}

// スタート位置の座標と向きを計算する
void StageManager::GetStartPosition(DirectX::XMFLOAT3& outPos, DirectX::XMFLOAT3& outRot) const
{
    auto pts = m_roadGenerator.GetCenterPoints();
    if (pts.empty()) return;

    int ptsSize = (int)pts.size();

    // コースを引き直した時におかしくならないための安全装置
    int safeGoalIdx = m_goalLineIndex;
    if (safeGoalIdx < 0) safeGoalIdx = 0;
    if (safeGoalIdx >= ptsSize) safeGoalIdx = ptsSize - 1;

    // 1ポイント手前にリスポーン
    int startIdx = (safeGoalIdx - 1) % ptsSize;
    if (startIdx < 0)
    {
        startIdx += ptsSize;
    }

    outPos = pts[startIdx];
    outPos.y += 1.0f; // 車が地面にめり込まないように少し浮かせて落下させる

    // 向きの計算
    int nextIdx = (startIdx + 1) % ptsSize;
    float dx = pts[nextIdx].x - outPos.x;
    float dz = pts[nextIdx].z - outPos.z;
    float yawRad = std::atan2(dx, dz);

    // 回転は Y軸のみ
    outRot = { 0.0f, DirectX::XMConvertToDegrees(-yawRad), 0.0f };
}

// ゴールラインを跨いだ瞬間を完璧に判定する
bool StageManager::CheckGoalLineCrossing(DirectX::XMFLOAT3 oldPos, DirectX::XMFLOAT3 newPos) const
{
    auto pts = m_roadGenerator.GetCenterPoints();
    if (pts.size() < 2) return false;

    int gIdx = m_goalLineIndex;
    if (gIdx < 0) gIdx = 0;
    if (gIdx >= pts.size()) gIdx = (int)pts.size() - 1;

    // ゴールラインの座標と、その少し先の座標
    DirectX::XMFLOAT3 gPos = pts[gIdx];
    DirectX::XMFLOAT3 nextPos = pts[(gIdx + 1) % pts.size()];
    if (gIdx == pts.size() - 1) nextPos = pts[gIdx - 1];

    // 道の進行方向のベクトル（向き）
    float dx = nextPos.x - gPos.x;
    float dz = nextPos.z - gPos.z;
    if (gIdx == pts.size() - 1) { dx = -dx; dz = -dz; }

    // 内積(Dot)を使って、車がゴールラインの「手前」か「奥」かを計算
    float dotOld = (oldPos.x - gPos.x) * dx + (oldPos.z - gPos.z) * dz;
    float dotNew = (newPos.x - gPos.x) * dx + (newPos.z - gPos.z) * dz;

    // 前のフレームはマイナス(手前)で、今のフレームがプラス(奥)なら「線を跨いだ」！
    if (dotOld <= 0.0f && dotNew > 0.0f)
    {
        // 他の場所で誤爆しないよう、ゴールラインの近く(半径2500以内)にいるかチェック
        float distSq = (newPos.x - gPos.x) * (newPos.x - gPos.x) + (newPos.z - gPos.z) * (newPos.z - gPos.z);
        if (distSq < 2500.0f * 2500.0f)
        {
            return true; // ミリ単位でゴールラインを突破！
        }
    }
    return false;
}