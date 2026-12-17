#include "Game/Bot/LocalBot.h"
#include "CourseRoad.h"
#include "Engine/Core/FixedStepTimer.h"
#include "Engine/Utility/MathUtility.h"
#include "ItemRules.h"
#include "Network/Sync/OilSync.h"
#include "RaceRules.h"
#include "Network/Sync/RemoteCarSync.h"

#include <algorithm>
#include <cmath>

namespace
{
    /// @brief 時刻 a が b 以降か（32bit で一周するので差で比べる）
    bool IsAtOrAfter(uint32_t a, uint32_t b) { return static_cast<int32_t>(a - b) >= 0; }
}

LocalBot::LocalBot(int number, uint8_t roomId, const LocalBotSettings& settings,
    const CarPhysicsParams& carParams, const NetworkConfig& config)
    : m_number(number)
    , m_roomId(roomId)
    , m_settings(settings)
    , m_carParams(carParams)
    , m_drivingParams(ApplyBotCheat(carParams, settings.cheat))
    , m_config(config)
    , m_link(settings.lossPercent / 100.0f, static_cast<uint32_t>(settings.delayMs), static_cast<uint32_t>(settings.jitterMs),
        3000u + static_cast<uint32_t>(number))
    , m_random(4000u + static_cast<uint32_t>(number))
{
    // 受け手と同じ性能で外挿して、受け手の画面での外れを測る（自分の車と同じ）
    m_senderDeadReckoning.SetCarParams(carParams);

    // 曲がれる速さとブレーキの効きは、車の性能から求める（ずるをしたら、書き換えた性能で運転して本当に速く走る）
    m_driver.SetCarParams(m_drivingParams);
}

CarPhysicsParams ApplyBotCheat(const CarPhysicsParams& params, BotCheat cheat)
{
    CarPhysicsParams result = params;
    switch (cheat)
    {
    case BotCheat::TopSpeed:
        result.maxSpeed *= 1.2f;
        result.acceleration *= 1.2f;
        break;
    case BotCheat::Acceleration:
        result.acceleration *= 2.0f;
        break;
    case BotCheat::TurnSpeed:
        result.turnSpeed *= 2.0f;
        break;
    case BotCheat::None:
    default:
        break;
    }
    return result;
}

bool LocalBot::Start()
{
    m_connection.GenerateClientId();

    // 車の性能のハッシュは自分と同じ（同じファイルを読んでいる）。違えばサーバーが入れない
    // bot は公式のコースの形で道の上かを決めるので、公式のハッシュを送る
    if (!m_connection.Connect(m_config, CarPhysics::HashParams(m_carParams), CourseRoad::OfficialHash()))
    {
        Fail("サーバーにつながりませんでした");
        return false;
    }
    return true;
}

void LocalBot::SetSettings(const LocalBotSettings& settings)
{
    // ずるは、次のステップから効く（レースの途中でメモリを書き換えた想定）
    if (settings.cheat != m_settings.cheat)
    {
        m_drivingParams = ApplyBotCheat(m_carParams, settings.cheat);
        m_driver.SetCarParams(m_drivingParams);
    }

    m_settings = settings;
    m_link.SetConditions(settings.lossPercent / 100.0f, static_cast<uint32_t>(settings.delayMs), static_cast<uint32_t>(settings.jitterMs));
}

void LocalBot::SetSoundCheckRole(SoundCheckRole role)
{
    // 走る運転から替わる時は、まず止まる所から始める（音を出す番が替わるだけなら、止まった場所はそのまま使う）
    if (m_soundCheckRole == SoundCheckRole::None && role != SoundCheckRole::None) m_soundCheckDriver.Begin();
    m_soundCheckRole = role;
}

bool LocalBot::IsInRoom() const
{
    return m_phase != Phase::Connecting && m_phase != Phase::Failed;
}

void LocalBot::Update(uint32_t nowMs, const BotCourseLine* course)
{
    if (m_phase == Phase::Failed) return;

    ReceiveTcp(nowMs);
    if (m_phase == Phase::Failed) return;

    // 入室を断られた・TCP が切れた・長く応答がない（判定は本物のクライアントと同じ）
    if (!m_connection.CheckAlive())
    {
        if (m_connection.GetState() == ConnectionState::Rejected)
        {
            Fail("部屋に入れませんでした（理由 " + std::to_string(static_cast<int>(m_connection.GetRejectReason())) + "）");
        }
        else
        {
            Fail("通信が切れました");
        }
        return;
    }

    ReceiveUdp(nowMs);
    m_connection.SendPingIfDue();

    const bool hasCourse = (course != nullptr) && course->IsValid();
    switch (m_phase)
    {
    case Phase::Lobby:
        UpdateLobby();
        break;

    case Phase::Loading:
    case Phase::Countdown:
        UpdateLoading(nowMs, course);
        break;

    case Phase::Racing:
    case Phase::Finished:
        if (hasCourse) UpdateRace(nowMs, *course);
        break;

    case Phase::Result:
        // 結果を見ている間も走り続ける（自分の画面で、急に止まって見えないように）
        if (hasCourse) UpdateRace(nowMs, *course);
        UpdateResult(nowMs);
        break;

    default:
        break;
    }

    // 回線の再現で遅らせていた座標のうち、時刻が来たものを本当に送る
    m_link.Flush(nowMs, [this](const PacketCarUpdate& packet)
        {
            m_connection.SendUdp(packet);
            ++m_carUpdatesSent;
        });
}

// ============================================================
// 受信
// ============================================================
void LocalBot::ReceiveTcp(uint32_t nowMs)
{
    for (const std::vector<char>& packet : m_connection.ReceiveTcp())
    {
        HandleTcpPacket(packet, nowMs);
    }
}

void LocalBot::HandleTcpPacket(const std::vector<char>& packet, uint32_t nowMs)
{
    PacketHeader header;
    if (!TryParsePacket(packet.data(), packet.size(), header)) return;

    switch (header.type)
    {
    case PacketType::JoinAccepted:
    {
        PacketJoinAccepted accepted;
        if (!TryParsePacket(packet.data(), packet.size(), accepted)) return;

        // サーバーには入った。続けて、自分（プレイヤー）のいる部屋に入る
        m_connection.OnJoinAccepted(accepted);
        m_connection.SendTcp(PacketRoomEnter{
            MakeHeader<PacketRoomEnter>(PacketType::RoomEnter, m_connection.GetMyClientId()), m_roomId });
        break;
    }

    case PacketType::JoinRejected:
    {
        PacketJoinRejected rejected;
        if (TryParsePacket(packet.data(), packet.size(), rejected)) m_connection.OnJoinRejected(rejected.reason);
        break;
    }

    case PacketType::RoomEntered:
        // 部屋にいた人の Join は、この前に届いている。自分を最後に入れる（MultiplayerManager と同じ）
        m_room.AddPlayer(m_connection.GetMyClientId());
        m_phase = Phase::Lobby;
        break;

    case PacketType::RoomEnterRejected:
    {
        // bot は選び直さない。入れなければ失敗にする（理由は画面に出す）
        PacketRoomEnterRejected rejected;
        if (TryParsePacket(packet.data(), packet.size(), rejected)) m_connection.OnJoinRejected(rejected.reason);
        break;
    }

    case PacketType::Join:
        m_room.AddPlayer(header.clientId);
        break;

    case PacketType::Leave:
        m_room.RemovePlayer(header.clientId);
        break;

    case PacketType::Ready:
    {
        PacketReady ready;
        if (!TryParsePacket(packet.data(), packet.size(), ready)) return;

        if (ready.state == ReadyState::StartGame)
        {
            if (m_phase == Phase::Lobby) OnRaceStarted(nowMs);
        }
        else
        {
            m_room.SetReady(ready.header.clientId, ready.state == ReadyState::Ready);
        }
        break;
    }

    case PacketType::Countdown:
    {
        PacketCountdown countdown;
        if (!TryParsePacket(packet.data(), packet.size(), countdown)) return;

        // GO は1回だけ変換する時刻なので、一番正しい時差を使う（本物のクライアントと同じ）
        m_goLocalMs = m_connection.GetClock().ToLocalMsUnsmoothed(countdown.goServerTimeMs);
        m_hasGoTime = true;
        break;
    }

    case PacketType::ItemResult:
    {
        PacketItemResult result;
        if (TryParsePacket(packet.data(), packet.size(), result)) OnItemResult(result, nowMs);
        break;
    }

    case PacketType::OilPlaced:
    {
        // 自分の画面と同じく、置かれたオイルを一覧に入れる（踏んだかは、この bot の車で決める）
        PacketOilPlaced placed;
        if (TryParsePacket(packet.data(), packet.size(), placed))
        {
            m_oils.Apply(OilSync::ToPlacement(placed, m_connection.GetClock()), m_connection.GetMyClientId(), nowMs);
        }
        break;
    }

    case PacketType::RaceResult:
        if (m_phase == Phase::Racing || m_phase == Phase::Finished || m_phase == Phase::Countdown || m_phase == Phase::Loading)
        {
            m_phase = Phase::Result;
            m_resultAtMs = nowMs;
        }
        break;

    default:
        // 生存確認・部屋の一覧・アイテム・サーバーのログなど、bot が使わないもの
        break;
    }
}

void LocalBot::ReceiveUdp(uint32_t nowMs)
{
    // Ping は ServerConnection の中で時計合わせにも使われる。ここでは往復時間を覚えるだけ
    // 他の人の座標は使わない（bot は他車を見ずに走る）
    m_received.Clear();
    m_connection.ReceiveUdp(m_received);

    for (const PacketPing& ping : m_received.pings)
    {
        m_lastRttMs = static_cast<int>(nowMs - ping.clientTimeMs);
    }
}

// ============================================================
// 試合の流れ
// ============================================================
void LocalBot::UpdateLobby()
{
    // 時計が合う前に準備完了にすると、GO の時刻を正しくローカルの時刻に直せない
    if (m_hasSentReady || !m_connection.GetClock().IsSynced()) return;

    const uint8_t myId = m_connection.GetMyClientId();
    m_connection.SendTcp(PacketReady{ MakeHeader<PacketReady>(PacketType::Ready, myId), ReadyState::Ready });
    m_room.SetReady(myId, true);
    m_hasSentReady = true;
}

void LocalBot::OnRaceStarted(uint32_t nowMs)
{
    // 開始時点の並びを残す（自分の画面の MultiplayerManager と同じ並びになる）
    m_room.StartRace();
    m_gridIndex = m_room.GetRaceSlot(m_connection.GetMyClientId());

    m_phase = Phase::Loading;
    m_loadCompleteAtMs = nowMs + std::uniform_int_distribution<uint32_t>(MIN_LOAD_MS, MAX_LOAD_MS)(m_random);
    m_hasSentLoadComplete = false;
    m_isPlacedOnGrid = false;
    m_hasGoTime = false;
    m_stepIndex = 0;
    m_stateTimeMs = 0;
    m_input = CarInputState{};
    m_stepHistory.clear();
    ResetItems();

    // 前のレースの送信の記録と、預かっていた座標を捨てる
    m_sendScheduler.Reset();
    m_senderDeadReckoning.Reset();
    m_link.Clear();
}

void LocalBot::UpdateLoading(uint32_t nowMs, const BotCourseLine* course)
{
    // 自分の画面がレースの画面を読み込んで、コースを渡してくれるまで待つ
    if (course == nullptr || !course->IsValid()) return;

    if (!m_isPlacedOnGrid) PlaceOnGrid(*course);

    if (!m_hasSentLoadComplete && IsAtOrAfter(nowMs, m_loadCompleteAtMs))
    {
        m_connection.SendTcp(MakeHeader<PacketHeader>(PacketType::LoadComplete, m_connection.GetMyClientId()));
        m_hasSentLoadComplete = true;
        m_phase = Phase::Countdown;
    }

    if (m_phase == Phase::Countdown && m_hasGoTime && IsAtOrAfter(nowMs, m_goLocalMs))
    {
        m_phase = Phase::Racing;
        return;
    }

    // GO までは、スタート位置に止まったまま送る（自分の画面で、GO の前から並んで見える）
    m_stateTimeMs = nowMs;
    SendCarIfDue(nowMs);
}

void LocalBot::PlaceOnGrid(const BotCourseLine& course)
{
    const BotStartPose& pose = course.GetStartPose((std::max)(m_gridIndex, 0));

    m_car = CarPhysicsState{};
    m_car.posX = pose.pos.x;
    m_car.posZ = pose.pos.z;
    m_car.yawDeg = pose.rotYDeg;
    m_posY = pose.pos.y;
    m_prevCar = m_car;

    // 走る線と進行度を、スタート位置から数え直す
    m_driver.Reset(course, m_car.posX, m_car.posZ);
    m_raceProgress = m_driver.GetProgress();
    m_isPlacedOnGrid = true;
}

void LocalBot::UpdateRace(uint32_t nowMs, const BotCourseLine& course)
{
    // GO から何ステップ進んでいるべきか（物理の時刻は GO から数える。自分の車と同じ 60Hz）
    const uint32_t elapsedMs = nowMs - m_goLocalMs;
    const uint32_t targetStep = static_cast<uint32_t>(static_cast<uint64_t>(elapsedMs) * STEPS_PER_SEC / 1000u);

    // 読み込みなどで長く止まっていた分は、一度に進めない（その間は止まっていたことにする）
    if (targetStep > m_stepIndex + MAX_CATCH_UP_STEPS)
    {
        m_stepIndex = targetStep - MAX_CATCH_UP_STEPS;
    }

    // 送るかどうかはステップごとに決める（自分の車の GameScene::SendLocalCar と同じ）。
    // まとめて進めた後の最後の状態だけで決めると、途中のステップで変わった操作（スピンの始まりなど）を送らずに飛ばしてしまう
    while (m_stepIndex < targetStep)
    {
        StepCar(course, m_stepIndex);
        ++m_stepIndex;
        m_stateTimeMs = StepEndMs(m_stepIndex);
        SendCarIfDue(nowMs);
    }

    // 取ってから少し待って、持っているアイテムを使う。消える時刻が来たオイルは消す
    UseItemIfDue(nowMs, course);
    m_oils.RemoveExpired(nowMs);

    // ステップが進まなかったフレームも、今の状態で決める（同じ時刻の状態は CarSendScheduler が2回送らない）
    if (m_stepIndex > 0) m_stateTimeMs = StepEndMs(m_stepIndex);
    SendCarIfDue(nowMs);
}

void LocalBot::UpdateResult(uint32_t nowMs)
{
    if (!IsAtOrAfter(nowMs, m_resultAtMs + RESULT_VIEW_MS)) return;

    // ロビーへ戻ったことを伝える（全員が戻ると、サーバーが次のレースを受け付ける）
    const uint8_t myId = m_connection.GetMyClientId();
    m_connection.SendTcp(MakeHeader<PacketHeader>(PacketType::LobbyReturn, myId));
    m_room.ResetForRematch(myId);
    m_hasSentReady = false;
    m_link.Clear();
    m_phase = Phase::Lobby;
}

// ============================================================
// 車
// ============================================================
uint32_t LocalBot::StepEndMs(uint32_t stepIndex) const
{
    return m_goLocalMs + static_cast<uint32_t>(static_cast<uint64_t>(stepIndex) * 1000u / STEPS_PER_SEC);
}

float LocalBot::CurrentSpeedScale() const
{
    // ゴールした後は、ゆっくり流す
    const float speedScale = m_settings.speedPercent / 100.0f;
    return (m_phase == Phase::Racing) ? speedScale : (std::min)(speedScale, AFTER_FINISH_SPEED_SCALE);
}

void LocalBot::StepCar(const BotCourseLine& course, uint32_t stepIndex)
{
    // ダッシュがあと何ステップ続くか（ダッシュ中はアクセルが全開に固定されるので、運転はそれを前提に先読みする）
    const uint32_t stepTimeMs = StepEndMs(stepIndex + 1);
    const int32_t boostLeftMs = m_boostEndMs ? static_cast<int32_t>(*m_boostEndMs - stepTimeMs) : 0;
    const int boostSteps = (boostLeftMs > 0) ? static_cast<int>(static_cast<uint32_t>(boostLeftMs) * STEPS_PER_SEC / 1000u) + 1 : 0;

    // 音の同期を確かめている間は、コースを走らずにその場で音を出す。それ以外はいつもの運転（ゴールした後は、ゆっくり流す）
    const bool isSoundCheck = (m_soundCheckRole != SoundCheckRole::None && m_phase == Phase::Racing);
    m_input = isSoundCheck
        ? m_soundCheckDriver.Decide(m_drivingParams, m_car, m_soundCheckRole == SoundCheckRole::Cue)
        : m_driver.Decide(course, m_car, CurrentSpeedScale(), boostSteps);

    // ダッシュとスピンは、自分の画面の車と同じく操作として入れる（受け手も同じ式で先読みする）
    m_input.boost = (boostLeftMs > 0) || (m_settings.cheat == BotCheat::BoostAlways && !isSoundCheck);
    if (m_spinEndMs && static_cast<int32_t>(stepTimeMs - *m_spinEndMs) < 0)
    {
        m_input = CarInputState();
        m_input.spin = true;
    }

    const float progressBefore = m_raceProgress;
    m_prevCar = m_car;

    // 道の上かは、自分の車と同じく、進める前の位置で決める（外ならダートで減速する。サーバーも同じ道の形で確かめる）。
    // 「ダートで減速しない」ずるは、道を外れても道の上だと言い張って、そのまま進める
    m_isOnRoad = (m_settings.cheat == BotCheat::IgnoreDirt) || CourseRoad::IsOnOfficialRoad(m_car.posX, m_car.posZ);

    // 自分の車と同じ式で進める（受け手も同じ式で先読みするので、操作が届いていれば予想が当たる）
    m_car = CarPhysics::Step(m_drivingParams, m_car, m_input, m_isOnRoad, FixedStepTimer::STEP_SEC);
    m_raceProgress = m_driver.UpdateProgress(course, m_car.posX, m_car.posZ);

    // 本当の音を鳴らすために、このステップで使った操作を残す（画面の車は少し前の時刻なので、その時刻の操作を引けるように）
    m_stepHistory.push_back({ stepTimeMs, m_input, m_car.forwardSpeed });
    if (m_stepHistory.size() > STEP_HISTORY_COUNT) m_stepHistory.pop_front();

    // 動いた後の位置で、箱とオイルを調べる（自分の画面の車と同じく、物理のステップごと）
    TryClaimBox(progressBefore, stepIndex);
    CheckOilHit(stepIndex);

    if (m_phase != Phase::Racing) return;
    if (m_raceProgress < static_cast<float>(RACE_LAP_COUNT)) return;

    // ゴールラインを越えた瞬間を、ステップの前後で補間する（RaceManager と同じ考え方）
    const float total = m_raceProgress - progressBefore;
    const float fraction = (total > 0.0f) ? std::clamp((static_cast<float>(RACE_LAP_COUNT) - progressBefore) / total, 0.0f, 1.0f) : 1.0f;
    const uint32_t stepStartMs = StepEndMs(stepIndex);
    const uint32_t stepEndMs = StepEndMs(stepIndex + 1);
    const uint32_t crossMs = stepStartMs + static_cast<uint32_t>(std::lround(static_cast<float>(stepEndMs - stepStartMs) * fraction));

    // 着順に関わるので TCP で送る（ゴールに届いた進行度は、座標と一緒に UDP で届く。サーバーは両方そろってから完走にする）
    m_connection.SendTcp(PacketFinishReport{
        MakeHeader<PacketFinishReport>(PacketType::FinishReport, m_connection.GetMyClientId()), crossMs - m_goLocalMs });
    m_phase = Phase::Finished;
}

// ============================================================
// 送信
// ============================================================
void LocalBot::SendCarIfDue(uint32_t nowMs)
{
    if (m_stateTimeMs == 0) return;

    // 送るかどうかは自分の車と同じ部品で決める（決まった間隔・操作が変わった瞬間・受け手の画面での外れ）
    const PacketCarUpdate packet = BuildCarUpdate();
    const RemoteMotion motion = RemoteCarSync::ToMotion(packet);
    const float drift = m_senderDeadReckoning.MeasureDrift(motion, m_stateTimeMs);

    const CarSendScheduler::Reason reason = m_sendScheduler.Decide(m_stateTimeMs, m_input, drift, FAR_CAR_DISTANCE);
    if (reason == CarSendScheduler::Reason::None) return;

    // 送ったつもりで記録する（回線で落ちたかは、送り手には分からない。本物と同じ）
    m_senderDeadReckoning.OnSent(motion, m_stateTimeMs);
    m_sendScheduler.OnSent(m_stateTimeMs, m_input, reason, nowMs);

    // 悪い回線の再現：捨てるか、遅らせて預ける（出すのは Update の最後の Flush）
    // 捨てた分も連番は進める（本物の回線と同じく、受け手が連番の抜けでロスに気づけるように）
    if (!m_link.Push(packet, nowMs))
    {
        ++m_carUpdatesDropped;
        m_connection.SkipCarSequence();
    }
}

PacketCarUpdate LocalBot::BuildCarUpdate() const
{
    PacketCarUpdate packet{};
    packet.header = MakeHeader<PacketCarUpdate>(PacketType::CarUpdate, m_connection.GetMyClientId());

    // 送った瞬間ではなく、この状態を計算した時刻を入れる（連番とトークンは UdpConnection が付ける）
    packet.sendTimeMs = m_connection.GetClock().ToServerMs(m_stateTimeMs);

    CarStateValues values;
    values.posX = m_car.posX;
    values.posY = m_posY;
    values.posZ = m_car.posZ;
    values.rotY = m_car.yawDeg;
    values.velX = m_car.velX; // 1フレームあたり（自分の車と同じ）
    values.velZ = m_car.velZ;

    // ゴールした後は 3 周で止める（4 周以上は 16bit の目盛りに入らない）
    values.raceProgress = (std::min)(m_raceProgress, static_cast<float>(RACE_LAP_COUNT));
    packet.state = QuantizeCarState(values);

    packet.accelInput = EncodeInputAxis(m_input.accel);
    packet.turnInput = EncodeInputAxis(m_input.turn);
    packet.flags.isHandbrake = m_input.handbrake ? 1 : 0; // 受け手はこれで、ドリフトを同じ物理で先読みする
    packet.flags.isBoosting = m_input.boost ? 1 : 0;
    packet.flags.isSpinning = m_input.spin ? 1 : 0;
    packet.flags.isOnRoad = m_isOnRoad ? 1 : 0;
    packet.flags.isFinished = (m_phase == Phase::Finished || m_phase == Phase::Result) ? 1 : 0;
    return packet;
}

void LocalBot::Fail(const std::string& reason)
{
    m_failure = reason;
    m_phase = Phase::Failed;
    m_connection.Disconnect();
}

LocalBotStatus LocalBot::GetStatus() const
{
    LocalBotStatus status;
    switch (m_phase)
    {
    case Phase::Connecting: status.phaseText = "入室中"; break;
    case Phase::Lobby:      status.phaseText = m_hasSentReady ? "準備完了（スタート待ち）" : "時計を合わせています"; break;
    case Phase::Loading:    status.phaseText = "読み込み中"; break;
    case Phase::Countdown:  status.phaseText = "GO を待っています"; break;
    case Phase::Racing:     status.phaseText = "走っています"; break;
    case Phase::Finished:   status.phaseText = "ゴール（結果待ち）"; break;
    case Phase::Result:     status.phaseText = "結果（ロビーへ戻ります）"; break;
    case Phase::Failed:     status.phaseText = "失敗"; break;
    }

    status.clientId = m_connection.GetMyClientId();
    status.gridIndex = m_gridIndex;
    status.raceProgress = m_raceProgress;
    status.speed = std::hypot(m_car.velX, m_car.velZ);
    status.rttMs = m_lastRttMs;
    status.carUpdatesSent = m_carUpdatesSent;
    status.carUpdatesDropped = m_carUpdatesDropped;
    status.carUpdatesQueued = m_link.GetQueuedCount();
    status.failure = m_failure;
    return status;
}

BotHudInfo LocalBot::GetHudInfo() const
{
    BotHudInfo info;
    info.raceProgress = m_raceProgress;
    info.speed = std::hypot(m_car.velX, m_car.velZ);
    info.forwardSpeed = m_car.forwardSpeed;
    info.maxSpeed = m_drivingParams.maxSpeed;
    info.isRacing = (m_phase == Phase::Racing);
    info.isFinished = (m_phase == Phase::Finished || m_phase == Phase::Result);
    info.isBoosting = info.isRacing && m_input.boost; // 最後のステップでダッシュしていたか
    info.isSpinning = m_input.spin;                   // 最後のステップでスピンしていたか
    info.heldItem = m_heldItem;
    return info;
}

std::optional<BotTruePose> LocalBot::GetTruePoseAt(uint32_t localMs) const
{
    // 走っていない間（ロビー・読み込み中・結果）は、画面に bot の車がいない
    const bool isOnTrack = (m_phase == Phase::Countdown || m_phase == Phase::Racing || m_phase == Phase::Finished);
    if (!isOnTrack || !m_isPlacedOnGrid) return std::nullopt;

    BotTruePose pose;
    pose.posY = m_posY;

    // GO の前は止まっている
    if (m_phase == Phase::Countdown || m_stepIndex == 0)
    {
        pose.posX = m_car.posX;
        pose.posZ = m_car.posZ;
        pose.yawDeg = m_car.yawDeg;
        return pose;
    }

    // 1つ前のステップと今のステップの間を混ぜる（自車を描く時の補間と同じ）
    const uint32_t prevMs = StepEndMs(m_stepIndex - 1);
    const uint32_t lastMs = StepEndMs(m_stepIndex);
    const float stepMs = static_cast<float>(lastMs - prevMs);
    const float sinceLastMs = static_cast<float>(static_cast<int32_t>(localMs - lastMs));

    if (sinceLastMs <= 0.0f)
    {
        const float alpha = std::clamp(1.0f + sinceLastMs / stepMs, 0.0f, 1.0f);
        pose.posX = std::lerp(m_prevCar.posX, m_car.posX, alpha);
        pose.posZ = std::lerp(m_prevCar.posZ, m_car.posZ, alpha);
        pose.yawDeg = MathUtility::WrapDegrees(
            m_prevCar.yawDeg + MathUtility::ShortestAngleDeltaDeg(m_prevCar.yawDeg, m_car.yawDeg) * alpha);
        return pose;
    }

    // 最後のステップより後を聞かれたら（bot はシーンの後に進むので、少しだけ起こる）、速度のまま少しだけ進める
    const float aheadSteps = (std::min)(sinceLastMs, MAX_TRUE_POSE_AHEAD_MS) / stepMs;
    pose.posX = m_car.posX + m_car.velX * aheadSteps; // 速度は1ステップあたり
    pose.posZ = m_car.posZ + m_car.velZ * aheadSteps;
    pose.yawDeg = m_car.yawDeg;
    return pose;
}

std::optional<BotTrueDrive> LocalBot::GetTrueDriveAt(uint32_t localMs) const
{
    const std::optional<BotTruePose> pose = GetTruePoseAt(localMs);
    if (!pose) return std::nullopt;

    BotTrueDrive drive;
    drive.posX = pose->posX;
    drive.posZ = pose->posZ;

    // GO の前は止まっていて、操作も無い
    if (m_phase == Phase::Countdown || m_stepHistory.empty()) return drive;

    // その時刻を含むステップの操作（ステップの操作は、進め終わった時刻までの 1 ステップのあいだ使っていた）。
    // 最後のステップより後を聞かれたら、最後の操作のまま
    const auto it = std::find_if(m_stepHistory.begin(), m_stepHistory.end(),
        [localMs](const StepRecord& record) { return static_cast<int32_t>(record.endMs - localMs) >= 0; });
    const StepRecord& record = (it != m_stepHistory.end()) ? *it : m_stepHistory.back();

    drive.input = record.input;
    drive.forwardSpeed = record.forwardSpeed;
    drive.isRacing = (m_phase == Phase::Racing);
    return drive;
}

// ============================================================
// アイテム（自分の画面の車と同じ決まりで取り、使い、滑る）
// ============================================================
void LocalBot::ResetItems()
{
    m_claimedBox.reset();
    m_heldItem.reset();
    m_boostEndMs.reset();
    m_spinEndMs.reset();
    m_oils.Reset();
}

void LocalBot::TryClaimBox(float progressBefore, uint32_t stepIndex)
{
    // 走っている間だけ。持っている間と、結果を待っている間は取らない（自分の画面の ItemSlot と同じ）
    if (m_phase != Phase::Racing || m_heldItem || m_claimedBox) return;

    for (size_t boxId = 0; boxId < ITEM_BOXES.size(); ++boxId)
    {
        // bot は道の真ん中を走るので、真ん中の列の箱だけを取りに行く（DriftBot と同じ）
        const ItemBoxPlacement& box = ITEM_BOXES[boxId];
        if (box.lateralOffset != 0.0f) continue;

        // 箱の場所を通り過ぎた回数が増えたら、このステップで触った
        if (std::floor(m_raceProgress - box.lapPoint) <= std::floor(progressBefore - box.lapPoint)) continue;

        const uint32_t touchMs = StepEndMs(stepIndex + 1);
        m_connection.SendItemMessage(PacketItemClaim{
            MakeHeader<PacketItemClaim>(PacketType::ItemClaim, m_connection.GetMyClientId()),
            static_cast<uint8_t>(boxId),
            m_connection.GetClock().ToServerMs(touchMs) });
        m_claimedBox = static_cast<uint8_t>(boxId);
        m_claimSentMs = touchMs;
        return;
    }
}

void LocalBot::OnItemResult(const PacketItemResult& result, uint32_t nowMs)
{
    if (!m_claimedBox || *m_claimedBox != result.boxId) return;
    m_claimedBox.reset();

    // 取れなかった（取られた・受け付けられなかった）なら、次の箱へ
    if (result.winnerId != m_connection.GetMyClientId()) return;

    // 取れたら、少し待ってから使う（取った瞬間に使うと、人の動きに見えない）
    m_heldItem = result.itemKind;
    m_useItemAtMs = nowMs + std::uniform_int_distribution<uint32_t>(MIN_ITEM_USE_DELAY_MS, MAX_ITEM_USE_DELAY_MS)(m_random);
}

void LocalBot::UseItemIfDue(uint32_t nowMs, const BotCourseLine& course)
{
    // 結果がいつまでも来ない請求はあきらめる
    if (m_claimedBox && static_cast<int32_t>(nowMs - m_claimSentMs) >= static_cast<int32_t>(ITEM_CLAIM_TIMEOUT_MS))
    {
        m_claimedBox.reset();
    }

    if (!m_heldItem || static_cast<int32_t>(nowMs - m_useItemAtMs) < 0) return;
    if (m_soundCheckRole != SoundCheckRole::None) return; // 音の同期を確かめている間は、持ったままにする
    if (m_spinEndMs && static_cast<int32_t>(nowMs - *m_spinEndMs) < 0) return; // スピン中は使えない

    const ItemKind kind = *m_heldItem;

    if (kind == ItemKind::Dash)
    {
        // ダッシュ中はアクセルが全開に固定され、ブレーキが効かない。カーブの手前で使うと曲がり切れずにダートへ出るので、
        // 全開のまま走り切れると分かるまで（直線に入るまで）持っておく
        if (!m_driver.IsBoostSafe(course, m_car, CurrentSpeedScale()))
        {
            m_useItemAtMs = nowMs + DASH_RECHECK_MS;
            return;
        }
        m_heldItem.reset();
        m_boostEndMs = nowMs + BOOST_DURATION_MS;
        return;
    }
    m_heldItem.reset();

    // オイルは車の真後ろに置く（自分の画面の車と同じ。進む向きは向き＋180° なので、後ろは +(sin, cos) の側）
    // この bot の画面にはすぐ出し、サーバーに伝える
    const float yawRad = DirectX::XMConvertToRadians(m_car.yawDeg);
    const DirectX::XMFLOAT3 pos = {
        m_car.posX + std::sin(yawRad) * OIL_DROP_BEHIND,
        m_posY,
        m_car.posZ + std::cos(yawRad) * OIL_DROP_BEHIND };
    const uint8_t myId = m_connection.GetMyClientId();
    const uint8_t placeSeq = ++m_oilPlaceSeq;
    m_oils.AddOwn(myId, placeSeq, pos, nowMs);
    m_connection.SendItemMessage(OilSync::MakePlace(myId, placeSeq, pos, nowMs, m_connection.GetClock()));
}

void LocalBot::CheckOilHit(uint32_t stepIndex)
{
    const uint32_t stepTimeMs = StepEndMs(stepIndex + 1);
    if (m_spinEndMs && static_cast<int32_t>(stepTimeMs - *m_spinEndMs) < 0) return; // もう滑っている

    // 踏んだかは、この bot の画面（この bot の車の位置）で決める
    const std::optional<OilHit> hit = m_oils.FindHit(m_car.posX, m_car.posZ, stepTimeMs);
    if (!hit) return;

    m_spinEndMs = stepTimeMs + OIL_SPIN_MS;
    if (hit->oilId)
    {
        m_connection.SendItemMessage(OilSync::MakeHit(m_connection.GetMyClientId(), *hit->oilId, stepTimeMs, m_connection.GetClock()));
    }
}
