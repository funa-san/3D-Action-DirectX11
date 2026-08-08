#include "GameScene.h"
#include "TimeManager.h"
#include "GameConfig.h"
#include "NetworkManager.h"
#include "SceneManager.h"
#include "ModelFactory.h"
#include "Input.h"
#include "StageEditorScene.h"
#include "PhysicsManager.h"
#include "CarController.h"
#include "CarFactory.h"
#include "CollisionDetector.h"
#include "CarVisualComponent.h"
#include "SpriteManager.h"

#include <imgui.h>
#include <fstream>
#include <iomanip>
#include <iostream>

GameScene::~GameScene() 
{
	Input::Release();
	PhysicsManager::Instance().ClearScene();
	// アプリが消える直前に現在の値を保存する
	GameConfig::SaveTransformConfig(m_savePath, m_cameraComp, m_allOffset, m_objectTransforms);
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

	// スカイボックスの初期化
	m_pSkyBox = std::make_unique<SkyBox>();
	m_pSkyBox->Init(device);

	// テクスチャロード
	m_pSkyBox->LoadTexture(device, L"Asset/Texture/Sky.dds");

	// Jsonファイルを読み込む
	GameConfig::LoadTransformConfig(m_savePath, m_cameraEye, m_cameraTarget, m_cameraDistance, m_cameraHeight, m_allOffset, m_objectTransforms);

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

	// 車の見た目を管理するコンポーネント
	auto visualComp = m_gameObjects[0]->AddComponent<CarVisualComponent>();
	visualComp->SetupVisuals(&m_allOffset, &m_objectTransforms, m_carController);

	// GameObjectsに格納されている各パーツを登録
	visualComp->AddTarget("Car", m_gameObjects[0].get());
	if (m_gameObjects.size() > 1) visualComp->AddTarget("Wheel_FL", m_gameObjects[1].get());
	if (m_gameObjects.size() > 2) visualComp->AddTarget("Wheel_FR", m_gameObjects[2].get());
	if (m_gameObjects.size() > 3) visualComp->AddTarget("Wheel_RL", m_gameObjects[3].get());
	if (m_gameObjects.size() > 4) visualComp->AddTarget("Wheel_RR", m_gameObjects[4].get());

	// カメラの生成と初期化
	m_cameraObject = std::make_unique<GameObject>();
	m_cameraComp = m_cameraObject->AddComponent<CameraComponent>();
	m_cameraComp->InitCamera(1280.0f, 720.0f);
	m_cameraComp->GetDistance() = m_cameraDistance;
	m_cameraComp->GetHeight() = m_cameraHeight;

	// カメラに追従ターゲットをセット（自車のモデルのポインタ、ベース回転、ローカル回転）
	m_cameraComp->SetFollowTarget(m_gameObjects[0].get(), &m_allOffset.rotY, &m_objectTransforms["Car"].rotY);

	// JSONから読み込んだ値をCameraに反映
	m_cameraComp->GetEye() = m_cameraEye;
	m_cameraComp->GetTarget() = m_cameraTarget;

    // UIの初期化（スピードメーター）
	float scale = 0.3f;       // サイズ（0.5f から 0.3f に小さくしました）
	float startX = 1000.0f;    // 最初の数字（百の位）のX座標（右に寄せました）
	float startY = 300.0f;     // Y座標（少し下に下げました）
	float spacing = 70.0f;      // 数字同士の間隔（ここを大きくすると間隔が広がります）

	for (int i = 0; i < 3; ++i)
	{
		m_speedDigits[i] = std::make_unique<Sprite2D>();
		m_speedDigits[i]->Load(m_pDevice, "Asset/Texture/Speedometer1.png");

		// 上で設定した変数を使って、サイズと位置を適用する
		m_speedDigits[i]->SetScale(scale, scale);
		m_speedDigits[i]->SetPos(startX + (i * spacing), startY);
	}

	// UIマネージャーに監視対象のポインタを渡す
	m_debugUIManager.Init(
		m_pDevice,
		m_carController,
		m_cameraComp,
		&m_allOffset,
		&m_objectTransforms,
		m_savePath,
		&MultiplayerManager::Instance()
	);

	// レース管理マネージャーの初期化
	m_raceManager.Init(&m_stageManager, m_carController, &m_allOffset);

	TimeManager::Instance().Init();
}

void GameScene::Update()
{
	Input::Update();

	// 毎フレーム時計を進める
	TimeManager::Instance().Update();
	float dt = TimeManager::Instance().GetDeltaTime();

	// PhysXのシミュレーション更新
	physx::PxScene* scene = PhysicsManager::Instance().GetScene();
	if (scene)
	{
		// 動的に計算されたdtを渡す
		scene->simulate(dt);
		scene->fetchResults(true);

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
		// レースの判定
		m_raceManager.Update();

		// 自車の物理挙動・入力処理の更新
		m_carController->Update();

		// m_raceManager から道の上にいるか取得して通信へ渡す
		bool isOnRoad = m_raceManager.GetIsOnRoad();
		MultiplayerManager::Instance().Update(m_pDevice, m_carController.get(), m_allOffset, m_objectTransforms, isOnRoad);

		// Sprite2DによるスピードメーターのUV更新 ▼
		float vx = m_carController->GetVelocityX();
		float vz = m_carController->GetVelocityZ();
		float speedMagnitude = std::sqrt(vx * vx + vz * vz);

		// 空気抵抗をシミュレートする
		float maxSpeed = 220.0f;           // 最高速度を220km/hに設定
		float accelerationCurve = 0.04f;   // 上がりの緩やかさ

		// std::exp を使うことで、最初はグンと上がり、220に近づくほどジワジワ上がるようになります
		int speedKmH = static_cast<int>(maxSpeed * (1.0f - std::exp(-speedMagnitude * accelerationCurve)));

		// 安全のためのカンスト処理（絶対に220を超えないようにする）
		if (speedKmH > 220) speedKmH = 220;
		if (speedKmH < 0) speedKmH = 0;

		int digits[3];
		digits[0] = (speedKmH / 100) % 10; // 百の位
		digits[1] = (speedKmH / 10) % 10; // 十の位
		digits[2] = speedKmH % 10; // 一の位

		for (int i = 0; i < 3; ++i)
		{
			if (!m_speedDigits[i]) continue;

			// ▼ 修正：透明にする処理（ゼロサプレス）を完全に消し、常に不透明(1.0f)で描画する ▼
			m_speedDigits[i]->SetColor(1.0f, 1.0f, 1.0f, 1.0f);

			// 1列に並んだ画像(Speedometer1.png)用のUV切り取り
			int uvIndex = (digits[i] == 0) ? 9 : (digits[i] - 1);
			m_speedDigits[i]->SetUVRect(uvIndex * 0.1f, 0.0f, 0.1f, 1.0f);
		}
	}

	// カメラオブジェクトの更新
	m_cameraObject->Update();

#ifdef _DEBUG
	// DebugビルドのときだけUI描画＆エディタへの遷移判定を行う
	if (m_debugUIManager.Draw()) return;
#endif

	m_view = m_cameraComp->GetView();
	m_proj = m_cameraComp->GetProj();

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

	MultiplayerManager::Instance().Draw(context, m_view, m_proj);

	SpriteManager::Instance().Begin();

	for (int i = 0; i < 3; ++i)
	{
		if (m_speedDigits[i])
		{
			m_speedDigits[i]->Draw();
		}
	}

	SpriteManager::Instance().End();
}