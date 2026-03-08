#include "GameScene.h"
#include "ModelFactory.h"
#include <imgui.h>


void GameScene::Init(ID3D11Device* device)
{
	// メモリ上にモデルをロード
	ModelType* charaType = ModelFactory::Instance().GetType(device, "Asset/Model/Idle.fbx");

	if (charaType)
	{
		m_pPlayerModel = charaType->GetModelData();
	}

	auto playerObj = std::make_unique<GameObject>(charaType);
	playerObj->SetPos(0.0f, 0.0f, 0.0f);
	playerObj->SetScale(1.0f, 1.0f, 1.0f); // モデルが大きすぎる/小さすぎる場合はここを調整
	m_gameObjects.push_back(std::move(playerObj));

	// 行列の初期化
	m_world = DirectX::XMMatrixIdentity();
	// カメラ
	m_view = DirectX::XMMatrixLookAtLH(
		DirectX::XMVectorSet(0.0f, 10.0f, -500.0f, 0.0f),
		DirectX::XMVectorSet(0.0f, 0.0f, 0.0f, 0.0f),
		DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f)
	);
	m_proj = DirectX::XMMatrixPerspectiveFovLH(DirectX::XMConvertToRadians(45.0f), 1280.0f / 720.0f, 0.1f, 1000.0f);
}

void GameScene::Update()
{
	// ImGuiのウィンドウとスライダーを作成
	ImGui::Begin("Object Control");

	// X, Y, Z の回転角を保持する変数
	static float rotX = 0.0f;
	static float rotY = 0.0f;
	static float rotZ = 0.0f;

	ImGui::SliderFloat("Rotation X", &rotX, 0.0f, 360.0f);
	ImGui::SliderFloat("Rotation Y", &rotY, 0.0f, 360.0f);
	ImGui::SliderFloat("Rotation Z", &rotZ, 0.0f, 360.0f);

	ImGui::End();

	// 度数法からラジアンに変換してオブジェクトに適用
	float radX = DirectX::XMConvertToRadians(rotX);
	float radY = DirectX::XMConvertToRadians(rotY);
	float radZ = DirectX::XMConvertToRadians(rotZ);

	for (auto& obj : m_gameObjects)
	{
		// 直接角度をセットする
		obj->SetRot(radX, radY, radZ);

		// オブジェクト内部の状態更新
		obj->Update();
	}
}

void GameScene::Draw(ID3D11DeviceContext* context)
{
	for (auto& obj : m_gameObjects)
	{
		obj->Draw(context, m_view, m_proj);
	}
}
