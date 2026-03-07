#include "GameScene.h"
#include "ModelFactory.h"

void GameScene::Init(ID3D11Device* device)
{
	// メモリ上にモデルをロード
	m_pPlayerModel = ModelFactory::Instance().GetCreateModel(device, "Asset/Model/Gun.fbx");

	if (m_pPlayerModel == nullptr)
	{
		// 出力ウィンドウにエラーを出す
		OutputDebugStringA("！！！モデルの読み込みに失敗しています！！！\n");
	}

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
	// 各パラメータ（本来はメンバ変数にするのが望ましいです）
	static DirectX::XMFLOAT3 scale = { 0.1f, 0.1f, 0.1f };
	static DirectX::XMFLOAT3 pos = { 0.0f, 0.0f, 0.0f };
	static DirectX::XMFLOAT3 rot = { 0.0f, 0.0f, 0.0f };

	// 回転を少しずつ増やす
	rot.y += 0.01f;

	// 1. 各行列を作成
	DirectX::XMMATRIX mScale = DirectX::XMMatrixScaling(scale.x, scale.y, scale.z);

	// 回転は X, Y, Z の順番で合成（ピッチ・ヨー・ロール）
	DirectX::XMMATRIX mRot = DirectX::XMMatrixRotationRollPitchYaw(rot.x, rot.y, rot.z);

	DirectX::XMMATRIX mTrans = DirectX::XMMatrixTranslation(pos.x, pos.y, pos.z);

	// 2. 行列を合成 (重要: S * R * T の順番)
	m_world = mScale * mRot * mTrans;
}

void GameScene::Draw(ID3D11DeviceContext* context)
{
	if (m_pPlayerModel)
	{
		// 定数バッファに行列を転送
		m_pPlayerModel->UpdateConstantBuffer(context, m_world, m_view, m_proj);

		// モデルの描画
		m_pPlayerModel->Draw(context);
	}
}
