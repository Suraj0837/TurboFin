#pragma once
#include "core/Types.hpp"
#include <cmath>
#include <stdexcept>
#include <limits>

namespace abides {

/**
 * @brief Banker's Rounding (Round-Half-to-Even) matching Python 3 `round()` contract.
 *
 * @param x Floating-point value.
 * @return int64_t Nearest integer with half-way ties rounded to the nearest even integer.
 * @throws std::invalid_argument if x is NaN.
 * @throws std::overflow_error if x is infinite or exceeds int64_t bounds.
 */
inline int64_t round_half_to_even(double x) {
    if (std::isnan(x)) {
        throw std::invalid_argument("Input cannot be NaN");
    }
    if (std::isinf(x)) {
        throw std::overflow_error("Input cannot be infinite");
    }

    // int64_t representable range is [-9223372036854775808, 9223372036854775807].
    // 2^63 is exactly 9223372036854775808.0. Any float >= 2^63 or < -2^63 is out of range.
    constexpr double two_pow_63 = 9223372036854775808.0;
    if (x >= two_pow_63 || x < -two_pow_63) {
        throw std::overflow_error("Input exceeds int64_t representational bounds");
    }

    double f = std::floor(x);
    double diff = x - f;
    if (diff == 0.5) {
        // True half-tie only occurs for |x| <= 2^52, well within int64_t representable range
        int64_t int_f = static_cast<int64_t>(f);
        return (int_f % 2 == 0) ? int_f : int_f + 1;
    }

    double rounded = std::round(x);
    if (rounded >= two_pow_63 || rounded < -two_pow_63) {
        throw std::overflow_error("Input exceeds int64_t representational bounds");
    }
    return static_cast<int64_t>(rounded);
}

/**
 * @brief Banker's Rounding (Round-Half-to-Even) to nearest discrete tick grid.
 * Matches Python 3 `round(raw_price / tick_size) * tick_size`.
 *
 * @param raw_price Floating-point or continuous target price.
 * @param tick_size Discrete tick size (must be strictly positive).
 * @return Price Discrete grid price as integer multiples of tick_size.
 * @throws std::invalid_argument if tick_size <= 0 or raw_price is NaN.
 * @throws std::overflow_error if raw_price is infinite or calculation overflows Price.
 */
inline Price round_to_tick_grid(double raw_price, Price tick_size) {
    if (tick_size <= 0) {
        throw std::invalid_argument("tick_size must be strictly positive (> 0)");
    }
    if (std::isnan(raw_price)) {
        throw std::invalid_argument("raw_price cannot be NaN");
    }
    if (std::isinf(raw_price)) {
        throw std::overflow_error("raw_price cannot be infinite");
    }

    constexpr int64_t max_price = std::numeric_limits<Price>::max();
    constexpr int64_t min_price = std::numeric_limits<Price>::min();
    const int64_t max_grid_int = max_price / tick_size;
    const int64_t min_grid_int = min_price / tick_size;

    double scaled = raw_price / static_cast<double>(tick_size);
    int64_t grid_index = round_half_to_even(scaled);

    // Bounds check strictly evaluates the rounded grid index, preventing integer overflow on grid_index * tick_size
    if (grid_index > max_grid_int || grid_index < min_grid_int) {
        throw std::overflow_error("Price exceeds supported integer representational range");
    }

    return grid_index * tick_size;
}

} // namespace abides
