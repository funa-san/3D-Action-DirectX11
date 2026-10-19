#include "ServerViewSync.h"
#include "ClockSync.h"

#include <algorithm>

void ServerViewSync::Reset()
{
    m_queue.clear();
    m_latest.reset();
    m_latestSequence = 0;
    m_rejectedCount = 0;
}

void ServerViewSync::Enqueue(const PacketServerEcho& echo, uint32_t applyLocalMs)
{
    m_queue.push_back({ echo, applyLocalMs });
}

void ServerViewSync::Update(uint32_t nowLocalMs, const ClockSync& clock)
{
    // 反映する時刻が来たものを、その時刻の順に当てる（揺れで預けた順と入れ替わることがある）
    const auto isDue = [nowLocalMs](const QueuedEcho& queued)
        {
            return static_cast<int32_t>(nowLocalMs - queued.applyLocalMs) >= 0;
        };
    const auto dueEnd = std::stable_partition(m_queue.begin(), m_queue.end(), isDue);
    std::stable_sort(m_queue.begin(), dueEnd, [](const QueuedEcho& a, const QueuedEcho& b)
        {
            return static_cast<int32_t>(a.applyLocalMs - b.applyLocalMs) < 0;
        });

    for (auto it = m_queue.begin(); it != dueEnd; ++it)
    {
        Apply(it->packet, nowLocalMs, clock);
    }
    m_queue.erase(m_queue.begin(), dueEnd);
}

void ServerViewSync::Apply(const PacketServerEcho& echo, uint32_t nowLocalMs, const ClockSync& clock)
{
    // 古い状態には戻さない。同じ連番は「受け付けた／弾いた」だけが変わった知らせなので当てる
    if (m_latest && static_cast<int32_t>(echo.sequence - m_latestSequence) < 0) return;

    const bool wasAccepted = !m_latest || m_latest->isLastAccepted;

    ServerView view;
    view.pose.posX = echo.posX;
    view.pose.posY = echo.posY;
    view.pose.posZ = echo.posZ;
    view.pose.rotX = echo.rotX;
    view.pose.rotY = echo.rotY;
    view.pose.rotZ = echo.rotZ;
    view.stateLocalMs = clock.ToLocalMs(echo.sendTimeMs);
    view.uplinkMs = static_cast<uint32_t>((std::max)(static_cast<int32_t>(echo.receivedServerMs - echo.sendTimeMs), 0));
    view.arrivedLocalMs = nowLocalMs;
    view.isLastAccepted = (echo.isLastAccepted != 0);

    if (wasAccepted && !view.isLastAccepted) ++m_rejectedCount;

    m_latest = view;
    m_latestSequence = echo.sequence;
}
