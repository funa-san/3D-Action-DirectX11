#include "Connection/ClientIdAllocator.h"

bool ClientIdAllocator::IsIdInUse(uint8_t id, const std::vector<std::unique_ptr<TcpSession>>& clients) const
{
    for (const auto& s : clients)
    {
        if (s->IsJoined() && s->GetId() == id) return true;
    }
    return false;
}

bool ClientIdAllocator::Allocate(uint8_t requestedId,
    const std::vector<std::unique_ptr<TcpSession>>& clients,
    uint8_t& outId) const
{
    if (!IsIdInUse(requestedId, clients))
    {
        outId = requestedId;
        return true;
    }

    // 衝突した場合、1〜(MAX_PLAYERS-1) の範囲で空いている最小のIDを探す
    for (int candidate = 1; candidate < MAX_PLAYERS; ++candidate)
    {
        if (!IsIdInUse(static_cast<uint8_t>(candidate), clients))
        {
            outId = static_cast<uint8_t>(candidate);
            return true;
        }
    }

    // 全ID使用中の異常事態
    return false;
}