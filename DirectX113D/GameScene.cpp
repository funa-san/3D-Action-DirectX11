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

	MultiplayerManager::Instance().Init();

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
}