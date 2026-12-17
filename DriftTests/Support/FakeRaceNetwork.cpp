#include "Support/FakeRaceNetwork.h"

int FakeRaceNetwork::GetRaceSlot(uint8_t id) const
{
    const auto it = raceSlots.find(id);
    return (it != raceSlots.end()) ? it->second : -1;
}
