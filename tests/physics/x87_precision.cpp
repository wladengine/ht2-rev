// Match the 53-bit x87 precision of the Windows comparison fixture.
// Linux initializes a new i386 process with a 64-bit significand.
#if !defined(__i386__) || !defined(__linux__)
#error The x87 precision fixture requires 32-bit Linux
#endif

namespace {
struct SetX87Precision {
    SetX87Precision()
    {
        unsigned short control;
        asm volatile("fnstcw %0" : "=m"(control));
        control = (control & ~0x0300u) | 0x0200u;
        asm volatile("fldcw %0" : : "m"(control));
    }
} setPrecisionBeforeMain;
}
