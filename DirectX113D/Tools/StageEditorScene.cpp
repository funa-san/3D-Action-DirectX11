#include "Tools/StageEditorScene.h"
#include "Engine/Scene/SceneManager.h"
#include "Game/Scenes/GameScene.h"
#include "Engine/Resource/ModelFactory.h"

#include "Engine/Input/IInputDevice.h"
#include <imgui.h>
#include <cmath>

StageEditorScene::~StageEditorScene()
{
    // シーンを抜けるときに振動を持ち越さない
    InputDevice().StopVibration();
}

void StageEditorScene::Init(ID3D11Device* device)
{
    m_pDevice = device;

    // カメラの初期化
    m_camera = std::make_unique<EditorCamera>(1280.0f, 720.0f);
    DirectX::XMFLOAT3 eye = { 0.0f, 300.0f, -600.0f };
    DirectX::XMFLOAT3 target = { 0.0f, 0.0f, 0.0f };
    m_camera->UpdateForEditor(eye, target);

    // スカイボックスの初期化
    m_pSkyBox = std::make_unique<SkyBox>();
    m_pSkyBox->Init(device);

    // マップマネージャーの初期化
    std::vector<DirectX::XMFLOAT3> loadedPoints;
    m_stageManager.Init(device, "Asset/Config/map.json", &loadedPoints, false);
   
    for (auto& p : loadedPoints)
    {
        m_editingSpline.AddPoint(p);
    }
    
    // もしロードしたデータに2つ以上点があったら、開始時にメッシュを生成しておく
    if (m_editingSpline.GetPoints().size() >= 2)
    {
        m_roadGenerator.Generate(m_editingSpline, 4000.0f, 150.0f, 10);
        if (!m_dynamicRoadModel)
        {
            m_dynamicRoadModel = std::make_unique<Model>();
        }
        m_dynamicRoadModel->CreateFromDynamicMesh(
            m_pDevice,
            m_roadGenerator.GetVertices(),
            m_roadGenerator.GetIndices(),
            "Asset/Texture/road3.jpg"
        );
        if (!m_dynamicKerbModel) m_dynamicKerbModel = std::make_unique<Model>();
        m_dynamicKerbModel->CreateFromDynamicMesh(
            m_pDevice, 
            m_roadGenerator.GetKerbVertices(),
            m_roadGenerator.GetKerbIndices(),
            "Asset/Texture/kerbtop.jpg"
        );
    }

    m_pMarkerModel = ModelFactory::Instance().GetType(device, "#Plane");
}

void StageEditorScene::Update(float dt)
{
    InputDevice().Update(dt);
    // カメラ更新
    UpdateCamera();

    // 表示は日本語、### の後ろは元の英語名（ウィンドウの識別に使う）

    // カメラ操作用のImGui
    ImGui::Begin("カメラ操作###Camera Control");

    // 名前が切れないよう、スライダーは幅の55%にして残りを名前に使う
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
    ImGui::DragFloat3("視点##EditorCamera", &m_camera->GetEye().x, 1.0f);
    ImGui::DragFloat3("注視点##EditorCamera", &m_camera->GetTarget().x, 1.0f);
    ImGui::PopItemWidth();

    if (ImGui::Button("カメラを初期位置に戻す"))
    {
        m_camera->GetEye() = { 0.0f, 300.0f, -600.0f };
        m_camera->GetTarget() = { 0.0f, 0.0f, 0.0f };
    }
    ImGui::End();

    // ImGui シーン切り替えUI
    ImGui::Begin("シーン切り替え###Scene Selector");
    bool changeToGame = false;
    if (ImGui::Button("保存してレース画面へ"))
    {
        m_stageManager.Save(m_editingSpline.GetPoints());
        changeToGame = true;
    }
    ImGui::End();

    if (changeToGame)
    {
        SceneManager::Instance().ChangeScene(std::make_unique<GameScene>(), m_pDevice);
        return;
    }

    // ==========================================
    // 道路編集用エディタ
    // ==========================================
    ImGui::Begin("道路エディタ###Road Editor");

    m_stageEditorUI.DrawSpawnEditor(m_stageManager);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::Text("登録した点: %d 個", static_cast<int>(m_editingSpline.GetPoints().size()));
    if (m_editingSpline.GetPoints().size() < 2)
    {
        ImGui::TextColored(ImVec4(1, 0, 0, 1), "道を作るには点が2個以上必要です");
    }

    // 追加ボタン
    if (ImGui::Button("点を追加（カメラの注視点に）"))
    {
        m_editingSpline.AddPoint(m_camera->GetTarget());
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // 生成ボタン
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.7f, 0.2f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.3f, 0.8f, 0.3f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.1f, 0.6f, 0.1f, 1.0f));
    // 幅いっぱい、高さ40の大きなボタン
    if (ImGui::Button("道を生成", ImVec2(ImGui::GetContentRegionAvail().x, 40)))
    {
        m_roadGenerator.Generate(m_editingSpline, 4000.0f, 150.0f, 10);

        if (!m_roadGenerator.GetVertices().empty())
        {
            if (!m_dynamicRoadModel)
            {
                m_dynamicRoadModel = std::make_unique<Model>();
            }

            m_dynamicRoadModel->CreateFromDynamicMesh(
                m_pDevice,
                m_roadGenerator.GetVertices(),
                m_roadGenerator.GetIndices(),
                "Asset/Texture/road3.jpg"
            );

            if (!m_dynamicKerbModel)
            {
                m_dynamicKerbModel = std::make_unique<Model>();
            }
            m_dynamicKerbModel->CreateFromDynamicMesh(
                m_pDevice,
                m_roadGenerator.GetKerbVertices(),
                m_roadGenerator.GetKerbIndices(),
                "Asset/Texture/kerbtop.jpg"
            );
        }
    }
    ImGui::PopStyleColor(3);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // 座標リスト
    if (ImGui::CollapsingHeader("点の一覧", ImGuiTreeNodeFlags_DefaultOpen))
    {
        auto& points = const_cast<std::vector<DirectX::XMFLOAT3>&>(m_editingSpline.GetPoints());
        if (points.size() >= 3)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.5f, 0.8f, 1.0f)); // 青系の色で目立たせる
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.3f, 0.6f, 0.9f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.1f, 0.4f, 0.7f, 1.0f));
            // 横幅いっぱいのボタン
            if (ImGui::Button("コースを閉じる（最初の点につなぐ）", ImVec2(ImGui::GetContentRegionAvail().x, 30.0f)))
            {
                // Point 0 の座標をコピーして、末尾に追加する
                m_editingSpline.AddPoint(points[0]);
            }
            ImGui::PopStyleColor(3);
            ImGui::Spacing();
        }

        for (size_t i = 0; i < points.size(); ++i)
        {
            // 同じ名前のボタン（「削除」）を点ごとに区別するため
            ImGui::PushID(static_cast<int>(i));

            // DragFloat3の幅を少し縮めて、右側に削除ボタンを置くスペースを作る
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 60.0f);

            std::string label = "P" + std::to_string(i); // 省略してスッキリさせる
            ImGui::DragFloat3(label.c_str(), &points[i].x, 1.0f);

            // 個別の削除ボタン
            ImGui::SameLine();
            if (ImGui::Button("削除", ImVec2(50.0f, 0.0f)))
            {
                // vectorからこの要素を削除する
                points.erase(points.begin() + i);

                // 要素を削除して配列がズレるので、ループのインデックスを1つ戻す
                --i;
            }
            ImGui::PopID();
        }
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // クリアボタン
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.7f, 0.2f, 0.2f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.8f, 0.3f, 0.3f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.6f, 0.1f, 0.1f, 1.0f));
    if (ImGui::Button("すべての点を消す"))
    {
        m_editingSpline.Clear();
        if (m_dynamicRoadModel)
        {
            m_dynamicRoadModel->ClearMeshes();
        }
    }
    ImGui::PopStyleColor(3);

    ImGui::End();

    // ステージエディタの更新
    DirectX::XMFLOAT3 playerPos = { 0.0f, 0.0f, 0.0f };
    m_stageManager.Update(dt);

    m_stageEditorUI.DrawStageEditor(m_stageManager, m_pDevice, playerPos,
        m_editingSpline.GetPoints(), m_roadGenerator.GetCenterPoints());
}

void StageEditorScene::Draw(ID3D11DeviceContext* context)
{
    // 空は一番最後に描く

    // 動的生成された道があれば描画
    if (m_dynamicRoadModel)
    {
        DirectX::XMMATRIX world = DirectX::XMMatrixIdentity(); // 原点に配置
        // 表示確認のため、UVスケールは 1.0f に設定
        m_dynamicRoadModel->Draw(context, world, m_camera->GetView(), m_camera->GetProj(), { 1.0f, 1.0f });
    }
    if (m_dynamicKerbModel)
    {
        DirectX::XMMATRIX world = DirectX::XMMatrixIdentity();
        m_dynamicKerbModel->Draw(context, world, m_camera->GetView(), m_camera->GetProj(), { 1.0f, 1.0f });
    }
    if (m_pMarkerModel)
    {
        for (const auto& pt : m_editingSpline.GetPoints())
        {
            // 点の位置に 5x5 サイズの小さな板を配置
            DirectX::XMMATRIX world = DirectX::XMMatrixScaling(40.0f, 1.0f, 40.0f) * DirectX::XMMatrixTranslation(pt.x, pt.y + 5.0f, pt.z);
            m_pMarkerModel->GetModelData()->Draw(context, world, m_camera->GetView(), m_camera->GetProj(), { 1.0f, 1.0f });
        }
    }
    m_stageManager.Draw(context, m_camera->GetView(), m_camera->GetProj(), &m_roadGenerator.GetCenterPoints());

    // 空（描き終わった所は深度で弾かれる）
    m_pSkyBox->Draw(context, m_camera->GetView(), m_camera->GetProj());
}

void StageEditorScene::UpdateCamera()
{
    DirectX::XMFLOAT3& eye = m_camera->GetEye();
    DirectX::XMFLOAT3& target = m_camera->GetTarget();

    // 現在のカメラベクトルと距離を取得
    DirectX::XMVECTOR vEye = DirectX::XMLoadFloat3(&eye);
    DirectX::XMVECTOR vTarget = DirectX::XMLoadFloat3(&target);
    DirectX::XMVECTOR vDir = DirectX::XMVectorSubtract(vTarget, vEye);

    // カメラとターゲットの距離を保存
    float distance = DirectX::XMVectorGetX(DirectX::XMVector3Length(vDir));
    if (distance < 0.001f) distance = 100.0f;

    // 向きを正規化（長さ1にする）
    vDir = DirectX::XMVector3Normalize(vDir);
    DirectX::XMVECTOR vUp = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    DirectX::XMVECTOR vRight = DirectX::XMVector3Normalize(DirectX::XMVector3Cross(vUp, vDir));

    // 視点移動
    float rotSpeed = 0.03f;
    float pitch = 0.0f; // 上下回転
    float yaw = 0.0f;   // 左右回転

    if (InputDevice().GetKeyPress(VK_UP))    pitch += rotSpeed; // 上を向く
    if (InputDevice().GetKeyPress(VK_DOWN))  pitch -= rotSpeed; // 下を向く
    if (InputDevice().GetKeyPress(VK_RIGHT)) yaw += rotSpeed;   // 右を向く
    if (InputDevice().GetKeyPress(VK_LEFT))  yaw -= rotSpeed;   // 左を向く

    if (pitch != 0.0f || yaw != 0.0f)
    {
        // 左右の回転 (Y軸基準)
        DirectX::XMMATRIX mRotYaw = DirectX::XMMatrixRotationY(yaw);
        vDir = DirectX::XMVector3TransformNormal(vDir, mRotYaw);
        vRight = DirectX::XMVector3TransformNormal(vRight, mRotYaw);

        // 上下の回転 (カメラの右方向ベクトル基準)
        DirectX::XMMATRIX mRotPitch = DirectX::XMMatrixRotationAxis(vRight, pitch);
        DirectX::XMVECTOR newDir = DirectX::XMVector3TransformNormal(vDir, mRotPitch);

        // 真上や真下を向きすぎて画面が反転するバグを防止
        float yDot = DirectX::XMVectorGetY(newDir);
        if (yDot < 0.99f && yDot > -0.99f) {
            vDir = newDir;
        }
    }

    // カメラの移動
    float speed = 20.0f; // 元のスピード設定
    if (InputDevice().GetKeyPress(VK_SHIFT)) speed *= 3.0f; // Shiftキーで3倍速

    DirectX::XMVECTOR vMove = DirectX::XMVectorZero();

    // 高さを維持したまま前進するための水平な前方向ベクトル
    DirectX::XMVECTOR vForwardXZ = DirectX::XMVector3Normalize(DirectX::XMVector3Cross(vRight, vUp));

    // 移動方向の加算
    if (InputDevice().GetKeyPress(VK_W)) vMove = DirectX::XMVectorAdd(vMove, vForwardXZ);        // W: 水平に前進
    if (InputDevice().GetKeyPress(VK_S)) vMove = DirectX::XMVectorSubtract(vMove, vForwardXZ);   // S: 水平に後退
    if (InputDevice().GetKeyPress(VK_D)) vMove = DirectX::XMVectorAdd(vMove, vRight);            // D: 右へカニ歩き
    if (InputDevice().GetKeyPress(VK_A)) vMove = DirectX::XMVectorSubtract(vMove, vRight);       // A: 左へカニ歩き
    if (InputDevice().GetKeyPress(VK_E)) vMove = DirectX::XMVectorAdd(vMove, vUp);               // E: 真上へ上昇
    if (InputDevice().GetKeyPress(VK_Q)) vMove = DirectX::XMVectorSubtract(vMove, vUp);          // Q: 真下へ下降

    // 移動ベクトルがゼロでなければ適用
    if (!DirectX::XMVector3Equal(vMove, DirectX::XMVectorZero()))
    {
        // 斜め移動でもスピードが一定になるように正規化してからスピードを掛ける
        vMove = DirectX::XMVector3Normalize(vMove);
        vMove = DirectX::XMVectorScale(vMove, speed);
        vEye = DirectX::XMVectorAdd(vEye, vMove);
    }

    // Targetの再計算と適用
    // 移動・回転したEyeとDirから、Targetの座標を再計算して距離分だけ前に押し出す
    vTarget = DirectX::XMVectorAdd(vEye, DirectX::XMVectorScale(vDir, distance));

    // クラスの変数に書き戻す
    DirectX::XMStoreFloat3(&eye, vEye);
    DirectX::XMStoreFloat3(&target, vTarget);

    // カメラの行列再計算
    m_camera->UpdateForEditor(eye, target);
}