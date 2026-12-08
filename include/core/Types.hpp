#pragma once
#include <cstdint>
#include <vector>
#include <optional>

namespace abides {

// Time is represented in nanoseconds since simulation epoch
using SimTime = uint64_t;

// Price is represented as integer ticks (e.g., 1 tick = 0.05 currency units)
// This strictly avoids floating point inaccuracies and enforces tick sizes.
using Price = int64_t;

// Quantities are exact discrete integer amounts
using Quantity = int64_t;

// Cash is represented as Cents (1/100th of the base fiat currency, e.g. $0.01).
// This strictly avoids floating point inaccuracies in monetary/accounting state.
using Cash = int64_t;

// Identifiers
using AgentId = uint32_t;
using OrderId = uint64_t;
using MessageId = uint64_t;
using RequestId = uint64_t;

enum class Side { BID, ASK };

enum class MarketSession {
    PRE_OPEN,
    CONTINUOUS_TRADING,
    POST_CLOSE,
    HALTED
};

enum class RejectionReason {
    UNKNOWN_ORDER,
    ALREADY_TERMINAL,
    INVALID_QUANTITY_OR_PRICE,
    INVALID_TICK_SIZE,
    MARKET_CLOSED,
    TRADING_HALTED
};

namespace nse {
    constexpr SimTime PRE_OPEN_START      = 32400000000000ULL; // 09:00:00.000 (ns from midnight)
    constexpr SimTime CONTINUOUS_START    = 33300000000000ULL; // 09:15:00.000 (ns from midnight)
    constexpr SimTime CONTINUOUS_END      = 55800000000000ULL; // 15:30:00.000 (ns from midnight)
    constexpr SimTime POST_CLOSE_END      = 57600000000000ULL; // 16:00:00.000 (ns from midnight)
    constexpr Price   DEFAULT_TICK_SIZE   = 5;                 // ₹0.05 statutory tick size
}

struct PriceLevelData {
    Price price = 0;
    Quantity quantity = 0;
};

struct MarketDataSnapshot {
    uint64_t sequence_number = 0;
    SimTime timestamp = 0;
    MarketSession session = MarketSession::CONTINUOUS_TRADING;
    std::optional<PriceLevelData> best_bid;
    std::optional<PriceLevelData> best_ask;
    std::vector<PriceLevelData> bids;
    std::vector<PriceLevelData> asks;
    Price last_trade_price = 0;
};

enum class SubscriptionType {
    TOP_OF_BOOK,
    DEPTH
};

} // namespace abides
