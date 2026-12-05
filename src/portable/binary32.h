#pragma once
#include <cfloat>

namespace ht2 {
namespace physics {

// Reproduce the binary32 stores in the original solver. GNU-compatible
// x87 targets can retain excess precision across a cast and assignment.
inline float storeBinary32(double value)
{
#if FLT_EVAL_METHOD > 0 && (!defined(_MSC_VER) || defined(__clang__))
    volatile float stored = static_cast<float>(value);
    return stored;
#else
    return static_cast<float>(value);
#endif
}

} // namespace physics
} // namespace ht2
