#include "MultiplayerManager.h"
#include "CollisionDetector.h"
#include "CarController.h"
#include "TimeManager.h"

#include <iostream>
#include <algorithm>
#include <imgui.h>
#include <random>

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

        // ID生成
        std::random_device rd;
        unsigned int seed = rd() ^ static_cast<unsigned int>(std::time(nullptr)) ^ static_cast<unsigned int>(GetCurrentProcessId());

        // 初期化
        std::mt19937 engine(seed);
        // 1〜250の範囲で均等に分布する整数を生成
        std::uniform_int_distribution<int> dist(1, 250);

        m_myClientId = static_cast<uint8_t>(dist(engine));

        std::cout << "[Network] My Generated Client ID: " << (int)m_myClientId << std::endl;
    }
}

void MultiplayerManager::SyncGameState(ID3D11Device* device, const TransformData& localOffset, float velX, float velZ, float steerAngle, bool isOnRoad, bool isFinished, uint8_t currentLap, const CarPartsTransforms& baseTransforms)
{
    if (!m_isOnlineMode) return;

    // 通信帯域を最小化するため、CarControllerそのものではなく必要な数値データだけをパケットに詰める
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
    myCarData.flags.isFinished = isFinished ? 1 : 0;
    myCarData.flags.lap = currentLap & 0x07;

    m_udpManager.SendPacket(SERVER_IP, SERVER_PORT, myCarData);

    // ネットワークから届いている全パケットを処理
    std::vector<PacketCarUpdate> receivedPackets;
    std::vector<PacketHitEvent> receivedHitEvents;
    m_udpManager.ReceivePackets(receivedPackets, receivedHitEvents);

    // 自分宛てのヒットイベント（攻撃）を抽出してキューに貯める
    for (const auto& hit : receivedHitEvents)
    {
        if (hit.targetId == m_myClientId)
        {
            m_recentHitEvents.push_back(hit);
        }
    }

    for (const auto& pkt : receivedPackets)
    {
        uint8_t id = pkt.header.clientId;
        if (id == m_myClientId) continue; // 自分自身のパケットの跳ね返りは無視する

        // 未知のIDからパケットが届いた場合、新しく他車を生成してハッシュマップに登録
        if (m_networkCars.find(id) == m_networkCars.end())
        {
            auto newCar = std::make_unique<NetworkCar>();
            newCar->Init(device, id, localOffset.scale,
                baseTransforms.body,
                baseTransforms.wheelFL, baseTransforms.wheelFR,
                baseTransforms.wheelRL, baseTransforms.wheelRR);

            m_networkCars[id] = std::move(newCar);
        }

        // 届いたパケットで他車の目標座標を上書きする
        m_networkCars[id]->UpdateFromPacket(pkt);
    }

    // 他車のデッドレコニング（予測移動）を進める
    float dt = TimeManager::Instance().GetDeltaTime();
    for (auto& [id, carPtr] : m_networkCars)
    {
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
    // std::moveによる所有権の移動
    std::vector<PacketHitEvent> events = std::move(m_recentHitEvents);

    // move後のベクターは空になるため、clearを呼んで安全に再利用可能な状態にする
    m_recentHitEvents.clear();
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
    // 開発用のネットワークシミュレーターUIを描画
    ImGui::Begin("Network Simulator");
    static uint32_t lastReceivedSeq = 0;
    static int simulateSeq = 1;

    ImGui::Text("Latest Seq: %d", lastReceivedSeq);
    ImGui::InputInt("Incoming Packet Seq", &simulateSeq);

    if (ImGui::Button("Simulate Receive"))
    {
        // 古いパケットの破棄ロジックのテスト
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

bool MultiplayerManager::SetOnlineMode(bool isOnline)
{
    m_isOnlineMode = isOnline;

    if (m_isOnlineMode && !m_tcpManager.IsConnected())
    {
        // TCPによる確実な接続を確立し、初期パケット（Join）を送信
        if (m_tcpManager.Connect(SERVER_IP, SERVER_PORT))
        {
            PacketHeader joinPacket = {};
            joinPacket.type = PacketType::Join;
            joinPacket.clientId = m_myClientId;
            joinPacket.packetSize = sizeof(PacketHeader);

            m_tcpManager.SendPacket(joinPacket);

            // ロビー状態をリセットし、自分自身をリストの先頭に追加
            m_readyPlayers.clear();
            m_readyPlayers.push_back(m_myClientId);

            // 入室直後は未準備状態とする
            m_playerReadyState.clear();
            m_playerReadyState[m_myClientId] = false;

            return true; // 接続成功
        }
        else
        {
            // 接続失敗時はオンラインモードを解除し、falseを返す
            m_isOnlineMode = false;
            return false;
        }
    }
    return true; // オフライン指定、または既に接続済みの場合は成功扱い
}

void MultiplayerManager::SendReadySignal()
{
    if (!m_isOnlineMode) return;

    // 自身の状態をトグルさせる
    m_playerReadyState[m_myClientId] = !m_playerReadyState[m_myClientId];

    PacketReady readyPkt = {};
    readyPkt.header.type = PacketType::Ready;
    readyPkt.header.clientId = m_myClientId;
    readyPkt.header.packetSize = sizeof(PacketReady);
    readyPkt.isStart = m_playerReadyState[m_myClientId] ? 1 : 0; // 1:Ready, 0:Not Ready

    m_tcpManager.SendPacket(readyPkt);
}

void MultiplayerManager::SendGameStartSignal()
{
    if (!m_isOnlineMode) return;

    m_isGameStarted = true;

    // ゲーム開始シグナルをTCPで確実に送信（ロスを許さないためUDPは使わない）
    PacketReady startPkt = {};
    startPkt.header.type = PacketType::Ready;
    startPkt.header.clientId = m_myClientId;
    startPkt.header.packetSize = sizeof(PacketReady);
    startPkt.isStart = 2;

    m_tcpManager.SendPacket(startPkt);
}

int MultiplayerManager::GetMyGridIndex() const
{
    if (!m_isOnlineMode) return 0;

    // O(N)かつアロケーションゼロ
    int index = 0;
    for (uint8_t id : m_readyPlayers)
    {
        if (id < m_myClientId) index++;
    }
    return index;
}

void MultiplayerManager::UpdateLobby()
{
    if (!m_isOnlineMode) return;

    // TCPのフレーミング（切り出し）済みパケットを一括で受け取る
    std::vector<std::vector<char>> packets = m_tcpManager.ReceivePackets();

    for (const auto& packetData : packets)
    {
        if (packetData.size() < sizeof(PacketHeader)) continue;

        PacketHeader* header = reinterpret_cast<PacketHeader*>(const_cast<char*>(packetData.data()));

        // サーバーから「誰かが入室した(Join)」と通知された場合
        if (header->type == PacketType::Join)
        {
            if (std::find(m_readyPlayers.begin(), m_readyPlayers.end(), header->clientId) == m_readyPlayers.end())
            {
                m_readyPlayers.push_back(header->clientId);
                m_playerReadyState[header->clientId] = false; // 新規参加者はNot Ready

                // もし自分が既にReadyなら、新規参加者へ自分の状態を教える
                if (m_myClientId != header->clientId && m_playerReadyState[m_myClientId])
                {
                    PacketReady readyPkt = {};
                    readyPkt.header.type = PacketType::Ready;
                    readyPkt.header.clientId = m_myClientId;
                    readyPkt.header.packetSize = sizeof(PacketReady);
                    readyPkt.isStart = 1;
                    m_tcpManager.SendPacket(readyPkt);
                }
            }
        }
        // 誰かが退出した(Leave)場合
        else if (header->type == PacketType::Leave)
        {
            m_readyPlayers.erase(std::remove(m_readyPlayers.begin(), m_readyPlayers.end(), header->clientId), m_readyPlayers.end());
            m_playerReadyState.erase(header->clientId); // 退出者の状態も消去
        }
        // ゲーム開始(Start)を押した場合
        else if (header->type == PacketType::Ready && packetData.size() == sizeof(PacketReady))
        {
            PacketReady* pkt = reinterpret_cast<PacketReady*>(const_cast<char*>(packetData.data()));

            if (pkt->isStart == 2)
            {
                m_isGameStarted = true; // ホストが開始ボタンを押した
            }
            else
            {
                // 1ならReady, 0なら未Readyを記録
                m_playerReadyState[header->clientId] = (pkt->isStart == 1);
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

bool MultiplayerManager::IsHost() const
{
    // 自分一人しかいない場合は、文句なしに自分がホスト
    if (m_readyPlayers.size() <= 1) return true;

    // ロビーにいる最もIDの小さいプレイヤーをホストとする
    uint8_t minId = 255;
    for (uint8_t id : m_readyPlayers) {
        if (id < minId) minId = id;
    }

    // 自分のIDが、部屋の中で一番小さければホスト
    return m_myClientId == minId;
}

bool MultiplayerManager::IsAllOthersReady() const
{
    // 自分一人しかいない場合は、他の全員は存在しないので無条件でTrue（準備完了）
    if (m_readyPlayers.size() <= 1) return true;

    // 自分以外のメンバーが全員Ready状態になっているか確認する
    for (uint8_t id : m_readyPlayers)
    {
        // 自分自身は判定から除外する
        if (id != m_myClientId)
        {
            auto it = m_playerReadyState.find(id);

            // 情報がない、もしくは false(Not Ready) の人が「一人でもいれば」即座に開始不可
            if (it == m_playerReadyState.end() || !it->second) return false;
        }
    }

    // 全員のチェックをすり抜けた ＝ 他の全員がReady状態である
    return true;
}