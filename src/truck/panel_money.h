#pragma once

#include <cmath>
#include <cstdio>
#include <cstring>

namespace panel_money {

// Keep the game's whole-dollar display. Account balances and order rewards are
// doubles, including after loading a save. Do not narrow them to an integer.
inline void Format(char (&out)[160], double amount, bool group) {
    if (!std::isfinite(amount)) {
        std::strcpy(out, "--");
        return;
    }
    if (std::fabs(amount) >= 1e19) {
        std::sprintf(out, "$%.8g", amount);
        return;
    }
    char digits[32];
    std::sprintf(digits, "%.0f", std::floor(std::fabs(amount)));
    char* dst = out;
    *dst++ = '$';
    if (amount <= -1.0) *dst++ = '-';
    const size_t length = std::strlen(digits);
    for (size_t i = 0; i < length; ++i) {
        if (group && i && (length - i) % 3 == 0) *dst++ = ' ';
        *dst++ = digits[i];
    }
    *dst = 0;
}

}
