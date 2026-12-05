#pragma once
#include "binary32.h"

namespace ht2 {
namespace physics {

struct HoldCapacity {
    float mass;
    float volume;
    float minimumMass;
};

// The mass passed to vehicle physics includes the ballast needed to reach
// the hold's minimum mass. The two demands may refer to the stored loads
// during vehicle initialization. Consume them after publishing both loads.
inline int loadCargo(HoldCapacity capacity, float& requestedVolume, float& requestedMass,
                     float& loadedVolume, float& loadedMass, float& ballast, int& state)
{
    if (!(requestedVolume > 0.f) || !(requestedMass > 0.f)) {
        loadedVolume = loadedMass = 0.f;
        ballast = capacity.minimumMass;
        return 0;
    }
    const double mass = requestedMass;
    ballast = mass < capacity.minimumMass ? storeBinary32(capacity.minimumMass - mass) : 0.f;
    const double total = mass + ballast;
    const float volumeRatio = storeBinary32(capacity.volume / static_cast<double>(requestedVolume));
    const float massRatio = storeBinary32(capacity.mass / total);
    double fraction = 1.0;
    int limit = 0;
    if (volumeRatio < 1.f || massRatio < 1.f) {
        if (volumeRatio < massRatio) {
            fraction = volumeRatio;
            limit = 1;
        } else {
            fraction = massRatio;
            limit = 2;
        }
    }
    loadedVolume = storeBinary32(fraction * requestedVolume);
    const double acceptedMass = fraction * total - ballast;
    loadedMass = storeBinary32(acceptedMass);
    if (loadedVolume > capacity.volume) loadedVolume = capacity.volume;
    if (acceptedMass > capacity.mass) loadedMass = capacity.mass;
    requestedVolume = storeBinary32(static_cast<double>(requestedVolume) - loadedVolume);
    requestedMass = storeBinary32(static_cast<double>(requestedMass) - loadedMass);
    state = 0;
    return limit;
}

} // namespace physics
} // namespace ht2
