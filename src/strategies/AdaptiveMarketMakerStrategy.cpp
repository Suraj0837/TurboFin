#include "strategies/AdaptiveMarketMakerStrategy.hpp"
#include <cmath>
#include <stdexcept>
#include <algorithm>

namespace abides {

namespace {

// Ties-to-even rounding matching Python 3 round() contract (banker's rounding)
inline int64_t round_half_to_even(double x) {
    double f = std::floor(x);
    double diff = x - f;
    if (std::abs(diff - 0.5) < 1e-9) {
        int64_t int_f = static_cast<int64_t>(f);
        return (int_f % 2 == 0) ? int_f : int_f + 1;
    }
    return static_cast<int64_t>(std::round(x));
}

} // anonymous namespace

AdaptiveMarketMakerStrategy::AdaptiveMarketMakerStrategy(const AdaptiveMarketMakerConfig& config)
    : config_(config),
      last_spread_(config.window_size),
      window_size_(config.window_size) {
    validate_config(config_);
    buy_order_size_ = config_.min_order_size;
    sell_order_size_ = config_.min_order_size;
    update_ladder_spacing();
}

AdaptiveMarketMakerStrategy::AdaptiveMarketMakerStrategy(size_t num_ticks,
                                                         double window_size,
                                                         Quantity min_order_size,
                                                         Price tick_size) {
    config_.num_ticks = num_ticks;
    config_.window_size = window_size;
    config_.min_order_size = min_order_size;
    config_.tick_size = tick_size;
    last_spread_ = window_size;
    window_size_ = window_size;
    validate_config(config_);
    buy_order_size_ = config_.min_order_size;
    sell_order_size_ = config_.min_order_size;
    update_ladder_spacing();
}

void AdaptiveMarketMakerStrategy::validate_config(const AdaptiveMarketMakerConfig& cfg) {
    if (cfg.num_ticks == 0) {
        throw std::invalid_argument("AdaptiveMarketMakerConfig: num_ticks must be >= 1");
    }
    if (cfg.window_size <= 0.0 || std::isnan(cfg.window_size) || std::isinf(cfg.window_size)) {
        throw std::invalid_argument("AdaptiveMarketMakerConfig: window_size must be positive and finite");
    }
    if (cfg.level_spacing <= 0.0 || std::isnan(cfg.level_spacing) || std::isinf(cfg.level_spacing)) {
        throw std::invalid_argument("AdaptiveMarketMakerConfig: level_spacing must be positive and finite");
    }
    if (cfg.spread_alpha < 0.0 || cfg.spread_alpha > 1.0 || std::isnan(cfg.spread_alpha)) {
        throw std::invalid_argument("AdaptiveMarketMakerConfig: spread_alpha must be in [0.0, 1.0]");
    }
    if (cfg.min_order_size < 1) {
        throw std::invalid_argument("AdaptiveMarketMakerConfig: min_order_size must be >= 1");
    }
    if (cfg.pov < 0.0 || cfg.pov > 1.0 || std::isnan(cfg.pov)) {
        throw std::invalid_argument("AdaptiveMarketMakerConfig: pov must be in [0.0, 1.0]");
    }
    if (cfg.skew_beta < 0.0 || std::isnan(cfg.skew_beta) || std::isinf(cfg.skew_beta)) {
        throw std::invalid_argument("AdaptiveMarketMakerConfig: skew_beta must be >= 0.0 and finite");
    }
    if (cfg.backstop_quantity < 0) {
        throw std::invalid_argument("AdaptiveMarketMakerConfig: backstop_quantity must be >= 0");
    }
    if (cfg.tick_size < 1) {
        throw std::invalid_argument("AdaptiveMarketMakerConfig: tick_size must be >= 1");
    }
    if (cfg.price_skew_param.has_value()) {
        if (*cfg.price_skew_param < 0.0 || std::isnan(*cfg.price_skew_param) || std::isinf(*cfg.price_skew_param)) {
            throw std::invalid_argument("AdaptiveMarketMakerConfig: price_skew_param must be >= 0.0 and finite");
        }
    }
}

void AdaptiveMarketMakerStrategy::set_num_ticks(size_t n) {
    if (n == 0) throw std::invalid_argument("num_ticks must be >= 1");
    config_.num_ticks = n;
}

void AdaptiveMarketMakerStrategy::set_window_size(double w) {
    if (w <= 0.0 || std::isnan(w) || std::isinf(w)) throw std::invalid_argument("window_size must be positive");
    config_.window_size = w;
    window_size_ = w;
    last_spread_ = w;
    update_ladder_spacing();
}

void AdaptiveMarketMakerStrategy::set_level_spacing(double s) {
    if (s <= 0.0 || std::isnan(s) || std::isinf(s)) throw std::invalid_argument("level_spacing must be positive");
    config_.level_spacing = s;
    update_ladder_spacing();
}

void AdaptiveMarketMakerStrategy::set_spread_alpha(double a) {
    if (a < 0.0 || a > 1.0 || std::isnan(a)) throw std::invalid_argument("spread_alpha must be in [0.0, 1.0]");
    config_.spread_alpha = a;
}

void AdaptiveMarketMakerStrategy::set_min_order_size(Quantity q) {
    if (q < 1) throw std::invalid_argument("min_order_size must be >= 1");
    config_.min_order_size = q;
    buy_order_size_ = std::max(buy_order_size_, q);
    sell_order_size_ = std::max(sell_order_size_, q);
}

void AdaptiveMarketMakerStrategy::set_pov(double p) {
    if (p < 0.0 || p > 1.0 || std::isnan(p)) throw std::invalid_argument("pov must be in [0.0, 1.0]");
    config_.pov = p;
}

void AdaptiveMarketMakerStrategy::set_skew_beta(double b) {
    if (b < 0.0 || std::isnan(b) || std::isinf(b)) throw std::invalid_argument("skew_beta must be >= 0.0");
    config_.skew_beta = b;
}

void AdaptiveMarketMakerStrategy::set_backstop_quantity(Quantity q) {
    if (q < 0) throw std::invalid_argument("backstop_quantity must be >= 0");
    config_.backstop_quantity = q;
}

void AdaptiveMarketMakerStrategy::set_price_skew_param(std::optional<double> param) {
    if (param.has_value() && (*param < 0.0 || std::isnan(*param) || std::isinf(*param))) {
        throw std::invalid_argument("price_skew_param must be >= 0.0");
    }
    config_.price_skew_param = param;
}

void AdaptiveMarketMakerStrategy::set_tick_size(Price ts) {
    if (ts < 1) throw std::invalid_argument("tick_size must be >= 1");
    config_.tick_size = ts;
}

void AdaptiveMarketMakerStrategy::set_cancel_on_quote(bool c) {
    config_.cancel_on_quote = c;
}

void AdaptiveMarketMakerStrategy::set_require_wakeup(bool req) {
    config_.require_wakeup = req;
}

void AdaptiveMarketMakerStrategy::set_fixed_transacted_volume(Quantity v) {
    config_.fixed_transacted_volume = v;
}

void AdaptiveMarketMakerStrategy::reset_state() {
    last_mid_ = std::nullopt;
    last_spread_ = config_.window_size;
    window_size_ = config_.window_size;
    buy_order_size_ = config_.min_order_size;
    sell_order_size_ = config_.min_order_size;
    current_transacted_volume_ = 0;
    last_obs_ = std::nullopt;
    update_ladder_spacing();
}

double AdaptiveMarketMakerStrategy::compute_sigmoid(double x, double beta) {
    if (beta == 0.0) {
        return 0.5;
    }
    // Numerically stable sigmoid function: exp-normalize trick
    if (x >= 0.0) {
        double z = std::exp(-beta * x);
        return 1.0 / (1.0 + z);
    } else {
        double z = std::exp(beta * x);
        return z / (1.0 + z);
    }
}

void AdaptiveMarketMakerStrategy::update_spread_ewma(Price spread) {
    if (config_.is_adaptive) {
        double spread_ewma = config_.spread_alpha * static_cast<double>(spread) +
                             (1.0 - config_.spread_alpha) * last_spread_;
        last_spread_ = spread_ewma;
        window_size_ = spread_ewma;
        update_ladder_spacing();
    }
}

void AdaptiveMarketMakerStrategy::update_ladder_spacing() {
    double base_window = config_.is_adaptive ? window_size_ : config_.window_size;
    double raw_spacing = config_.level_spacing * base_window;
    if (raw_spacing >= static_cast<double>(std::numeric_limits<Price>::max()) || std::isinf(raw_spacing)) {
        ladder_spacing_ = std::numeric_limits<Price>::max();
        return;
    }
    int64_t spacing = round_half_to_even(raw_spacing);
    ladder_spacing_ = (spacing < 1) ? 1 : static_cast<Price>(spacing);
}

void AdaptiveMarketMakerStrategy::update_order_sizes(Quantity position) {
    Quantity transacted_vol = current_transacted_volume_;
    if (transacted_vol == 0 && config_.fixed_transacted_volume > 0) {
        transacted_vol = config_.fixed_transacted_volume;
    }

    Quantity qty = static_cast<Quantity>(round_half_to_even(config_.pov * static_cast<double>(transacted_vol)));

    if (config_.skew_beta == 0.0) {
        buy_order_size_ = std::max(qty, config_.min_order_size);
        sell_order_size_ = std::max(qty, config_.min_order_size);
    } else {
        double prop_sell = compute_sigmoid(static_cast<double>(position), config_.skew_beta);
        Quantity sell_size = static_cast<Quantity>(std::ceil(prop_sell * static_cast<double>(qty)));
        Quantity buy_size = static_cast<Quantity>(std::floor((1.0 - prop_sell) * static_cast<double>(qty)));

        buy_order_size_ = std::max(buy_size, config_.min_order_size);
        sell_order_size_ = std::max(sell_size, config_.min_order_size);
    }
}

std::pair<std::vector<Price>, std::vector<Price>>
AdaptiveMarketMakerStrategy::compute_ladder_prices(Price mid, Quantity buy_vol, Quantity sell_vol) const {
    Price mid_point = mid;
    if (config_.price_skew_param.has_value()) {
        double total_vol = static_cast<double>(buy_vol + sell_vol);
        if (total_vol > 0.0) {
            double trade_imbalance = (2.0 * static_cast<double>(buy_vol) / total_vol) - 1.0;
            mid_point = static_cast<Price>(round_half_to_even(static_cast<double>(mid) + trade_imbalance * (*config_.price_skew_param)));
        }
    }

    double half_window = 0.5 * window_size_;
    Price highest_bid = 0;
    Price lowest_ask = 0;

    switch (config_.anchor) {
        case MarketMakerAnchor::MIDDLE:
            highest_bid = mid_point - static_cast<Price>(std::floor(half_window));
            lowest_ask = mid_point + static_cast<Price>(std::ceil(half_window));
            break;
        case MarketMakerAnchor::BOTTOM:
            highest_bid = mid_point - 1;
            lowest_ask = mid_point + static_cast<Price>(round_half_to_even(window_size_));
            break;
        case MarketMakerAnchor::TOP:
            highest_bid = mid_point - static_cast<Price>(round_half_to_even(window_size_));
            lowest_ask = mid_point + 1;
            break;
    }

    Price step = ladder_spacing_;
    if (step > 0 && static_cast<uint64_t>(config_.num_ticks - 1) > static_cast<uint64_t>(std::numeric_limits<Price>::max()) / static_cast<uint64_t>(step)) {
        throw std::overflow_error("Ladder geometry exceeds supported Price integer range");
    }

    Price lowest_bid = highest_bid - static_cast<Price>((config_.num_ticks - 1) * step);
    Price highest_ask = lowest_ask + static_cast<Price>((config_.num_ticks - 1) * step);

    auto align_grid = [this](Price p) -> Price {
        if (config_.tick_size <= 1) return p;
        double scaled = static_cast<double>(p) / static_cast<double>(config_.tick_size);
        // Ties-to-even rounding matching Python 3 round() contract
        int64_t rounded = round_half_to_even(scaled);
        return rounded * config_.tick_size;
    };

    highest_bid = align_grid(highest_bid);
    lowest_bid = align_grid(lowest_bid);
    lowest_ask = align_grid(lowest_ask);
    highest_ask = align_grid(highest_ask);

    std::vector<Price> bids;
    bids.reserve(config_.num_ticks);
    for (size_t i = 0; i < config_.num_ticks; ++i) {
        Price raw = lowest_bid + static_cast<Price>(i * step);
        Price aligned = align_grid(raw);
        if (aligned <= 0) {
            aligned = config_.tick_size;
        }
        bids.push_back(aligned);
    }

    std::vector<Price> asks;
    asks.reserve(config_.num_ticks);
    for (size_t i = 0; i < config_.num_ticks; ++i) {
        Price raw = lowest_ask + static_cast<Price>(i * step);
        Price aligned = align_grid(raw);
        if (aligned <= 0) {
            aligned = config_.tick_size;
        }
        asks.push_back(aligned);
    }

    return {bids, asks};
}

std::vector<OrderAction>
AdaptiveMarketMakerStrategy::generate_ladder_actions(const TradingContext& ctx, Price mid) {
    update_order_sizes(ctx.position);

    Quantity buy_vol = 0;
    Quantity sell_vol = 0;
    if (last_obs_.has_value()) {
        buy_vol = last_obs_->bid_volume;
        sell_vol = last_obs_->ask_volume;
    }

    auto [bids, asks] = compute_ladder_prices(mid, buy_vol, sell_vol);

    std::vector<OrderAction> actions;
    // Estimated capacity: 1 cancel + 2 * num_ticks submits
    actions.reserve(1 + bids.size() + asks.size());

    // Step 1: Cancellation of existing resting orders if cancel_on_quote is active
    if (config_.cancel_on_quote) {
        actions.push_back(OrderAction{
            ActionType::CANCEL,
            Side::BID, // side is unused for cancel-all
            0,
            0,
            0 // target_order_id = 0 triggers cancel_all_open_orders
        });
    }

    // Step 2: Bid ladder placement
    if (!bids.empty()) {
        if (config_.backstop_quantity != 0) {
            // Level 0 (outermost bid) receives backstop_quantity
            actions.push_back(OrderAction{
                ActionType::SUBMIT,
                Side::BID,
                bids[0],
                config_.backstop_quantity,
                0
            });
            for (size_t i = 1; i < bids.size(); ++i) {
                actions.push_back(OrderAction{
                    ActionType::SUBMIT,
                    Side::BID,
                    bids[i],
                    buy_order_size_,
                    0
                });
            }
        } else {
            for (Price bid_price : bids) {
                actions.push_back(OrderAction{
                    ActionType::SUBMIT,
                    Side::BID,
                    bid_price,
                    buy_order_size_,
                    0
                });
            }
        }
    }

    // Step 3: Ask ladder placement
    if (!asks.empty()) {
        if (config_.backstop_quantity != 0) {
            // Inner levels receive sell_order_size_
            for (size_t i = 0; i + 1 < asks.size(); ++i) {
                actions.push_back(OrderAction{
                    ActionType::SUBMIT,
                    Side::ASK,
                    asks[i],
                    sell_order_size_,
                    0
                });
            }
            // Outermost ask (index asks.size() - 1) receives backstop_quantity
            actions.push_back(OrderAction{
                ActionType::SUBMIT,
                Side::ASK,
                asks.back(),
                config_.backstop_quantity,
                0
            });
        } else {
            for (Price ask_price : asks) {
                actions.push_back(OrderAction{
                    ActionType::SUBMIT,
                    Side::ASK,
                    ask_price,
                    sell_order_size_,
                    0
                });
            }
        }
    }

    return actions;
}

std::vector<OrderAction>
AdaptiveMarketMakerStrategy::on_market_data(const TradingContext& ctx, const MarketObservation& obs) {
    last_obs_ = obs;

    if (obs.best_bid > 0 && obs.best_ask > 0 && obs.best_ask > obs.best_bid) {
        Price mid = obs.best_bid + (obs.best_ask - obs.best_bid) / 2;
        last_mid_ = mid;
        Price spread = obs.best_ask - obs.best_bid;
        update_spread_ewma(spread);
    }

    if (!config_.require_wakeup && last_mid_.has_value()) {
        return generate_ladder_actions(ctx, *last_mid_);
    }

    return {};
}

std::vector<OrderAction>
AdaptiveMarketMakerStrategy::on_wakeup(const TradingContext& ctx) {
    if (!last_mid_.has_value()) {
        return {};
    }
    return generate_ladder_actions(ctx, *last_mid_);
}

} // namespace abides
