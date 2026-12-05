#pragma once
#include <objidl.h>
#include <cmath>
#include <vector>

namespace freight_admission {
// Identity of the first consignment and the warehouse offer which supplied it.
// The warehouse deadline and the delivery deadline are separate game clocks.
struct Window {
    int sourceTown, gate, cargo, destination;
    double pickup, closes;
};
static_assert(sizeof(Window)==32,"FreightOffer1 x86 stream format");
inline Window& Current() { static Window state={-1,-1,-1,-1,0.,0.}; return state; }
// One current posting per gate and vehicle class. The stock offer only saves its closing time.
struct Posting {
    int town, gate, kind, reserved;
    double opened, closes;
};
static_assert(sizeof(Posting)==32,"FreightOffer1 posting record");
inline std::vector<Posting>& Postings() { static std::vector<Posting> entries; return entries; }
inline void Posted(int town, int gate, int kind, double opened, double closes)
{
    Posting next={town,gate,kind,0,opened,closes};
    for (auto& old : Postings())
        if (old.town==town && old.gate==gate && old.kind==kind) { old=next; return; }
    Postings().push_back(next);
}
inline double AgeFraction(int town, int gate, int kind, double now, double closes)
{
    for (const auto& p : Postings())
        if (p.town==town && p.gate==gate && p.kind==kind && p.closes==closes)
            return (now-p.opened)/(closes-p.opened);
    // A stock save has the deadline only. Its shortest posting lasts 200 seconds.
    return 1.-(closes-now)/200.;
}
inline void Reset() { Current()={-1,-1,-1,-1,0.,0.}; Postings().clear(); }
inline bool Save(IStorage* stg)
{
    const auto& w=Current();
    if (w.sourceTown<0 && Postings().empty()) {
        HRESULT hr=stg->DestroyElement(L"FreightOffer1");
        return SUCCEEDED(hr) || hr==STG_E_FILENOTFOUND;
    }
    IStream* stream=nullptr;
    if (FAILED(stg->CreateStream(L"FreightOffer1",STGM_CREATE|STGM_WRITE|STGM_SHARE_EXCLUSIVE,0,0,&stream))) return false;
    ULONG written=0;
    bool ok=SUCCEEDED(stream->Write(&w,sizeof(w),&written)) && written==sizeof(w);
    for (const auto& p : Postings()) {
        if (!ok) break;
        ok=SUCCEEDED(stream->Write(&p,sizeof p,&written)) && written==sizeof p;
    }
    stream->Release();
    return ok;
}
inline void Load(IStorage* stg, void (*rebase)(double*))
{
    Reset();
    IStream* stream=nullptr;
    if (FAILED(stg->OpenStream(L"FreightOffer1",nullptr,STGM_READ|STGM_SHARE_EXCLUSIVE,0,&stream))) return;
    Window w={};
    ULONG n=0;
    if (SUCCEEDED(stream->Read(&w,sizeof(w),&n)) && n==sizeof(w)) {
        if (w.sourceTown>=0 && w.gate>=0 && std::isfinite(w.pickup) && std::isfinite(w.closes)) {
            rebase(&w.pickup);
            rebase(&w.closes);
            Current()=w;
        }
        Posting p;
        for (unsigned records=0; records<4096 && SUCCEEDED(stream->Read(&p,sizeof p,&n)) && n==sizeof p; ++records) {
            if (p.town<0 || p.gate<0 || unsigned(p.kind)>1 || !std::isfinite(p.opened) ||
                !std::isfinite(p.closes) || !(p.opened<p.closes)) continue;
            rebase(&p.opened);
            rebase(&p.closes);
            Posted(p.town,p.gate,p.kind,p.opened,p.closes);
        }
    }
    stream->Release();
}
}
