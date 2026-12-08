#include "strategies/NoiseStrategy.hpp"

namespace abides {

NoiseStrategy::NoiseStrategy(const NoiseStrategyConfig& config)
    : config_(config) {
    if (config_.external_rng != nullptr) {
        active_rng_ = config_.external_rng;
    } else {
        owned_rng_ = std::make_unique<RandomGenerator>(config_.seed);
        active_rng_ = owned_rng_.get();
    }
    awakened_ = (!config_.require_wakeup && !config_.wakeup_time.has_value());
}

NoiseStrategy::NoiseStrategy(uint64_t seed, Quantity order_quantity,
                             NoiseQuantityMode quantity_mode,
                             NoiseSideMode side_mode)
    : NoiseStrategy(NoiseStrategyConfig{
          seed,
          nullptr,
          side_mode,
          quantity_mode,
          NoisePricingMode::AT_MARKET_QUOTE,
          20,
          49,
          order_quantity}) {}

std::vector<OrderAction> NoiseStrategy::on_market_data(const TradingContext& ctx, const MarketObservation& obs) {
    (void)ctx;
    last_obs_ = obs;
    if (order_attempted_) {
        return {};
    }
    if (!awakened_) {
        // Not yet awakened by on_wakeup: cache observation only, emit no order
        return {};
    }
    order_attempted_ = true;
    return evaluate_decision(obs);
}

std::vector<OrderAction> NoiseStrategy::on_wakeup(const TradingContext& ctx) {
    if (order_attempted_) {
        return {};
    }
    if (config_.wakeup_time.has_value() && ctx.current_time < *config_.wakeup_time) {
        return {};
    }
    awakened_ = true;
    if (last_obs_.has_value()) {
        order_attempted_ = true;
        return evaluate_decision(*last_obs_);
    }
    return {};
}

Side NoiseStrategy::sample_side() {
    if (config_.side_mode == NoiseSideMode::ALWAYS_BUY) {
        return Side::BID;
    }
    if (config_.side_mode == NoiseSideMode::ALWAYS_SELL) {
        return Side::ASK;
    }
    // RANDOM mode: 50% BUY (1), 50% SELL (0)
    int64_t draw = active_rng_->uniform_int(0, 1);
    return (draw == 1) ? Side::BID : Side::ASK;
}

Quantity NoiseStrategy::sample_quantity() {
    if (config_.quantity_mode == NoiseQuantityMode::FIXED) {
        return config_.order_quantity;
    }
    // UNIFORM_RANDOM mode: uniform_int in [min_quantity, max_quantity]
    if (config_.min_quantity <= 0 || config_.max_quantity < config_.min_quantity) {
        return 0;
    }
    return static_cast<Quantity>(active_rng_->uniform_int(config_.min_quantity, config_.max_quantity));
}

std::vector<OrderAction> NoiseStrategy::evaluate_decision(const MarketObservation& obs) {
    // 1. Parameter validation
    if (config_.quantity_mode == NoiseQuantityMode::FIXED && config_.order_quantity <= 0) {
        return {};
    }
    if (config_.quantity_mode == NoiseQuantityMode::UNIFORM_RANDOM &&
        (config_.min_quantity <= 0 || config_.max_quantity < config_.min_quantity)) {
        return {};
    }

    // 2. Sequential draws matching Python ABIDES placeOrder()
    // First draw: side selection
    Side side = sample_side();

    // Second draw: quantity selection
    Quantity qty = sample_quantity();
    if (qty <= 0) {
        return {};
    }

    // 3. Price selection
    Price order_price = 0;
    if (config_.pricing_mode == NoisePricingMode::AT_MARKET_QUOTE) {
        if (side == Side::BID) {
            // BUY: requires valid best_ask > 0 (crossing aggressive quote)
            if (obs.best_ask <= 0) {
                return {}; // Best ask quote absent -> NO ACTION
            }
            order_price = obs.best_ask;
        } else {
            // SELL: requires valid best_bid > 0 (crossing aggressive quote)
            if (obs.best_bid <= 0) {
                return {}; // Best bid quote absent -> NO ACTION
            }
            order_price = obs.best_bid;
        }
    } else if (config_.pricing_mode == NoisePricingMode::AT_MIDPOINT) {
        // AT_MIDPOINT: requires two-sided book
        if (obs.best_bid <= 0 || obs.best_ask <= 0) {
            return {}; // Midpoint unavailable -> NO ACTION
        }
        order_price = (obs.best_bid + obs.best_ask) / 2;
    }

    if (order_price <= 0) {
        return {};
    }

    // 4. Return single submit action
    return {OrderAction{ActionType::SUBMIT, side, order_price, qty, 0}};
}

} // namespace abides
