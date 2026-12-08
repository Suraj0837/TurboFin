#include "strategies/ValueStrategy.hpp"

namespace abides {

ValueStrategy::ValueStrategy(const ValueStrategyConfig& config)
    : config_(config) {}

ValueStrategy::ValueStrategy(Price fundamental_value, Quantity order_quantity, Price threshold,
                             ValuePricingMode pricing_mode, ReferencePricePolicy ref_policy)
    : config_{fundamental_value, order_quantity, threshold, pricing_mode, ref_policy} {}

std::vector<OrderAction> ValueStrategy::on_market_data(const TradingContext& ctx, const MarketObservation& obs) {
    (void)ctx;
    last_obs_ = obs;
    return evaluate_decision(obs);
}

std::vector<OrderAction> ValueStrategy::on_wakeup(const TradingContext& ctx) {
    (void)ctx;
    if (last_obs_.has_value()) {
        return evaluate_decision(*last_obs_);
    }
    return {};
}

std::optional<Price> ValueStrategy::determine_reference_price(const MarketObservation& obs) const {
    // 1. Two-sided book: midpoint exists
    if (obs.best_bid > 0 && obs.best_ask > 0) {
        return (obs.best_bid + obs.best_ask) / 2;
    }

    // 2. Fallback to last_trade_price if policy allows and valid trade price exists
    if (config_.ref_policy == ReferencePricePolicy::MIDPOINT_OR_LAST_TRADE && obs.last_trade_price > 0) {
        return obs.last_trade_price;
    }

    // 3. Otherwise reference price cannot be determined
    return std::nullopt;
}

std::vector<OrderAction> ValueStrategy::evaluate_decision(const MarketObservation& obs) const {
    // Parameter validation: fundamental value and order quantity must be strictly positive, threshold non-negative
    if (config_.fundamental_value <= 0 || config_.order_quantity <= 0 || config_.threshold < 0) {
        return {};
    }

    auto ref_opt = determine_reference_price(obs);
    if (!ref_opt.has_value() || *ref_opt <= 0) {
        return {}; // No usable market reference price
    }

    Price ref_price = *ref_opt;
    Price diff = config_.fundamental_value - ref_price;

    // Undervalued: fundamental_value > ref_price + threshold
    if (diff > config_.threshold) {
        Price order_price = config_.fundamental_value;
        if (config_.pricing_mode == ValuePricingMode::AT_MARKET_QUOTE) {
            if (obs.best_ask <= 0) {
                return {}; // Best ask quote absent: cannot price AT_MARKET_QUOTE
            }
            order_price = obs.best_ask;
        } else if (config_.pricing_mode == ValuePricingMode::AT_MIDPOINT) {
            order_price = ref_price;
        }
        return {OrderAction{ActionType::SUBMIT, Side::BID, order_price, config_.order_quantity, 0}};
    }

    // Overvalued: ref_price - fundamental_value > threshold <=> diff < -threshold
    if (diff < -config_.threshold) {
        Price order_price = config_.fundamental_value;
        if (config_.pricing_mode == ValuePricingMode::AT_MARKET_QUOTE) {
            if (obs.best_bid <= 0) {
                return {}; // Best bid quote absent: cannot price AT_MARKET_QUOTE
            }
            order_price = obs.best_bid;
        } else if (config_.pricing_mode == ValuePricingMode::AT_MIDPOINT) {
            order_price = ref_price;
        }
        return {OrderAction{ActionType::SUBMIT, Side::ASK, order_price, config_.order_quantity, 0}};
    }

    // Fairly valued or difference is exactly 0: NO ACTION
    return {};
}

} // namespace abides
