#include "CarController.h"
#include "Input.h"

#include <imgui.h>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <nlohmann/json.hpp>
using json = nlohmann::json;

void CarController::Init(physx::PxRigidDynamic* actor, TransformData* allOffset)
{
	m_carActor = actor;
	m_pAllOffset = allOffset;
	m_currentLap = 1;
	m_currentLapTime = 0.0f;
	m_passedHalfway = false;
	m_hasStartedRace = false;

	// 順位用変数の初期化
	m_currentPointIndex = 0;
	m_currentRank = 1;

	// 車が制せされたら、JSONからパラメータを読み込む
	LoadConfig();
}

void CarController::SetCarObjects(
	GameObject* car, TransformData* baseCar,
	GameObject* fl, TransformData* baseFL,
	GameObject* fr, TransformData* baseFR,
	GameObject* rl, TransformData* baseRL,
	GameObject* rr, TransformData* baseRR)
{
	m_carObj  = car;     m_baseCar = baseCar;
	m_wheelFL = fl;      m_baseFL  = baseFL;
	m_wheelFR = fr;      m_baseFR  = baseFR;
	m_wheelRL = rl;      m_baseRL  = baseRL;
	m_wheelRR = rr;      m_baseRR  = baseRR;
}

void CarController::Update(float dt)
{
	// 無敵時間（クールダウン）の更新
	UpdateInvincibleTimer();

	// 車の移動処理
	// 入力の取得 
	float accelInput = 0.0f;

	// キーボード入力（Wで前進(-1)、Sで後退(+1)）
	if (Input::GetKeyPress(VK_W)) accelInput -= 1.0f;
	if (Input::GetKeyPress(VK_S)) accelInput += 1.0f;

	// コントローラー入力（トリガー）
	float rt = Input::GetRightTrigger(); // アクセル
	float lt = Input::GetLeftTrigger();  // ブレーキ/バック
	if (rt > 0.1f) accelInput -= rt; // アクセルは前進方向（マイナス）へ
	if (lt > 0.1f) accelInput += lt; // ブレーキは後退方向（プラス）へ

	// 複数の入力が重なった場合でも最大値を -1.0 ～ 1.0 に収める
	accelInput = std::clamp(accelInput, -1.0f, 1.0f);

	float turnInput = 0.0f;

	// キーボード入力（Dで右折(-1)、Aで左折(+1)）
	if (Input::GetKeyPress(VK_D)) turnInput -= 1.0f;
	if (Input::GetKeyPress(VK_A)) turnInput += 1.0f;

	// コントローラー入力（左スティック）
	float stickX = Input::GetLeftAnalogStick().x;

	// デッドゾーンの設定
	if (std::abs(stickX) > 0.15f)
	{
		turnInput -= stickX;
	}

	// 最大値を -1.0 ～ 1.0 に収める
	turnInput = std::clamp(turnInput, -1.0f, 1.0f);

	// スペースキー または XBOXのAボタン でサイドブレーキ
	bool isHandbrake = Input::GetKeyPress(VK_SPACE) || Input::GetButtonPress(XINPUT_A);

	// 現在の車が「向いている方向(Forward)」と「右方向(Right)」のベクトルを計算
	float radY = DirectX::XMConvertToRadians(m_pAllOffset->rotY);
	float forwardX = sin(radY);
	float forwardZ = cos(radY);
	float rightX = cos(radY);
	float rightZ = -sin(radY);

	// アクセルによる加速
	m_velocityX += forwardX * accelInput * m_carAcceleration;
	m_velocityZ += forwardZ * accelInput * m_carAcceleration;

	// 現在の速度ベクトルを前方向のスピードと横方向の滑りに分解する
	float forwardSpeed = (m_velocityX * forwardX) + (m_velocityZ * forwardZ);
	float lateralSpeed = (m_velocityX * rightX) + (m_velocityZ * rightZ);

	// 摩擦の計算
	forwardSpeed *= 0.98f; // 空気抵抗など
	float lateralFriction = m_normalFriction; // 通常時

	// ダートにいるときのペナルティ
	if (!m_isOnRoad)
	{
		forwardSpeed *= 0.94f; // 毎フレーム強烈に減速する
		lateralFriction = 0.995f; // 氷の上のように制御不能になる
	}
	if (isHandbrake)
	{
		lateralFriction = m_handbrakeFriction; // サイドブレーキ時
	}
	else if (std::abs(lateralSpeed) > 5.0f)
	{
		lateralFriction = m_driftFriction; // 一度滑り出したら、ある程度滑り続ける
	}

	lateralSpeed *= lateralFriction; // 横滑りを減衰させる

	// ハンドル操作
	if (std::abs(forwardSpeed) > 0.5f) // スピードが出ている時だけ曲がれる
	{
		float turnPower = (forwardSpeed > 0.0f) ? 1.0f : -1.0f;
		float driftOversteer = (isHandbrake) ? m_driftOversteer : 1.0f; // ドリフト中は車体がスピンしやすくなる
		m_pAllOffset->rotY += turnInput * m_turnSpeed * turnPower * driftOversteer;
	}

	// 分解した速度を合成して、実際のXYZの速度ベクトルに戻す
	m_velocityX = (forwardSpeed * forwardX) + (lateralSpeed * rightX);
	m_velocityZ = (forwardSpeed * forwardZ) + (lateralSpeed * rightZ);

	// 最高速度の制限
	float currentSpeedSq = m_velocityX * m_velocityX + m_velocityZ * m_velocityZ;
	if (currentSpeedSq > m_carMaxSpeed * m_carMaxSpeed)
	{
		m_velocityX *= 0.95f;
		m_velocityZ *= 0.95f;
	}

	// 座標を更新
	m_pAllOffset->posX += m_velocityX;
	m_pAllOffset->posZ += m_velocityZ;

	if (m_carActor)
	{
		physx::PxTransform pose = m_carActor->getGlobalPose();
		pose.p.x = m_pAllOffset->posX;
		pose.p.z = m_pAllOffset->posZ;
		pose.q = physx::PxQuat(DirectX::XMConvertToRadians(m_pAllOffset->rotY), physx::PxVec3(0.0f, 1.0f, 0.0f));
		m_carActor->setGlobalPose(pose);
	}

	// タイヤのビジュアル・アニメーション

	// ステアリング角度
	float targetSteerAngle = turnInput * -30.0f;
	m_steerAngle += (targetSteerAngle - m_steerAngle) * 0.2f;

	// 前輪の回転
	m_frontSpinAngle += forwardSpeed * 1.0f;
	if (m_frontSpinAngle > 360.0f) m_frontSpinAngle -= 360.0f;
	if (m_frontSpinAngle < 0.0f) m_frontSpinAngle += 360.0f;

	// 後輪の回転（サイドブレーキ中は停止）
	if (!isHandbrake) {
		m_rearSpinAngle += forwardSpeed * 1.0f;
		if (m_rearSpinAngle > 360.0f) m_rearSpinAngle -= 360.0f;
		if (m_rearSpinAngle < 0.0f) m_rearSpinAngle += 360.0f;
	}

	ApplyTransform(m_carObj, m_baseCar, 0.0f, 0.0f);
	ApplyTransform(m_wheelFL, m_baseFL, -m_frontSpinAngle, m_steerAngle);
	ApplyTransform(m_wheelFR, m_baseFR, m_frontSpinAngle, m_steerAngle);
	ApplyTransform(m_wheelRL, m_baseRL, -m_rearSpinAngle, 0.0f);
	ApplyTransform(m_wheelRR, m_baseRR, m_rearSpinAngle, 0.0f);
}

void CarController::UpdateLap(bool isCrossingGoal, int currentIndex, int goalIndex, int maxIndex, float deltaTime) 
{
	if (maxIndex < 2) return;

	m_currentLapTime += deltaTime; // タイムを進める

	// コースのちょうど反対側の番号を計算
	int halfIndex = (goalIndex + (maxIndex / 2)) % maxIndex;

	// 中間地点の近くを通過したら、フラグを立てる
	int distToHalf = std::abs(currentIndex - halfIndex);
	if (distToHalf < 10 || distToHalf > maxIndex - 10)
	{
		m_passedHalfway = true;
	}

	// 曖昧なインデックス距離ではなくゴールラインを跨いだ瞬間にラップを加算
	if (isCrossingGoal)
	{
		if (!m_hasStartedRace)
		{
			// 最初のスタートライン通過時：タイム計測を開始する
			m_currentLapTime = 0.0f;
			m_hasStartedRace = true;
			// 最初の通過なので、ラップ数は増やさない
		}
		else if (m_passedHalfway)
		{
			// 正規の周回完了
			m_currentLap++;
			if (m_currentLapTime < m_bestLapTime) m_bestLapTime = m_currentLapTime;
			m_currentLapTime = 0.0f;
			m_passedHalfway = false; // 次の周回のためにリセット
		}
	}
}

DirectX::XMFLOAT3 CarController::GetFrontBumperPos() const
{
	if (!m_pAllOffset) return { 0.0f, 0.0f, 0.0f };

	// 車の向いている方向（ラジアン）
	float radY = DirectX::XMConvertToRadians(m_pAllOffset->rotY);

	// 車の前方向ベクトル
	float forwardX = std::sin(radY);
	float forwardZ = std::cos(radY);

	// 車の中心から先端（フロントバンパー）までの距離
	// ※ 140.0f（当たり判定のOBBの縦幅の半分）など、モデルのサイズに合わせて調整してください
	float bumperOffset = 70.0f;

	DirectX::XMFLOAT3 bumperPos;
	bumperPos.x = m_pAllOffset->posX + (forwardX * bumperOffset);
	bumperPos.y = m_pAllOffset->posY;
	bumperPos.z = m_pAllOffset->posZ + (forwardZ * bumperOffset);

	return bumperPos;
}

std::array<DirectX::XMFLOAT3, 4> CarController::GetCarCorners() const
{
	// ゼロ初期化された4つの要素を持つ配列をスタックに確保
	std::array<DirectX::XMFLOAT3, 4> corners{};
	if (!m_pAllOffset) return corners;

	float radY = DirectX::XMConvertToRadians(m_pAllOffset->rotY);

	// 車の向いている方向
	float s, c;
	DirectX::XMScalarSinCos(&s, &c, radY);

	// 車の前方向・右方向ベクトル
	float forwardX = s;
	float forwardZ = c;
	float rightX = c;
	float rightZ = -s;

	float cx = m_pAllOffset->posX;
	float cy = m_pAllOffset->posY;
	float cz = m_pAllOffset->posZ;

	// 車の中心から各端までの距離
	float fl = forwardX * CAR_HALF_LENGTH;
	float fz = forwardZ * CAR_HALF_LENGTH;
	float rl = rightX * CAR_HALF_WIDTH;
	float rz = rightZ * CAR_HALF_WIDTH;

	corners[0] = { cx + fl - rl, cy, cz + fz - rz }; // 左前
	corners[1] = { cx + fl + rl, cy, cz + fz + rz }; // 右前
	corners[2] = { cx - fl - rl, cy, cz - fz - rz }; // 左後
	corners[3] = { cx - fl + rl, cy, cz - fz + rz }; // 右後

	return corners;
}

// 行列合成関数
void CarController::ApplyTransform(GameObject* obj, TransformData* local, float animRotX, float animRotY)
{
	if (!obj || !local) return;

	// ホイール自身の行列
	DirectX::XMMATRIX mLocal =
		DirectX::XMMatrixScaling(local->scale, local->scale, local->scale) *
		DirectX::XMMatrixRotationRollPitchYaw(
			DirectX::XMConvertToRadians(local->rotX + animRotX),
			DirectX::XMConvertToRadians(local->rotY + animRotY),
			DirectX::XMConvertToRadians(local->rotZ)
		) *
		DirectX::XMMatrixTranslation(local->posX, local->posY, local->posZ);

	// 車体全体の行列
	DirectX::XMMATRIX mAll =
		DirectX::XMMatrixScaling(m_pAllOffset->scale, m_pAllOffset->scale, m_pAllOffset->scale) *
		DirectX::XMMatrixRotationRollPitchYaw(
			DirectX::XMConvertToRadians(m_pAllOffset->rotX),
			DirectX::XMConvertToRadians(m_pAllOffset->rotY),
			DirectX::XMConvertToRadians(m_pAllOffset->rotZ)
		) *
		DirectX::XMMatrixTranslation(m_pAllOffset->posX, m_pAllOffset->posY, m_pAllOffset->posZ);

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
	obj->SetRot(DirectX::XMConvertToRadians(local->rotX + m_pAllOffset->rotX + animRotX),
		DirectX::XMConvertToRadians(local->rotY + m_pAllOffset->rotY + animRotY),
		DirectX::XMConvertToRadians(local->rotZ + m_pAllOffset->rotZ));
}

void CarController::DrawDebugGUI()
{
	if (ImGui::CollapsingHeader("Car Physics (Speed & Drift)", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::DragFloat("Acceleration", &m_carAcceleration, 0.01f);
		ImGui::DragFloat("Max Speed", &m_carMaxSpeed, 0.5f);
		ImGui::DragFloat("Turn Speed (Base)", &m_turnSpeed, 0.1f);

		ImGui::Separator();
		ImGui::Text("Drift & Friction Settings");

		// 0.0f(完全に止まる) ～ 1.0f(氷の上のように滑る) の範囲でスライダー化
		ImGui::SliderFloat("Normal Grip", &m_normalFriction, 0.0f, 1.0f);
		ImGui::SliderFloat("Drift Slide", &m_driftFriction, 0.0f, 1.0f);
		ImGui::SliderFloat("Handbrake Slide", &m_handbrakeFriction, 0.0f, 1.0f);
		ImGui::DragFloat("Drift Turn Multiplier", &m_driftOversteer, 0.1f);
	}
}

void CarController::SaveConfig()
{
	json j;
	j["acceleration"] = m_carAcceleration;
	j["max_speed"] = m_carMaxSpeed;
	j["turn_speed"] = m_turnSpeed;
	j["normal_friction"] = m_normalFriction;
	j["drift_friction"] = m_driftFriction;
	j["handbrake_friction"] = m_handbrakeFriction;
	j["drift_oversteer"] = m_driftOversteer;

	std::ofstream file("Asset/Config/car_physics.json");
	if (file.is_open()) file << std::setw(4) << j << std::endl;
}

void CarController::LoadConfig()
{
	std::ifstream file("Asset/Config/car_physics.json");
	if (!file.is_open()) return;

	json j;
	try {
		file >> j;
	}
	catch (...) {
		return;
	}

	if (!j.is_object()) return;

	// 保存されたデータがあれば上書きする
	if (j.contains("acceleration"))       m_carAcceleration = j["acceleration"];
	if (j.contains("max_speed"))          m_carMaxSpeed = j["max_speed"];
	if (j.contains("turn_speed"))         m_turnSpeed = j["turn_speed"];
	if (j.contains("normal_friction"))    m_normalFriction = j["normal_friction"];
	if (j.contains("drift_friction"))     m_driftFriction = j["drift_friction"];
	if (j.contains("handbrake_friction")) m_handbrakeFriction = j["handbrake_friction"];
	if (j.contains("drift_oversteer"))    m_driftOversteer = j["drift_oversteer"];
}