#include "MultiplayerManager.h"
#include "NetworkClock.h"
#include "TimeManager.h"

#include <iostream>
#include <algorithm>
#include <random>
#include <ctime>
#include <cmath>
#include <limits>
#include <Windows.h>
#include <imgui.h>

MultiplayerManager::~MultiplayerManager()
{
    CloseSockets();
}

void MultiplayerManager::Init()
{
    m_config = NetworkConfig::LoadOrDefault("Asset/Config/network.json");

    // 他車の先読みに使う車の性能（全員が同じファイルを読むので、送り手の車と同じ値になる）
    CarPhysics::LoadParams(CarPhysics::CONFIG_PATH, m_carParams);
    m_predictionMeter.SetCarParams(m_carParams);

    // 希望IDを乱数で決める（衝突したらサーバーが振り直す）
    std::random_device rd;
    const unsigned int seed = rd() ^ static_cast<unsigned int>(std::time(nullptr))
        ^ static_cast<unsigned int>(GetCurrentProcessId());
    std::mt19937 engine(seed);
    std::uniform_int_distribution<int> dist(1, 250);
    m_myClientId = static_cast<uint8_t>(dist(engine));

    std::cout << "[Network] My Generated Client ID: " << static_cast<int>(m_myClientId) << std::endl;
}

// ============================================================
// 接続
// ============================================================
bool MultiplayerManager::StartOnline()
{
    if (IsOnlineMode()) return true;

    if (!m_udpManager.Init(m_config.serverIp, m_config.serverPort))
    {
        std::cout << "[Network Error] Failed to init UDP." << std::endl;
        return false;
    }

    if (!m_tcpManager.Connect(m_config.serverIp, m_config.serverPort))
    {
        m_udpManager.Release();
        return false;
    }

    ResetLobbyState();
    m_connectionState = ConnectionState::Online;

    // 接続し直したら時計合わせもやり直す
    m_clockSync.Reset();

    // 前回の切断テストが残っていると、接続した直後に送受信が止まってしまう
    m_diagnostics.StopDisconnectSimulation();

    const uint32_t now = NetworkClock::NowMs();
    m_lastServerResponseMs = now;
    m_lastHeartbeatSentMs = now;
    m_lastPingSentMs = 0;

    m_tcpManager.SendPacket(PacketJoin{ MakeHeader<PacketJoin>(PacketType::Join, m_myClientId), PROTOCOL_VERSION });
    return true;
}

void MultiplayerManager::LeaveOnline()
{
    CloseSockets();
    ResetLobbyState();
    m_connectionState = ConnectionState::Offline;
}

void MultiplayerManager::CloseSockets()
{
    m_udpManager.Release();
    m_tcpManager.Disconnect();
}

void MultiplayerManager::UpdateConnection()
{
    if (!IsOnlineMode()) return;

    // 受信を先に行う（読み込みで止まった直後に、届いていた応答を見落とさないため）
    PollTcp();

    if (m_connectionState == ConnectionState::Rejected)
    {
        CloseSockets();
        return;
    }

    const uint32_t now = NetworkClock::NowMs();

    // TCPが切れた、またはサーバーから長時間なにも届かない
    if (!m_tcpManager.IsConnected() || now - m_lastServerResponseMs > CONNECTION_TIMEOUT_MS)
    {
        OnConnectionLost();
        return;
    }

    if (now - m_lastHeartbeatSentMs >= HEARTBEAT_INTERVAL_MS)
    {
        m_lastHeartbeatSentMs = now;
        m_tcpManager.SendPacket(MakeHeader<PacketHeader>(PacketType::Heartbeat, m_myClientId));
    }
}

void MultiplayerManager::PollTcp()
{
    const std::vector<std::vector<char>> packets = m_tcpManager.ReceivePackets();
    if (packets.empty()) return;

    // 何か届いた＝サーバーは生きている
    m_lastServerResponseMs = NetworkClock::NowMs();

    for (const auto& packetData : packets)
    {
        PacketHeader header;
        if (!TryParsePacket(packetData.data(), packetData.size(), header)) continue;

        switch (header.type)
        {
        case PacketType::JoinAccepted: OnJoinAccepted(header.clientId);       break;
        case PacketType::JoinRejected: OnJoinRejected(packetData);            break;
        case PacketType::Join:         AddPlayerToRoom(header.clientId);      break;
        case PacketType::Leave:        RemovePlayerFromRoom(header.clientId); break;
        case PacketType::Ready:        OnReadyPacket(packetData);             break;
        case PacketType::Countdown:    OnCountdownPacket(packetData);         break;
        case PacketType::RaceResult:   OnRaceResultPacket(packetData);        break;
        case PacketType::Heartbeat:    break; // 受信時刻の更新だけで十分
        default:                       break; // 未知の種別は無視する
        }
    }
}

void MultiplayerManager::OnJoinAccepted(uint8_t assignedId)
{
    if (m_myClientId != assignedId)
    {
        std::cout << "[Network] Client ID was reassigned by server: "
            << static_cast<int>(m_myClientId) << " -> " << static_cast<int>(assignedId) << std::endl;
        m_myClientId = assignedId;
    }

    AddPlayerToRoom(m_myClientId);
}

void MultiplayerManager::OnJoinRejected(const std::vector<char>& packetData)
{
    PacketJoinRejected rejected;
    if (!TryParsePacket(packetData.data(), packetData.size(), rejected)) return;

    std::cout << "[Network] Join rejected. Reason: " << static_cast<int>(rejected.reason) << std::endl;

    m_rejectReason = rejected.reason;
    m_connectionState = ConnectionState::Rejected;
}

void MultiplayerManager::OnReadyPacket(const std::vector<char>& packetData)
{
    PacketReady ready;
    if (!TryParsePacket(packetData.data(), packetData.size(), ready)) return;

    // 開始の合図は、サーバーが条件を確認したものしか届かない
    if (ready.state == ReadyState::StartGame)
    {
        OnRaceStarted();
        return;
    }

    const uint8_t id = ready.header.clientId;

    // 部屋にいない人の状態は記録しない
    if (!IsInRoom(id)) return;

    m_playerReadyState[id] = (ready.state == ReadyState::Ready);

#ifdef _DEBUG
    std::cout << "[Lobby] Player " << static_cast<int>(id)
        << (m_playerReadyState[id] ? " is READY" : " canceled READY") << std::endl;
#endif
}

void MultiplayerManager::OnCountdownPacket(const std::vector<char>& packetData)
{
    PacketCountdown countdown;
    if (!TryParsePacket(packetData.data(), packetData.size(), countdown)) return;

    if (m_clockSync.IsSynced())
    {
        // サーバー時刻を自分の時計に直す（届くまでの遅延に関係なく、全員が同じ瞬間にGO）
        m_goLocalMs = m_clockSync.ToLocalMs(countdown.goServerTimeMs);
    }
    else
    {
        // 時計合わせが間に合わなかった場合は、残り時間だけを使う（届くまでの遅延ぶん遅れる）
        m_goLocalMs = NetworkClock::NowMs() + (countdown.goServerTimeMs - countdown.serverTimeMs);
        std::cout << "[Network Warning] Clock is not synced. Using relative countdown." << std::endl;
    }

    m_hasGoTime = true;
}

void MultiplayerManager::OnRaceResultPacket(const std::vector<char>& packetData)
{
    PacketRaceResult result;
    if (!TryParsePacket(packetData.data(), packetData.size(), result)) return;
    if (result.entryCount > MAX_RESULT_ENTRIES) return;

    m_raceResult = result;
    std::cout << "[Network] Race result received (" << static_cast<int>(result.entryCount) << " players)." << std::endl;
}

void MultiplayerManager::OnRaceStarted()
{
    m_isGameStarted = true;
    m_hasGoTime = false;
    m_hasReportedFinish = false;
    m_raceResult.reset();

    // 途中で誰かが抜けても 1P〜4P がずれないよう、開始時点の並びを保存する
    m_raceRoster = m_playersInRoom;

    // サーバーと同じく全員の準備状態を解除する
    for (auto& [id, isReady] : m_playerReadyState)
    {
        isReady = false;
    }

    std::cout << "[Network] Race started with " << m_raceRoster.size() << " players." << std::endl;
}

void MultiplayerManager::OnConnectionLost()
{
    std::cout << "[Network] Connection to server lost." << std::endl;

    CloseSockets();
    ClearRaceSyncState();

    m_connectionState = ConnectionState::Lost;
}

// ============================================================
// ロビー
// ============================================================
void MultiplayerManager::UpdateLobby()
{
    UpdateConnection();
    if (!IsOnlineMode()) return;

    // ロビーにいる間に時計を合わせ、レース開始時には同期済みにしておく
    SendPingIfDue();
    ReceiveUdp(TimeManager::Instance().GetDeltaTime());

#ifdef _DEBUG
    // 参加者リストが全クライアントで一致しているかの確認用
    static size_t s_lastSize = 0;
    if (m_playersInRoom.size() != s_lastSize)
    {
        s_lastSize = m_playersInRoom.size();
        std::cout << "[Lobby] Me=" << static_cast<int>(m_myClientId) << " Room=[";
        for (uint8_t id : m_playersInRoom) std::cout << static_cast<int>(id) << " ";
        std::cout << "]" << std::endl;
    }
#endif
}

void MultiplayerManager::AddPlayerToRoom(uint8_t id)
{
    if (IsInRoom(id)) return;

    // サーバーが入室順に通知してくるので、届いた順に並べれば全員が同じ並びになる
    m_playersInRoom.push_back(id);
    m_playerReadyState.try_emplace(id, false);
}

void MultiplayerManager::RemovePlayerFromRoom(uint8_t id)
{
    std::erase(m_playersInRoom, id);
    m_playerReadyState.erase(id);

    // 遅れて届いたUDPで復活しないよう、ApplyDelayedPackets でも部屋にいるかを確認している
    m_networkCars.erase(id);
    m_predictionMeter.RemoveCar(id);

    // 同じIDが次の試合で別の人に割り当てられても、古い連番で弾かれないようにする
    m_udpManager.ResetClientSequence(id);

    std::cout << "[Network] Player " << static_cast<int>(id) << " left." << std::endl;
}

bool MultiplayerManager::IsInRoom(uint8_t id) const
{
    return std::find(m_playersInRoom.begin(), m_playersInRoom.end(), id) != m_playersInRoom.end();
}

void MultiplayerManager::SendReadySignal()
{
    if (!IsOnlineMode()) return;

    bool& isReady = m_playerReadyState[m_myClientId];
    isReady = !isReady;

    m_tcpManager.SendPacket(PacketReady{
        MakeHeader<PacketReady>(PacketType::Ready, m_myClientId),
        isReady ? ReadyState::Ready : ReadyState::NotReady });
}

void MultiplayerManager::SendGameStartSignal()
{
    if (!IsOnlineMode() || m_isGameStarted) return;

    // 押しっぱなしでも、要求は一定間隔でしか送らない
    const uint32_t now = NetworkClock::NowMs();
    if (now - m_lastStartRequestMs < START_REQUEST_INTERVAL_MS) return;
    m_lastStartRequestMs = now;

    // ここでは開始しない。サーバーが条件を確認して全員へ通知する
    m_tcpManager.SendPacket(PacketReady{
        MakeHeader<PacketReady>(PacketType::Ready, m_myClientId), ReadyState::StartGame });
}

void MultiplayerManager::ResetLobbyState()
{
    m_playersInRoom.clear();
    m_playerReadyState.clear();
    m_raceRoster.clear();
    m_isGameStarted = false;

    ClearRaceSyncState();
}

void MultiplayerManager::ResetForRematch()
{
    m_isGameStarted = false;
    m_raceRoster.clear();
    ClearRaceSyncState();

    // 自分の分だけ解除する（先に戻って準備完了した人の状態を消さないため）
    m_playerReadyState[m_myClientId] = false;

    // ロビーに戻ったことを伝える（全員が戻るとサーバーが次の入室を受け付ける）
    if (IsOnlineMode())
    {
        m_tcpManager.SendPacket(MakeHeader<PacketHeader>(PacketType::LobbyReturn, m_myClientId));
    }
}

int MultiplayerManager::GetReadyMemberCount() const
{
    int count = 0;
    for (uint8_t id : m_playersInRoom)
    {
        if (IsPlayerReady(id)) ++count;
    }
    return count;
}

bool MultiplayerManager::IsPlayerReady(uint8_t id) const
{
    const auto it = m_playerReadyState.find(id);
    return it != m_playerReadyState.end() && it->second;
}

bool MultiplayerManager::IsHost() const
{
    // サーバーと同じく、入室順の先頭をホストとする
    return !m_playersInRoom.empty() && m_playersInRoom.front() == m_myClientId;
}

int MultiplayerManager::GetMyGridIndex() const
{
    if (!IsOnlineMode()) return 0;

    const int slot = GetRaceSlot(m_myClientId);
    if (slot >= 0) return slot;

    std::cout << "[Network Warning] My client ID (" << static_cast<int>(m_myClientId)
        << ") is not in the race roster. Falling back to grid 0." << std::endl;
    return 0;
}

int MultiplayerManager::GetRaceSlot(uint8_t id) const
{
    const auto it = std::find(m_raceRoster.begin(), m_raceRoster.end(), id);
    if (it == m_raceRoster.end()) return -1;

    return static_cast<int>(std::distance(m_raceRoster.begin(), it));
}

// ============================================================
// レース同期
// ============================================================
void MultiplayerManager::SyncGameState(ID3D11Device* device, const LocalCarSnapshot& local, const CarPartsTransforms& baseTransforms)
{
    if (!IsOnlineMode()) return;

    const float dt = TimeManager::Instance().GetDeltaTime();

    // 切断テスト中は送受信を止め、他車の予測移動だけを進める
    // 10秒以上続けるとサーバーから切断され、本物の切断と同じ流れを確認できる
    if (m_diagnostics.IsSimulatingDisconnect())
    {
        UpdateNetworkCars(dt);
        return;
    }

    UpdateConnection();
    if (!IsOnlineMode()) return;

    // 送信レートを描画レートから切り離す
    const float sendInterval = 1.0f / std::max(m_sendRateHz, 1.0f);
    m_sendTimer += dt;
    if (m_sendTimer >= sendInterval)
    {
        m_sendTimer = std::fmod(m_sendTimer, sendInterval);
        SendLocalCarState(local);
    }

    SendPingIfDue();
    ReceiveUdp(dt);
    QueueReceivedPackets();
    ApplyDelayedPackets(device, local.transform.scale, baseTransforms);
    UpdateNetworkCars(dt);
}

void MultiplayerManager::NotifyLoadComplete()
{
    if (!IsOnlineMode()) return;

    m_tcpManager.SendPacket(MakeHeader<PacketHeader>(PacketType::LoadComplete, m_myClientId));
}

void MultiplayerManager::ReportFinish(uint32_t raceTimeMs)
{
    if (!IsOnlineMode() || m_hasReportedFinish) return;
    m_hasReportedFinish = true;

    // 着順に関わるので、確実に届くTCPで送る
    m_tcpManager.SendPacket(PacketFinishReport{
        MakeHeader<PacketFinishReport>(PacketType::FinishReport, m_myClientId), raceTimeMs });
}

std::optional<uint32_t> MultiplayerManager::GetGoLocalTime() const
{
    if (!m_hasGoTime) return std::nullopt;
    return m_goLocalMs;
}

void MultiplayerManager::ClearRaceSyncState()
{
    m_networkCars.clear();
    m_delayedCarUpdates = {};

    // 計測の履歴はレースごとに捨てる（集計はリセットするまで残す）
    m_predictionMeter.ClearHistory();

    m_sendTimer = 0.0f;
    m_hasGoTime = false;
    m_hasReportedFinish = false;
    m_raceResult.reset();
}

void MultiplayerManager::SendLocalCarState(const LocalCarSnapshot& local)
{
    PacketCarUpdate myCarData = {};
    myCarData.header = MakeHeader<PacketCarUpdate>(PacketType::CarUpdate, m_myClientId);

    // 送信した瞬間ではなく「この状態を計算した時刻」を入れる（受け手の先読みが正確になる）
    // 物理がまだ一度も動いていなければ今の時刻を使う
    const uint32_t stateTimeMs = (local.stateTimeMs != 0) ? local.stateTimeMs : NetworkClock::NowMs();
    myCarData.sendTimeMs = m_clockSync.ToServerMs(stateTimeMs);

    myCarData.posX = local.transform.posX;
    myCarData.posY = local.transform.posY;
    myCarData.posZ = local.transform.posZ;
    myCarData.rotX = local.transform.rotX;
    myCarData.rotY = local.transform.rotY;
    myCarData.rotZ = local.transform.rotZ;

    myCarData.velX = local.velX;
    myCarData.velZ = local.velZ;

    // 操作も送る（前輪の角度は受け手が操作から作るので、角度そのものは送らない）
    myCarData.accelInput = EncodeInputAxis(local.input.accel);
    myCarData.turnInput = EncodeInputAxis(local.input.turn);
    myCarData.flags.isHandbrake = local.input.handbrake ? 1 : 0;

    myCarData.flags.isOnRoad = local.isOnRoad ? 1 : 0;
    myCarData.flags.isFinished = local.isFinished ? 1 : 0;
    myCarData.raceProgress = local.raceProgress;

    // デバッグの改ざんテストは、この本物の状態をもとに1か所だけ変えて送る
    m_lastSentCarUpdate = myCarData;

    m_udpManager.SendPacket(myCarData);
    m_diagnostics.AddSentBytes(sizeof(PacketCarUpdate));
}

void MultiplayerManager::SendPingIfDue()
{
    // 入室が確定するまではサーバーに認証されていないので送らない
    if (!IsInRoom(m_myClientId)) return;

    const uint32_t now = NetworkClock::NowMs();
    if (now - m_lastPingSentMs < m_clockSync.GetPingIntervalMs()) return;
    m_lastPingSentMs = now;

    // 送信時刻をパケットに入れて往復させる
    const PacketPing ping{ MakeHeader<PacketPing>(PacketType::Ping, m_myClientId), now, 0 };
    m_udpManager.SendPacket(ping);
    m_diagnostics.AddSentBytes(sizeof(PacketPing));
}

void MultiplayerManager::ReceiveUdp(float dt)
{
    m_received.Clear();
    m_udpManager.ReceivePackets(m_received);

    // 帯域の計測はロビーでもレース中でも毎フレーム行う
    m_diagnostics.AddReceivedBytes(m_received.carUpdates.size() * sizeof(PacketCarUpdate));
    m_diagnostics.AddReceivedBytes(m_received.pings.size() * sizeof(PacketPing));
    m_diagnostics.UpdateBandwidth(dt);

    if (m_received.datagramCount == 0) return;

    // UDPが届いていればサーバーは生きている
    const uint32_t now = NetworkClock::NowMs();
    m_lastServerResponseMs = now;

    for (const PacketPing& ping : m_received.pings)
    {
        m_clockSync.AddSample(ping, now);
        m_diagnostics.OnPingReceived(ping.clientTimeMs);
    }
}

void MultiplayerManager::QueueReceivedPackets()
{
    // 人工レイテンシを再現するため、反映する時刻を付けて積む
    const auto releaseTime = std::chrono::steady_clock::now() + m_diagnostics.GetSimulatedLatency();

    for (const auto& pkt : m_received.carUpdates)
    {
        if (pkt.header.clientId == m_myClientId) continue;
        if (m_diagnostics.ShouldDropPacket()) continue;

        m_delayedCarUpdates.push({ pkt, releaseTime });
    }
}

void MultiplayerManager::ApplyDelayedPackets(ID3D11Device* device, float allScale, const CarPartsTransforms& baseTransforms)
{
    const auto now = std::chrono::steady_clock::now();
    const uint32_t nowLocalMs = NetworkClock::NowMs();
    const uint32_t nowServerMs = m_clockSync.ToServerMs(nowLocalMs);

    // 先読みの誤差と一緒に残す条件（この端末に掛けている障害シミュレーション）
    PredictionErrorMeter::Conditions conditions;
    conditions.simulatedLatencyMs = static_cast<int>(m_diagnostics.GetSimulatedLatency().count());
    conditions.simulatedDropRate = m_diagnostics.GetSimulatedDropRate();

    while (!m_delayedCarUpdates.empty() && m_delayedCarUpdates.front().releaseTime <= now)
    {
        const PacketCarUpdate pkt = m_delayedCarUpdates.front().packet;
        m_delayedCarUpdates.pop();

        const uint8_t id = pkt.header.clientId;

        // 退出した人の古い座標で車が復活しないよう、部屋にいないIDは無視する
        if (!IsInRoom(id)) continue;

        // 先読みの誤差を測る（サーバー時刻で比べるので、時計が合ってからだけ）
        if (m_clockSync.IsSynced())
        {
            m_predictionMeter.OnPacket(id, RemotePrediction::FromPacket(pkt), pkt.sendTimeMs, nowServerMs, conditions);
        }

        auto it = m_networkCars.find(id);
        if (it == m_networkCars.end())
        {
            auto newCar = std::make_unique<NetworkCar>();
            newCar->Init(device, id, allScale,
                baseTransforms.body, baseTransforms.wheelFL, baseTransforms.wheelFR,
                baseTransforms.wheelRL, baseTransforms.wheelRR);
            newCar->SetPredictionMode(m_predictionMode);

            it = m_networkCars.emplace(id, std::move(newCar)).first;
        }

        it->second->UpdateFromPacket(pkt, GetPacketAgeMs(pkt, nowServerMs), nowLocalMs);
    }
}

void MultiplayerManager::UpdateNetworkCars(float dt)
{
    const uint32_t nowLocalMs = NetworkClock::NowMs();

    for (auto& [id, carPtr] : m_networkCars)
    {
        carPtr->Update(dt, nowLocalMs);
    }
}

uint32_t MultiplayerManager::GetPacketAgeMs(const PacketCarUpdate& packet, uint32_t nowServerMs) const
{
    if (!m_clockSync.IsSynced()) return 0;

    // 相手の時計がずれていると、未来の時刻（引き算で巨大な値）や極端に古い時刻になる
    // その場合は先読みしない（車が飛ぶより、少し遅れて見える方が安全）
    const uint32_t ageMs = nowServerMs - packet.sendTimeMs;
    return (ageMs <= MAX_TRUSTED_PACKET_AGE_MS) ? ageMs : 0;
}

void MultiplayerManager::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj)
{
    const bool showGhost = m_diagnostics.IsGhostVisible();

    for (auto& [id, car] : m_networkCars)
    {
        if (showGhost) car->DrawGhost(context, view, proj);
        car->Draw(context, view, proj);
    }
}

void MultiplayerManager::DrawDebugGUI()
{
    m_diagnostics.DrawDebugGUI(m_udpManager, m_sendRateHz, m_clockSync);

    // ---- 他車の表示に使う先読み ----
    // 同じ回線の条件のまま切り替えて、見え方の違いを確かめる（動画での比較用）
    ImGui::Spacing();
    ImGui::SeparatorText("他車の表示に使う先読み");

    bool isModeChanged = false;
    if (ImGui::RadioButton("直線##DisplayPrediction", m_predictionMode == RemotePrediction::Mode::Linear))
    {
        m_predictionMode = RemotePrediction::Mode::Linear;
        isModeChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("円弧（進む向き）##DisplayPrediction", m_predictionMode == RemotePrediction::Mode::ArcCourse))
    {
        m_predictionMode = RemotePrediction::Mode::ArcCourse;
        isModeChanged = true;
    }
    ImGui::TextDisabled("人工遅延を 200ms 以上にして切り替えると違いが分かります");

    if (isModeChanged)
    {
        for (auto& [id, car] : m_networkCars)
        {
            car->SetPredictionMode(m_predictionMode);
        }
    }

    // 他車の先読みがどれだけ外れたか（表示の方式に関係なく、全方式を計測し続ける）
    m_predictionMeter.DrawDebugGUI();

#ifdef _DEBUG
    // ---- 不正対策の確認 ----
    // 走っている途中で押すと、実際より速いゴールタイムを報告する（改造クライアントの再現）
    // サーバーは進行度がゴールに届くまで完走にしないので、1位にならないことを確かめられる
    constexpr uint32_t FAKE_FINISH_TIME_MS = 5000;

    ImGui::Spacing();
    ImGui::SeparatorText("不正対策の確認");
    ImGui::TextDisabled("押すと、今すぐ %u ms でゴールしたと報告します", static_cast<unsigned>(FAKE_FINISH_TIME_MS));
    if (ImGui::Button("偽のゴール報告を送る"))
    {
        DebugSendFakeFinishReport(FAKE_FINISH_TIME_MS);
    }

    // サーバーが弾けば、相手の画面の自車は何も変わらない（サーバーのログに Rejected が出る）
    ImGui::TextDisabled("自車の状態を1か所だけ改ざんして1回送ります");
    if (ImGui::Button("NaN の座標を送る"))
    {
        DebugSendTamperedCarUpdate(true);
    }
    ImGui::SameLine();
    if (ImGui::Button("ありえない速度を送る"))
    {
        DebugSendTamperedCarUpdate(false);
    }
#endif
}

#ifdef _DEBUG
void MultiplayerManager::DebugSendFakeFinishReport(uint32_t raceTimeMs)
{
    if (!IsOnlineMode()) return;

    // 本物の報告（ReportFinish）と違い、送信済みかどうかを見ずに送る
    m_tcpManager.SendPacket(PacketFinishReport{
        MakeHeader<PacketFinishReport>(PacketType::FinishReport, m_myClientId), raceTimeMs });

    std::cout << "[Debug] Sent a fake finish report: " << raceTimeMs << " ms" << std::endl;
}

void MultiplayerManager::DebugSendTamperedCarUpdate(bool breakPosition)
{
    if (!IsOnlineMode()) return;

    // まだ一度も送っていなければ、もとにする本物の状態がない（空のまま送るとサーバーが黙って捨てる）
    if (m_lastSentCarUpdate.header.type != PacketType::CarUpdate)
    {
        std::cout << "[Debug] No car update has been sent yet. Start the race first." << std::endl;
        return;
    }

    // 秒速6万（最高速度の約17倍）。相手の画面では0.3秒の先読みで約1万8千先へ飛ぶ
    constexpr float FAKE_VELOCITY_PER_FRAME = 1000.0f;

    // 本物の最後の状態をもとに、1か所だけ変える（ほかの判定に引っかからないようにするため）
    PacketCarUpdate tampered = m_lastSentCarUpdate;
    if (breakPosition)
    {
        tampered.posX = std::numeric_limits<float>::quiet_NaN();
    }
    else
    {
        tampered.velX = FAKE_VELOCITY_PER_FRAME;
        tampered.velZ = 0.0f;
    }

    m_udpManager.SendPacket(tampered);
    std::cout << "[Debug] Sent a tampered car update: "
        << (breakPosition ? "NaN position" : "impossible velocity") << std::endl;
}
#endif