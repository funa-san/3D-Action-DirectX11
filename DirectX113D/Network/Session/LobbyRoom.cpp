#include "Network/Session/LobbyRoom.h"

#include <algorithm>
#include <iterator>

void LobbyRoom::AddPlayer(uint8_t id)
{
    if (Contains(id)) return;

    // サーバーが入室順に通知してくるので、届いた順に並べれば全員が同じ並びになる
    m_players.push_back(id);
    m_readyStates.try_emplace(id, false);
}

void LobbyRoom::RemovePlayer(uint8_t id)
{
    std::erase(m_players, id);
    m_readyStates.erase(id);
}

bool LobbyRoom::Contains(uint8_t id) const
{
    return std::find(m_players.begin(), m_players.end(), id) != m_players.end();
}

bool LobbyRoom::SetReady(uint8_t id, bool isReady)
{
    // 退出と準備の通知が入れ違っても、いない人の状態が残らないようにする
    if (!Contains(id)) return false;

    m_readyStates[id] = isReady;
    return true;
}

bool LobbyRoom::ToggleReady(uint8_t id)
{
    // 部屋にいない人の状態は作らない（SetReady と同じ決まり）
    if (!Contains(id)) return false;

    bool& isReady = m_readyStates[id];
    isReady = !isReady;
    return isReady;
}

bool LobbyRoom::IsReady(uint8_t id) const
{
    const auto it = m_readyStates.find(id);
    return it != m_readyStates.end() && it->second;
}

int LobbyRoom::GetReadyCount() const
{
    int count = 0;
    for (uint8_t id : m_players)
    {
        if (IsReady(id)) ++count;
    }
    return count;
}

bool LobbyRoom::IsHost(uint8_t id) const
{
    return !m_players.empty() && m_players.front() == id;
}

void LobbyRoom::StartRace()
{
    m_isRaceStarted = true;

    // 途中で誰かが抜けても 1P〜4P がずれないよう、開始時点の並びを保存する
    m_raceRoster = m_players;

    // サーバーと同じく全員の準備状態を解除する
    for (auto& [id, isReady] : m_readyStates)
    {
        isReady = false;
    }
}

int LobbyRoom::GetRaceSlot(uint8_t id) const
{
    const auto it = std::find(m_raceRoster.begin(), m_raceRoster.end(), id);
    if (it == m_raceRoster.end()) return -1;

    return static_cast<int>(std::distance(m_raceRoster.begin(), it));
}

void LobbyRoom::ResetForRematch(uint8_t myId)
{
    m_isRaceStarted = false;
    m_raceRoster.clear();

    // 自分の分だけ解除する（先に戻って準備完了した人の状態を消さないため）
    m_readyStates[myId] = false;
}

void LobbyRoom::Clear()
{
    m_players.clear();
    m_readyStates.clear();
    m_raceRoster.clear();
    m_isRaceStarted = false;
}