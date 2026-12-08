#pragma once
#include "core/ITradingStrategy.hpp"
#include "core/Types.hpp"
#include "core/Domain.hpp"
#include <optional>

namespace abides {

enum class ValuePricingMode {
    AT_FUNDAMENTAL,   // Places limit order at fundamental_value (default: price-protected, takes liquidity if crossing)
    AT_MARKET_QUOTE,  // Places limit order at best_ask for BUY, best_bid for SELL (market-quote aggressive)
    AT_MIDPOINT       // Places limit order at calculated midpoint
};

enum class ReferencePricePolicy {
    MIDPOINT_REQUIRED,       // Requires both best_bid > 0 and best_ask > 0 (default)
    MIDPOINT_OR_LAST_TRADE   // Uses midpoint if available; falls back to last_trade_price if last_trade_price > 0
};

struct ValueStrategyConfig {
    Price fundamental_value = 0;
    Quantity order_quantity = 1;
    Price threshold = 0;
    ValuePricingMode pricing_mode = ValuePricingMode::AT_FUNDAMENTAL;
    ReferencePricePolicy ref_policy = ReferencePricePolicy::MIDPOINT_REQUIRED;
};

class ValueStrategy : public ITradingStrategy {
public:
    explicit ValueStrategy(const ValueStrategyConfig& config);
    ValueStrategy(Price fundamental_value, Quantity order_quantity, Price threshold = 0,
                  ValuePricingMode pricing_mode = ValuePricingMode::AT_FUNDAMENTAL,
                  ReferencePricePolicy ref_policy = ReferencePricePolicy::MIDPOINT_REQUIRED);

    std::vector<OrderAction> on_market_data(const TradingContext& ctx, const MarketObservation& obs) override;
    std::vector<OrderAction> on_wakeup(const TradingContext& ctx) override;

    // Configuration observers and mutators
    const ValueStrategyConfig& get_config() const { return config_; }
    Price get_fundamental_value() const { return config_.fundamental_value; }
    void set_fundamental_value(Price value) { config_.fundamental_value = value; }
    Quantity get_order_quantity() const { return config_.order_quantity; }
    void set_order_quantity(Quantity qty) { config_.order_quantity = qty; }
    Price get_threshold() const { return config_.threshold; }
    void set_threshold(Price thresh) { config_.threshold = thresh; }
    ValuePricingMode get_pricing_mode() const { return config_.pricing_mode; }
    void set_pricing_mode(ValuePricingMode mode) { config_.pricing_mode = mode; }
    ReferencePricePolicy get_reference_policy() const { return config_.ref_policy; }
    void set_reference_policy(ReferencePricePolicy policy) { config_.ref_policy = policy; }

    // Observation cache observer
    const std::optional<MarketObservation>& get_last_observation() const { return last_obs_; }

private:
    ValueStrategyConfig config_;
    std::optional<MarketObservation> last_obs_;

    std::optional<Price> determine_reference_price(const MarketObservation& obs) const;
    std::vector<OrderAction> evaluate_decision(const MarketObservation& obs) const;
};

} // namespace abides
