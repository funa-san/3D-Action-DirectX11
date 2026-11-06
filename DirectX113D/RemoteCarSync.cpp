#include "RemoteCarSync.h"

#include <imgui.h>

void RemoteCarSync::Enqueue(const PacketCarUpdate& packet, uint32_t releaseLocalMs)
{
    // 届いた順の番号も付ける（反映時刻が同じなら、届いた順に反映する）
    m_delayedPackets.push({ packet, releaseLocalMs, m_nextArrivalOrder++ });
}

void RemoteCarSync::TakeDueStates(uint32_t nowLocalMs, const ClockSync& clockSync, const LobbyRoom& room, std::vector<RemoteCarState>& out)
{
    const uint32_t nowServerMs = clockSync.ToServerMs(nowLocalMs);

    // 反映時刻が今以前のものを取り出す（時刻は一周するので、差の符号で比べる）
    while (!m_delayedPackets.empty()
        && static_cast<int32_t>(m_delayedPackets.top().releaseLocalMs - nowLocalMs) <= 0)
    {
        const PacketCarUpdate packet = m_delayedPackets.top().packet;
        m_delayedPackets.pop();

        const uint8_t id = packet.header.clientId;

        // 退出した人の古い座標で車が復活しないよう、部屋にいないIDは無視する
        if (!room.Contains(id)) continue;

        // 後から送ったものが先に渡されていたら、この古いパケットは捨てる
        if (!IsNewerThanLatest(id, packet.sequence))
        {
            ++m_stalePacketCount;
            continue;
        }
        m_latestSequences[id] = packet.sequence;

        // ゲームの型に直して渡す（ここから先はパケットの形を知らない）
        out.push_back(ToRemoteCarState(packet, clockSync, nowLocalMs, nowServerMs));
    }
}

void RemoteCarSync::RemoveCar(uint8_t id)
{
    m_latestSequences.erase(id);
}

void RemoteCarSync::Clear()
{
    m_latestSequences.clear();
    m_delayedPackets = {};
    m_stalePacketCount = 0;
}

void RemoteCarSync::DrawDebugGUI()
{
    ImGui::Spacing();
    ImGui::SeparatorText("他車の受信");

    // 遅延の揺れを入れると増える（揺れが 0 の時に増えたら、本物の回線で順番が入れ替わっている）
    ImGui::Text("遅れて届き、捨てた古いパケット: %d", m_stalePacketCount);
}

bool RemoteCarSync::IsNewerThanLatest(uint8_t id, uint32_t sequence) const
{
    const auto it = m_latestSequences.find(id);
    if (it == m_latestSequences.end()) return true;

    // 連番が一周して 0 に戻っても正しく比べられるよう、符号付きの差で判定する
    return static_cast<int32_t>(sequence - it->second) > 0;
}

RemoteMotion RemoteCarSync::ToMotion(const PacketCarUpdate& packet)
{
    RemoteMotion motion;

    // 16bit に詰めて届くので、値に戻してから使う（向きは -180〜180 に畳まれている）
    const CarStateValues values = DequantizeCarState(packet.state);

    // 速度は 1/60秒あたりで届くので、秒あたりに直す
    motion.posX = values.posX;
    motion.posY = values.posY;
    motion.posZ = values.posZ;
    motion.velX = values.velX * RemotePrediction::FRAMES_PER_SEC;
    motion.velZ = values.velZ * RemotePrediction::FRAMES_PER_SEC;
    motion.yawDeg = values.rotY;

    // 操作は、送り手の CarPhysics に渡されたものと同じ形に戻す
    motion.input.accel = DecodeInputAxis(packet.accelInput);
    motion.input.turn = DecodeInputAxis(packet.turnInput);
    motion.input.handbrake = (packet.flags.isHandbrake == 1);
    motion.input.boost = (packet.flags.isBoosting == 1); // ダッシュ中なら、送り手と同じ倍率で先を予想する
    motion.isOnRoad = (packet.flags.isOnRoad == 1);
    return motion;
}

RemoteCarState RemoteCarSync::ToRemoteCarState(const PacketCarUpdate& packet, const ClockSync& clockSync,
    uint32_t nowLocalMs, uint32_t nowServerMs)
{
    RemoteCarState state;
    state.clientId = packet.header.clientId;
    state.motion = ToMotion(packet);

    const CarStateValues values = DequantizeCarState(packet.state);
    state.rotX = values.rotX;
    state.rotZ = values.rotZ;
    state.raceProgress = values.raceProgress;
    state.isFinished = (packet.flags.isFinished == 1);

    state.receivedLocalMs = nowLocalMs;
    state.stateServerMs = packet.sendTimeMs;
    state.receivedServerMs = nowServerMs;
    state.ageMs = GetPacketAgeMs(packet, clockSync, nowServerMs);
    state.isClockSynced = clockSync.IsSynced();
    return state;
}

uint32_t RemoteCarSync::GetPacketAgeMs(const PacketCarUpdate& packet, const ClockSync& clockSync, uint32_t nowServerMs)
{
    if (!clockSync.IsSynced()) return 0;

    // 相手の時計がずれていると、未来の時刻（引き算で巨大な値）や極端に古い時刻になる
    // その場合は先読みしない（車が飛ぶより、少し遅れて見える方が安全）
    const uint32_t ageMs = nowServerMs - packet.sendTimeMs;
    return (ageMs <= MAX_TRUSTED_PACKET_AGE_MS) ? ageMs : 0;
}