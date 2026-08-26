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

        // Ping用の時間を現在時刻で初期化しておく
        m_lastPingTime = std::chrono::steady_clock::now();

        std::cout << "[Network] My Generated Client ID: " << (int)m_myClientId << std::endl;
    }
}

void MultiplayerManager::SyncGameState(ID3D11Device* device, const TransformData& localOffset, float velX, float velZ, float steerAngle, bool isOnRoad, bool isFinished, uint8_t currentLap, const CarPartsTransforms& baseTransforms, float finishTime)
{
    if (!m_isOnlineMode) return;
    float dt = TimeManager::Instance().GetDeltaTime();

    // 回線切断テスト中
    if (m_simulateDisconnect)
    {
        // 送受信を行わず、他車のアップデートだけを進行させる
        for (auto& [id, carPtr] : m_networkCars) {
            carPtr->Update(dt);
        }
        return;
    }

    // インゲーム中のTCPイベント処理
    // レース中も切断を検知し、OSのTCP受信バッファを空にするためにパケットを回収
    std::vector<std::vector<char>> tcpPackets = m_tcpManager.ReceivePackets();
    for (const auto& packetData : tcpPackets)
    {
        if (packetData.size() < sizeof(PacketHeader)) continue;
        PacketHeader* header = reinterpret_cast<PacketHeader*>(const_cast<char*>(packetData.data()));

        if (header->type == PacketType::Leave)
        {
            std::cout << "[Network] Player " << (int)header->clientId << " disconnected during race." << std::endl;
            // サーバーから切断通知が来たプレイヤーを完全に削除し、メモリを解放する
            m_networkCars.erase(header->clientId);

            // ロビーから引き継いだ参加者リストからも消す
            m_readyPlayers.erase(std::remove(m_readyPlayers.begin(), m_readyPlayers.end(), header->clientId), m_readyPlayers.end());
        }
    }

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
    myCarData.finishTime = finishTime;

    // パケット送信時にバイト数を加算
    m_udpManager.SendPacket(SERVER_IP, SERVER_PORT, myCarData);
    m_txBytesAcc += sizeof(PacketCarUpdate);

    // 0.5秒間隔でPingパケットをサーバーに送信する
    m_pingTimer += TimeManager::Instance().GetDeltaTime();
    if (m_pingTimer >= 0.5f)
    {
        m_pingTimer = 0.0f;
        PacketHeader pingPkt = { PacketType::Ping, m_myClientId, sizeof(PacketHeader) };
        m_udpManager.SendPacket(SERVER_IP, SERVER_PORT, pingPkt);
        m_txBytesAcc += sizeof(PacketHeader);
    }

    // ネットワークから届いている全パケットを処理
    std::vector<PacketCarUpdate> receivedPackets;
    std::vector<PacketHitEvent> receivedHitEvents;
    bool pingReceived = false;

    m_udpManager.ReceivePackets(receivedPackets, receivedHitEvents, &pingReceived);

    // 受信したバイト数を加算
    m_rxBytesAcc += receivedPackets.size() * sizeof(PacketCarUpdate);
    m_rxBytesAcc += receivedHitEvents.size() * sizeof(PacketHitEvent);
    if (pingReceived) m_rxBytesAcc += sizeof(PacketHeader);

    // 帯域モニターの計算
    m_bandwidthTimer += dt;
    if (m_bandwidthTimer >= 0.1f)
    {
        // 1秒間あたりのKBに変換
        m_txKbps = (m_txBytesAcc / 1024.0f) / m_bandwidthTimer;
        m_rxKbps = (m_rxBytesAcc / 1024.0f) / m_bandwidthTimer;

        m_txHistory[m_bandwidthOffset] = m_txKbps;
        m_rxHistory[m_bandwidthOffset] = m_rxKbps;
        m_bandwidthOffset = (m_bandwidthOffset + 1) % 90;

        m_txBytesAcc = 0.0f;
        m_rxBytesAcc = 0.0f;
        m_bandwidthTimer = 0.0f;
    }

    auto now = std::chrono::steady_clock::now();

    // Ping処理
    if (pingReceived) 
    {
        m_currentPing = std::chrono::duration<float, std::milli>(now - m_lastPingTime).count();
        m_pingHistory[m_pingHistoryOffset] = m_currentPing;
        m_pingHistoryOffset = (m_pingHistoryOffset + 1) % 90;
    }

    // レイテンシシミュレーターの実装 
    auto delayDuration = std::chrono::milliseconds(m_simulatedLatencyMs);

    for (const auto& pkt : receivedPackets)
    {
        uint8_t id = pkt.header.clientId;
        if (id == m_myClientId) continue;

        // 意図的なパケットロスのシミュレーション
        if (m_simulatedDropRate > 0 && (rand() % 100) < m_simulatedDropRate) continue;

        // キューに積む
        m_delayedCarUpdates.push({ pkt, now + delayDuration });
    }

    // 自分宛てのヒットイベント（攻撃）を抽出してキューに貯める
    for (const auto& hit : receivedHitEvents)
    {
        if (hit.targetId == m_myClientId)
        {
            m_recentHitEvents.push_back(hit);
        }
    }

    // 遅延時間が経過し、処理すべき時間（releaseTime）を迎えたパケットだけを取り出して反映
    while (!m_delayedCarUpdates.empty() && m_delayedCarUpdates.front().releaseTime <= now)
    {
        PacketCarUpdate pkt = m_delayedCarUpdates.front().packet;
        m_delayedCarUpdates.pop();

        uint8_t id = pkt.header.clientId;

        // 未知のIDからパケットが届いた場合、新しく他車を生成
        if (m_networkCars.find(id) == m_networkCars.end())
        {
            auto newCar = std::make_unique<NetworkCar>();
            newCar->Init(device, id, localOffset.scale,
                baseTransforms.body, baseTransforms.wheelFL, baseTransforms.wheelFR,
                baseTransforms.wheelRL, baseTransforms.wheelRR);

            m_networkCars[id] = std::move(newCar);
        }

        // 届いたパケットで他車の目標座標を上書き
        m_networkCars[id]->UpdateFromPacket(pkt);
    }

    while (!m_delayedHitEvents.empty() && m_delayedHitEvents.front().releaseTime <= now)
    {
        PacketHitEvent hit = m_delayedHitEvents.front().packet;
        m_delayedHitEvents.pop();
        m_recentHitEvents.push_back(hit);
    }

    // 他車のデッドレコニングを進める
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
        if (m_showGhost)
        {
            car->DrawGhost(context, view, proj);
        }
        car->Draw(context, view, proj);
    }
}

void MultiplayerManager::DrawDebugGUI()
{
    // スライダー群を描画
    ImGui::SliderInt("Packet Drop Rate (%)", &m_simulatedDropRate, 0, 100);
    ImGui::SliderInt("Artificial Latency (ms)", &m_simulatedLatencyMs, 0, 500); // 最大500msの遅延
    ImGui::Checkbox("Show Raw Server Ghost", &m_showGhost);

    // パケット順序逆転シミュレーター
    ImGui::Spacing();
    ImGui::SeparatorText("Sequence Validation Test");
    ImGui::Checkbox("Simulate Out-of-Order Packets", &m_udpManager.m_simOutOfOrder);

    // シーケンスチェックで安全に破棄されたパケット数を表示（これがカウントされれば防御成功！）
    ImGui::Text("Discarded Old Packets: %d", m_udpManager.m_discardedOldPackets);
    if (ImGui::Button("Reset Counter")) {
        m_udpManager.m_discardedOldPackets = 0;
    }

    // 帯域モニター
    ImGui::Spacing();
    ImGui::SeparatorText("Bandwidth Monitor");
    ImGui::Text("TX (Send): %.2f KB/s", m_txKbps);
    ImGui::Text("RX (Recv): %.2f KB/s", m_rxKbps);

    ImGui::PushItemWidth(-1);
    // 送信帯域グラフ
    ImGui::PushStyleColor(ImGuiCol_PlotLines, ImVec4(1.0f, 0.8f, 0.0f, 1.0f));
    ImGui::PlotLines("##TXGraph", m_txHistory, 90, m_bandwidthOffset, nullptr, 0.0f, 5.0f, ImVec2(0, 40));
    ImGui::PopStyleColor();

    // 受信帯域グラフ
    ImGui::PushStyleColor(ImGuiCol_PlotLines, ImVec4(0.0f, 0.8f, 1.0f, 1.0f));
    ImGui::PlotLines("##RXGraph", m_rxHistory, 90, m_bandwidthOffset, nullptr, 0.0f, 10.0f, ImVec2(0, 40));
    ImGui::PopStyleColor();
    ImGui::PopItemWidth();

    // ロス率が1%以上の時は、目立つように警告色(赤)で文字を出す
    if (m_simulatedDropRate > 0)
    {
        ImGui::TextColored(ImVec4(1.0f, 0.2f, 0.2f, 1.0f), "WARNING: Packet Loss Active!");
    }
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

            // 代わりにフラグを立ててサーバーから既存プレイヤーの情報が届くのを待ちます
            m_readyPlayers.clear();
            m_playerReadyState.clear();
            m_isJustJoined = true;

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

    // 入室した順番をそのまま返すようにする
    auto it = std::find(m_readyPlayers.begin(), m_readyPlayers.end(), m_myClientId);
    if (it != m_readyPlayers.end())
    {
        return static_cast<int>(std::distance(m_readyPlayers.begin(), it));
    }

    return 0;
}

void MultiplayerManager::UpdateLobby()
{
    if (!m_isOnlineMode) return;

    // TCPのフレーミング済みパケットを一括で受け取る
    std::vector<std::vector<char>> packets = m_tcpManager.ReceivePackets();

    for (const auto& packetData : packets)
    {
        if (packetData.size() < sizeof(PacketHeader)) continue;

        PacketHeader* header = reinterpret_cast<PacketHeader*>(const_cast<char*>(packetData.data()));

        // サーバーから誰かが入室したと通知された場合
        if (header->type == PacketType::Join)
        {
            if (std::find(m_readyPlayers.begin(), m_readyPlayers.end(), header->clientId) == m_readyPlayers.end())
            {
                m_readyPlayers.push_back(header->clientId);
                m_playerReadyState[header->clientId] = false;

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
            // 繰り上げ演出機能
            m_readyPlayers.erase(std::remove(m_readyPlayers.begin(), m_readyPlayers.end(), header->clientId), m_readyPlayers.end());
            m_playerReadyState.erase(header->clientId);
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

    // 自分自身の追加タイミング
    // TCPパケットをすべて受け取り終わった直後に、
    // 列の最後に自分自身を並ばせます
    if (m_isJustJoined)
    {
        m_readyPlayers.push_back(m_myClientId);
        m_playerReadyState[m_myClientId] = false;
        m_isJustJoined = false;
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

void MultiplayerManager::ResetForRematch()
{
    m_isGameStarted = false;

    // 全員のReady状態を解除する
    for (auto& pair : m_playerReadyState)
    {
        pair.second = false;
    }

    // 自分自身のReady解除をサーバー(他プレイヤー)にも通知する
    if (m_isOnlineMode && m_tcpManager.IsConnected())
    {
        PacketReady readyPkt = {};
        readyPkt.header.type = PacketType::Ready;
        readyPkt.header.clientId = m_myClientId;
        readyPkt.header.packetSize = sizeof(PacketReady);
        readyPkt.isStart = 0; // 0: Not Ready (準備未完了)
        m_tcpManager.SendPacket(readyPkt);
    }
}

bool MultiplayerManager::IsHost() const
{
    // 自分一人しかいない場合は、文句なしに自分がホスト
    if (m_readyPlayers.size() <= 1) return true;

	// 1番目に入室した人がホスト扱いになるので、先頭のIDと自分のIDを比較する
    return m_readyPlayers.front() == m_myClientId;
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