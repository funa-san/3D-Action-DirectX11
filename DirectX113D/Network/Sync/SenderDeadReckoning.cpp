#include "Network/Sync/SenderDeadReckoning.h"

#include <cmath>

float SenderDeadReckoning::MeasureDrift(const RemoteMotion& current, uint32_t stateTimeMs) const
{
    if (!m_hasSent) return 0.0f;

    // 受け手と同じ外挿で、今の時刻まで進める
    // 時刻は 32bit の ms で一周するので、差で求める
    const float ageSec = static_cast<float>(stateTimeMs - m_lastSentStateMs) / 1000.0f;
    const RemoteMotion predicted = RemotePrediction::PredictPhysics(m_lastSent, ageSec, m_carParams);

    // 当たり判定も順位も地面の上の位置で決まるので、水平の距離で比べる
    return std::hypot(current.posX - predicted.posX, current.posZ - predicted.posZ);
}

void SenderDeadReckoning::OnSent(const RemoteMotion& sent, uint32_t stateTimeMs)
{
    m_hasSent = true;
    m_lastSent = sent;
    m_lastSentStateMs = stateTimeMs;
}