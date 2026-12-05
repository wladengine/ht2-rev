#pragma once

namespace map_overlay {
void Configure();
void ReleaseImages();
bool DrawRoads(BYTE* surface, const BYTE* roads, int count, bool reveal,
               double scale, double ox, double oy, bool zoom);
bool DrawVehicle(BYTE* surface, double x, double y, BYTE* image);
}
