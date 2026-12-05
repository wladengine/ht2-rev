// Road-controlled competitors have no physical cab in which to keep a ratio.
// Driver names survive relinking the player list. The optional storage stream
// keeps a pending shift across saves without extending the stock AI chunks.
#pragma once
#include <map>
#include <string>
#include <objidl.h>
#include <cmath>
#include "../truck/rival_shift.h"

namespace freight_gears {
struct Drive {
    int model = -1;
    double last = -1;
    RivalShift shift{};
};

inline std::map<std::string,Drive>& Drivers()
{
    static std::map<std::string,Drive> drivers;
    return drivers;
}

inline double Advance(const char* name, int model, double mass, double speed, double grade,
                      double now, double dt, double request)
{
    Drive& d = Drivers()[name];
    // A newly materialised truck may return to road control at a different speed.
    if (d.model != model || now < d.last || now-d.last > dt+.00001) d=Drive{};
    bool tick = d.model != model || now != d.last;
    d.model=model;
    d.last=now;
    return Car_RivalManualStep(model,mass,speed,grade,dt,request,d.shift,tick);
}

// Version 1 is little-endian on the canonical x86 storage path. Names are
// stored as their original bytes. Ages are relative to the AI clock.
struct Record {
    char name[128];
    int model,gear;
    double age,remaining,engaged;
};
static_assert(sizeof(Record)==160,"freight gear stream layout");

inline bool Save(IStorage* storage, double now, bool enabled)
{
    const wchar_t* key=L"FreightGears1";
    IStream* stream=nullptr;
    bool ok=true;
    if (enabled) for (const auto& entry : Drivers()) {
        const Drive& d=entry.second;
        double age=now-d.last;
        if (age<0 || age>1 || entry.first.size()>=sizeof(Record::name) || d.shift.gear<2) continue;
        if (!stream && FAILED(storage->CreateStream(key,STGM_CREATE|STGM_WRITE|STGM_SHARE_EXCLUSIVE,0,0,&stream)))
            return false;
        Record r{};
        memcpy(r.name,entry.first.data(),entry.first.size());
        r.model=d.model; r.gear=d.shift.gear; r.age=age;
        r.remaining=d.shift.remaining; r.engaged=d.shift.engaged;
        ULONG written=0;
        if (FAILED(stream->Write(&r,sizeof r,&written)) || written!=sizeof r) { ok=false; break; }
    }
    if (!stream) {
        HRESULT hr=storage->DestroyElement(key);
        return SUCCEEDED(hr) || hr==STG_E_FILENOTFOUND;
    }
    stream->Release();
    if (!ok) storage->DestroyElement(key);
    return ok;
}

inline void Load(IStorage* storage, double now, bool enabled)
{
    Drivers().clear();
    IStream* stream=nullptr;
    if (!enabled || FAILED(storage->OpenStream(L"FreightGears1",nullptr,STGM_READ|STGM_SHARE_EXCLUSIVE,0,&stream))) return;
    for (;;) {
        Record r;
        ULONG bytes=0;
        HRESULT hr=stream->Read(&r,sizeof r,&bytes);
        if (SUCCEEDED(hr) && bytes==0) break;
        if (FAILED(hr) || bytes!=sizeof r || !memchr(r.name,0,sizeof r.name) || !r.name[0] ||
            r.model<0 || r.model>=80 || r.gear<2 || r.gear>=15 || !(r.age>=0 && r.age<=1) ||
            !(r.remaining>=0 && r.remaining<=.5) || !(r.engaged>=0 && r.engaged<=1) ||
            Drivers().size()>=256 || Drivers().count(r.name)) { Drivers().clear(); break; }
        Drive& d=Drivers()[r.name];
        d.model=r.model; d.last=now-r.age; d.shift={r.gear,r.remaining,r.engaged};
    }
    stream->Release();
}
}
