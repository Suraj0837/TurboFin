#pragma once
#include "core/ITradingStrategy.hpp"
#include "core/Types.hpp"
#include "core/Domain.hpp"
#include "core/RNG.hpp"
#include <optional>
#include <memory>
#include <vector>
#include <cstddef>
#include <stdexcept>

namespace abides {

enum class MomentumPricingMode {
    AT_MARKET_QUOTE, // Places at opposite touch: best_ask for BUY, best_bid for SELL (default aggressive)
    AT_MIDPOINT      // Places at calculated integer midpoint (optional passive mode)
};

enum class MomentumQuantityMode {
    UNIFORM_RANDOM, // Samples uniformly from [min_quantity, max_quantity] (default Python ABIDES [1, 10])
    FIXED           // Uses fixed order_quantity
};

struct MomentumStrategyConfig {
    size_t short_window = 20; // Short SMA lookback window (default 20)
    size_t long_window = 50;  // Long SMA lookback window (default 50)
    double threshold = 0.0;   // Minimum difference between SMAs to trigger action (default 0.0)

    MomentumPricingMode pricing_mode = MomentumPricingMode::AT_MARKET_QUOTE;
    MomentumQuantityMode quantity_mode = MomentumQuantityMode::UNIFORM_RANDOM;

    Quantity min_quantity = 1;    // Lower bound for UNIFORM_RANDOM (inclusive, default 1)
    Quantity max_quantity = 10;   // Upper bound for UNIFORM_RANDOM (inclusive, default 10)
    Quantity order_quantity = 10; // Default for FIXED quantity mode

    Price tick_size = 1;          // Tick size grid (default 1; if > 1, prices round to nearest tick multiple)

    uint64_t seed = 42;
    RandomGenerator* external_rng = nullptr; // Optional external generator; if null, uses internal owned RNG

    bool require_wakeup = false; // If true, market data only updates history; orders emitted on on_wakeup
};

class MomentumStrategy : public ITradingStrategy {
public:
    explicit MomentumStrategy(const MomentumStrategyConfig& config);
    MomentumStrategy(size_t short_window, size_t long_window,
                     Quantity order_quantity = 10,
                     MomentumQuantityMode quantity_mode = MomentumQuantityMode::FIXED,
                     double threshold = 0.0);

    std::vector<OrderAction> on_market_data(const TradingContext& ctx, const MarketObservation& obs) override;
    std::vector<OrderAction> on_wakeup(const TradingContext& ctx) override;

    // Configuration validation
    static void validate_config(const MomentumStrategyConfig& cfg);

    // Configuration observers and mutators with strict validation
    const MomentumStrategyConfig& get_config() const { return config_; }
    size_t get_short_window() const { return config_.short_window; }
    void set_short_window(size_t w) {
        if (w == 0) throw std::invalid_argument("short_window must be strictly positive (> 0)");
        if (config_.long_window < w) throw std::invalid_argument("long_window cannot be less than short_window");
        config_.short_window = w;
    }
    size_t get_long_window() const { return config_.long_window; }
    void set_long_window(size_t w) {
        if (w < config_.short_window) throw std::invalid_argument("long_window cannot be less than short_window");
        config_.long_window = w;
    }
    double get_threshold() const { return config_.threshold; }
    void set_threshold(double t) {
        if (t < 0.0) throw std::invalid_argument("threshold must be non-negative (>= 0.0)");
        config_.threshold = t;
    }
    MomentumPricingMode get_pricing_mode() const { return config_.pricing_mode; }
    void set_pricing_mode(MomentumPricingMode mode) { config_.pricing_mode = mode; }
    MomentumQuantityMode get_quantity_mode() const { return config_.quantity_mode; }
    void set_quantity_mode(MomentumQuantityMode mode) { config_.quantity_mode = mode; }
    Quantity get_order_quantity() const { return config_.order_quantity; }
    void set_order_quantity(Quantity qty) {
        if (qty <= 0) throw std::invalid_argument("order_quantity must be strictly positive (> 0)");
        config_.order_quantity = qty;
    }
    Quantity get_min_quantity() const { return config_.min_quantity; }
    Quantity get_max_quantity() const { return config_.max_quantity; }
    void set_quantity_bounds(Quantity min_q, Quantity max_q) {
        if (min_q <= 0) throw std::invalid_argument("min_quantity must be strictly positive (> 0)");
        if (max_q < min_q) throw std::invalid_argument("max_quantity cannot be less than min_quantity");
        config_.min_quantity = min_q;
        config_.max_quantity = max_q;
    }
    Price get_tick_size() const { return config_.tick_size; }
    void set_tick_size(Price ts) {
        if (ts <= 0) throw std::invalid_argument("tick_size must be strictly positive (> 0)");
        config_.tick_size = ts;
    }
    bool get_require_wakeup() const { return config_.require_wakeup; }
    void set_require_wakeup(bool req) { config_.require_wakeup = req; }

    // Price history and observation observers
    const std::vector<double>& get_price_history() const { return price_history_; }
    const std::optional<MarketObservation>& get_last_observation() const { return last_obs_; }
    void clear_history() { price_history_.clear(); }

    // Signal and moving average analytics (for inspection and verification)
    std::optional<double> compute_short_sma() const;
    std::optional<double> compute_long_sma() const;
    std::optional<double> get_current_signal() const;

protected:
    MomentumStrategyConfig config_;
    std::unique_ptr<RandomGenerator> owned_rng_;
    RandomGenerator* active_rng_ = nullptr;
    std::vector<double> price_history_;
    std::optional<MarketObservation> last_obs_;

    Quantity sample_quantity();
    std::vector<OrderAction> evaluate_decision(const MarketObservation& obs);
};

} // namespace abides
