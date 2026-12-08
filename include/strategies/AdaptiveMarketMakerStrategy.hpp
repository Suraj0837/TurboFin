#pragma once
#include "core/ITradingStrategy.hpp"
#include "core/Types.hpp"
#include "core/Domain.hpp"
#include <optional>
#include <memory>
#include <vector>
#include <cstddef>
#include <cmath>
#include <stdexcept>
#include <algorithm>

namespace abides {

enum class MarketMakerAnchor {
    MIDDLE, // Highest bid = mid - floor(0.5 * window), lowest ask = mid + ceil(0.5 * window)
    BOTTOM, // Highest bid = mid - 1, lowest ask = mid + window
    TOP     // Highest bid = mid - window, lowest ask = mid + 1
};

struct AdaptiveMarketMakerConfig {
    // Ladder geometry
    bool is_adaptive = true;         // If true, window_size tracks spread EWMA
    MarketMakerAnchor anchor = MarketMakerAnchor::MIDDLE;
    size_t num_ticks = 10;           // Number of price levels on each side (default 10 in RQ1, 20 in base)
    double window_size = 50.0;       // Initial window size / spread in ticks (cents)
    double level_spacing = 5.0;      // Level spacing multiplier (default 5.0 in RQ1, 0.5 in base)
    double spread_alpha = 0.75;      // EWMA smoothing factor for spread (default 0.75 in RQ1, 0.85 in base)

    // Order sizing & inventory skew
    Quantity min_order_size = 1;     // Minimum order size per level (default 1 in RQ1, 20 in base)
    double pov = 0.025;              // Participation rate of transacted volume (default 0.025 in RQ1, 0.05 in base)
    double skew_beta = 0.0;          // Inventory skew parameter (0 = neutral / ignore inventory)
    Quantity backstop_quantity = 50000; // Outermost liquidity backstop (default 50,000 in RQ1, 0 in base)

    // Price skew / trade imbalance
    std::optional<double> price_skew_param = std::nullopt; // Price skew per unit of trade imbalance

    // Tick grid
    Price tick_size = 5;             // Price grid alignment (default 5 for Python RQ1 & NSE equity)

    // Lifecycle & execution mode
    bool cancel_on_quote = true;     // If true, emits CANCEL (target_order_id = 0) to replace ladder
    bool require_wakeup = true;      // If true, quotes emitted on on_wakeup(); on_market_data() caches & updates EWMA

    // Transacted volume input
    Quantity fixed_transacted_volume = 0; // Fixed/mock volume if external volume query unavailable
};

class AdaptiveMarketMakerStrategy : public ITradingStrategy {
public:
    explicit AdaptiveMarketMakerStrategy(const AdaptiveMarketMakerConfig& config);
    AdaptiveMarketMakerStrategy(size_t num_ticks = 10,
                                double window_size = 50.0,
                                Quantity min_order_size = 1,
                                Price tick_size = 5);

    std::vector<OrderAction> on_market_data(const TradingContext& ctx, const MarketObservation& obs) override;
    std::vector<OrderAction> on_wakeup(const TradingContext& ctx) override;

    // Fail-fast configuration validation
    static void validate_config(const AdaptiveMarketMakerConfig& cfg);

    // Getters and mutators with strict validation
    const AdaptiveMarketMakerConfig& get_config() const { return config_; }
    void set_num_ticks(size_t n);
    void set_window_size(double w);
    void set_level_spacing(double s);
    void set_spread_alpha(double a);
    void set_min_order_size(Quantity q);
    void set_pov(double p);
    void set_skew_beta(double b);
    void set_backstop_quantity(Quantity q);
    void set_price_skew_param(std::optional<double> param);
    void set_tick_size(Price ts);
    void set_cancel_on_quote(bool c);
    void set_require_wakeup(bool req);
    void set_fixed_transacted_volume(Quantity v);

    // Strategy state inspection
    std::optional<Price> get_last_mid() const { return last_mid_; }
    double get_last_spread() const { return last_spread_; }
    double get_window_size() const { return window_size_; }
    Price get_ladder_spacing() const { return ladder_spacing_; }
    Quantity get_buy_order_size() const { return buy_order_size_; }
    Quantity get_sell_order_size() const { return sell_order_size_; }
    const std::optional<MarketObservation>& get_last_observation() const { return last_obs_; }
    void set_transacted_volume(Quantity vol) { current_transacted_volume_ = vol; }
    void reset_state();

    // Ladder calculation exposed for test inspection
    std::pair<std::vector<Price>, std::vector<Price>> compute_ladder_prices(Price mid, Quantity buy_vol = 0, Quantity sell_vol = 0) const;

    // Helper: Sigmoid function
    static double compute_sigmoid(double x, double beta);

protected:
    AdaptiveMarketMakerConfig config_;
    std::optional<Price> last_mid_;
    double last_spread_ = 50.0;
    double window_size_ = 50.0;
    Price ladder_spacing_ = 5;
    Quantity buy_order_size_ = 1;
    Quantity sell_order_size_ = 1;
    Quantity current_transacted_volume_ = 0;
    std::optional<MarketObservation> last_obs_;

    void update_spread_ewma(Price spread);
    void update_ladder_spacing();
    void update_order_sizes(Quantity position);
    std::vector<OrderAction> generate_ladder_actions(const TradingContext& ctx, Price mid);
};

} // namespace abides
