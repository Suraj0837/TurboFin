#pragma once
#include "core/ITradingStrategy.hpp"
#include "core/Types.hpp"
#include "core/Domain.hpp"
#include "core/RNG.hpp"
#include <optional>
#include <memory>
#include <vector>

namespace abides {

enum class NoiseSideMode {
    RANDOM,      // 50% BUY, 50% SELL (default Python ABIDES behavior)
    ALWAYS_BUY,  // Deterministic BUY (for unit testing)
    ALWAYS_SELL  // Deterministic SELL (for unit testing)
};

enum class NoiseQuantityMode {
    UNIFORM_RANDOM, // Samples uniformly from [min_quantity, max_quantity] (default)
    FIXED           // Uses fixed order_quantity
};

enum class NoisePricingMode {
    AT_MARKET_QUOTE, // Places at opposite touch: best_ask for BUY, best_bid for SELL (default)
    AT_MIDPOINT      // Places at midpoint (optional passive mode)
};

struct NoiseStrategyConfig {
    uint64_t seed = 42;
    RandomGenerator* external_rng = nullptr; // Canonical name: Optional external generator; if null, uses internal owned RNG
    NoiseSideMode side_mode = NoiseSideMode::RANDOM;
    NoiseQuantityMode quantity_mode = NoiseQuantityMode::UNIFORM_RANDOM;
    NoisePricingMode pricing_mode = NoisePricingMode::AT_MARKET_QUOTE;

    Quantity min_quantity = 20;   // Default ABIDES lower bound (inclusive)
    Quantity max_quantity = 49;   // Default ABIDES upper bound (inclusive, matching Python randint(20, 50))
    Quantity order_quantity = 20; // Default for FIXED quantity mode

    std::optional<SimTime> wakeup_time = std::nullopt; // Scheduled decision timestamp (matches Python ABIDES wakeup_time)
    bool require_wakeup = false; // If true, market data before on_wakeup is cached only and cannot trigger an order
};

class NoiseStrategy : public ITradingStrategy {
public:
    explicit NoiseStrategy(const NoiseStrategyConfig& config);
    explicit NoiseStrategy(uint64_t seed, Quantity order_quantity = 20,
                           NoiseQuantityMode quantity_mode = NoiseQuantityMode::FIXED,
                           NoiseSideMode side_mode = NoiseSideMode::RANDOM);

    std::vector<OrderAction> on_market_data(const TradingContext& ctx, const MarketObservation& obs) override;
    std::vector<OrderAction> on_wakeup(const TradingContext& ctx) override;

    // Configuration observers and mutators
    const NoiseStrategyConfig& get_config() const { return config_; }
    NoiseSideMode get_side_mode() const { return config_.side_mode; }
    void set_side_mode(NoiseSideMode mode) { config_.side_mode = mode; }
    NoiseQuantityMode get_quantity_mode() const { return config_.quantity_mode; }
    void set_quantity_mode(NoiseQuantityMode mode) { config_.quantity_mode = mode; }
    NoisePricingMode get_pricing_mode() const { return config_.pricing_mode; }
    void set_pricing_mode(NoisePricingMode mode) { config_.pricing_mode = mode; }
    Quantity get_order_quantity() const { return config_.order_quantity; }
    void set_order_quantity(Quantity qty) { config_.order_quantity = qty; }
    Quantity get_min_quantity() const { return config_.min_quantity; }
    Quantity get_max_quantity() const { return config_.max_quantity; }
    void set_quantity_bounds(Quantity min_q, Quantity max_q) {
        config_.min_quantity = min_q;
        config_.max_quantity = max_q;
    }
    std::optional<SimTime> get_wakeup_time() const { return config_.wakeup_time; }
    void set_wakeup_time(std::optional<SimTime> t) {
        config_.wakeup_time = t;
        if (t.has_value()) {
            awakened_ = false;
        } else if (!config_.require_wakeup) {
            awakened_ = true;
        }
    }
    bool get_require_wakeup() const { return config_.require_wakeup; }
    void set_require_wakeup(bool req) {
        config_.require_wakeup = req;
        if (req) {
            awakened_ = false;
        } else if (!config_.wakeup_time.has_value()) {
            awakened_ = true;
        }
    }

    // Observation cache observer
    const std::optional<MarketObservation>& get_last_observation() const { return last_obs_; }

    // Lifecycle observers (Phase 9B Issue C: one-order lifecycle)
    bool has_attempted() const { return order_attempted_; }
    bool is_awakened() const { return awakened_; }

protected:
    NoiseStrategyConfig config_;
    std::unique_ptr<RandomGenerator> owned_rng_;
    RandomGenerator* active_rng_ = nullptr;
    std::optional<MarketObservation> last_obs_;
    bool order_attempted_ = false;
    bool awakened_ = false;

    Side sample_side();
    Quantity sample_quantity();
    std::vector<OrderAction> evaluate_decision(const MarketObservation& obs);
};

} // namespace abides
