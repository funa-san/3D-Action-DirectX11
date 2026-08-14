#include "MultiplayerManager.h"
#include "CollisionDetector.h"
#include "CarController.h"
#include "TimeManager.h"

#include <iostream>
#include <imgui.h>

MultiplayerManager::~MultiplayerManager()
{
    Release();
}

void MultiplayerManager::Release()
{
    m_udpManager.Release();
    m_tcpManager.Disconnect();
}

void MultiplayerManager::Init()
{
    if (!m_udpManager.Init(0))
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

void MultiplayerManager::SyncGameState(ID3D11Device* device, const TransformData& localOffset, float velX, float velZ, float steerAngle, bool isOnRoad, const CarPartsTransforms& baseTransforms)
{
    if (!m_isOnlineMode) return;

    // 自車の状態をパケットに詰めて送信
    PacketCarUpdate myCarData = {};
    myCarData.header.type = PacketType::CarUpdate;
    myCarData.header.clientId = m_myClientId;
    myCarData.header.packetSize = sizeof(PacketCarUpdate);

    myCarData.posX = localOffset.posX;
    myCarData.posY = localOffset.posY;
    myCarData.posZ = localOffset.posZ;
    myCarData.rotX = localOffset.rotX;
    myCarData.rotY = localOffset.rotY;
    myCarData.rotZ = localOffset.rotZ;

    myCarData.velX = velX;
    myCarData.velY = 0.0f;
    myCarData.velZ = velZ;
    myCarData.steerAngle = steerAngle;
    myCarData.flags.isOnRoad = isOnRoad ? 1 : 0;

    m_udpManager.SendPacket(SERVER_IP, SERVER_PORT, myCarData);

    // ネットワークからパケットを受信
    std::vector<PacketCarUpdate> receivedPackets;
    std::vector<PacketHitEvent> receivedHitEvents;
    m_udpManager.ReceivePackets(receivedPackets, receivedHitEvents);

    // 自分宛てのヒットイベントは、後でGameSceneに渡すために貯めておく
    for (const auto& hit : receivedHitEvents)
    {
        if (hit.targetId == m_myClientId)
        {
            m_recentHitEvents.push_back(hit);
        }
    }

    // 他車の座標更新と生成
    for (const auto& pkt : receivedPackets)
    {
        uint8_t id = pkt.header.clientId;
        if (id == m_myClientId) continue; // 自分は無視

        if (m_networkCars.find(id) == m_networkCars.end())
        {
            std::cout << "[Network] New player detected! Generating car for ID: " << (int)id << std::endl;
            auto newCar = std::make_unique<NetworkCar>();

            newCar->Init(device, id, localOffset.scale,
                baseTransforms.body,
                baseTransforms.wheelFL, baseTransforms.wheelFR,
                baseTransforms.wheelRL, baseTransforms.wheelRR);

            m_networkCars[id] = std::move(newCar);
        }
        m_networkCars[id]->UpdateFromPacket(pkt);
    }

    float dt = TimeManager::Instance().GetDeltaTime();

    for (auto& [id, carPtr] : m_networkCars)
    {
        // NetworkCarのUpdateにだけ dt を渡す
        carPtr->Update(dt);
    }
}

void MultiplayerManager::SendHitEvent(uint8_t targetId, float knockbackX, float knockbackZ)
{
    if (!m_isOnlineMode) return;

    PacketHitEvent hitEvent = {};
    hitEvent.header.type = PacketType::HitEvent;
    hitEvent.header.clientId = m_myClientId;
    hitEvent.header.packetSize = sizeof(PacketHitEvent);
    hitEvent.targetId = targetId;
    hitEvent.knockbackX = knockbackX;
    hitEvent.knockbackZ = knockbackZ;

    m_udpManager.SendPacket(SERVER_IP, SERVER_PORT, hitEvent);
}

std::vector<PacketHitEvent> MultiplayerManager::GetAndClearHitEvents()
{
    std::vector<PacketHitEvent> events = m_recentHitEvents;
    m_recentHitEvents.clear(); // 取得したら空にする
    return events;
}

void MultiplayerManager::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj)
{
    for (auto& [id, car] : m_networkCars)
    {
        car->Draw(context, view, proj);
    }
}

void MultiplayerManager::DrawDebugGUI()
{
    ImGui::Begin("Network Simulator");
    static uint32_t lastReceivedSeq = 0;
    static int simulateSeq = 1;

    ImGui::Text("Latest Seq: %d", lastReceivedSeq);
    ImGui::InputInt("Incoming Packet Seq", &simulateSeq);

    if (ImGui::Button("Simulate Receive"))
    {
        if (static_cast<uint32_t>(simulateSeq) > lastReceivedSeq)
        {
            lastReceivedSeq = static_cast<uint32_t>(simulateSeq);
            std::cout << "[Network] Success! Received NEW packet. (Seq: " << simulateSeq << ")\n";
        }
        else
        {
            std::cout << "[Network Warning] Dropped OLD packet! (Seq: " << simulateSeq << ")\n";
        }
        simulateSeq++;
    }
    ImGui::End();
}

// ========================================================
// ロビー＆マッチング関連の処理 (TCP)
// ========================================================
void MultiplayerManager::SetOnlineMode(bool isOnline)
{
    m_isOnlineMode = isOnline;

    if (m_isOnlineMode && !m_tcpManager.IsConnected())
    {
        if (m_tcpManager.Connect(SERVER_IP, SERVER_PORT))
        {
            // TCP接続確立直後にJoinパケットを1回だけ送る
            PacketHeader joinPacket = {};
            joinPacket.type = PacketType::Join;
            joinPacket.clientId = m_myClientId;
            joinPacket.packetSize = sizeof(PacketHeader);

            m_tcpManager.SendPacket(joinPacket);

            // ロビー状態をリセットし、自分自身をリストに追加しておく
            m_readyPlayers.clear();
            m_readyPlayers.insert(m_myClientId);
        }
    }
}

void MultiplayerManager::SendReadySignal()
{
    // TCPでのJoinパケットが「待機」の意味を兼ねるため、
    // ここで無駄なパケットを毎フレーム送信して帯域を潰すことはしません。（イベント駆動の純化）
}

void MultiplayerManager::SendGameStartSignal()
{
    if (!m_isOnlineMode) return;

    m_isGameStarted = true;

    PacketReady startPacket = {};
    startPacket.header.type = PacketType::Ready;
    startPacket.header.clientId = m_myClientId;
    startPacket.header.packetSize = sizeof(PacketReady);
    startPacket.isStart = 1;

    m_tcpManager.SendPacket(startPacket);
}

int MultiplayerManager::GetMyGridIndex() const
{
    if (!m_isOnlineMode) return 0; // オフラインなら常に0P

    int index = 0;
    for (uint8_t id : m_readyPlayers)
    {
        if (id == m_myClientId)
        {
            return index; // 参加者の中で自分が何番目か
        }
        index++;
    }
    return 0;
}

void MultiplayerManager::UpdateLobby()
{
    if (!m_isOnlineMode) return;

    // フレーミング済みの完全なパケットのリストを受け取る
    std::vector<std::vector<char>> packets = m_tcpManager.ReceivePackets();

    for (const auto& packetData : packets)
    {
        if (packetData.size() < sizeof(PacketHeader)) continue;

        PacketHeader* header = reinterpret_cast<PacketHeader*>(const_cast<char*>(packetData.data()));

        // サーバーから「誰かが入室した(Join)」、または「元からいた」と教えられた場合
        if (header->type == PacketType::Join)
        {
            m_readyPlayers.insert(header->clientId);
            std::cout << "[Lobby] Player ID " << (int)header->clientId << " is in the lobby." << std::endl;
        }
        // 誰かが退出した(Leave)場合
        else if (header->type == PacketType::Leave)
        {
            m_readyPlayers.erase(header->clientId);
            std::cout << "[Lobby] Player ID " << (int)header->clientId << " left the lobby." << std::endl;
        }
        // 誰かがゲーム開始(Start)を押した場合
        else if (header->type == PacketType::Ready && packetData.size() == sizeof(PacketReady))
        {
            PacketReady* pkt = reinterpret_cast<PacketReady*>(const_cast<char*>(packetData.data()));
            if (pkt->isStart == 1)
            {
                m_isGameStarted = true;
                std::cout << "[Lobby] Game Start Signal received from ID " << (int)header->clientId << "!" << std::endl;
            }
        }
    }
}

bool MultiplayerManager::IsAllReady() const
{
    if (!m_isOnlineMode) return true;
    return (m_readyPlayers.size() >= m_targetPlayerCount);
}

void MultiplayerManager::ResetLobbyState()
{
    m_readyPlayers.clear();
    m_isGameStarted = false;
}