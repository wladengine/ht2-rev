#pragma once

struct KioskHireOffer {
    const char* name;
    const char* town;
    double metres;
    int market;
    int sector;
    int waitMinutes;
};

extern "C" int __cdecl Ai_KioskHireOffers(int townId, KioskHireOffer* offers, int capacity);
