#include "Room/RoomDirectory.h"
#include "CourseRoad.h"

#include <cstdio>
#include <iostream>
#include <random>

namespace
{
    /**
     * @brief 入室ごとのトークンを作る（0 は「まだ無い」の意味なので使わない）
     * @details std::random_device は Windows では OS の暗号用の乱数を使うので、前の値から次を推測されにくい
     * @return 0 以外の乱数
     */
    uint32_t GenerateSessionToken()
    {
        std::random_device device;
        uint32_t token = NO_SESSION_TOKEN;
        while (token == NO_SESSION_TOKEN)
        {
            token = static_cast<uint32_t>(device());
        }
        return token;
    }

    /// @brief 入室を断った理由（ログ用）
    const char* ToString(JoinRejectReason reason)
    {
        switch (reason)
        {
        case JoinRejectReason::RoomFull:            return "room is full";
        case JoinRejectReason::RaceInProgress:      return "race in progress";
        case JoinRejectReason::VersionMismatch:     return "protocol version mismatch";
        case JoinRejectReason::CarSettingsMismatch: return "car settings mismatch";
        case JoinRejectReason::CourseMismatch:      return "course mismatch";
        }
        return "unknown";
    }

    /// @brief 部屋の中の試合のパケットか（部屋にいる人からだけ受け付け、その部屋の担当に渡す）
    bool IsRoomPacket(PacketType type)
    {
        switch (type)
        {
        case PacketType::Ready:
        case PacketType::LoadComplete:
        case PacketType::FinishReport:
        case PacketType::ItemClaim:
        case PacketType::OilPlace:
        case PacketType::OilHit:
        case PacketType::LobbyReturn:
            return true;
        default:
            return false;
        }
    }

    /// @brief ログに出す部屋の番号（人が読むので 1 から。おまかせは 0）
    int ToRoomNumber(uint8_t roomId)
    {
        return (roomId == NO_ROOM) ? 0 : roomId + 1;
    }
}

RoomDirectory::RoomDirectory(ClientSessions& sessions, const ProgressTrail& trail, ReliableLinks& reliable, CarMotionVerifier& motion)
    : m_sessions(sessions)
    , m_reliable(reliable)
{
    for (size_t i = 0; i < m_rooms.size(); ++i)
    {
        m_controllers[i] = std::make_unique<MatchController>(static_cast<uint8_t>(i), m_rooms[i], sessions, trail, reliable, motion);
    }
}

void RoomDirectory::SetOfficialCarParamsHash(uint32_t carParamsHash)
{
    m_officialCarParamsHash = carParamsHash;
    for (MatchRoom& room : m_rooms) room.SetOfficialCarParamsHash(carParamsHash);
}

void RoomDirectory::EnableCourseCheck()
{
    for (MatchRoom& room : m_rooms) room.SetCheckpoints(COURSE_CHECKPOINTS);
}

MatchRoom* RoomDirectory::FindRoom(uint8_t roomId)
{
    return (roomId < m_rooms.size()) ? &m_rooms[roomId] : nullptr;
}

// ============================================================
// 届いたパケット
// ============================================================
void RoomDirectory::HandlePacket(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs)
{
    PacketHeader header;
    if (!TryParsePacket(packet.data(), packet.size(), header)) return;

    if (header.type == PacketType::Join)
    {
        HandleJoin(session, packet);
        return;
    }

    // 入室前の相手からは Join 以外を受け付けない
    if (!session.IsJoined()) return;

    if (IsRoomPacket(header.type))
    {
        // 部屋にいない人の試合のパケットは、どの部屋にも渡さない（一覧を見ている間に古いパケットが届くことがある）
        if (!session.IsInRoom()) return;
        m_controllers[session.GetRoomId()]->HandlePacket(session, packet, nowMs);
        return;
    }

    switch (header.type)
    {
    case PacketType::RoomEnter: HandleRoomEnter(session, packet); break;
    case PacketType::RoomLeave: HandleRoomLeave(session);         break;

    case PacketType::Heartbeat:
        // 受信時刻の更新は、読み込んだ時に TcpSession が済ませている
        break;

    default:
        std::cout << "[Security] Client " << static_cast<int>(session.GetId())
            << " sent an unexpected packet type (" << static_cast<int>(header.type) << "). Dropped.\n";
        break;
    }
}

void RoomDirectory::HandleJoin(TcpSession& session, const std::vector<char>& packet)
{
    if (session.IsJoined())
    {
        std::cout << "[Security] Duplicate Join from client " << static_cast<int>(session.GetId()) << ". Ignored.\n";
        return;
    }

    // ビルドの食い違いは原因の分かりにくい不具合になるので、入口で弾く
    PacketJoin join;
    if (!TryParsePacket(packet.data(), packet.size(), join) || join.protocolVersion != PROTOCOL_VERSION)
    {
        RejectJoin(session, JoinRejectReason::VersionMismatch);
        return;
    }

    // 公式の値があれば、どの部屋にも入れないので入口で断る（部屋ごとの基準は、部屋に入る時に比べる）
    if (m_officialCarParamsHash && join.carParamsHash != *m_officialCarParamsHash)
    {
        char text[96];
        std::snprintf(text, sizeof(text), "[Match] Car settings differ (required: %08X, client: %08X).\n",
            *m_officialCarParamsHash, join.carParamsHash);
        std::cout << text;
        RejectJoin(session, JoinRejectReason::CarSettingsMismatch);
        return;
    }

    // サーバーは公式の道の形で「道の上か」を決めて計算し直す。道の形が違う人は、正直に走っても疑われてしまうので、入口で断る
    if (join.courseHash != CourseRoad::OfficialHash())
    {
        char text[96];
        std::snprintf(text, sizeof(text), "[Match] Course differs (required: %08X, client: %08X).\n",
            CourseRoad::OfficialHash(), join.courseHash);
        std::cout << text;
        RejectJoin(session, JoinRejectReason::CourseMismatch);
        return;
    }

    uint8_t id = 0;
    if (!m_idAllocator.Allocate(join.header.clientId, m_sessions.GetAll(), id))
    {
        RejectJoin(session, JoinRejectReason::RoomFull);
        return;
    }

    if (id != join.header.clientId)
    {
        std::cout << "[TCP] Client ID " << static_cast<int>(join.header.clientId)
            << " was already in use. Reassigned to " << static_cast<int>(id) << ".\n";
    }

    // UDP で本人だと確かめるためのトークンを決める（値そのものはログに出さない）
    const uint32_t sessionToken = GenerateSessionToken();
    session.Join(id, sessionToken, join.carParamsHash);
    std::cout << "[TCP] Client ID " << static_cast<int>(id) << " joined the server.\n";

    // トークンは TCP で本人にだけ渡す（他の人には教えない）
    session.Send(PacketJoinAccepted{ MakeHeader<PacketJoinAccepted>(PacketType::JoinAccepted, id), sessionToken, m_reliable.GetItemTransport() });

    // 入ったばかりの人にはすぐ一覧を送る（一覧が変わるまで待たせない）
    session.Send(MakeRoomList());
}

void RoomDirectory::HandleRoomEnter(TcpSession& session, const std::vector<char>& packet)
{
    PacketRoomEnter enter;
    if (!TryParsePacket(packet.data(), packet.size(), enter)) return;

    if (session.IsInRoom())
    {
        std::cout << "[Match] Client ID " << static_cast<int>(session.GetId())
            << " is already in room " << ToRoomNumber(session.GetRoomId()) << ". Room change ignored.\n";
        return;
    }

    JoinRejectReason reason;
    const std::optional<uint8_t> roomId = RoomSelector::Pick(m_rooms, enter.roomId, session.GetCarParamsHash(), reason);
    if (!roomId)
    {
        std::cout << "[Match] Client ID " << static_cast<int>(session.GetId()) << " could not enter room "
            << ToRoomNumber(enter.roomId) << ": " << ToString(reason) << "\n";

        // 部屋に入れなくても、サーバーからは切断しない（一覧に戻って別の部屋を選べる）
        session.Send(PacketRoomEnterRejected{
            MakeHeader<PacketRoomEnterRejected>(PacketType::RoomEnterRejected, session.GetId()), enter.roomId, reason });
        return;
    }

    session.SetRoomId(*roomId);
    m_controllers[*roomId]->Admit(session);
}

void RoomDirectory::HandleRoomLeave(TcpSession& session)
{
    if (!session.IsInRoom()) return;

    // 先に部屋の番号を外す（残った人への退出の通知が、出た本人に届かないように）
    const uint8_t roomId = session.GetRoomId();
    session.SetRoomId(NO_ROOM);
    m_controllers[roomId]->RemoveMember(session.GetId());
}

void RoomDirectory::RejectJoin(TcpSession& session, JoinRejectReason reason)
{
    std::cout << "[TCP] Join rejected: " << ToString(reason) << "\n";

    // 理由を送ってから切断する（送り残しはセッション破棄時に送る）
    session.Send(PacketJoinRejected{ MakeHeader<PacketJoinRejected>(PacketType::JoinRejected, 0), reason });
    session.MarkForClose();
}

// ============================================================
// 時間で進む処理・切断
// ============================================================
void RoomDirectory::Update(uint64_t nowMs)
{
    for (const auto& controller : m_controllers) controller->Update(nowMs);

    // 人数やレース中かは、部屋の出入りのほか、試合の進み方（開始・全員がロビーに戻る）でも変わる。
    // どこで変わったかを追いかけず、毎回作って比べ、変わった時だけ全員に配る
    const PacketRoomList list = MakeRoomList();
    if (m_lastSentList && RoomSelector::IsSameList(*m_lastSentList, list)) return;

    m_sessions.BroadcastToJoined(list);
    m_lastSentList = list;
}

void RoomDirectory::OnClientLeft(const TcpSession& session)
{
    std::cout << "[TCP] Client ID " << static_cast<int>(session.GetId()) << " left the server.\n";

    if (session.IsInRoom()) m_controllers[session.GetRoomId()]->RemoveMember(session.GetId());
}

PacketRoomList RoomDirectory::MakeRoomList() const
{
    PacketRoomList list = RoomSelector::BuildList(m_rooms);
    list.header = MakeHeader<PacketRoomList>(PacketType::RoomList, 0);
    return list;
}
