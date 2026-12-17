#include "Network/Session/MultiplayerManager.h"
#include "Engine/Platform/NetworkClock.h"

#include <iostream>
#include <algorithm>
#include <cmath>
#include <limits>
#include <imgui.h>

void MultiplayerManager::Init()
{
    m_config = NetworkConfig::LoadOrDefault("Asset/Config/network.json");
    // 希望するIDを決める（衝突したらサーバーが振り直す）
    m_connection.GenerateClientId();
}

// ============================================================
// 接続
// ============================================================
bool MultiplayerManager::StartOnline(uint32_t carParamsHash, uint32_t courseHash)
{
    if (IsOnlineMode()) return true;

    if (!m_connection.Connect(m_config, carParamsHash, courseHash)) return false;

    // 前の部屋とレースの状態を捨てる（入室の結果は、この後サーバーから届く）
    ResetLobbyState();

    // 前回の切断テストが残っていると、接続した直後に送受信が止まってしまう
    m_diagnostics.StopDisconnectSimulation();

    // 悪い回線の再現（ロス）を RUDP のデータグラムにも掛ける（送り直しで届くことを、画面で確かめられるように）
    m_connection.SetReliableLossSimulation([this]() { return m_diagnostics.ShouldDropPacket(); });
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
    case PacketType::RoomList:     OnRoomListPacket(packetData);          break;
    case PacketType::RoomEntered:  OnRoomEntered(packetData);             break;
    case PacketType::RoomEnterRejected: OnRoomEnterRejected(packetData);  break;
    case PacketType::Join:         m_room.AddPlayer(header.clientId);     break;
    case PacketType::Leave:        RemovePlayerFromRoom(header.clientId); break;
    case PacketType::Ready:        OnReadyPacket(packetData);             break;
    case PacketType::Countdown:    OnCountdownPacket(packetData);         break;
    case PacketType::RaceResult:   OnRaceResultPacket(packetData);        break;
    case PacketType::ItemResult:   OnItemResultPacket(packetData);        break;
    case PacketType::OilPlaced:    OnOilPlacedPacket(packetData);         break;
    case PacketType::OilHit:       OnOilHitPacket(packetData);            break;
    case PacketType::ServerLog:    OnServerLogPacket(packetData);         break;
    case PacketType::Heartbeat:    break; // 受信時刻の更新だけで十分
    default:                       break; // 未知の種別は無視する
    }
}

void MultiplayerManager::OnJoinAccepted(const std::vector<char>& packetData)
{
    PacketJoinAccepted accepted;
    if (!TryParsePacket(packetData.data(), packetData.size(), accepted)) return;

    // IDが振り直されていれば従う（サーバーには入ったが、まだどの部屋にもいない。部屋はロビーで選ぶ）
    m_connection.OnJoinAccepted(accepted);
}

void MultiplayerManager::OnJoinRejected(const std::vector<char>& packetData)
{
    PacketJoinRejected rejected;
    if (!TryParsePacket(packetData.data(), packetData.size(), rejected)) return;

    m_connection.OnJoinRejected(rejected.reason);
}

void MultiplayerManager::OnRoomListPacket(const std::vector<char>& packetData)
{
    PacketRoomList list;
    if (!TryParsePacket(packetData.data(), packetData.size(), list)) return;

    // 画面はパケットを読まないので、ゲームの型に直しておく
    std::array<RoomSummary, ROOM_COUNT> summaries;
    for (int i = 0; i < ROOM_COUNT; ++i)
    {
        summaries[i].memberCount = list.rooms[i].memberCount;
        summaries[i].isRacing = (list.rooms[i].isRacing != 0);
    }
    m_roomSummaries = summaries;
}

void MultiplayerManager::OnRoomEntered(const std::vector<char>& packetData)
{
    PacketRoomEntered entered;
    if (!TryParsePacket(packetData.data(), packetData.size(), entered)) return;

    // 部屋にいた人の Join と準備状態は、この前に届いている。自分を最後に入れるので「既存…→自分」の順になる
    m_myRoomId = entered.roomId;
    m_isEnteringRoom = false;
    m_room.AddPlayer(GetMyClientId());
    std::cout << "[Network] Entered room " << (static_cast<int>(m_myRoomId) + 1) << "." << std::endl;
}

void MultiplayerManager::OnRoomEnterRejected(const std::vector<char>& packetData)
{
    PacketRoomEnterRejected rejected;
    if (!TryParsePacket(packetData.data(), packetData.size(), rejected)) return;

    // サーバーからは切断されていないので、一覧に戻って選び直せる。理由はロビーが通知に出す
    m_isEnteringRoom = false;
    m_roomEnterRejection = rejected.reason;
    std::cout << "[Network] Could not enter the room. Reason: " << static_cast<int>(rejected.reason) << std::endl;
}

void MultiplayerManager::EnterRoom(uint8_t roomId)
{
    // 入室の許可が来る前は、サーバーが部屋の頼みを受け付けない
    if (!IsOnlineMode() || !IsJoinedServer() || IsInRoom() || m_isEnteringRoom) return;

    m_isEnteringRoom = true;
    m_connection.SendTcp(PacketRoomEnter{ MakeHeader<PacketRoomEnter>(PacketType::RoomEnter, GetMyClientId()), roomId });
}

void MultiplayerManager::LeaveRoom()
{
    // レースが始まった後は、出ると他の人の画面で車が消えるだけなので、ロビーにいる間だけ出られる
    if (!IsOnlineMode() || !IsInRoom() || m_room.IsRaceStarted()) return;

    m_connection.SendTcp(MakeHeader<PacketHeader>(PacketType::RoomLeave, GetMyClientId()));

    // 部屋の人と準備状態の写しを捨てる（サーバーは返事を送らない。一覧は変わるので後から届く）
    m_room.Clear();
    ClearRaceSyncState();
    m_myRoomId = NO_ROOM;
}

std::optional<JoinRejectReason> MultiplayerManager::TakeRoomEnterRejection()
{
    std::optional<JoinRejectReason> rejection = m_roomEnterRejection;
    m_roomEnterRejection.reset();
    return rejection;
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

#if defined(_DEBUG) || defined(DRIFT_DEV_TOOLS)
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

    m_goServerMs = countdown.goServerTimeMs;
    m_hasGoTime = true;
}

void MultiplayerManager::OnRaceResultPacket(const std::vector<char>& packetData)
{
    PacketRaceResult packet;
    if (!TryParsePacket(packetData.data(), packetData.size(), packet)) return;
    if (packet.entryCount > MAX_RESULT_ENTRIES) return;

    // ゲームの型に直す（未完走の DNF_TIME_MS は、値が無いことで表す）
    RaceResult result;
    for (int i = 0; i < packet.entryCount; ++i)
    {
        const RaceResultEntry entry = packet.entries[i];

        RaceResult::Entry converted;
        converted.clientId = entry.clientId;
        if (entry.finishTimeMs != DNF_TIME_MS)
        {
            converted.finishTimeMs = entry.finishTimeMs;
        }
        result.entries.push_back(converted);
    }

    m_raceResult = std::move(result);
    std::cout << "[Network] Race result received (" << static_cast<int>(packet.entryCount) << " players)." << std::endl;
}

void MultiplayerManager::OnItemResultPacket(const std::vector<char>& packetData)
{
    PacketItemResult result;
    if (!TryParsePacket(packetData.data(), packetData.size(), result)) return;

    // ゲームの型に直して渡す（時刻はローカル時刻に直してある。反映と表示はゲーム側）
    m_itemOutcomes.push_back(m_itemSync.OnResult(result, GetMyClientId(), m_connection.GetClock(), NetworkClock::NowMs()));
}

void MultiplayerManager::OnOilPlacedPacket(const std::vector<char>& packetData)
{
    PacketOilPlaced placed;
    if (!TryParsePacket(packetData.data(), packetData.size(), placed)) return;

    // ゲームの型に直して渡す（効き始めと消える時刻は、ローカル時刻に直してある）
    m_oilPlacements.push_back(OilSync::ToPlacement(placed, m_connection.GetClock()));
}

void MultiplayerManager::OnOilHitPacket(const std::vector<char>& packetData)
{
    PacketOilHit hit;
    if (!TryParsePacket(packetData.data(), packetData.size(), hit)) return;
    m_oilHits.push_back({ hit.header.clientId, hit.oilId });
}

void MultiplayerManager::SendOilPlace(uint8_t placeSeq, const DirectX::XMFLOAT3& pos, uint32_t placeLocalMs)
{
    if (!IsOnlineMode()) return;
    m_connection.SendItemMessage(OilSync::MakePlace(GetMyClientId(), placeSeq, pos, placeLocalMs, m_connection.GetClock()));
}

void MultiplayerManager::SendOilHit(uint16_t oilId, uint32_t hitLocalMs)
{
    if (!IsOnlineMode()) return;
    m_connection.SendItemMessage(OilSync::MakeHit(GetMyClientId(), oilId, hitLocalMs, m_connection.GetClock()));
}

void MultiplayerManager::OnServerLogPacket(const std::vector<char>& packetData)
{
    // 長さが合わないものは読まない（文字列の長さはヘッダーの packetSize で決まる）
    if (std::optional<std::string> line = ParseServerLogPacket(packetData.data(), packetData.size()))
    {
        m_serverLog.Add(std::move(*line));
    }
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
    ReceiveUdp(NetworkClock::NowMs());

#if defined(_DEBUG) || defined(DRIFT_DEV_TOOLS)
    // 参加者リストが全クライアントで一致しているかの確認用
    const std::vector<uint8_t>& players = m_room.GetPlayers();
    if (players.size() != m_loggedRoomSize)
    {
        m_loggedRoomSize = players.size();
        std::cout << "[Lobby] Me=" << static_cast<int>(GetMyClientId()) << " Room=[";
        for (uint8_t id : players) std::cout << static_cast<int>(id) << " ";
        std::cout << "]" << std::endl;
    }
#endif
}

void MultiplayerManager::RemovePlayerFromRoom(uint8_t id)
{
    m_room.RemovePlayer(id);

    // その人の連番を忘れる（同じIDが次の試合で別の人に割り当てられても、古い連番で弾かれない）
    // 車はゲーム側が部屋の一覧を見て消す。遅れて届いたUDPで復活しないよう、渡す時にも部屋にいるかを確認している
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
    m_myRoomId = NO_ROOM;
    m_isEnteringRoom = false;
    m_roomEnterRejection.reset();
    m_roomSummaries.reset();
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
void MultiplayerManager::ReceiveGameState()
{
    // 前のフレームの分を残さない（同じ状態を2回反映しないように）
    m_arrivedCarStates.clear();
    m_capturedCarPackets.clear();
    m_itemOutcomes.clear();
    m_oilPlacements.clear();
    m_oilHits.clear();

    if (!IsOnlineMode()) return;

    // 切断テスト中は送受信を止める（他車の先読みは、ゲーム側で進み続ける）
    // 10秒以上続けるとサーバーから切断され、本物の切断と同じ流れを確認できる
    if (m_diagnostics.IsSimulatingDisconnect()) return;

    UpdateConnection();
    if (!IsOnlineMode()) return;

    // 人工の遅れを待っていたアイテムの請求を送る
    SendDueItemClaims();

    SendPingIfDue();
    ReceiveUdp(NetworkClock::NowMs());
    QueueReceivedPackets();

    // 反映時刻が来た他車の状態を、ゲームの型に直して取り出す（反映と表示はゲーム側）
    m_remoteCars.TakeDueStates(NetworkClock::NowMs(), m_connection.GetClock(), m_room, m_arrivedCarStates);
}

void MultiplayerManager::SendLocalCar(const LocalCarSnapshot& local)
{
    // 前のフレームの分を残さない（同じパケットを2回記録しないように）
    m_sentCarPackets.clear();

    if (!IsOnlineMode() || m_diagnostics.IsSimulatingDisconnect()) return;

    // 物理がまだ一度も進んでいなければ、送る状態がない（最初のフレームは0ステップのことがある）
    if (local.stateTimeMs == 0) return;

    // 受け手が受け取るのと同じ形（1バイトの操作など）に直してから、受け手の画面での外れを測る
    const PacketCarUpdate packet = BuildCarUpdate(local);
    const RemoteMotion sentMotion = RemoteCarSync::ToMotion(packet);
    const float drift = m_senderDeadReckoning.MeasureDrift(sentMotion, local.stateTimeMs);

    // 送るかどうかは、物理のステップの時刻・操作の変化・受け手の画面での外れで決める（フレームの数では決めない）
    const CarSendScheduler::Reason reason = m_sendScheduler.Decide(local.stateTimeMs, local.input, drift, local.nearestCarDistance);
    if (reason == CarSendScheduler::Reason::None) return;

    SendCarUpdate(packet);
    m_senderDeadReckoning.OnSent(sentMotion, local.stateTimeMs);
    m_sendScheduler.OnSent(local.stateTimeMs, local.input, reason, NetworkClock::NowMs());
}

void MultiplayerManager::SetCarParams(const CarPhysicsParams& params)
{
    m_senderDeadReckoning.SetCarParams(params);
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

void MultiplayerManager::SendItemClaim(uint8_t boxId, uint32_t touchLocalMs)
{
    if (!IsOnlineMode()) return;

    // 悪い回線の再現をしていれば、その遅れだけ待ってから送る（触れた時刻はパケットの中なので、公平さは変わらない）
    const uint32_t delayMs = static_cast<uint32_t>(m_diagnostics.NextPacketDelay().count());
    m_itemSync.QueueClaim(GetMyClientId(), boxId, touchLocalMs, m_connection.GetClock(), NetworkClock::NowMs() + delayMs);

    // 遅れがなければ、このフレームのうちに送る
    SendDueItemClaims();
}

void MultiplayerManager::SendDueItemClaims()
{
    m_itemSync.TakeDueClaims(NetworkClock::NowMs(), m_dueItemClaims);

    // 一度きりで必ず届いてほしいので、ふだんは RUDP で送る（比べる時はサーバーの起動引数で TCP にする）
    // 触れた時刻はパケットの中にあるので、届くのが遅れても公平さは変わらない。変わるのは、確定するまで待つ時間
    for (const PacketItemClaim& claim : m_dueItemClaims)
    {
        m_connection.SendItemMessage(claim);
    }
}

std::optional<uint32_t> MultiplayerManager::GetGoLocalTime() const
{
    if (!m_hasGoTime) return std::nullopt;
    return m_goLocalMs;
}

std::optional<uint32_t> MultiplayerManager::GetGoServerTime() const
{
    if (!m_hasGoTime) return std::nullopt;
    return m_goServerMs;
}

void MultiplayerManager::ClearRaceSyncState()
{
    // 預かり中のパケットと連番を捨てる（他車の車そのものは、ゲーム側が接続の状態を見て消す）
    m_remoteCars.Clear();
    m_arrivedCarStates.clear();
    m_capturedCarPackets.clear();
    m_sentCarPackets.clear();
    m_itemSync.Reset();
    m_itemOutcomes.clear();

    // 次のレースの最初の状態は、間隔を待たずに送る
    m_sendScheduler.Reset();
    m_senderDeadReckoning.Reset();
    m_hasGoTime = false;
    m_hasReportedFinish = false;
    m_raceResult.reset();
}

PacketCarUpdate MultiplayerManager::BuildCarUpdate(const LocalCarSnapshot& local) const
{
    PacketCarUpdate myCarData = {};
    myCarData.header = MakeHeader<PacketCarUpdate>(PacketType::CarUpdate, GetMyClientId());

    // 送信した瞬間ではなく「この状態を計算した時刻」を入れる（受け手の先読みが正確になる）
    // 物理がまだ一度も動いていなければ今の時刻を使う
    const uint32_t stateTimeMs = (local.stateTimeMs != 0) ? local.stateTimeMs : NetworkClock::NowMs();
    myCarData.sendTimeMs = m_connection.GetClock().ToServerMs(stateTimeMs);

    // 位置・向き・速度・進行度は 16bit に詰めて送る（目盛りは NetworkPacket.h の CAR_*_STEP）
    CarStateValues values;
    values.posX = local.transform.posX;
    values.posY = local.transform.posY;
    values.posZ = local.transform.posZ;
    values.rotX = local.transform.rotX;
    values.rotY = local.transform.rotY;
    values.rotZ = local.transform.rotZ;
    values.velX = local.velX;
    values.velZ = local.velZ;
    values.raceProgress = local.raceProgress;
    myCarData.state = QuantizeCarState(values);

    // 操作も送る（前輪の角度は受け手が操作から作るので、角度そのものは送らない）
    myCarData.accelInput = EncodeInputAxis(local.input.accel);
    myCarData.turnInput = EncodeInputAxis(local.input.turn);
    myCarData.flags.isHandbrake = local.input.handbrake ? 1 : 0;
    myCarData.flags.isBoosting = local.input.boost ? 1 : 0; // ダッシュも操作と同じく送る（受け手が同じ倍率で先を予想する）
    myCarData.flags.isSpinning = local.input.spin ? 1 : 0;  // スピンも同じ（受け手が同じ速さで回して先を予想する）

    myCarData.flags.isOnRoad = local.isOnRoad ? 1 : 0;
    myCarData.flags.isFinished = local.isFinished ? 1 : 0;
    return myCarData;
}

void MultiplayerManager::SendCarUpdate(const PacketCarUpdate& packet)
{
    // デバッグの改ざんテストは、この本物の状態をもとに1か所だけ変えて送る
    m_lastSentCarUpdate = packet;

    m_connection.SendUdp(packet);
    m_diagnostics.AddSentBytes(sizeof(PacketCarUpdate));

    // リプレイで「相手の画面での自車」を再現できるよう、送ったものと送った時刻を残す
    m_sentCarPackets.push_back({ packet, NetworkClock::NowMs() });

}

void MultiplayerManager::SendPingIfDue()
{
    if (m_connection.SendPingIfDue())
    {
        m_diagnostics.AddSentBytes(sizeof(PacketPing));
    }
}

void MultiplayerManager::ReceiveUdp(uint32_t nowMs)
{
    // 帯域は「届いたバイト数 ÷ 実際に経った時間」なので、ゲームのフレーム時間（上限で切ってある）ではなく、
    // 通信の時計で前回の受信からの時間を測る。通信の層がゲームの時計を知らずに済む
    const float elapsedSec = (m_lastReceiveMs == 0) ? 0.0f : static_cast<float>(nowMs - m_lastReceiveMs) / 1000.0f;
    m_lastReceiveMs = nowMs;

    // 受信と時計合わせは接続の担当。ここでは帯域とRTTを記録する
    m_received.Clear();
    m_connection.ReceiveUdp(m_received);

    // RUDP で届いた知らせは、TCP で届いたものと同じ形なので同じ処理に渡す（次のフレームまで待たせない）
    for (const std::vector<char>& message : m_connection.TakeReliableMessages())
    {
        HandleTcpPacket(message);
    }

    // 帯域は届いたバイト数そのもので数える
    // 帯域の計測はロビーでもレース中でも毎フレーム行う
    m_diagnostics.AddReceivedBytes(m_received.receivedBytes);
    m_diagnostics.UpdateBandwidth(elapsedSec);

    for (const PacketPing& ping : m_received.pings)
    {
        m_diagnostics.OnPingReceived(ping.clientTimeMs);
    }
}

void MultiplayerManager::QueueReceivedPackets()
{
    // 悪い回線の再現はここで行い、他車の処理にはいつ反映するかだけを渡す
    const uint32_t nowMs = NetworkClock::NowMs();
    const uint8_t myId = GetMyClientId();

    for (const auto& pkt : m_received.carUpdates)
    {
        if (pkt.header.clientId == myId) continue;

        // リプレイの記録用に、本物の回線で届いたままのものを残す（人工の遅れやロスは、再生する時に掛け直せる）
        m_capturedCarPackets.push_back({ pkt, nowMs });

        if (m_diagnostics.ShouldDropPacket()) continue;

        const uint32_t delayMs = static_cast<uint32_t>(m_diagnostics.NextPacketDelay().count());
        m_remoteCars.Enqueue(pkt, nowMs + delayMs);
    }
}

void MultiplayerManager::DrawDebugGUI()
{
    // 座標をいつ送るか（決まった間隔・操作が変わったらすぐ送る）と、送った回数・古さ
    m_sendScheduler.DrawDebugGUI();

    // 時計合わせ・悪い回線の再現・受信の検証・通信量
    ImGui::Spacing();
    m_diagnostics.DrawDebugGUI(m_connection.GetMalformedPacketCount(), m_connection.GetClock());

    // 他車の受信（捨てた古いパケットの数）。先読みの切り替えと計測はゲーム側（RemoteCarManager）
    m_remoteCars.DrawDebugGUI();

#if defined(_DEBUG) || defined(DRIFT_DEV_TOOLS)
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
    if (ImGui::Button("ワープした座標を送る"))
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

#if defined(_DEBUG) || defined(DRIFT_DEV_TOOLS)
void MultiplayerManager::DebugSendFakeFinishReport(uint32_t raceTimeMs)
{
    if (!IsOnlineMode()) return;

    // 本物の報告（ReportFinish）と違い、送信済みかどうかを見ずに送る
    m_connection.SendTcp(PacketFinishReport{
        MakeHeader<PacketFinishReport>(PacketType::FinishReport, GetMyClientId()), raceTimeMs });

    std::cout << "[Debug] Sent a fake finish report: " << raceTimeMs << " ms" << std::endl;
}

void MultiplayerManager::DebugSendTamperedCarUpdate(bool warpPosition)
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

    // 1回で動ける距離（最高速 × 3倍の余裕 × 0.5秒 ＝ 約5千）を大きく超える
    constexpr float WARP_DISTANCE = 10000.0f;

    // 本物の最後の状態をもとに、1か所だけ変える（ほかの判定に引っかからないようにするため）
    // 量子化したので NaN はパケットに乗らない（整数にする時に 0 になる）。代わりにワープを送る
    PacketCarUpdate tampered = m_lastSentCarUpdate;
    CarStateValues values = DequantizeCarState(tampered.state);
    if (warpPosition)
    {
        values.posX += WARP_DISTANCE;
    }
    else
    {
        values.velX = FAKE_VELOCITY_PER_FRAME;
        values.velZ = 0.0f;
    }
    tampered.state = QuantizeCarState(values);

    m_connection.SendUdp(tampered);
    std::cout << "[Debug] Sent a tampered car update: "
        << (warpPosition ? "warped position" : "impossible velocity") << std::endl;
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

MultiplayerManager& MultiplayerManager::Instance()
{
    static MultiplayerManager instance;
    return instance;
}
