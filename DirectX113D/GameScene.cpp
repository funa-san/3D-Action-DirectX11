#include "GameScene.h"
#include "SceneManager.h"
#include "ModelFactory.h"
#include "Input.h"
#include <imgui.h>
#include <fstream>
#include <iomanip>
#include "StageEditorScene.h"

GameScene::~GameScene() 
{
	Input::Release();
	SaveToJson();  // アプリが消える直前に現在の値を保存する
}

void GameScene::Init(ID3D11Device* device)
{
	m_pDevice = device;

	Input::Create();

	m_camera = std::make_unique<Camera>(1280.0f, 720.0f);

	// スカイボックスの初期化
	m_pSkyBox = std::make_unique<SkyBox>();
	m_pSkyBox->Init(device);

	// テクスチャロード
	m_pSkyBox->LoadTexture(device, L"Asset/Texture/blueskay.dds");

	// Jsonファイルを読み込む
	LoadFromJson();

	m_camera->GetDistance() = 400.0f;
	m_camera->GetHeight() = 120.0f;

	// マップマネージャーの初期化
	m_stageManager.Init(device, "Asset/Config/map.json");

	// モデル読み込み
	ModelType* playerCar = ModelFactory::Instance().GetType(device, "Asset/Model/Carbody.mymesh");
	ModelType* wheelModel = ModelFactory::Instance().GetType(device, "Asset/Model/wheel.mymesh");
	ModelFactory::Instance().GetType(m_pDevice, "#Plane");

	// 車体の生成
	m_gameObjects.push_back(std::make_unique<GameObject>(playerCar));
	if (m_objectTransforms.find("Car") == m_objectTransforms.end())
	{
		m_objectTransforms["Car"] = TransformData();
	}

	// ホイールを生成
	std::string wheelNames[] = { "Wheel_FL", "Wheel_FR", "Wheel_RL", "Wheel_RR" };
	for (int i = 0; i < 4; i++) {
		m_gameObjects.push_back(std::make_unique<GameObject>(wheelModel));
		if (m_objectTransforms.find(wheelNames[i]) == m_objectTransforms.end()) {
			m_objectTransforms[wheelNames[i]] = TransformData();
		}
	}

	// 行列の初期化
	m_world = DirectX::XMMatrixIdentity();

    // JSONから読み込んだ値をCameraに反映
    m_camera->GetEye()    = m_cameraEye;
    m_camera->GetTarget() = m_cameraTarget;


	for (auto& obj : m_gameObjects)
	{
		obj->SetPos(m_transform.posX, m_transform.posY, m_transform.posZ);
		float radX = DirectX::XMConvertToRadians(m_transform.rotX);
		float radY = DirectX::XMConvertToRadians(m_transform.rotY);
		float radZ = DirectX::XMConvertToRadians(m_transform.rotZ);
		obj->SetRot(radX, radY, radZ);
		obj->SetScale(m_transform.scale, m_transform.scale, m_transform.scale);
	}
}

void GameScene::Update()
{
	Input::Update();
	// 車の移動処理

    // ==========================================
	// 車の移動処理（ドリフト・慣性ベース）
	// ==========================================

	// マウス入力でアクセルとブレーキ
	if (Input::GetKeyPress(VK_LBUTTON))
	{ // 左クリックでアクセル
		m_carSpeed += m_carAcceleration;
	}
	else if (Input::GetKeyPress(VK_RBUTTON)) 
	{ // 右クリックでブレーキ（バック）
		m_carSpeed -= m_carAcceleration * 1.5f; // ブレーキは少し強めに効かせる
	}
	else 
	{
		// どちらも押していない時は、摩擦で徐々にスピードが落ちる
		m_carSpeed *= m_carFriction;
	}

	// 最高速度とバックの制限
	if (m_carSpeed > m_carMaxSpeed) m_carSpeed = m_carMaxSpeed;
	if (m_carSpeed < -m_carMaxSpeed * 0.5f) m_carSpeed = -m_carMaxSpeed * 0.5f; // バックは遅め

	// ハンドル操作
	float turnInput = 0.0f;
	if (Input::GetKeyPress(VK_A)) turnInput = 1.0f;
	if (Input::GetKeyPress(VK_D)) turnInput = -1.0f;

	// スピードが出ている時だけ曲がれるようにする
	if (abs(m_carSpeed) > 0.5f)
	{
		// 前進している時は普通に曲がり、バックしている時は逆ハンドルになるように調整
		float turnDirection = (m_carSpeed > 0.0f) ? 1.0f : -1.0f;
		m_allOffset.rotY += turnInput * 2.5f * turnDirection;
	}

	// 向いている方向から、進むべきベクトルを計算する
	float radY = DirectX::XMConvertToRadians(m_allOffset.rotY);
	float dirX = sin(radY); // X方向の推進力
	float dirZ = cos(radY); // Z方向の推進力

	// 座標にスピードを適用
	m_allOffset.posX += dirX * m_carSpeed;
	m_allOffset.posZ += dirZ * m_carSpeed;

	// カメラの更新
	static float currentYawOffset = 0.0f;
	float targetYawOffset = turnInput * DirectX::XMConvertToRadians(-20.0f); // 曲がる方向に少しカメラを振る
	currentYawOffset += (targetYawOffset - currentYawOffset) * 0.05f;

	float totalRotY = m_allOffset.rotY + m_objectTransforms["Car"].rotY;
	float carYawRad = DirectX::XMConvertToRadians(totalRotY) + currentYawOffset;

	m_camera->Update(*m_gameObjects[0], carYawRad);

	ImGui::Begin("Object Control");

	// カメラ操作セクション
	if (ImGui::CollapsingHeader("Camera Control", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::DragFloat3("Camera Pos", &m_camera->GetEye().x, 1.0f);       // カメラを動かす
		ImGui::DragFloat3("Camera Target", &m_camera->GetTarget().x, 1.0f); // 注視点を動かす

		// カメラのパラメータ調整用UI
		ImGui::DragFloat("Camera Distance", &m_camera->GetDistance(), 5.0f);
		ImGui::DragFloat("Camera Height", &m_camera->GetHeight(), 5.0f);

		// 角度の表示
		float carYawRad = DirectX::XMConvertToRadians(m_allOffset.rotY);
		float carYawDeg = DirectX::XMConvertToDegrees(carYawRad);
		ImGui::Text("Camera Yaw (Deg): %.2f", carYawDeg);
	}

	// プリセットボタン
	if (ImGui::Button("Reset Camera"))
	{
		m_camera->GetEye() = { 0.0f, 200.0f, -600.0f };
		m_camera->GetTarget() = { 0.0f,   0.0f,    0.0f };
	}


	// 全体操作セクション
	if (ImGui::CollapsingHeader("All Objects", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::DragFloat3("All Pos", &m_allOffset.posX, 0.1f);
		ImGui::DragFloat3("All Rot", &m_allOffset.rotX, 0.5f);
		ImGui::DragFloat("All Scale", &m_allOffset.scale, 0.01f);
	}
	ImGui::Separator();

	// 個別操作セクション
	for (auto& [name, data] : m_objectTransforms)
	{
		ImGui::PushID(name.c_str());

		if (ImGui::TreeNode(name.c_str()))
		{
			ImGui::DragFloat3("Local Pos", &data.posX, 0.1f);
			ImGui::DragFloat3("Local Rot", &data.rotX, 0.5f);
			ImGui::DragFloat("Local Scale", &data.scale, 0.01f);
			ImGui::TreePop();
		}

		ImGui::PopID();
	}

	if (ImGui::Button("Save Config")) SaveToJson();

	ImGui::End();

	ImGui::Begin("Scene Selector");
	bool changeToStageEditor = false;
	if (ImGui::Button("Go to Stage Editor Scene"))
	{
		changeToStageEditor = true;
	}
	ImGui::End();

	if (changeToStageEditor)
	{
		SceneManager::Instance().ChangeScene(new StageEditorScene(), m_pDevice);
		return;
	}

	// 反映処理
	// 車体
	ApplyTransform("Car", m_gameObjects[0].get());
	// ホイール
	std::string wheelNames[] = { "Wheel_FL", "Wheel_FR", "Wheel_RL", "Wheel_RR" };
	for (int i = 0; i < 4; i++) {
		ApplyTransform(wheelNames[i], m_gameObjects[i + 1].get());
	}

	m_view = m_camera->GetView();
	m_proj = m_camera->GetProj();

	// Map更新もワールド座標でOK
	m_stageManager.Update(m_pDevice, m_gameObjects[0]->GetPos());

	for (auto& obj : m_gameObjects) obj->Update();
}

void GameScene::Draw(ID3D11DeviceContext* context)
{
	// スカイドームの描画
	m_pSkyBox->Draw(context, m_view, m_proj);

	// 地面を描画
	m_stageManager.Draw(context, m_view, m_proj);

	for (auto& obj : m_gameObjects)
	{
		obj->Draw(context, m_view, m_proj);
	}
}

void GameScene::SaveToJson() 
{
	json j;

	j["camera"] = {
		{"eye", {
			m_camera->GetEye().x,
			m_camera->GetEye().y,
			m_camera->GetEye().z }},
		{"target", {
			m_camera->GetTarget().x,
			m_camera->GetTarget().y,
			m_camera->GetTarget().z }},

		{"distance", m_camera->GetDistance()},
		{"height", m_camera->GetHeight()}

	};

	for (auto& [name, data] : m_objectTransforms) 
	{
		j[name] = {
			{"pos", {data.posX, data.posY, data.posZ}},
			{"rot", {data.rotX, data.rotY, data.rotZ}},
			{"scale", data.scale}
		};

	}

	// 全体オフセットの保存
	j["all_offset"] = {
		{"pos", {m_allOffset.posX, m_allOffset.posY, m_allOffset.posZ}},
		{"rot", {m_allOffset.rotX, m_allOffset.rotY, m_allOffset.rotZ}},
		{"scale", m_allOffset.scale}
	};

	std::ofstream file(m_savePath);
	if (file.is_open()) file << std::setw(4) << j << std::endl;
}

void GameScene::LoadFromJson()
{
	std::ifstream file(m_savePath);
	if (!file.is_open()) return;

	json j;
	try {
		file >> j;
	}
	catch (...) {
		return;
	}

	// カメラの読み込み
	if (j.contains("camera"))
	{
		auto& c = j["camera"];

		m_camera->GetEye() = {
			c["eye"][0].get<float>(),
			c["eye"][1].get<float>(),
			c["eye"][2].get<float>()
		};

		m_camera->GetTarget() = {
			c["target"][0].get<float>(),
			c["target"][1].get<float>(),
			c["target"][2].get<float>()
		};

		if (c.contains("distance")) m_camera->GetDistance() = c["distance"].get<float>();
		if (c.contains("height"))   m_camera->GetHeight() = c["height"].get<float>();
	}

	// 全体オフセットの読み込み
	if (j.contains("all_offset")) {
		auto& a = j["all_offset"];
		m_allOffset.posX = a["pos"][0];
		m_allOffset.posY = a["pos"][1];
		m_allOffset.posZ = a["pos"][2];
		m_allOffset.rotX = a["rot"][0];
		m_allOffset.rotY = a["rot"][1];
		m_allOffset.rotZ = a["rot"][2];
		m_allOffset.scale = a["scale"];
	}

	// 個別パーツの読み込み
	for (auto& [name, data] : j.items()) {
		// 特定のキーワードはスキップする
		if (name == "camera" || name == "all_offset") continue;

		m_objectTransforms[name].posX = data["pos"][0];
		m_objectTransforms[name].posY = data["pos"][1];
		m_objectTransforms[name].posZ = data["pos"][2];
		m_objectTransforms[name].rotX = data["rot"][0];
		m_objectTransforms[name].rotY = data["rot"][1];
		m_objectTransforms[name].rotZ = data["rot"][2];
		m_objectTransforms[name].scale = data["scale"];
	}
}

void GameScene::ApplyTransform(const std::string& name, GameObject* obj)
{
	auto& local = m_objectTransforms[name];

	// ホイール自身の行列
	DirectX::XMMATRIX mLocal =
		DirectX::XMMatrixScaling(local.scale, local.scale, local.scale) *
		DirectX::XMMatrixRotationRollPitchYaw(DirectX::XMConvertToRadians(local.rotX),
			DirectX::XMConvertToRadians(local.rotY),
			DirectX::XMConvertToRadians(local.rotZ)) *
		DirectX::XMMatrixTranslation(local.posX, local.posY, local.posZ);

	// 車体全体の行列
	DirectX::XMMATRIX mAll =
		DirectX::XMMatrixScaling(m_allOffset.scale, m_allOffset.scale, m_allOffset.scale) *
		DirectX::XMMatrixRotationRollPitchYaw(DirectX::XMConvertToRadians(m_allOffset.rotX),
			DirectX::XMConvertToRadians(m_allOffset.rotY),
			DirectX::XMConvertToRadians(m_allOffset.rotZ)) *
		DirectX::XMMatrixTranslation(m_allOffset.posX, m_allOffset.posY, m_allOffset.posZ);

	// 合成
	DirectX::XMMATRIX finalWorld = mLocal * mAll;

	// 分解して GameObject にセット
	DirectX::XMVECTOR s, r, t;
	DirectX::XMMatrixDecompose(&s, &r, &t, finalWorld);

	DirectX::XMFLOAT3 fPos, fScale;
	DirectX::XMStoreFloat3(&fPos, t);
	DirectX::XMStoreFloat3(&fScale, s);

	obj->SetPos(fPos.x, fPos.y, fPos.z);
	obj->SetScale(fScale.x, fScale.y, fScale.z);

	// 回転は簡易的に加算で対応
	obj->SetRot(DirectX::XMConvertToRadians(local.rotX + m_allOffset.rotX),
		DirectX::XMConvertToRadians(local.rotY + m_allOffset.rotY),
		DirectX::XMConvertToRadians(local.rotZ + m_allOffset.rotZ));
}