#pragma once

struct RivalShift { int gear; double remaining, engaged; };
extern "C" double __cdecl Car_RivalManualStep(int type, double mass, double speed, double grade, double dt,
                                  double request, RivalShift& shift, bool newTick);
