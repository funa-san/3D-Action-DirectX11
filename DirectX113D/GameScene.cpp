#include "NetworkManager.h"

#include "GameScene.h"
#include "SceneManager.h"
#include "ModelFactory.h"
#include "Input.h"
#include "StageEditorScene.h"
#include "PhysicsManager.h"
#include "CarController.h"
#include "CarFactory.h"

#include <imgui.h>
#include <fstream>
#include <iomanip>
#include <iostream>

GameScene::~GameScene() 
{
	Input::Release();
	PhysicsManager::Instance().ClearScene();
	m_networkManager.Release(); // ネットワークの解放
	SaveToJson();  // アプリが消える直前に現在の値を保存する
}

void GameScene::Init(ID3D11Device* device)
{
	m_pDevice = device;

	Input::Create();

	PhysicsManager::Instance().Init();

	physx::PxPhysics* physics = PhysicsManager::Instance().GetPhysics();
	physx::PxScene* scene = PhysicsManager::Instance().GetScene();

	if (physics && scene)
	{
		physx::PxMaterial* material = physics->createMaterial(0.5f, 0.5f, 0.5f);

		physx::PxPlane plane(0.0f, 1.0f, 0.0f, 0.0f);
		physx::PxRigidStatic* groundPlane = physx::PxCreatePlane(*physics, plane, *material);
		groundPlane->setActorFlag(physx::PxActorFlag::eVISUALIZATION, true);
		scene->addActor(*groundPlane);
	}

	m_camera = std::make_unique<Camera>(1280.0f, 720.0f);

	// スカイボックスの初期化
	m_pSkyBox = std::make_unique<SkyBox>();
	m_pSkyBox->Init(device);

	// テクスチャロード
	m_pSkyBox->LoadTexture(device, L"Asset/Texture/Sky.dds");

	// Jsonファイルを読み込む
	LoadFromJson();

	m_camera->GetDistance() = 400.0f;
	m_camera->GetHeight() = 120.0f;

	// マップマネージャーの初期化
	m_stageManager.Init(device, "Asset/Config/map.json");
	ModelFactory::Instance().GetType(m_pDevice, "#Plane");

	// スタート位置の取得
	DirectX::XMFLOAT3 startPos = { 0.0f, 1.0f, 0.0f };
	DirectX::XMFLOAT3 startRot = { 0.0f, 0.0f, 0.0f };
	m_stageManager.GetStartPosition(startPos, startRot);

	// JSONでロードされた前回の座標を上書きする
	m_allOffset.posX = startPos.x;
	m_allOffset.posY = startPos.y;
	m_allOffset.posZ = startPos.z;
	m_allOffset.rotY = startRot.y;

	// 車の生成
	m_carController = CarFactory::CreatePlayerCar(
		device,
		m_gameObjects,
		m_objectTransforms,
		&m_allOffset,
		&m_carActor
	);

	// ゲーム開始時の位置を「過去の座標」としてセットしておく
	m_carController->SetOldPos(startPos);

	// PhysXの座標もスタート地点に瞬間移動させる
	if (m_carActor)
	{
		physx::PxTransform pose = m_carActor->getGlobalPose();
		pose.p = physx::PxVec3(startPos.x, startPos.y, startPos.z);
		// クォータニオンを使ってY軸の回転をセット
		pose.q = physx::PxQuat(DirectX::XMConvertToRadians(startRot.y), physx::PxVec3(0.0f, 1.0f, 0.0f));
		m_carActor->setGlobalPose(pose);
	}

	// 行列の初期化
	m_world = DirectX::XMMatrixIdentity();

    // JSONから読み込んだ値をCameraに反映
    m_camera->GetEye()    = m_cameraEye;
    m_camera->GetTarget() = m_cameraTarget;

	// ==========================================
	// ネットワークの初期化（自動ポート振り分け）
	// ==========================================
	//m_myPort = 50000;
	//m_targetPort = 50001;
	//m_myClientId = 1; // 最初は自分を「プレイヤー1」とする

	// まず 50000番 で初期化（待ち受け）を試みる
	//if (!m_networkManager.Init(m_myPort))
	//{
	//	// 失敗した場合＝すでに1つ目のexeが50000番を使っている証拠！
	//	// ならば自分は「プレイヤー2」として、50001番で起動する
	//	m_myPort = 50001;
	//	m_targetPort = 50000;
	//	m_myClientId = 2;

	//	m_networkManager.Init(m_myPort);
	//	std::cout << "Starting as Player 2 (Port:" << m_myPort << ")" << std::endl;
	//}
	//else
	//{
	//	std::cout << "Starting as Player 1 (Port:" << m_myPort << ")" << std::endl;
	//}

	if (!m_networkManager.Init(0))
	{
		std::cout << "[Network Error] Failed to init network." << std::endl;
	}
	else
	{
		std::cout << "[Network] Client initialized." << std::endl;
		m_myClientId = (uint8_t)(GetCurrentProcessId() % 250 + 1);
		std::cout << "My Client ID: " << (int)m_myClientId << std::endl;
	}
}

void GameScene::Update()
{
	Input::Update();

	// PhysXのシミュレーション更新
	physx::PxScene* scene = PhysicsManager::Instance().GetScene();
	if (scene)
	{
		// PhysXの世界の時間を進める（1フレーム 1/60秒として計算）
		scene->simulate(1.0f / 60.0f);
		scene->fetchResults(true);

		// 描画用の「線」データを取得する=
		const physx::PxRenderBuffer& renderBuffer = scene->getRenderBuffer();

		// 線の本数と、データの中身
		physx::PxU32 lineCount = renderBuffer.getNbLines();
		const physx::PxDebugLine* lines = renderBuffer.getLines();

		for (physx::PxU32 i = 0; i < lineCount; i++)
		{
			// 座標を取り出す
			DirectX::XMFLOAT3 p0(lines[i].pos0.x, lines[i].pos0.y, lines[i].pos0.z);
			DirectX::XMFLOAT3 p1(lines[i].pos1.x, lines[i].pos1.y, lines[i].pos1.z);

			// PhysXの色データを、DirectXのRGBA(float4)に変換する
			physx::PxU32 color = lines[i].color0;
			float r = ((color >> 16) & 0xff) / 255.0f;
			float g = ((color >> 8) & 0xff) / 255.0f;
			float b = (color & 0xff) / 255.0f;
			DirectX::XMFLOAT4 col_float4(r, g, b, 1.0f);
		}

		// 物理演算された車の位置を、描画用の m_allOffset にコピーする
		if (m_carActor)
		{
			physx::PxTransform pose = m_carActor->getGlobalPose();

			// 今回は落下のテストなので、高さ(Y)だけを同期させる
			m_allOffset.posY = pose.p.y + 0.1f;
		}
	}

	if (m_carController)
	{
		// ダート判定
		DirectX::XMFLOAT3 carPos = { m_allOffset.posX, m_allOffset.posY, m_allOffset.posZ };
		bool isOnRoad = m_stageManager.IsOnRoad(carPos);
		// 判定結果を車に教えてから、Updateを回す
		m_carController->SetIsOnRoad(isOnRoad);

		// ラップ判定
		DirectX::XMFLOAT3 oldPos = m_carController->GetOldPos();
		bool isCrossing = m_stageManager.CheckGoalLineCrossing(oldPos, carPos);

		int closestIdx = m_stageManager.GetClosestPointIndex(carPos);
		int goalIdx = m_stageManager.GetGoalLineIndex();
		int maxIdx = m_stageManager.GetTotalPointsCount();

		// isCrossing を渡す
		m_carController->UpdateLap(isCrossing, closestIdx, goalIdx, maxIdx, 1.0f / 60.0f);

		// 今の座標を、次のフレームのために過去の座標として保存する
		m_carController->SetOldPos(carPos);

		m_carController->Update();

		// 毎フレーム自車の座標をパケットに詰めて送信する
		PacketCarUpdate myCarData = {};
		myCarData.type = PacketType::CarUpdate;
		myCarData.clientId = m_myClientId;// 自分のID

		// 座標と回転を詰め込む
		myCarData.posX = m_allOffset.posX;
		myCarData.posY = m_allOffset.posY;
		myCarData.posZ = m_allOffset.posZ;
		myCarData.rotX = m_allOffset.rotX;
		myCarData.rotY = m_allOffset.rotY;
		myCarData.rotZ = m_allOffset.rotZ;

		// デッドレコニング用に現在の速度をパケットに詰める
		myCarData.velX = m_carController->GetVelocityX();
		myCarData.velY = 0.0f; // 現在は上下のジャンプ速度がないので0
		myCarData.velZ = m_carController->GetVelocityZ();

		// アニメーション用のステアリング角度
		myCarData.steerAngle = m_carController->GetSteer();

		// フラグ
		myCarData.flags.isOnRoad = isOnRoad ? 1 : 0;
		// ※速度ベクトルなどは後日必要になったタイミングで追加します

		// 自分のPC(127.0.0.1)のポート50000番に向けて送信
		//m_networkManager.SendCarUpdate("127.0.0.1", m_targetPort, myCarData);
		m_networkManager.SendCarUpdate(SERVER_IP, SERVER_PORT, myCarData);

		// ネットワークからパケットを受信する
		std::vector<PacketCarUpdate> receivedPackets;
		m_networkManager.ReceivePackets(receivedPackets);

		// 届いたパケットの中身を確認する
		for (const auto& pkt : receivedPackets)
		{
			// ※テストのため、receivedPackets(ID:1)のパケットも他車として生成してしまいます。
			// マルチプレイ本番では if (pkt.clientId != 1) とします。
			if (pkt.clientId == myCarData.clientId)
			{
				continue; // これ以下の処理（他車の生成など）を行わずにスキップ
			}

			uint8_t id = pkt.clientId;

			// もし知らないIDのパケットが届いたら、動的に車を生成
			if (m_networkCars.find(id) == m_networkCars.end())
			{
				std::cout << "[Network] New player detected! Generating car for ID: " << (int)id << std::endl;

				auto newCar = std::make_unique<NetworkCar>();

				// マップの中にある構造体データをそのまま渡す
				auto& transforms = m_objectTransforms;

				newCar->Init(m_pDevice, id, m_allOffset.scale,
					transforms["Car"],
					transforms["Wheel_FL"], transforms["Wheel_FR"],
					transforms["Wheel_RL"], transforms["Wheel_RR"]);

				m_networkCars[id] = std::move(newCar);
			}

			// 受け取ったパケットの座標データで、他車の位置を更新！
			m_networkCars[id]->UpdateFromPacket(pkt);
		}
		for (auto& [id, car] : m_networkCars)
		{
			car->Update();
		}
	}

	// カメラの更新
	static float currentYawOffset = 0.0f;

	float totalRotY = m_allOffset.rotY + m_objectTransforms["Car"].rotY;
	float carYawRad = DirectX::XMConvertToRadians(totalRotY) + currentYawOffset;
	m_camera->Update(*m_gameObjects[0], carYawRad);

	// UI描画関数を呼び出す
	if (DrawDebugGUI()) return;

	m_view = m_camera->GetView();
	m_proj = m_camera->GetProj();

	// Map更新もワールド座標
	m_stageManager.Update();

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

	// ネットワークで繋がった他のプレイヤーの車を描画！
	for (auto& [id, car] : m_networkCars)
	{
		car->Draw(context, m_view, m_proj);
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

	if (!j.is_object()) return;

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

bool GameScene::DrawDebugGUI()
{
	if (m_carController)
	{
		ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver); // 左上に配置
		ImGui::SetNextWindowSize(ImVec2(250, 120), ImGuiCond_FirstUseEver);
		ImGui::Begin("RACE INFO", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize);

		// フォントサイズを大きく見せる工夫
		ImGui::SetWindowFontScale(1.5f);
		ImGui::TextColored(ImVec4(1, 1, 0, 1), "LAP: %d", m_carController->GetCurrentLap());
		ImGui::Text("TIME: %.2f", m_carController->GetCurrentLapTime());

		if (m_carController->GetBestLapTime() < 9000.0f) {
			ImGui::TextColored(ImVec4(0, 1, 1, 1), "BEST: %.2f", m_carController->GetBestLapTime());
		}
		else {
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
		if (scene)
		{
			// 車の現在座標を基準にする
			physx::PxVec3 origin(m_allOffset.posX, m_allOffset.posY + 100.0f, m_allOffset.posZ);
			physx::PxVec3 unitDir(0.0f, -1.0f, 0.0f); // 真下方向
			physx::PxReal maxDistance = 200.0f;       // 200m先まで届く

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
	if (ImGui::CollapsingHeader("Camera Control", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::DragFloat3("Camera Pos", &m_camera->GetEye().x, 1.0f);
		ImGui::DragFloat3("Camera Target", &m_camera->GetTarget().x, 1.0f);
		ImGui::DragFloat("Camera Distance", &m_camera->GetDistance(), 5.0f);
		ImGui::DragFloat("Camera Height", &m_camera->GetHeight(), 5.0f);

		float carYawRad = DirectX::XMConvertToRadians(m_allOffset.rotY);
		float carYawDeg = DirectX::XMConvertToDegrees(carYawRad);
		ImGui::Text("Camera Yaw (Deg): %.2f", carYawDeg);
	}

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

	//車のパラメーター調整UIを呼び出す
	if (m_carController)
	{
		m_carController->DrawDebugGUI();
	}

	if (ImGui::Button("Save Config"))
	{
		SaveToJson(); // 座標の保存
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

	if (changeToStageEditor)
	{
		SceneManager::Instance().ChangeScene(new StageEditorScene(), m_pDevice);
		return true; // シーンが変わったことを知らせる
	}

	// ==========================================
	// ネットワークパケット受信シミュレーター 
	// ==========================================
	ImGui::Begin("Network Simulator");
	static uint32_t lastReceivedSeq = 0;
	static int simulateSeq = 1;

	ImGui::Text("Latest Seq: %d", lastReceivedSeq);
	ImGui::InputInt("Incoming Packet Seq", &simulateSeq);

	// パケットを受信したフリをするボタン
	if (ImGui::Button("Simulate Receive"))
	{
		if (static_cast<uint32_t>(simulateSeq) > lastReceivedSeq) 
		{
			// 正常な最新パケットが届いた場合
			lastReceivedSeq = static_cast<uint32_t>(simulateSeq);			std::cout << "[Network] Success! Received NEW packet. (Seq: " << simulateSeq << ")\n";
		}
		else
		{
			// 過去のパケットが遅れて届いた場合
			std::cout << "[Network Warning] Dropped OLD packet! (Seq: " << simulateSeq << ")\n";
		}
		simulateSeq++; // 次のテスト用に自動で+1しておく
	}
	ImGui::End();

	return false;
}

void GameScene::ApplyTransform(const std::string& name, GameObject* obj)
{
	auto& local = m_objectTransforms[name];

	// アニメーション用の変数を準備
	float animRotX = 0.0f;
	float animRotY = 0.0f;

	// タイヤごとにアニメーションを割り当てる
	if (m_carController) {
		if (name == "Wheel_FL") { animRotX = -m_carController->GetFrontSpin(); animRotY = m_carController->GetSteer(); }
		if (name == "Wheel_FR") { animRotX = m_carController->GetFrontSpin(); animRotY = m_carController->GetSteer(); }
		if (name == "Wheel_RL") { animRotX = -m_carController->GetRearSpin(); }
		if (name == "Wheel_RR") { animRotX = m_carController->GetRearSpin(); }
	}

	// ホイール自身の行列
	DirectX::XMMATRIX mLocal =
		DirectX::XMMatrixScaling(local.scale, local.scale, local.scale) *
		DirectX::XMMatrixRotationRollPitchYaw(
			DirectX::XMConvertToRadians(local.rotX + animRotX), // アニメ追加
			DirectX::XMConvertToRadians(local.rotY + animRotY), // アニメ追加
			DirectX::XMConvertToRadians(local.rotZ)
		) *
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
	obj->SetRot(DirectX::XMConvertToRadians(local.rotX + m_allOffset.rotX + animRotX),
		DirectX::XMConvertToRadians(local.rotY + m_allOffset.rotY + animRotY),
		DirectX::XMConvertToRadians(local.rotZ + m_allOffset.rotZ));
}