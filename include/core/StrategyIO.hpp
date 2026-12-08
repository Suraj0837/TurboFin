#pragma once
#include "core/Types.hpp"
#include "core/Domain.hpp"

namespace abides {

struct TradingContext {
    const SimTime current_time;
    const Cash cash;
    const Quantity position;
    const size_t open_order_count = 0;
    // Provides safe, read-only values. DOES NOT contain pointers to Kernel or Exchange.
};

} // namespace abides
