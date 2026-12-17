#include "Game/UI/RaceStandings.h"

#include <algorithm>

// 並べ方だけを決める関数（通信も車も知らない。テストからはこのファイルだけで使える）

int RaceStandings::SortInto(std::vector<StandingsEntry>& entries, std::array<StandingRow, MAX_RACE_PLAYERS>& rows)
{
    std::sort(entries.begin(), entries.end(), [](const StandingsEntry& a, const StandingsEntry& b)
        {
            return RaceOrder::IsAhead(a.order, b.order);
        });

    const int count = static_cast<int>((std::min)(entries.size(), rows.size()));
    for (int i = 0; i < count; ++i) rows[i] = entries[i].row;
    return count;
}

StandingsView RaceStandings::SeenBy(const StandingsView& view, int viewerSlot, int viewerBotNumber)
{
    StandingsView seen = view;
    seen.localSlot = viewerSlot;
    for (int i = 0; i < seen.count; ++i)
    {
        StandingRow& row = seen.rows[i];
        row.isMe = (row.slot == viewerSlot);
        row.botNumber = row.isMe ? viewerBotNumber : 0;
    }
    return seen;
}

int RaceStandings::RankOf(const StandingsView& view, int slot)
{
    for (int i = 0; i < view.count; ++i)
    {
        if (view.rows[i].slot == slot) return i + 1;
    }
    return 0;
}
