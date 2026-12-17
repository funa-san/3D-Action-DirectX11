#include "ReliableChannel.h"

#include <algorithm>

bool IsReliableSequenceNewer(uint16_t a, uint16_t b)
{
    return static_cast<int16_t>(static_cast<uint16_t>(a - b)) > 0;
}

void ReliableChannel::Reset(uint16_t firstSequence)
{
    *this = ReliableChannel(firstSequence);
}

void ReliableChannel::Queue(const void* data, size_t size)
{
    const char* bytes = static_cast<const char*>(data);
    m_waiting.emplace_back(bytes, bytes + size);
    ++m_stats.messagesQueued;
}

void ReliableChannel::CollectOutgoing(uint32_t nowMs, std::vector<Outgoing>& out)
{
    out.clear();

    // 窓に空きがあれば、待たせていた知らせに番号を付ける
    while (!m_waiting.empty() && CanAssignSequence())
    {
        InFlight message;
        message.sequence = m_nextSequence++;
        message.payload = std::move(m_waiting.front());
        m_waiting.pop_front();
        m_inFlight.push_back(std::move(message));
    }

    // まだ送っていないもの・送り直す時間になったものを送る
    const uint32_t resendMs = GetResendIntervalMs();
    for (InFlight& message : m_inFlight)
    {
        const bool isFirst = (message.sendCount == 0);
        if (!isFirst && static_cast<int32_t>(nowMs - message.lastSentMs) < static_cast<int32_t>(resendMs)) continue;

        Outgoing datagram = MakeOutgoingHeader();
        datagram.hasMessage = true;
        datagram.sequence = message.sequence;
        datagram.payload = message.payload;
        out.push_back(std::move(datagram));

        if (isFirst)
        {
            message.firstSentMs = nowMs;
            ++m_stats.firstSends;
        }
        else
        {
            ++m_stats.resends;
        }
        message.lastSentMs = nowMs;
        ++message.sendCount;
    }

    // 送る知らせが無くても、受け取った印は返す（返さないと、相手が送り直し続ける）
    if (out.empty() && m_isAckPending)
    {
        out.push_back(MakeOutgoingHeader());
        ++m_stats.ackOnlySends;
    }

    // 何か送れば、それに受け取った印が載っている
    if (!out.empty()) m_isAckPending = false;
}

bool ReliableChannel::OnReceive(bool hasMessage, uint16_t sequence, bool hasAck, uint16_t ack, uint32_t ackBits, uint32_t nowMs)
{
    if (hasAck) ApplyAck(ack, ackBits, nowMs);
    if (!hasMessage) return false;

    // 重複でも印は返す（前に返した印が落ちたので、相手が送り直してきている）
    m_isAckPending = true;

    const bool isNew = MarkReceived(sequence);
    if (isNew) ++m_stats.delivered;
    else ++m_stats.duplicates;
    return isNew;
}

uint32_t ReliableChannel::GetResendIntervalMs() const
{
    const float intervalMs = m_rttMs * RESEND_RTT_SCALE;
    return static_cast<uint32_t>(std::clamp(intervalMs, static_cast<float>(MIN_RESEND_MS), static_cast<float>(MAX_RESEND_MS)));
}

bool ReliableChannel::CanAssignSequence() const
{
    if (m_inFlight.empty()) return true;
    const uint16_t span = static_cast<uint16_t>(m_nextSequence - m_inFlight.front().sequence);
    return span < WINDOW;
}

ReliableChannel::Outgoing ReliableChannel::MakeOutgoingHeader() const
{
    Outgoing datagram;
    datagram.hasAck = m_hasReceived;
    datagram.ack = m_latestReceived;
    datagram.ackBits = m_receivedBits;
    return datagram;
}

void ReliableChannel::ApplyAck(uint16_t ack, uint32_t ackBits, uint32_t nowMs)
{
    for (auto it = m_inFlight.begin(); it != m_inFlight.end();)
    {
        if (it->sendCount > 0 && IsAcked(it->sequence, ack, ackBits))
        {
            const uint32_t ackMs = static_cast<uint32_t>((std::max)(static_cast<int32_t>(nowMs - it->firstSentMs), 0));
            ++m_stats.acked;
            m_stats.lastAckMs = ackMs;
            m_stats.maxAckMs = (std::max)(m_stats.maxAckMs, ackMs);
            m_stats.totalAckMs += ackMs;

            // 1回しか送っていないものだけで往復時間を測る（送り直したものは、どちらへの確認か分からない）
            if (it->sendCount == 1)
            {
                m_rttMs += (static_cast<float>(ackMs) - m_rttMs) * RTT_SMOOTHING;
            }
            it = m_inFlight.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

bool ReliableChannel::IsAcked(uint16_t sequence, uint16_t ack, uint32_t ackBits)
{
    if (sequence == ack) return true;
    if (!IsReliableSequenceNewer(ack, sequence)) return false;

    const uint16_t distance = static_cast<uint16_t>(ack - sequence); // 1〜
    return distance <= 32 && ((ackBits >> (distance - 1)) & 1u) != 0;
}

bool ReliableChannel::MarkReceived(uint16_t sequence)
{
    if (!m_hasReceived)
    {
        m_hasReceived = true;
        m_latestReceived = sequence;
        m_receivedBits = 0;
        return true;
    }

    if (sequence == m_latestReceived) return false;

    if (IsReliableSequenceNewer(sequence, m_latestReceived))
    {
        // 一番新しい番号が進んだ分だけ、印をずらす（前の一番新しい番号も印に入る）
        const uint16_t shift = static_cast<uint16_t>(sequence - m_latestReceived);
        m_receivedBits = (shift >= 32) ? 0u : (m_receivedBits << shift);
        if (shift <= 32) m_receivedBits |= 1u << (shift - 1);
        m_latestReceived = sequence;
        return true;
    }

    // 古い番号：印の範囲の外なら、もう受け取っている（送り手は WINDOW 個より先へ進まないので、範囲の外の新しい知らせは来ない）
    const uint16_t distance = static_cast<uint16_t>(m_latestReceived - sequence);
    if (distance > 32) return false;

    const uint32_t bit = 1u << (distance - 1);
    if ((m_receivedBits & bit) != 0) return false;
    m_receivedBits |= bit;
    return true;
}
