#include "Text.h"

namespace Doom
{
std::string hexString(int value)
{
    constexpr auto digits = std::string_view {"0123456789ABCDEF"};

    auto out = std::string {};

    if (value < 0)
        out += '-';

    // 0u - x rather than -x: the same modular negation (INT_MIN included), without
    // MSVC's C4146 for a unary minus on an unsigned operand.
    auto magnitude = value < 0 ? 0u - static_cast<unsigned int>(value)
                               : static_cast<unsigned int>(value);

    auto reversed = std::string {};

    do
    {
        reversed += digits[magnitude & 0xF];
        magnitude >>= 4;
    } while (magnitude != 0);

    out.append(reversed.rbegin(), reversed.rend());
    return out;
}
} // namespace Doom
