#include "Game/Race/StartCountdown.h"
#include "Network/Session/IRaceNetwork.h"
#include "Engine/Core/IClock.h"

#include <algorithm>

void StartCountdown::Init(const IRaceNetwork& network, const IClock& clock)
{
    m_network = &network;
    m_clock = &clock;
    m_hasGoTime = false;
    m_goLocalMs = 0;
}

bool StartCountdown::TryResolveGoTime()
{
    if (m_hasGoTime) return false;

    if (m_network->IsOnlineMode())
    {
        // 全員の読み込みが終わると、サーバーからGOの時刻が届く
        const std::optional<uint32_t> goLocalMs = m_network->GetGoLocalTime();
        if (!goLocalMs) return false;

        m_goLocalMs = *goLocalMs;
    }
    else
    {
        m_goLocalMs = m_clock->NowMs() + OFFLINE_START_DELAY_MS;
    }

    m_hasGoTime = true;
    return true;
}

StartCountdownStep StartCountdown::Update(RaceState currentPhase, float currentTimer)
{
    StartCountdownStep step;
    step.phase = currentPhase;
    step.timer = currentTimer;

    if (!m_network || !m_clock) return step;

    if (TryResolveGoTime())
    {
        step.goResolvedMs = m_goLocalMs;
    }
    step.hasGoTime = m_hasGoTime;
    if (!m_hasGoTime) return step;

    // 残り時間は時計の差で求める（処理落ちしても、他の人と同じ瞬間にGOになる）
    const int32_t remainingMs = static_cast<int32_t>(m_goLocalMs - m_clock->NowMs());
    const float secondsUntilGo = static_cast<float>(remainingMs) / 1000.0f;

    // UIは Countdown で 2.99→0、Go で 0→-1 のタイマーを想定している
    step.timer = (std::min)(secondsUntilGo, COUNTDOWN_SEC - 0.01f);
    step.phase = ToStartPhase(secondsUntilGo);

    // 段階が変わらないまま 3,2,1 の秒が切り替わった瞬間に、2, 1 の音を鳴らす
    // （3 の音は Countdown に入った時に、呼ぶ側が鳴らす）
    step.shouldBeep = (step.phase == currentPhase) && (currentPhase == RaceState::Countdown)
        && (static_cast<int>(currentTimer) != static_cast<int>(step.timer));
    return step;
}

std::optional<uint32_t> StartCountdown::GetGoLocalTime() const
{
    return m_hasGoTime ? std::optional<uint32_t>(m_goLocalMs) : std::nullopt;
}

RaceState StartCountdown::ToStartPhase(float secondsUntilGo)
{
    if (secondsUntilGo > COUNTDOWN_SEC)   return RaceState::WaitSync;
    if (secondsUntilGo > 0.0f)            return RaceState::Countdown;
    if (secondsUntilGo > -GO_DISPLAY_SEC) return RaceState::Go;
    return RaceState::Racing;
}
