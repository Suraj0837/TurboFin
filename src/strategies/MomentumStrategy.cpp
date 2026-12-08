#include "strategies/MomentumStrategy.hpp"
#include <numeric>
#include <cmath>
#include <stdexcept>

namespace abides {

void MomentumStrategy::validate_config(const MomentumStrategyConfig& cfg) {
    if (cfg.short_window == 0) {
        throw std::invalid_argument("short_window must be strictly positive (> 0)");
    }
    if (cfg.long_window < cfg.short_window) {
        throw std::invalid_argument("long_window must be greater than or equal to short_window");
    }
    if (cfg.threshold < 0.0) {
        throw std::invalid_argument("threshold must be non-negative (>= 0.0)");
    }
    if (cfg.quantity_mode == MomentumQuantityMode::FIXED && cfg.order_quantity <= 0) {
        throw std::invalid_argument("order_quantity must be strictly positive in FIXED mode");
    }
    if (cfg.quantity_mode == MomentumQuantityMode::UNIFORM_RANDOM) {
        if (cfg.min_quantity <= 0) {
            throw std::invalid_argument("min_quantity must be strictly positive in UNIFORM_RANDOM mode");
        }
        if (cfg.max_quantity < cfg.min_quantity) {
            throw std::invalid_argument("max_quantity must be greater than or equal to min_quantity");
        }
    }
    if (cfg.tick_size <= 0) {
        throw std::invalid_argument("tick_size must be strictly positive (> 0)");
    }
}

MomentumStrategy::MomentumStrategy(const MomentumStrategyConfig& config)
    : config_(config) {
    validate_config(config_);

    if (config_.external_rng != nullptr) {
        active_rng_ = config_.external_rng;
    } else {
        owned_rng_ = std::make_unique<RandomGenerator>(config_.seed);
        active_rng_ = owned_rng_.get();
    }
}

MomentumStrategy::MomentumStrategy(size_t short_window, size_t long_window,
                                   Quantity order_quantity,
                                   MomentumQuantityMode quantity_mode,
                                   double threshold) {
    config_.short_window = short_window;
    config_.long_window = long_window;
    config_.order_quantity = order_quantity;
    config_.quantity_mode = quantity_mode;
    config_.threshold = threshold;
    validate_config(config_);

    owned_rng_ = std::make_unique<RandomGenerator>(config_.seed);
    active_rng_ = owned_rng_.get();
}

std::optional<double> MomentumStrategy::compute_short_sma() const {
    if (config_.short_window == 0 || price_history_.size() < config_.short_window) {
        return std::nullopt;
    }
    double sum = 0.0;
    size_t start = price_history_.size() - config_.short_window;
    for (size_t i = start; i < price_history_.size(); ++i) {
        sum += price_history_[i];
    }
    return sum / static_cast<double>(config_.short_window);
}

std::optional<double> MomentumStrategy::compute_long_sma() const {
    if (config_.long_window == 0 || price_history_.size() < config_.long_window) {
        return std::nullopt;
    }
    double sum = 0.0;
    size_t start = price_history_.size() - config_.long_window;
    for (size_t i = start; i < price_history_.size(); ++i) {
        sum += price_history_[i];
    }
    return sum / static_cast<double>(config_.long_window);
}

std::optional<double> MomentumStrategy::get_current_signal() const {
    auto short_sma = compute_short_sma();
    auto long_sma = compute_long_sma();
    if (!short_sma || !long_sma) {
        return std::nullopt;
    }
    return *short_sma - *long_sma;
}

Quantity MomentumStrategy::sample_quantity() {
    if (config_.quantity_mode == MomentumQuantityMode::FIXED) {
        return config_.order_quantity;
    }
    if (config_.min_quantity <= 0 || config_.max_quantity < config_.min_quantity) {
        return 0;
    }
    return static_cast<Quantity>(active_rng_->uniform_int(config_.min_quantity, config_.max_quantity));
}

std::vector<OrderAction> MomentumStrategy::evaluate_decision(const MarketObservation& obs) {
    // 1. Parameter validation
    if (config_.short_window == 0 || config_.long_window < config_.short_window || config_.threshold < 0.0) {
        return {};
    }
    if (config_.quantity_mode == MomentumQuantityMode::FIXED && config_.order_quantity <= 0) {
        return {};
    }
    if (config_.quantity_mode == MomentumQuantityMode::UNIFORM_RANDOM &&
        (config_.min_quantity <= 0 || config_.max_quantity < config_.min_quantity)) {
        return {};
    }

    // 2. Insufficient history guard
    if (price_history_.size() < config_.long_window) {
        return {};
    }

    // 3. Compute SMAs and signal
    auto short_sma = compute_short_sma();
    auto long_sma = compute_long_sma();
    if (!short_sma || !long_sma) {
        return {};
    }

    double diff = *short_sma - *long_sma;
    Side side;
    if (config_.threshold == 0.0) {
        // When threshold is 0.0, diff == 0.0 falls to BUY, exactly matching Python ABIDES:
        // "Edge Case: Short SMA == Long SMA -> handled by >= condition, falls to buy"
        if (diff >= 0.0) {
            side = Side::BID;
        } else {
            side = Side::ASK;
        }
    } else {
        if (diff > config_.threshold) {
            side = Side::BID;
        } else if (diff < -config_.threshold) {
            side = Side::ASK;
        } else {
            return {}; // In neutral band: HOLD (no action)
        }
    }

    // 4. Sample quantity
    Quantity qty = sample_quantity();
    if (qty <= 0) {
        return {};
    }

    // 5. Select order price based on mode and optional tick_size grid rounding
    Price order_price = 0;
    if (config_.pricing_mode == MomentumPricingMode::AT_MARKET_QUOTE) {
        if (side == Side::BID) {
            if (obs.best_ask <= 0) {
                return {}; // Missing ask quote -> cannot price aggressive BUY
            }
            Price raw_price = obs.best_ask;
            order_price = (config_.tick_size > 1)
                ? static_cast<Price>(std::round(static_cast<double>(raw_price) / config_.tick_size)) * config_.tick_size
                : raw_price;
        } else {
            if (obs.best_bid <= 0) {
                return {}; // Missing bid quote -> cannot price aggressive SELL
            }
            Price raw_price = obs.best_bid;
            order_price = (config_.tick_size > 1)
                ? static_cast<Price>(std::round(static_cast<double>(raw_price) / config_.tick_size)) * config_.tick_size
                : raw_price;
        }
    } else if (config_.pricing_mode == MomentumPricingMode::AT_MIDPOINT) {
        if (obs.best_bid <= 0 || obs.best_ask <= 0 || obs.best_ask < obs.best_bid) {
            return {};
        }
        double raw_mid = static_cast<double>(obs.best_bid) * 0.5 + static_cast<double>(obs.best_ask) * 0.5;
        order_price = static_cast<Price>(std::round(raw_mid / config_.tick_size)) * config_.tick_size;
    }

    if (order_price <= 0) {
        return {};
    }

    return {OrderAction{ActionType::SUBMIT, side, order_price, qty, 0}};
}

std::vector<OrderAction> MomentumStrategy::on_market_data(const TradingContext& ctx, const MarketObservation& obs) {
    // Missing quotes check: if touch quotes are missing, cannot evaluate or update history
    if (obs.best_bid <= 0 || obs.best_ask <= 0) {
        return {};
    }

    double mid = static_cast<double>(obs.best_bid) * 0.5 + static_cast<double>(obs.best_ask) * 0.5;
    price_history_.push_back(mid);
    last_obs_ = obs;

    // Outstanding order guard: if earlier order is still open on book, suppress new order
    // Matches Python ABIDES momentum_agent.py lines 132-133: if len(self.orders) > 0: return
    if (ctx.open_order_count > 0) {
        return {};
    }

    // If require_wakeup is set, market data only updates history; decisions are gated to on_wakeup
    if (config_.require_wakeup) {
        return {};
    }

    return evaluate_decision(obs);
}

std::vector<OrderAction> MomentumStrategy::on_wakeup(const TradingContext& ctx) {
    // Outstanding order guard: if earlier order is still open on book, suppress new order
    if (ctx.open_order_count > 0) {
        return {};
    }
    if (!last_obs_.has_value()) {
        return {};
    }
    return evaluate_decision(*last_obs_);
}

} // namespace abides
