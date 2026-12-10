#pragma once

#include <cstdint>

#if defined(_MSC_VER) && !defined(__clang__)
#define ALWAYS_INLINE __forceinline
#elif defined(__GNUC__) || defined(__clang__)
#define ALWAYS_INLINE inline __attribute__((always_inline))
#else
#define ALWAYS_INLINE inline
#endif

[[nodiscard]] constexpr uint64_t zigzag_encode(const int64_t v) noexcept {
    return (static_cast<uint64_t>(v) << 1) ^ static_cast<uint64_t>(v >> 63);
}

[[nodiscard]] constexpr int64_t zigzag_decode(const uint64_t u) noexcept {
    return static_cast<int64_t>(u >> 1) ^ -static_cast<int64_t>(u & 1);
}

/// 2 * |literal| + (literal < 0).
[[nodiscard]] constexpr uint64_t palrup_code(const int32_t literal) noexcept {
    const uint64_t magnitude = literal < 0 ? -static_cast<int64_t>(literal) : literal;
    return 2 * magnitude + (literal < 0);
}

[[nodiscard]] constexpr int32_t literal_from_palrup_code(const uint64_t code) noexcept {
    const auto magnitude = static_cast<int32_t>(code >> 1);
    return (code & 1) != 0 ? -magnitude : magnitude;
}
