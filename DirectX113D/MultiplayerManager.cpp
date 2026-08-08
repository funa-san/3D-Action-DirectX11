#include "MultiplayerManager.h"
#include "CollisionDetector.h"
#include "CarController.h"
#include <iostream>
#include <imgui.h>

MultiplayerManager::~MultiplayerManager()
{
    Release();
}

void MultiplayerManager::Release()
{
    m_networkManager.Release();
}

void MultiplayerManager::Init()
{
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

void MultiplayerManager::Update(ID3D11Device* device, CarController* localCar, const TransformData& localOffset, std::map<std::string, TransformData>& baseTransforms, bool isOnRoad)
{
    if (!localCar) return;

    // オフラインモードなら、以降の通信処理（送信・受信・他車更新）を一切行わずスキップする
    if (!m_isOnlineMode) return;

    if (m_hitCooldown > 0) m_hitCooldown--;

    // 毎フレーム自車の座標をパケットに詰めて送信する
    PacketCarUpdate myCarData = {};
    myCarData.header.type = PacketType::CarUpdate;
    myCarData.header.clientId = m_myClientId;

    myCarData.posX = localOffset.posX;
    myCarData.posY = localOffset.posY;
    myCarData.posZ = localOffset.posZ;
    myCarData.rotX = localOffset.rotX;
    myCarData.rotY = localOffset.rotY;
    myCarData.rotZ = localOffset.rotZ;

    myCarData.velX = localCar->GetVelocityX();
    myCarData.velY = 0.0f;
    myCarData.velZ = localCar->GetVelocityZ();
    myCarData.steerAngle = localCar->GetSteer();
    myCarData.flags.isOnRoad = isOnRoad ? 1 : 0;

    m_networkManager.SendPacket(SERVER_IP, SERVER_PORT, myCarData);

    // ネットワークからパケットを受信する
    std::vector<PacketCarUpdate> receivedPackets;
    std::vector<PacketHitEvent> receivedHitEvents;
    std::vector<PacketReady> receivedReadyEvents;
    m_networkManager.ReceivePackets(receivedPackets, receivedHitEvents, receivedReadyEvents);

    // 届いたヒットイベントを処理して、自車を弾き飛ばす
    for (const auto& hit : receivedHitEvents)
    {
        if (hit.targetId == m_myClientId)
        {
            localCar->AddKnockback(hit.knockbackX, hit.knockbackZ);
        }
    }

    // 届いたパケットの中身を確認する
    for (const auto& pkt : receivedPackets)
    {
        if (pkt.header.clientId == m_myClientId) continue;

        uint8_t id = pkt.header.clientId;
        if (m_networkCars.find(id) == m_networkCars.end())
        {
            std::cout << "[Network] New player detected! Generating car for ID: " << (int)id << std::endl;
            auto newCar = std::make_unique<NetworkCar>();

            newCar->Init(device, id, localOffset.scale,
                baseTransforms["Car"],
                baseTransforms["Wheel_FL"], baseTransforms["Wheel_FR"],
                baseTransforms["Wheel_RL"], baseTransforms["Wheel_RR"]);

            m_networkCars[id] = std::move(newCar);
        }
        m_networkCars[id]->UpdateFromPacket(pkt);
    }

    for (auto& [id, carPtr] : m_networkCars)
    {
        NetworkCar* car = carPtr.get();
        car->Update();

        // OBBの作成と当たり判定
        OBB2D myCarOBB = CollisionDetector::CreateOBB2D(localOffset.posX, localOffset.posZ, localOffset.rotY, 70.0f, 140.0f);
        OBB2D otherCarOBB = CollisionDetector::CreateOBB2D(car->GetPosX(), car->GetPosZ(), car->GetRotY(), 90.0f, 160.0f);

        if (!CollisionDetector::CheckOBBCollision(myCarOBB, otherCarOBB)) continue;

        float dx = myCarOBB.center.x - otherCarOBB.center.x;
        float dz = myCarOBB.center.y - otherCarOBB.center.y;
        float dist = std::sqrt(dx * dx + dz * dz);
        if (dist <= 0.001f) continue;

        float normalX = dx / dist;
        float normalZ = dz / dist;

        float relVelX = localCar->GetVelocityX() - car->GetVelX();
        float relVelZ = localCar->GetVelocityZ() - car->GetVelZ();
        float impactSpeed = -(relVelX * normalX + relVelZ * normalZ);

        if (m_hitCooldown <= 0 && impactSpeed > 0.0f)
        {
            float impulse = impactSpeed * 1.2f;
            float knockbackX = normalX * impulse;
            float knockbackZ = normalZ * impulse;

            localCar->AddKnockback(knockbackX, knockbackZ);
            car->AddKnockback(-knockbackX, -knockbackZ);

            PacketHitEvent hitEvent = {};
            hitEvent.header.type = PacketType::HitEvent;
            hitEvent.targetId = car->GetClientId();
            hitEvent.knockbackX = -knockbackX;
            hitEvent.knockbackZ = -knockbackZ;
            m_networkManager.SendPacket(SERVER_IP, SERVER_PORT, hitEvent);

            m_hitCooldown = 15;
        }

        // めり込みの強制解消
        float separationSpeed = 6.0f;
        car->ShiftPosition(-normalX * separationSpeed, -normalZ * separationSpeed);
        localCar->ShiftPosition(normalX * separationSpeed, normalZ * separationSpeed);
    }
}

void MultiplayerManager::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj)
{
    // ネットワークで繋がった他のプレイヤーの車を描画
    for (auto& [id, car] : m_networkCars)
    {
        car->Draw(context, view, proj);
    }
}

void MultiplayerManager::DrawDebugGUI()
{
    // ネットワークパケット受信シミュレーター 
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
}

// ========================================================
// ロビー＆マッチング関連の処理
// ========================================================

void MultiplayerManager::SendReadySignal()
{
    if (!m_isOnlineMode) return;

    // 自分をReadyリストに追加
    m_readyPlayers.insert(m_myClientId);

    // パケットを作って相手に送信する
    PacketReady readyPacket = {};
    readyPacket.header.type = PacketType::Ready;
    readyPacket.header.clientId = m_myClientId;

    readyPacket.isStart = 0; // 待機中を送る

    m_networkManager.SendPacket(SERVER_IP, SERVER_PORT, readyPacket);
    //std::cout << "[Lobby] Sent Ready Signal!" << std::endl;
}

void MultiplayerManager::UpdateLobby()
{
    // ソロプレイ（オフライン）なら通信待ちをする必要はない
    if (!m_isOnlineMode) return;

    std::vector<PacketCarUpdate> receivedPackets;
    std::vector<PacketHitEvent> receivedHitEvents;
    std::vector<PacketReady> receivedReadyEvents;

    // パケットを受信
    m_networkManager.ReceivePackets(receivedPackets, receivedHitEvents, receivedReadyEvents);

    // 相手からのReadyパケットが届いているか確認する
    for (const auto& pkt : receivedReadyEvents)
    {
        // 届いた人のIDをリストに登録していく（N人対応）
        m_readyPlayers.insert(pkt.header.clientId);

		// ゲーム開始の合図が届いたら、フラグを立てる
        if (pkt.isStart == 1)
        {
            m_isGameStarted = true;
        }
    }
}

bool MultiplayerManager::IsAllReady() const
{
    // オフラインモードなら、待つ相手がいないので常に「揃っている」と判定
    if (!m_isOnlineMode) return true;

    // 目標人数に達したらスタート
    return (m_readyPlayers.size() >= m_targetPlayerCount);
}

void MultiplayerManager::ResetLobbyState()
{
    m_readyPlayers.clear(); // リストを空にする
    m_isGameStarted = false; // ゲーム終了時に開始フラグも元に戻す
}

void MultiplayerManager::SendGameStartSignal()
{
    if (!m_isOnlineMode) return;

    m_isGameStarted = true; // 自分自身を開始状態にする

    PacketReady startPacket = {};
    startPacket.header.type = PacketType::Ready;
    startPacket.header.clientId = m_myClientId;

    // 強制スタートの合図を相手に送る
    startPacket.isStart = 1;

    m_networkManager.SendPacket(SERVER_IP, SERVER_PORT, startPacket);
}