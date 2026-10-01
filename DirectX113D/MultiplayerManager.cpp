#include "MultiplayerManager.h"
#include "NetworkClock.h"
#include "TimeManager.h"

#include <iostream>
#include <algorithm>
#include <cmath>
#include <limits>
#include <imgui.h>

void MultiplayerManager::Init()
{
    m_config = NetworkConfig::LoadOrDefault("Asset/Config/network.json");

    // 他車の先読みに使う車の性能（全員が同じファイルを読むので、送り手の車と同じ値になる）
    CarPhysicsParams carParams;
    CarPhysics::LoadParams(CarPhysics::CONFIG_PATH, carParams);
    m_remoteCars.SetCarParams(carParams);

    // 希望するIDを決める（衝突したらサーバーが振り直す）
    m_connection.GenerateClientId();
}

// ============================================================
// 接続
// ============================================================
bool MultiplayerManager::StartOnline()
{
    if (IsOnlineMode()) return true;

    if (!m_connection.Connect(m_config)) return false;

    // 前の部屋とレースの状態を捨てる（入室の結果は、この後サーバーから届く）
    ResetLobbyState();

    // 前回の切断テストが残っていると、接続した直後に送受信が止まってしまう
    m_diagnostics.StopDisconnectSimulation();
    return true;
}

void MultiplayerManager::LeaveOnline()
{
    m_connection.Disconnect();
    ResetLobbyState();
}

void MultiplayerManager::UpdateConnection()
{
    if (!IsOnlineMode()) return;

    // 受信を先に行う（読み込みで止まった直後に、届いていた応答を見落とさないため）
    for (const std::vector<char>& packetData : m_connection.ReceiveTcp())
    {
        HandleTcpPacket(packetData);
    }

    // 通信が途絶えたら、レースの同期状態も捨てる（入室を断られた時は、まだ何も始まっていない）
    if (!m_connection.CheckAlive() && m_connection.GetState() == ConnectionState::Lost)
    {
        ClearRaceSyncState();
    }
}

void MultiplayerManager::HandleTcpPacket(const std::vector<char>& packetData)
{
    PacketHeader header;
    if (!TryParsePacket(packetData.data(), packetData.size(), header)) return;

    switch (header.type)
    {
    case PacketType::JoinAccepted: OnJoinAccepted(packetData);            break;
    case PacketType::JoinRejected: OnJoinRejected(packetData);            break;
    case PacketType::Join:         m_room.AddPlayer(header.clientId);     break;
    case PacketType::Leave:        RemovePlayerFromRoom(header.clientId); break;
    case PacketType::Ready:        OnReadyPacket(packetData);             break;
    case PacketType::Countdown:    OnCountdownPacket(packetData);         break;
    case PacketType::RaceResult:   OnRaceResultPacket(packetData);        break;
    case PacketType::Heartbeat:    break; // 受信時刻の更新だけで十分
    default:                       break; // 未知の種別は無視する
    }
}

void MultiplayerManager::OnJoinAccepted(const std::vector<char>& packetData)
{
    PacketJoinAccepted accepted;
    if (!TryParsePacket(packetData.data(), packetData.size(), accepted)) return;

    // IDが振り直されていれば従ってから、自分を部屋に入れる
    m_connection.OnJoinAccepted(accepted.header.clientId, accepted.sessionToken);
    m_room.AddPlayer(GetMyClientId());
}

void MultiplayerManager::OnJoinRejected(const std::vector<char>& packetData)
{
    PacketJoinRejected rejected;
    if (!TryParsePacket(packetData.data(), packetData.size(), rejected)) return;

    m_connection.OnJoinRejected(rejected.reason);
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
    const bool isReady = (ready.state == ReadyState::Ready);

    // 部屋にいない人の状態は記録しない
    if (!m_room.SetReady(id, isReady)) return;

#ifdef _DEBUG
    std::cout << "[Lobby] Player " << static_cast<int>(id)
        << (isReady ? " is READY" : " canceled READY") << std::endl;
#endif
}

void MultiplayerManager::OnCountdownPacket(const std::vector<char>& packetData)
{
    PacketCountdown countdown;
    if (!TryParsePacket(packetData.data(), packetData.size(), countdown)) return;

    const ClockSync& clock = m_connection.GetClock();
    if (clock.IsSynced())
    {
        // サーバー時刻を自分の時計に直す（届くまでの遅延に関係なく、全員が同じ瞬間にGO）
        // 1回だけ変換する時刻なので、寄せている途中の時差ではなく、一番正しい推定をそのまま使う
        m_goLocalMs = clock.ToLocalMsUnsmoothed(countdown.goServerTimeMs);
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
    m_hasGoTime = false;
    m_hasReportedFinish = false;
    m_raceResult.reset();

    // 開始時点の並びを残し、全員の準備状態を解除する（途中で抜けても 1P〜4P がずれない）
    m_room.StartRace();

    std::cout << "[Network] Race started with " << m_room.GetRaceRosterSize() << " players." << std::endl;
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
    const std::vector<uint8_t>& players = m_room.GetPlayers();
    if (players.size() != s_lastSize)
    {
        s_lastSize = players.size();
        std::cout << "[Lobby] Me=" << static_cast<int>(GetMyClientId()) << " Room=[";
        for (uint8_t id : players) std::cout << static_cast<int>(id) << " ";
        std::cout << "]" << std::endl;
    }
#endif
}

void MultiplayerManager::RemovePlayerFromRoom(uint8_t id)
{
    m_room.RemovePlayer(id);

    // 車と計測の履歴を捨てる（遅れて届いたUDPで復活しないよう、反映の時にも部屋にいるかを確認している）
    // 連番は車が持っているので一緒に消える（同じIDが次の試合で別の人に割り当てられても、古い連番で弾かれない）
    m_remoteCars.RemoveCar(id);

    std::cout << "[Network] Player " << static_cast<int>(id) << " left." << std::endl;
}

void MultiplayerManager::SendReadySignal()
{
    if (!IsOnlineMode()) return;

    const uint8_t myId = GetMyClientId();
    const bool isReady = m_room.ToggleReady(myId);

    m_connection.SendTcp(PacketReady{
        MakeHeader<PacketReady>(PacketType::Ready, myId),
        isReady ? ReadyState::Ready : ReadyState::NotReady });
}

void MultiplayerManager::SendGameStartSignal()
{
    if (!IsOnlineMode() || m_room.IsRaceStarted()) return;

    // 押しっぱなしでも、要求は一定間隔でしか送らない
    const uint32_t now = NetworkClock::NowMs();
    if (now - m_lastStartRequestMs < START_REQUEST_INTERVAL_MS) return;
    m_lastStartRequestMs = now;

    // ここでは開始しない。サーバーが条件を確認して全員へ通知する
    m_connection.SendTcp(PacketReady{
        MakeHeader<PacketReady>(PacketType::Ready, GetMyClientId()), ReadyState::StartGame });
}

void MultiplayerManager::ResetLobbyState()
{
    m_room.Clear();
    ClearRaceSyncState();
}

void MultiplayerManager::ResetForRematch()
{
    ClearRaceSyncState();

    // レースの並びを捨て、自分の準備だけを解除する（先に戻って準備完了した人の状態を消さないため）
    m_room.ResetForRematch(GetMyClientId());

    // ロビーに戻ったことを伝える（全員が戻るとサーバーが次の入室を受け付ける）
    if (IsOnlineMode())
    {
        m_connection.SendTcp(MakeHeader<PacketHeader>(PacketType::LobbyReturn, GetMyClientId()));
    }
}

int MultiplayerManager::GetMyGridIndex() const
{
    if (!IsOnlineMode()) return 0;

    const int slot = GetRaceSlot(GetMyClientId());
    if (slot >= 0) return slot;

    std::cout << "[Network Warning] My client ID (" << static_cast<int>(GetMyClientId())
        << ") is not in the race roster. Falling back to grid 0." << std::endl;
    return 0;
}

// ============================================================
// レース同期
// ============================================================
void MultiplayerManager::ReceiveGameState(ID3D11Device* device, float allScale, const CarPartsTransforms& baseTransforms)
{
    if (!IsOnlineMode()) return;

    // 切断テスト中は送受信を止める（他車の先読みは、物理の後の UpdateRemoteCars で進み続ける）
    // 10秒以上続けるとサーバーから切断され、本物の切断と同じ流れを確認できる
    if (m_diagnostics.IsSimulatingDisconnect()) return;

    UpdateConnection();
    if (!IsOnlineMode()) return;

    SendPingIfDue();
    ReceiveUdp(TimeManager::Instance().GetDeltaTime());
    QueueReceivedPackets();

    // 反映時刻が来た他車の状態を適用する（描く時刻の姿勢にするのは、物理の後の UpdateRemoteCars）
    m_remoteCars.ApplyDuePackets(m_connection.GetClock(), m_room, GetMeasureConditions(),
        device, allScale, baseTransforms);
}

void MultiplayerManager::SendLocalCar(const LocalCarSnapshot& local)
{
    if (!IsOnlineMode() || m_diagnostics.IsSimulatingDisconnect()) return;

    // 物理がまだ一度も進んでいなければ、送る状態がない（最初のフレームは0ステップのことがある）
    if (local.stateTimeMs == 0) return;

    // 送るかどうかは、物理のステップの時刻と操作の変化で決める（フレームの数では決めない）
    const CarSendScheduler::Reason reason = m_sendScheduler.Decide(local.stateTimeMs, local.input);
    if (reason == CarSendScheduler::Reason::None) return;

    SendLocalCarState(local);
    m_sendScheduler.OnSent(local.stateTimeMs, local.input, reason, NetworkClock::NowMs());
}

void MultiplayerManager::NotifyLoadComplete()
{
    if (!IsOnlineMode()) return;

    m_connection.SendTcp(MakeHeader<PacketHeader>(PacketType::LoadComplete, GetMyClientId()));
}

void MultiplayerManager::ReportFinish(uint32_t raceTimeMs)
{
    if (!IsOnlineMode() || m_hasReportedFinish) return;
    m_hasReportedFinish = true;

    // 着順に関わるので、確実に届くTCPで送る
    m_connection.SendTcp(PacketFinishReport{
        MakeHeader<PacketFinishReport>(PacketType::FinishReport, GetMyClientId()), raceTimeMs });
}

std::optional<uint32_t> MultiplayerManager::GetGoLocalTime() const
{
    if (!m_hasGoTime) return std::nullopt;
    return m_goLocalMs;
}

void MultiplayerManager::ClearRaceSyncState()
{
    // 他車・預かり中のパケット・計測の履歴を捨てる（計測の集計はリセットするまで残す）
    m_remoteCars.Clear();

    // 次のレースの最初の状態は、間隔を待たずに送る
    m_sendScheduler.Reset();
    m_hasGoTime = false;
    m_hasReportedFinish = false;
    m_raceResult.reset();
}

void MultiplayerManager::SendLocalCarState(const LocalCarSnapshot& local)
{
    PacketCarUpdate myCarData = {};
    myCarData.header = MakeHeader<PacketCarUpdate>(PacketType::CarUpdate, GetMyClientId());

    // 送信した瞬間ではなく「この状態を計算した時刻」を入れる（受け手の先読みが正確になる）
    // 物理がまだ一度も動いていなければ今の時刻を使う
    const uint32_t stateTimeMs = (local.stateTimeMs != 0) ? local.stateTimeMs : NetworkClock::NowMs();
    myCarData.sendTimeMs = m_connection.GetClock().ToServerMs(stateTimeMs);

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

    m_connection.SendUdp(myCarData);
    m_diagnostics.AddSentBytes(sizeof(PacketCarUpdate));
}

void MultiplayerManager::SendPingIfDue()
{
    if (m_connection.SendPingIfDue())
    {
        m_diagnostics.AddSentBytes(sizeof(PacketPing));
    }
}

void MultiplayerManager::ReceiveUdp(float dt)
{
    // 受信と時計合わせは接続の担当。ここでは帯域とRTTを記録する
    m_received.Clear();
    m_connection.ReceiveUdp(m_received);

    // 帯域は届いたバイト数そのもので数える
    // 帯域の計測はロビーでもレース中でも毎フレーム行う
    m_diagnostics.AddReceivedBytes(m_received.receivedBytes);
    m_diagnostics.UpdateBandwidth(dt);

    for (const PacketPing& ping : m_received.pings)
    {
        m_diagnostics.OnPingReceived(ping.clientTimeMs);
    }
}

void MultiplayerManager::QueueReceivedPackets()
{
    // 悪い回線の再現はここで行い、他車の処理にはいつ反映するかだけを渡す
    const auto now = std::chrono::steady_clock::now();
    const uint8_t myId = GetMyClientId();

    for (const auto& pkt : m_received.carUpdates)
    {
        if (pkt.header.clientId == myId) continue;
        if (m_diagnostics.ShouldDropPacket()) continue;

        m_remoteCars.Enqueue(pkt, now + m_diagnostics.NextPacketDelay());
    }
}

PredictionErrorMeter::Conditions MultiplayerManager::GetMeasureConditions() const
{
    PredictionErrorMeter::Conditions conditions;
    conditions.simulatedLatencyMs = static_cast<int>(m_diagnostics.GetSimulatedLatency().count());
    conditions.simulatedDropRate = m_diagnostics.GetSimulatedDropRate();
    conditions.simulatedJitterMs = m_diagnostics.GetSimulatedJitterMs();
    return conditions;
}

void MultiplayerManager::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj)
{
    m_remoteCars.Draw(context, view, proj, m_diagnostics.IsGhostVisible());
}

void MultiplayerManager::DrawDebugGUI()
{
    // 座標をいつ送るか（決まった間隔・操作が変わったらすぐ送る）と、送った回数・古さ
    m_sendScheduler.DrawDebugGUI();

    // 時計合わせ・悪い回線の再現・受信の検証・通信量
    ImGui::Spacing();
    m_diagnostics.DrawDebugGUI(m_connection.GetMalformedPacketCount(), m_connection.GetClock());

    // 他車の表示に使う先読みの切り替えと、先読みのずれの計測
    m_remoteCars.DrawDebugGUI();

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
    // トークンが違うUDPは、サーバーが中身を見る前に捨てる（サーバーのログに wrong session token と出る）
    ImGui::TextDisabled("中身は本物のまま、トークンだけ違うものにして1回送ります");
    if (ImGui::Button("違うトークンで座標を送る"))
    {
        DebugSendCarUpdateWithWrongToken();
    }
#endif
}

#ifdef _DEBUG
void MultiplayerManager::DebugSendFakeFinishReport(uint32_t raceTimeMs)
{
    if (!IsOnlineMode()) return;

    // 本物の報告（ReportFinish）と違い、送信済みかどうかを見ずに送る
    m_connection.SendTcp(PacketFinishReport{
        MakeHeader<PacketFinishReport>(PacketType::FinishReport, GetMyClientId()), raceTimeMs });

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

    m_connection.SendUdp(tampered);
    std::cout << "[Debug] Sent a tampered car update: "
        << (breakPosition ? "NaN position" : "impossible velocity") << std::endl;
}

void MultiplayerManager::DebugSendCarUpdateWithWrongToken()
{
    if (!IsOnlineMode()) return;

    // まだ一度も送っていなければ、もとにする本物の状態がない
    if (m_lastSentCarUpdate.header.type != PacketType::CarUpdate)
    {
        std::cout << "[Debug] No car update has been sent yet. Start the race first." << std::endl;
        return;
    }

    // 中身は本物のまま、トークンだけ違うものにする（同じ回線の他人が、このIDを名乗った場合の再現）
    m_connection.CorruptNextUdpTokenForTest();
    m_connection.SendUdp(m_lastSentCarUpdate);
    std::cout << "[Debug] Sent a car update with a wrong session token." << std::endl;
}
#endif