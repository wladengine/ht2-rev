#include <windows.h>
#include <objbase.h>
#include "../../src/ai/freight_admission.h"
#include <cstdio>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Line %d: %s\n", __LINE__, #expr); return 1; } } while (0)

int main()
{
    ILockBytes* bytes = nullptr;
    IStorage* storage = nullptr;
    CHECK(SUCCEEDED(CreateILockBytesOnHGlobal(nullptr, TRUE, &bytes)));
    CHECK(SUCCEEDED(StgCreateDocfileOnILockBytes(bytes, STGM_CREATE | STGM_READWRITE |
                                                  STGM_SHARE_EXCLUSIVE, 0, &storage)));
    using namespace freight_admission;
    auto unchanged=[](double*) {};
    Load(storage,unchanged);
    CHECK(Current().sourceTown==-1);
    Posted(1,2,0,10.,410.);
    Posted(1,2,1,40.,240.);
    CHECK(AgeFraction(1,2,0,110.,410.)==.25);
    CHECK(AgeFraction(1,2,1,140.,240.)==.5);
    CHECK(Save(storage));
    Reset();
    Load(storage,unchanged);
    CHECK(Current().sourceTown==-1 && Postings().size()==2);
    Current()={1,2,68,3,100.,240.};
    Posted(1,2,0,410.,810.);
    CHECK(Save(storage));
    Reset();
    Load(storage,unchanged);
    CHECK(Current().destination==3 && Current().closes==240. && Postings().size()==2);
    CHECK(AgeFraction(1,2,0,610.,810.)==.5);
    CHECK(AgeFraction(1,2,1,180.,280.)==.5); // Changed deadline is a stock posting without an age.
    Load(storage,[](double* t) { *t-=90.; });
    CHECK(Current().pickup==10. && Current().closes==150.);
    CHECK(AgeFraction(1,2,1,50.,150.)==.5);
    IStream* stream=nullptr;
    CHECK(SUCCEEDED(storage->OpenStream(L"FreightOffer1",nullptr,STGM_WRITE|STGM_SHARE_EXCLUSIVE,0,&stream)));
    ULARGE_INTEGER length{};
    length.QuadPart=sizeof(Window)+sizeof(Posting)-1;
    CHECK(SUCCEEDED(stream->SetSize(length)));
    stream->Release();
    Load(storage,unchanged);
    CHECK(Current().closes==240. && Postings().empty());
    Reset();
    CHECK(Save(storage));
    CHECK(storage->OpenStream(L"FreightOffer1",nullptr,STGM_READ|STGM_SHARE_EXCLUSIVE,0,&stream)==STG_E_FILENOTFOUND);
    storage->Release();
    bytes->Release();
}
