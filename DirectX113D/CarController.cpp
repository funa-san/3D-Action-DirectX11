#include "CarController.h"
#include "Input.h"

#include <imgui.h>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <nlohmann/json.hpp>

void CarController::Init(physx::PxRigidDynamic* actor, TransformData* allOffset)
{
	m_carActor = actor;
	m_pAllOffset = allOffset;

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

void CarController::Update()
{
	// 車の移動処理
	// 入力の取得 
	float accelInput = 0.0f;
	if (Input::GetKeyPress(VK_W)) accelInput = -1.0f;
	if (Input::GetKeyPress(VK_S)) accelInput = 1.0f;

	float turnInput = 0.0f;
	if (Input::GetKeyPress(VK_D)) turnInput = -1.0f;
	if (Input::GetKeyPress(VK_A)) turnInput = 1.0f;

	// スペースキーでサイドブレーキz
	bool isHandbrake = Input::GetKeyPress(VK_SPACE);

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
	else if (abs(lateralSpeed) > 5.0f)
	{
		lateralFriction = m_driftFriction; // 一度滑り出したら、ある程度滑り続ける
	}

	lateralSpeed *= lateralFriction; // 横滑りを減衰させる
	if (isHandbrake)
	{
		lateralFriction = m_handbrakeFriction; // サイドブレーキ時
	}
	else if (abs(lateralSpeed) > 5.0f)
	{
		lateralFriction = m_driftFriction; // 一度滑り出したら、ある程度滑り続ける
	}
	lateralSpeed *= lateralFriction; // 横滑りを減衰させる

	// ハンドル操作
	if (abs(forwardSpeed) > 0.5f) // スピードが出ている時だけ曲がれる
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
		float ratio = m_carMaxSpeed / sqrt(currentSpeedSq);
		m_velocityX *= ratio;
		m_velocityZ *= ratio;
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

	// コースのちょうど反対側（中間地点）の番号を計算
	int halfIndex = (goalIndex + (maxIndex / 2)) % maxIndex;

	// 中間地点の近くを通過したら、フラグを立てる
	int distToHalf = std::abs(currentIndex - halfIndex);
	if (distToHalf < 10 || distToHalf > maxIndex - 10)
	{
		m_passedHalfway = true;
	}

	// 曖昧なインデックス距離ではなく、ゴールラインを「跨いだ瞬間」にラップを加算！
	if (m_passedHalfway && isCrossingGoal)
	{
		m_currentLap++;
		if (m_currentLapTime < m_bestLapTime) m_bestLapTime = m_currentLapTime;
		m_currentLapTime = 0.0f;
		m_passedHalfway = false;
	}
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