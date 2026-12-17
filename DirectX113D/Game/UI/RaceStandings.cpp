#include "Game/UI/RaceStandings.h"
#include "Network/Session/IRaceNetwork.h"
#include "Game/RemoteCar/RemoteCarManager.h"
#include "Game/Bot/LocalBotManager.h"
#include "Game/Bot/LocalBot.h"

namespace RaceStandings
{
    StandingsView Collect(const IRaceNetwork& net, const RemoteCarManager& remoteCars, const IRaceVehicle& localCar)
    {
        const bool isOnline = net.IsOnlineMode();
        const uint8_t myId = net.GetMyClientId();

        StandingsView view;
        view.localSlot = isOnline ? net.GetMyGridIndex() : 0;

        // 1行ずつ、何Pか・並びを決める値・回線の様子を集める
        std::vector<StandingsEntry> entries;
        entries.reserve(MAX_RACE_PLAYERS);

        StandingsEntry me;
        me.row.slot = view.localSlot;
        me.row.isMe = true;
        me.row.isLocalPlayer = true;
        me.order = RaceOrder::MakeKey(localCar);
        me.order.id = myId; // オフラインの時も、通信の窓口の ID にそろえる
        entries.push_back(me);

        if (isOnline)
        {
            for (const auto& [id, car] : remoteCars.GetCars())
            {
                const int slot = net.GetRaceSlot(id);
                if (slot < 0 || !car.drive) continue;

                // 相手の回線の様子は、届いたパケットから受け手が測った値（遅れとロス）
                StandingsEntry other;
                other.row.slot = slot;
                other.row.link = net.GetPeerLinkStats(id);
                other.row.isTimeout = car.drive->IsTimeout();
                other.order = RaceOrder::MakeKey(*car.drive);
                other.order.id = id;
                entries.push_back(other);
            }
        }

        view.count = SortInto(entries, view.rows);
        return view;
    }

    std::array<PlayerName, MAX_RACE_PLAYERS> CollectPlayerNames(const IRaceNetwork& net, const LocalBotManager& bots)
    {
        std::array<PlayerName, MAX_RACE_PLAYERS> names{};
        if (!net.IsOnlineMode()) return names;

        for (uint8_t id : net.GetPlayersInRoom())
        {
            const int slot = net.GetRaceSlot(id);
            if (slot < 0 || slot >= MAX_RACE_PLAYERS) continue;

            if (const LocalBot* bot = bots.FindByClientId(id))
            {
                names[slot].isBot = true;
                names[slot].botNumber = bot->GetNumber();
            }
        }
        return names;
    }
}
