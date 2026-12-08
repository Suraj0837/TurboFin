#pragma once
#include <vector>
#include "core/StrategyIO.hpp"
#include "core/Domain.hpp"

namespace abides {

class ITradingStrategy {
public:
    virtual ~ITradingStrategy() = default;

    // React to new domain-level market information
    virtual std::vector<OrderAction> on_market_data(const TradingContext& ctx, const MarketObservation& obs) = 0;
    
    // React to timer-based awakenings
    virtual std::vector<OrderAction> on_wakeup(const TradingContext& ctx) = 0;
};

} // namespace abides
