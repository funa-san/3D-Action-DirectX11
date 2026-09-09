#include "MultiplayerManager.h"
#include "CollisionDetector.h"
#include "CarController.h"
#include "TimeManager.h"

#include <iostream>
#include <algorithm>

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
    // 接続先はJSONから読み込む（見つからなければデフォルト値で継続する）
    m_config = NetworkConfig::LoadOrDefault("Asset/Config/network.json");

    if (!m_udpManager.Init(0))
    {
        std::cout << "[Network Error] Failed to init network." << std::endl;
    }
    else
    {
        std::cout << "[Network] Client initialized." << std::endl;

        // クライアントIDの希望値を乱数で決める
        std::random_device rd;
        unsigned int seed = rd() ^ static_cast<unsigned int>(std::time(nullptr)) ^ static_cast<unsigned int>(GetCurrentProcessId());

        std::mt19937 engine(seed);
        // 1〜250の範囲で均等に分布する整数を生成
        std::uniform_int_distribution<int> dist(1, 250);

        m_myClientId = static_cast<uint8_t>(dist(engine));

        // Ping計測の基準時間を初期化しておく
        m_diagnostics.Init();

        std::cout << "[Network] My Generated Client ID: " << (int)m_myClientId << std::endl;
    }
}

void MultiplayerManager::SyncGameState(ID3D11Device* device, const LocalCarSnapshot& local, const CarPartsTransforms& baseTransforms)
{
    if (!m_isOnlineMode) return;

    const float dt = TimeManager::Instance().GetDeltaTime();

    // 回線切断テスト中は送受信を止め、他車の予測移動だけを進行させる
    if (m_diagnostics.IsSimulatingDisconnect())
    {
        UpdateNetworkCars(dt);
        return;
    }

    PollRaceTcpEvents();
    SendLocalCarState(local);
    ReceiveAndQueuePackets(dt);
    ApplyDelayedPackets(device, local.transform.scale, baseTransforms);
    UpdateNetworkCars(dt);
}

void MultiplayerManager::RemovePlayerFromRoom(uint8_t id)
{
    m_readyPlayers.erase(
        std::remove(m_readyPlayers.begin(), m_readyPlayers.end(), id),
        m_readyPlayers.end());

    m_playerReadyState.erase(id);

    // 同じIDが別のプレイヤーへ再割り当てされた際に、
    // 前のセッションのシーケンス履歴で新しいパケットが破棄されるのを防ぐ
    m_udpManager.ResetClientSequence(id);
}

void MultiplayerManager::PollRaceTcpEvents()
{
    // レース中も切断を検知し、OSのTCP受信バッファを空にするためにパケットを回収する
    const std::vector<std::vector<char>> tcpPackets = m_tcpManager.ReceivePackets();

    for (const auto& packetData : tcpPackets)
    {
        PacketHeader header;
        if (!TryParsePacket(packetData.data(), packetData.size(), header)) continue;
        if (header.type != PacketType::Leave) continue;

        std::cout << "[Network] Player " << static_cast<int>(header.clientId)
            << " disconnected during race." << std::endl;

        // 切断通知が来たプレイヤーの車を破棄し、メモリを解放する
        m_networkCars.erase(header.clientId);

        // 参加者リスト・Ready状態・シーケンス履歴もまとめて片付ける
        RemovePlayerFromRoom(header.clientId);
    }
}

void MultiplayerManager::SendLocalCarState(const LocalCarSnapshot& local)
{
    // 通信帯域を最小化するため、CarControllerそのものではなく必要な数値データだけを詰める
    PacketCarUpdate myCarData = {};
    myCarData.header.type = PacketType::CarUpdate;
    myCarData.header.clientId = m_myClientId;
    myCarData.header.packetSize = sizeof(PacketCarUpdate);

    myCarData.posX = local.transform.posX;
    myCarData.posY = local.transform.posY;
    myCarData.posZ = local.transform.posZ;
    myCarData.rotX = local.transform.rotX;
    myCarData.rotY = local.transform.rotY;
    myCarData.rotZ = local.transform.rotZ;

    myCarData.velX = local.velX;
    myCarData.velY = 0.0f;
    myCarData.velZ = local.velZ;

    myCarData.steerAngle = local.steerAngle;
    myCarData.flags.isOnRoad = local.isOnRoad ? 1 : 0;
    myCarData.flags.isFinished = local.isFinished ? 1 : 0;
    myCarData.flags.lap = local.lap & 0x07;
    myCarData.finishTime = local.finishTime;

    m_udpManager.SendPacket(m_config.serverIp, m_config.serverPort, myCarData);
    m_diagnostics.AddSentBytes(sizeof(PacketCarUpdate));
}

void MultiplayerManager::SendPingIfDue(float dt)
{
    // 送信間隔の判定と送信時刻の記録は診断クラスが行う
    if (!m_diagnostics.ShouldSendPing(dt)) return;

    const PacketHeader pingPkt = { PacketType::Ping, m_myClientId, sizeof(PacketHeader) };
    m_udpManager.SendPacket(m_config.serverIp, m_config.serverPort, pingPkt);
    m_diagnostics.AddSentBytes(sizeof(PacketHeader));
}

void MultiplayerManager::ReceiveAndQueuePackets(float dt)
{
    SendPingIfDue(dt);

    // ネットワークから届いている全パケットを処理する
    ReceivedPackets received;
    m_udpManager.ReceivePackets(received);

    // 受信したバイト数を計測に加算する
    m_diagnostics.AddReceivedBytes(received.carUpdates.size() * sizeof(PacketCarUpdate));
    m_diagnostics.AddReceivedBytes(received.hitEvents.size() * sizeof(PacketHitEvent));
    if (received.pingReceived)
    {
        m_diagnostics.AddReceivedBytes(sizeof(PacketHeader));
        m_diagnostics.OnPingReceived();
    }

    m_diagnostics.UpdateBandwidth(dt);

    // 人工レイテンシを再現するため、すぐには反映せず反映すべき時刻を付けてキューへ積む
    const auto releaseTime = std::chrono::steady_clock::now() + m_diagnostics.GetSimulatedLatency();

    for (const auto& pkt : received.carUpdates)
    {
        if (pkt.header.clientId == m_myClientId) continue;

        // 意図的なパケットロスのシミュレーション
        if (m_diagnostics.ShouldDropPacket()) continue;

        m_delayedCarUpdates.push({ pkt, releaseTime });
    }

    // 自分宛てのヒットイベントも、座標と同じ条件でキューに積む
    for (const auto& hit : received.hitEvents)
    {
        if (hit.targetId != m_myClientId) continue;
        if (m_diagnostics.ShouldDropPacket()) continue;

        m_delayedHitEvents.push({ hit, releaseTime });
    }
}

void MultiplayerManager::ApplyDelayedPackets(ID3D11Device* device, float allScale, const CarPartsTransforms& baseTransforms)
{
    const auto now = std::chrono::steady_clock::now();

    // 遅延時間が経過し、反映すべき時刻（releaseTime）を迎えたパケットだけを取り出す
    while (!m_delayedCarUpdates.empty() && m_delayedCarUpdates.front().releaseTime <= now)
    {
        const PacketCarUpdate pkt = m_delayedCarUpdates.front().packet;
        m_delayedCarUpdates.pop();

        const uint8_t id = pkt.header.clientId;

        // 未知のIDからパケットが届いた場合、新しく他車を生成する
        auto it = m_networkCars.find(id);
        if (it == m_networkCars.end())
        {
            auto newCar = std::make_unique<NetworkCar>();
            newCar->Init(device, id, allScale,
                baseTransforms.body, baseTransforms.wheelFL, baseTransforms.wheelFR,
                baseTransforms.wheelRL, baseTransforms.wheelRR);

            // 検索結果を再利用し、ハッシュ探索を1回で済ませる
            it = m_networkCars.emplace(id, std::move(newCar)).first;
        }

        // 届いたパケットで他車の目標座標を上書きする
        it->second->UpdateFromPacket(pkt);
    }

    while (!m_delayedHitEvents.empty() && m_delayedHitEvents.front().releaseTime <= now)
    {
        m_recentHitEvents.push_back(m_delayedHitEvents.front().packet);
        m_delayedHitEvents.pop();
    }
}

void MultiplayerManager::UpdateNetworkCars(float dt)
{
    // 他車のデッドレコニング（予測移動）と補間を進める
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

    m_udpManager.SendPacket(m_config.serverIp, m_config.serverPort, hitEvent);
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
    const bool showGhost = m_diagnostics.IsGhostVisible();

    for (auto& [id, car] : m_networkCars)
    {
        if (showGhost)
        {
            car->DrawGhost(context, view, proj);
        }
        car->Draw(context, view, proj);
    }
}

void MultiplayerManager::DrawDebugGUI()
{
    // 描画の中身は診断クラスが持つ
    m_diagnostics.DrawDebugGUI(m_udpManager);
}

bool MultiplayerManager::SetOnlineMode(bool isOnline)
{
    m_isOnlineMode = isOnline;

    if (m_isOnlineMode && !m_tcpManager.IsConnected())
    {
        // TCPによる確実な接続を確立し、初期パケット（Join）を送信
        if (m_tcpManager.Connect(m_config.serverIp, m_config.serverPort))
        {
            PacketHeader joinPacket = {};
            joinPacket.type = PacketType::Join;
            joinPacket.clientId = m_myClientId;
            joinPacket.packetSize = sizeof(PacketHeader);

            m_tcpManager.SendPacket(joinPacket);

            // 代わりにフラグを立ててサーバーから既存プレイヤーの情報が届くのを待ちます
            m_readyPlayers.clear();
            m_playerReadyState.clear();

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

    // リストは全クライアントで同じ入室順に並んでいるため、
    // 自分の位置がそのままスタートグリッド番号（0=1P, 1=2P, ...）になる
    auto it = std::find(m_readyPlayers.begin(), m_readyPlayers.end(), m_myClientId);
    if (it != m_readyPlayers.end())
    {
        return static_cast<int>(std::distance(m_readyPlayers.begin(), it));
    }

    // ここに来るのは参加者リストの構築に失敗している異常事態
    // 黙って0を返すと全員が同じ位置に湧くため、原因追跡できるようログを出す
    std::cout << "[Network Warning] My client ID (" << static_cast<int>(m_myClientId)
        << ") is not in the room list. Falling back to grid 0." << std::endl;
    return 0;
}

void MultiplayerManager::AddPlayerToRoom(uint8_t id)
{
    // 既に登録済みなら何もしない（同じ通知を二重に受け取った場合の保険）
    if (std::find(m_readyPlayers.begin(), m_readyPlayers.end(), id) != m_readyPlayers.end()) return;

    // 受信した順にそのまま並べる
    // サーバーが「既存プレイヤーを入室順 → 最後に自分」の順で送ってくるため、
    // TCPの順序保証によって全クライアントが同じ入室順のリストを持つことになる
    m_readyPlayers.push_back(id);

    // Ready状態の初期値を登録する（Readyパケットが先に届いていた場合は上書きしない）
    if (m_playerReadyState.find(id) == m_playerReadyState.end())
    {
        m_playerReadyState[id] = false;
    }
}

void MultiplayerManager::UpdateLobby()
{
    if (!m_isOnlineMode) return;

    // TCPのフレーミング済みパケットを一括で受け取る
    std::vector<std::vector<char>> packets = m_tcpManager.ReceivePackets();

    for (const auto& packetData : packets)
    {
        // 外部から届いたバイト列なので、長さを検証してから型として解釈する
        PacketHeader header;
        if (!TryParsePacket(packetData.data(), packetData.size(), header)) continue;

        switch (header.type)
        {
        // サーバーが確定させた自分のIDの通知
        case PacketType::JoinAccepted:
        {
            if (m_myClientId != header.clientId)
            {
                std::cout << "[Network] Client ID was reassigned by server: "
                    << static_cast<int>(m_myClientId) << " -> "
                    << static_cast<int>(header.clientId) << std::endl;
                m_myClientId = header.clientId;
            }

            // サーバーが受理した時点で自分を参加者リストへ登録する
            AddPlayerToRoom(m_myClientId);
            break;
        }

        // 誰かが入室したという通知
        case PacketType::Join:
        {
            AddPlayerToRoom(header.clientId);

            // もし自分が既にReadyなら、新規参加者へ自分の状態を教える
            if (m_myClientId != header.clientId && m_playerReadyState[m_myClientId])
            {
                PacketReady readyPkt = {};
                readyPkt.header.type = PacketType::Ready;
                readyPkt.header.clientId = m_myClientId;
                readyPkt.header.packetSize = sizeof(PacketReady);
                readyPkt.isStart = 1;
                m_tcpManager.SendPacket(readyPkt);
            }
            break;
        }

        // 誰かが退出したという通知（繰り上げ演出もこれで動く）
        case PacketType::Leave:
            RemovePlayerFromRoom(header.clientId);
            break;

        // 準備完了 / ゲーム開始
        case PacketType::Ready:
        {
            PacketReady readyPkt;
            if (!TryParsePacket(packetData.data(), packetData.size(), readyPkt)) break;

            if (readyPkt.isStart == 2)
            {
                m_isGameStarted = true; // ホストが開始ボタンを押した
            }
            else
            {
                // 1ならReady, 0なら未Readyを記録
                m_playerReadyState[header.clientId] = (readyPkt.isStart == 1);
            }
            break;
        }

        default:
            // 未知の種別は無視する（将来パケットが増えても古いクライアントが壊れないように）
            break;
        }
    }

#ifdef _DEBUG
    // 参加者リストが全クライアントで一致しているかの確認用
    static size_t s_lastSize = 0;
    if (m_readyPlayers.size() != s_lastSize)
    {
        s_lastSize = m_readyPlayers.size();
        std::cout << "[Lobby] Me=" << static_cast<int>(m_myClientId) << " Room=[";
        for (uint8_t id : m_readyPlayers) std::cout << static_cast<int>(id) << " ";
        std::cout << "] MyGrid=" << GetMyGridIndex() << std::endl;
    }
#endif
}

bool MultiplayerManager::IsAllReady() const
{
    if (!m_isOnlineMode) return true;

    // size_t と int の符号付き比較を避けるため、明示的にキャストして比較する
    return static_cast<int>(m_readyPlayers.size()) >= m_config.targetPlayerCount;
}

void MultiplayerManager::ResetLobbyState()
{
    m_readyPlayers.clear();

    // 参加者リストと対で管理している状態なので、片方だけ残さない
    m_playerReadyState.clear();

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

    // m_readyPlayersは入室順に並んでいるため、先頭＝最初に入室した人
    // サーバーに問い合わせなくても、全クライアントが同じ結論に到達できる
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