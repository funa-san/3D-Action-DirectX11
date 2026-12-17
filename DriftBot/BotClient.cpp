#include "BotClient.h"
#include "CourseRoad.h"
#include "ItemRules.h"
#include "Engine/Platform/NetworkClock.h"
#include "Network/Session/NetworkConfig.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>

namespace
{
    /// @brief bot ごとの走る位置のずれ（同じ場所に重なって見えないように、横に並べる）
    constexpr float LANE_SPACING = 400.0f;

    /// @brief 物理の1ステップ（パケットの速度は 1/60 秒あたり）
    constexpr float STEPS_PER_SEC = 60.0f;

    /// @brief 1回の Update で進める時間の上限（止まっていた後に一気に進むと、サーバーにワープと判定される）
    constexpr float MAX_STEP_SEC = 0.1f;

    /// @brief 読み込みにかかる時間（ふり）。bot ごとに違うと、全員の読み込みを待つ流れも試せる
    constexpr uint32_t MIN_LOAD_MS = 200;
    constexpr uint32_t MAX_LOAD_MS = 1500;

    /// @brief 時刻 a が b 以降か（32bit で一周するので差で比べる）
    bool IsAtOrAfter(uint32_t a, uint32_t b) { return static_cast<int32_t>(a - b) >= 0; }
}

BotClient::BotClient(int index, const BotOptions& options)
    : m_index(index)
    , m_options(options)
    , m_link(options.lossRate, options.delayMs, options.jitterMs, 1000u + static_cast<uint32_t>(index))
    , m_course(options.lapLength, LANE_SPACING * static_cast<float>(index))
    , m_random(2000u + static_cast<uint32_t>(index))
{
}

bool BotClient::Start()
{
    m_connection.GenerateClientId();

    NetworkConfig config;
    config.serverIp = m_options.serverIp;
    config.serverPort = m_options.serverPort;

    // 円を走るのでコースは使わないが、サーバーは道の形が同じ人だけを入れるので、公式のハッシュを送る
    if (!m_connection.Connect(config, m_options.carParamsHash, CourseRoad::OfficialHash()))
    {
        Fail("could not connect to the server");
        return false;
    }

    m_lastUpdateMs = NetworkClock::NowMs();
    return true;
}

void BotClient::Update(uint32_t nowMs)
{
    if (IsFinished()) return;

    ReceiveTcp(nowMs);
    if (IsFinished()) return;

    // 入室を断られた・TCP が切れた・長く応答がない場合はここで分かる（判定は本物のクライアントと同じ）
    if (!m_connection.CheckAlive())
    {
        if (m_connection.GetState() == ConnectionState::Rejected)
        {
            Fail("join rejected (reason " + std::to_string(static_cast<int>(m_connection.GetRejectReason())) + ")");
        }
        else
        {
            Fail("connection lost");
        }
        return;
    }

    ReceiveUdp(nowMs);
    m_connection.SendPingIfDue();

    switch (m_phase)
    {
    case Phase::Lobby:     UpdateLobby(nowMs);   break;
    case Phase::Loading:
    case Phase::Countdown: UpdateLoading(nowMs); break;
    case Phase::Racing:
    case Phase::Finished:  UpdateRace(nowMs);    break;
    case Phase::Result:    UpdateResult(nowMs);  break;
    default:                                     break;
    }

    // 回線の再現で遅らせていた座標のうち、時刻が来たものを本当に送る
    m_link.Flush(nowMs, [this](const PacketCarUpdate& packet)
        {
            m_connection.SendUdp(packet);
            ++m_report.carUpdatesSent;
        });

    m_lastUpdateMs = nowMs;
}

void BotClient::Abort(const std::string& reason)
{
    if (!IsFinished()) Fail(reason);
}

// ============================================================
// 受信
// ============================================================
void BotClient::ReceiveTcp(uint32_t nowMs)
{
    for (const std::vector<char>& packet : m_connection.ReceiveTcp())
    {
        HandleTcpPacket(packet, nowMs);
    }
}

void BotClient::HandleTcpPacket(const std::vector<char>& packet, uint32_t nowMs)
{
    PacketHeader header;
    if (!TryParsePacket(packet.data(), packet.size(), header)) return;

    switch (header.type)
    {
    case PacketType::Join:
        // 自分より前からいる人、または後から入ってきた人（届いた順が入室順）
        if (FindMember(header.clientId) == nullptr) m_members.push_back({ header.clientId, false });
        break;

    case PacketType::JoinAccepted:
    {
        PacketJoinAccepted accepted;
        if (!TryParsePacket(packet.data(), packet.size(), accepted)) return;

        // サーバーには入った。続けて部屋に入る（部屋の人の Join と準備状態は、入れた時に届く）
        m_connection.OnJoinAccepted(accepted);
        m_connection.SendTcp(PacketRoomEnter{ MakeHeader<PacketRoomEnter>(PacketType::RoomEnter, GetClientId()), m_options.roomId });
        break;
    }

    case PacketType::RoomEntered:
    {
        PacketRoomEntered entered;
        if (!TryParsePacket(packet.data(), packet.size(), entered)) return;

        m_members.push_back({ GetClientId(), false });
        m_roomId = entered.roomId;
        m_phase = Phase::Lobby;
        Log(std::string(IsHost() ? "Entered as host of room " : "Entered room ") + std::to_string(m_roomId + 1) + ".");
        break;
    }

    case PacketType::JoinRejected:
    {
        PacketJoinRejected rejected;
        if (TryParsePacket(packet.data(), packet.size(), rejected)) m_connection.OnJoinRejected(rejected.reason);
        break;
    }

    case PacketType::RoomEnterRejected:
    {
        // bot は部屋を選び直さない。入れなければ、入室を断られた時と同じく失敗にする
        PacketRoomEnterRejected rejected;
        if (TryParsePacket(packet.data(), packet.size(), rejected)) m_connection.OnJoinRejected(rejected.reason);
        break;
    }

    case PacketType::Leave:
        std::erase_if(m_members, [&](const Member& m) { return m.id == header.clientId; });
        break;

    case PacketType::Ready:
    {
        PacketReady ready;
        if (!TryParsePacket(packet.data(), packet.size(), ready)) return;

        if (ready.state == ReadyState::StartGame)
        {
            if (m_phase != Phase::Lobby) return;

            // ホストの開始が通った。読み込みにかかる時間は bot ごとに変える
            m_phase = Phase::Loading;
            m_hasRequestedStart = false;
            m_hasSentLoadComplete = false;
            m_hasGoTime = false;
            m_loadCompleteAtMs = nowMs + std::uniform_int_distribution<uint32_t>(MIN_LOAD_MS, MAX_LOAD_MS)(m_random);
            Log("Race " + std::to_string(m_report.racesCompleted + 1) + ": loading.");
        }
        else if (Member* member = FindMember(ready.header.clientId))
        {
            member->isReady = (ready.state == ReadyState::Ready);
        }
        break;
    }

    case PacketType::Countdown:
    {
        PacketCountdown countdown;
        if (!TryParsePacket(packet.data(), packet.size(), countdown)) return;

        // GO は1回だけ変換する時刻なので、寄せている途中ではなく一番正しい時差を使う（本物のクライアントと同じ）
        m_goLocalMs = m_connection.GetClock().ToLocalMsUnsmoothed(countdown.goServerTimeMs);
        m_hasGoTime = true;
        break;
    }

    case PacketType::ItemResult:
    {
        PacketItemResult result;
        if (!TryParsePacket(packet.data(), packet.size(), result)) return;

        // 「誰も取っていない」は、受け付けられなかった請求の本人にだけ届く
        if (result.winnerId == GetClientId())        ++m_report.itemWins;
        else if (result.winnerId == NO_ITEM_WINNER)  ++m_report.itemRejected;

        // 誰かが取った箱は、戻るまで消えている（サーバーは消えている箱への請求に返事をしないので、測る数字にも入れない）
        if (result.winnerId != NO_ITEM_WINNER) m_boxRespawnServerMs[result.boxId] = result.respawnServerMs;

        // 自分が請求した箱なら、請求してから結果が分かるまでの時間を記録する（誰が取ったかは問わない）
        const auto pending = m_claimSentMs.find(result.boxId);
        if (pending != m_claimSentMs.end())
        {
            m_report.itemResultMs.Add(static_cast<int32_t>(nowMs - pending->second));
            m_claimSentMs.erase(pending);
        }
        break;
    }

    case PacketType::RaceResult:
    {
        PacketRaceResult result;
        if (TryParsePacket(packet.data(), packet.size(), result)) OnRaceResult(result, nowMs);
        break;
    }

    default:
        // 生存確認・サーバーのログなど、bot が使わないもの
        break;
    }
}

void BotClient::ReceiveUdp(uint32_t nowMs)
{
    // Ping は ServerConnection の中で時計合わせにも使われる。ここでは往復時間を記録するだけ
    m_received.Clear();
    m_connection.ReceiveUdp(m_received);

    for (const PacketPing& ping : m_received.pings)
    {
        const int32_t rtt = static_cast<int32_t>(nowMs - ping.clientTimeMs);
        m_report.rttMs.Add(rtt);
        m_report.samples.push_back({ nowMs, 'r', rtt });
    }

    const ClockSync& clock = m_connection.GetClock();
    for (const PacketCarUpdate& update : m_received.carUpdates)
    {
        if (update.header.clientId == GetClientId()) continue;
        ++m_report.carUpdatesReceived;
        m_report.carUpdateSenders.insert(update.header.clientId);

        if (clock.IsSynced())
        {
            const int32_t age = static_cast<int32_t>(clock.ToServerMs(nowMs) - update.sendTimeMs);
            m_report.stateAgeMs.Add(age);
            m_report.samples.push_back({ nowMs, 'a', age });
        }

        // 連番が飛んだ分は届かなかった。前より古い連番は、順番が入れ替わって届いた
        auto [it, isFirst] = m_lastSequence.try_emplace(update.header.clientId, update.sequence);
        if (isFirst)
        {
            m_lastArrival[update.header.clientId] = { nowMs, update.sendTimeMs };
            continue;
        }

        const int32_t step = static_cast<int32_t>(update.sequence - it->second);
        if (step > 1)
        {
            const int32_t burst = step - 1;
            m_report.carUpdatesMissing += static_cast<uint64_t>(burst);
            m_report.lossBurstLength.Add(burst);
            m_report.samples.push_back({ nowMs, 'l', burst });
        }
        else if (step <= 0)
        {
            ++m_report.carUpdatesReordered;
        }

        if (step > 0)
        {
            it->second = update.sequence;

            // ジッター：届いた間隔が、送った間隔からどれだけずれたか。
            // 送った間隔は相手の時刻どうし、届いた間隔は自分の時刻どうしの差なので、時計のずれは引き算で消える
            ArrivalMark& last = m_lastArrival[update.header.clientId];
            const int32_t arrivalGap = static_cast<int32_t>(nowMs - last.arrivalMs);
            const int32_t sendGap = static_cast<int32_t>(update.sendTimeMs - last.sendMs);
            const int32_t jitter = std::abs(arrivalGap - sendGap);
            m_report.jitterMs.Add(jitter);
            m_report.samples.push_back({ nowMs, 'j', jitter });
            last = { nowMs, update.sendTimeMs };
        }
    }
}

// ============================================================
// 試合の流れ
// ============================================================
void BotClient::UpdateLobby(uint32_t nowMs)
{
    // 時計が合う前に準備完了にすると、GO の時刻を正しくローカルの時刻に直せない
    if (!m_hasSentReady)
    {
        if (!m_connection.GetClock().IsSynced()) return;
        SendReady();
    }

    // 開始を頼めるのはホストだけ。全員そろって準備完了になったら頼む（通らなければ少し待って頼み直す）
    if (!IsHost()) return;
    if (m_members.size() < static_cast<size_t>(m_options.botCount) || !IsEveryoneReady()) return;
    if (m_hasRequestedStart && !IsAtOrAfter(nowMs, m_lastStartRequestMs + START_RETRY_MS)) return;

    m_connection.SendTcp(PacketReady{ MakeHeader<PacketReady>(PacketType::Ready, GetClientId()), ReadyState::StartGame });
    m_hasRequestedStart = true;
    m_lastStartRequestMs = nowMs;
}

void BotClient::UpdateLoading(uint32_t nowMs)
{
    if (!m_hasSentLoadComplete && IsAtOrAfter(nowMs, m_loadCompleteAtMs))
    {
        m_connection.SendTcp(MakeHeader<PacketHeader>(PacketType::LoadComplete, GetClientId()));
        m_hasSentLoadComplete = true;
    }

    if (!m_hasGoTime) return;
    m_phase = Phase::Countdown;

    if (IsAtOrAfter(nowMs, m_goLocalMs)) BeginRace(nowMs);
}

void BotClient::BeginRace(uint32_t nowMs)
{
    m_phase = Phase::Racing;
    m_progress = 0.0f;

    // 全員が同じ速さだと毎回同じ着順・同じ取り合いになるので、レースごとに少し変える
    m_raceSpeed = m_options.speedPerSec * std::uniform_real_distribution<float>(0.95f, 1.0f)(m_random);

    m_lastSendMs = nowMs - 1000; // GO の瞬間の位置をすぐ送る
    m_link.Clear();

    // 前のレースで結果が届かなかった請求は、届かなかったと数えて捨てる（次のレースの結果と取り違えない）
    m_report.itemUnanswered += static_cast<int>(m_claimSentMs.size());
    m_claimSentMs.clear();
    m_boxRespawnServerMs.clear(); // レースの始めは全部の箱がある
    Log("Race " + std::to_string(m_report.racesCompleted + 1) + ": GO.");
}

void BotClient::UpdateRace(uint32_t nowMs)
{
    if (m_phase == Phase::Racing)
    {
        const float stepSec = (std::min)(static_cast<float>(nowMs - m_lastUpdateMs) / 1000.0f, MAX_STEP_SEC);
        const float previous = m_progress;
        const float finish = static_cast<float>(RACE_LAP_COUNT);
        m_progress = (std::min)(previous + m_raceSpeed * stepSec / m_options.lapLength, finish);

        ClaimItemsPassed(previous, nowMs);

        if (m_progress >= finish)
        {
            // 報告は TCP、ゴールに届いた進行度は UDP で送る。サーバーは両方そろってから完走にする
            const uint32_t raceTimeMs = nowMs - m_goLocalMs;
            m_connection.SendTcp(PacketFinishReport{ MakeHeader<PacketFinishReport>(PacketType::FinishReport, GetClientId()), raceTimeMs });
            m_phase = Phase::Finished;

            char text[64];
            std::snprintf(text, sizeof(text), "Finished in %.2f s.", static_cast<double>(raceTimeMs) / 1000.0);
            Log(text);
        }
    }

    // ゴールした後も、結果が出るまで止まった位置を送り続ける（進行度がゴールに届いたことをサーバーが確かめられるように）
    const uint32_t intervalMs = static_cast<uint32_t>(1000.0f / m_options.sendRateHz);
    if (IsAtOrAfter(nowMs, m_lastSendMs + intervalMs)) SendCarUpdate(nowMs);
}

void BotClient::OnRaceResult(const PacketRaceResult& result, uint32_t nowMs)
{
    m_report.results.push_back(result);
    ++m_report.racesCompleted;

    std::string text = "Race " + std::to_string(m_report.racesCompleted) + " result: ";
    for (int i = 0; i < result.entryCount && i < MAX_RESULT_ENTRIES; ++i)
    {
        const RaceResultEntry& entry = result.entries[i];
        if (entry.clientId != GetClientId()) continue;

        if (entry.finishTimeMs == DNF_TIME_MS)
        {
            text += "DNF.";
        }
        else
        {
            ++m_report.racesFinished;
            text += "place " + std::to_string(i + 1) + ".";
        }
    }
    Log(text);

    // ロビーに戻ったら、全員がもう一度準備完了を送る（サーバーはロビーに戻った人の準備を外す）
    for (Member& member : m_members) member.isReady = false;
    m_hasSentReady = false;

    m_phase = Phase::Result;
    m_resultAtMs = nowMs;
}

void BotClient::UpdateResult(uint32_t nowMs)
{
    if (!IsAtOrAfter(nowMs, m_resultAtMs + RESULT_VIEW_MS)) return;

    m_connection.SendTcp(MakeHeader<PacketHeader>(PacketType::LobbyReturn, GetClientId()));
    m_link.Clear();

    if (m_report.racesCompleted >= m_options.raceCount)
    {
        m_connection.Disconnect();
        m_phase = Phase::Done;
        Log("Done.");
        return;
    }
    m_phase = Phase::Lobby;
}

// ============================================================
// 送信
// ============================================================
void BotClient::SendReady()
{
    m_connection.SendTcp(PacketReady{ MakeHeader<PacketReady>(PacketType::Ready, GetClientId()), ReadyState::Ready });
    m_hasSentReady = true;

    if (Member* me = FindMember(GetClientId())) me->isReady = true;
}

void BotClient::SendCarUpdate(uint32_t nowMs)
{
    const BotPose pose = m_course.PoseAt(m_progress);
    const bool isMoving = (m_phase == Phase::Racing);
    const float speedPerStep = isMoving ? m_raceSpeed / STEPS_PER_SEC : 0.0f;

    PacketCarUpdate update{};
    update.header = MakeHeader<PacketCarUpdate>(PacketType::CarUpdate, GetClientId());
    update.sendTimeMs = m_connection.GetClock().ToServerMs(nowMs); // 連番とトークンは UdpConnection が付ける
    CarStateValues values;
    values.posX = pose.x;
    values.posZ = pose.z;
    values.rotY = pose.headingRad;
    values.velX = std::cos(pose.headingRad) * speedPerStep;
    values.velZ = std::sin(pose.headingRad) * speedPerStep;
    values.raceProgress = m_progress;
    update.state = QuantizeCarState(values); // 本物のクライアントと同じく 16bit に詰めて送る
    update.accelInput = EncodeInputAxis(isMoving ? 1.0f : 0.0f);
    update.flags.isOnRoad = 1;
    update.flags.isFinished = (m_phase == Phase::Finished) ? 1 : 0;

    if (!m_link.Push(update, nowMs)) ++m_report.carUpdatesDropped;
    m_lastSendMs = nowMs;
}

void BotClient::ClaimItemsPassed(float previousProgress, uint32_t nowMs)
{
    for (size_t boxId = 0; boxId < ITEM_BOXES.size(); ++boxId)
    {
        // bot は道の真ん中を走るので、真ん中の列の箱だけを取りに行く
        const ItemBoxPlacement& box = ITEM_BOXES[boxId];
        if (box.lateralOffset != 0.0f) continue;

        // 箱の場所を通り過ぎた回数が増えたら、その瞬間に触った
        if (std::floor(m_progress - box.lapPoint) <= std::floor(previousProgress - box.lapPoint)) continue;

        // 取られて消えている箱は請求しない（本物のゲームと同じ）
        const auto taken = m_boxRespawnServerMs.find(static_cast<uint8_t>(boxId));
        if (taken != m_boxRespawnServerMs.end() &&
            static_cast<int32_t>(m_connection.GetClock().ToServerMs(nowMs) - taken->second) < 0) continue;

        // サーバーが決めた方法（ふだんは RUDP、比べる時は TCP）で送る
        m_connection.SendItemMessage(PacketItemClaim{
            MakeHeader<PacketItemClaim>(PacketType::ItemClaim, GetClientId()),
            static_cast<uint8_t>(boxId),
            m_connection.GetClock().ToServerMs(nowMs) });
        ++m_report.itemClaims;
        m_claimSentMs.try_emplace(static_cast<uint8_t>(boxId), nowMs); // 前の請求の結果を待っている間は、最初の時刻のまま測る
    }
}

// ============================================================
// 部屋の人
// ============================================================
BotClient::Member* BotClient::FindMember(uint8_t id)
{
    for (Member& member : m_members)
    {
        if (member.id == id) return &member;
    }
    return nullptr;
}

bool BotClient::IsHost() const
{
    return !m_members.empty() && m_members.front().id == m_connection.GetMyClientId();
}

bool BotClient::IsEveryoneReady() const
{
    return std::all_of(m_members.begin(), m_members.end(), [](const Member& m) { return m.isReady; });
}

void BotClient::Fail(const std::string& reason)
{
    m_report.failure = reason;
    m_phase = Phase::Failed;
    m_connection.Disconnect();
    Log("FAILED: " + reason);
}

void BotClient::Log(const std::string& text) const
{
    std::cout << "[Bot " << (m_index + 1) << " / client " << static_cast<int>(m_connection.GetMyClientId()) << "] " << text << "\n";
}
