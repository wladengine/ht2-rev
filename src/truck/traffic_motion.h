#pragma once

#include <cstdint>

namespace traffic_motion {
// WMOT uses four little-endian 32-bit words followed by six binary32 values.
struct Snapshot {
    std::int32_t model;
    std::int32_t halfLane;
    std::int32_t targetLane;
    std::uint32_t targetOrdered;
    float linear[3];
    float angular[3];
};
static_assert(sizeof(Snapshot) == 40, "WMOT record size");

bool Capture(unsigned char* player, Snapshot& state);
bool Take(unsigned char* player, int model, Snapshot& state);
void Forget(unsigned char* player);
void DiscardUnloaded();
}
