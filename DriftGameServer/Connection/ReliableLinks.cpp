#include "Connection/ReliableLinks.h"

void ReliableLinks::Send(uint8_t clientId, const void* data, size_t size)
{
    // 大きいものは RUDP では運ばない（アイテムの知らせは数十バイト。大きいものは TCP で送る）
    if (size == 0 || size > MAX_RELIABLE_PAYLOAD) return;
    m_channels[clientId].Queue(data, size);
}

bool ReliableLinks::OnReceive(uint8_t clientId, const PacketReliable& head, uint64_t nowMs)
{
    const bool hasMessage = (head.flags & RELIABLE_HAS_MESSAGE) != 0;
    const bool hasAck = (head.flags & RELIABLE_HAS_ACK) != 0;

    // 部品の時刻は 32bit（差だけを使うので、64bit の下位をそのまま使ってよい）
    return m_channels[clientId].OnReceive(hasMessage, head.sequence, hasAck, head.ack, head.ackBits, static_cast<uint32_t>(nowMs));
}

void ReliableLinks::CollectOutgoing(uint64_t nowMs, std::vector<Outgoing>& out)
{
    out.clear();
    for (auto& [clientId, channel] : m_channels)
    {
        channel.CollectOutgoing(static_cast<uint32_t>(nowMs), m_scratch);
        for (ReliableChannel::Outgoing& datagram : m_scratch)
        {
            out.push_back({ clientId, std::move(datagram) });
        }
    }
}

const ReliableChannel* ReliableLinks::Find(uint8_t clientId) const
{
    const auto it = m_channels.find(clientId);
    return (it != m_channels.end()) ? &it->second : nullptr;
}
