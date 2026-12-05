#pragma once

namespace traffic_signal {
// Announce a discretionary change on a loaded road-following vehicle.
// Lane numbers increase to the driver's right.
int Request(void* player, int occupied, int desired, double now);
// Ease lateral velocity during an announced crossing and its cancellation.
double LateralStep(void* player, int lane, double offset, double width,
                   double remaining, double step, double limit, double dt);
void Position(void* player, double laneCoordinate);
void Cancel(void* player);
int Direction(void* player, double now, bool flash);
void Draw(void* player, unsigned char* car, unsigned char* view, double now);
}
